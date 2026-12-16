#include <cstdio>
#include "NPC.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <glm/gtc/constants.hpp>
#include "environment/Farm.h"
#include "JobPlanner.h"

NPC::NPC() 
    : worldPosition(0.0f, 0.0f, 0.0f),
      worldRotation(0.0f),
      animationTime(0.0f),
      aabbSize(0.8f, 2.5f, 0.6f),
      sm(CharacterState::Idle),
      currentModelType(ModelType::Peasant1),
      modelScale(1.0f)
{
    physics.mass = 70.0f;
    physics.useGravity = true;
    
    animations[CharacterState::Idle]     = std::make_unique<IdleAnimation>();
    animations[CharacterState::Walking]  = std::make_unique<WalkAnimation>();
    animations[CharacterState::Running]  = std::make_unique<RunAnimation>();
    animations[CharacterState::Jumping]  = std::make_unique<JumpAnimation>();
    animations[CharacterState::UsingTool] = std::make_unique<ToolUseAnimation>();
    animations[CharacterState::Sitting]  = std::make_unique<IdleAnimation>();
}

NPC::~NPC() {
    skeleton.Cleanup();
}

void NPC::Init(ModelType type) {
    skeleton.Init();
    UpdateAABB();
    LoadModel(type);
}

void NPC::Init(ModelType type, std::unique_ptr<CharacterModel> loadedModel) {
    skeleton.Init();
    RestoreModel(type, std::move(loadedModel));
    UpdateAABB();
}

void NPC::LoadModel(ModelType type) {
    currentModelType = type;

    characterModel = std::make_unique<CharacterModel>();

    if (characterModel->LoadModel(type)) {
        // Scale model to approximately 2.5 units tall (matching our skeleton)
        float modelHeight = characterModel->GetModelHeight();
        if (modelHeight > 0.001f) {
            modelScale = 2.5f / modelHeight;
        }
        if (!previewAnimation.empty() && !characterModel->HasAnimation(previewAnimation)) previewAnimation.clear();
        std::cout << "[NPC] Loaded model: " << GetModelTypeName(type)
                  << " (scale: " << modelScale << ")" << std::endl;
    } else {
        std::cerr << "[NPC] Failed to load model, falling back to skeleton" << std::endl;
        characterModel.reset();
    }
}

// The clip for a state, or a stand-in clip the model has (UsingTool -> Plant). Without either,
// the bind pose plus procedural rotations is drawn, which looks like a T-pose.
std::string NPC::StateClip(CharacterState state) const {
    const std::string clip = GetCharacterStateClip(state);
    if (!characterModel || characterModel->HasAnimation(clip)) return clip;
    if (state == CharacterState::UsingTool && characterModel->HasAnimation("Plant")) return "Plant";
    if (state == CharacterState::Sitting && characterModel->HasAnimation("Idle")) return "Idle"; // seat pose is layered on
    return clip;
}

void NPC::Update(float dt) {
    if (!inBed) { // lying on a bed: held up by the mattress, not the ground
        physics.Update(dt);
        worldPosition.y += physics.velocity.y * dt;
    }
    animationTime += dt;
    AdvancePreview(dt);
    sm.Update(dt);
    actionTime += dt;
    if (emoteTimer > 0) emoteTimer = std::max(0.0f, emoteTimer - dt);
    // A one-shot intro (sitting down) hands over to its loop clip.
    if (!queuedClip.empty() && characterModel && actionTime >= characterModel->GetAnimationDuration(actionClip)) {
        PlayAction(queuedClip, true);
        queuedClip.clear();
    }
    // Sit down on arrival at a seat, stand up when the visit ends. With a real seated clip the
    // procedural seat pose stays off (the clip lowers the hips itself).
    const bool seated = activityHours > 0 && (activity.type == JobType::VisitTavern || activity.seated) && !clipSeated;
    sitAmount = std::clamp(sitAmount + (seated ? dt : -dt) / .4f, 0.0f, 1.0f);
    
    // Always update skeleton for animation data (even when rendering model)
    skeleton.ResetPose();
    
    float blendNew = sm.GetBlend();
    float blendOld = sm.GetInverseBlend();

    const auto hasClip = [this](CharacterState state) {
        return characterModel && characterModel->HasAnimation(StateClip(state));
    };
    if (!hasClip(sm.current)) animations[sm.current]->Apply(skeleton, animationTime, blendNew);
    if (sm.isTransitioning && !hasClip(sm.previous))
        animations[sm.previous]->Apply(skeleton, animationTime, blendOld);

    if (sm.current == CharacterState::Jumping && IsGrounded()) {
        sm.ChangeState(CharacterState::Idle, 0.15f); 
    }
    
    UpdateAABB();
}


void NPC::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    if (hidden && !inBed) return; // asleep indoors (a villager in bed is drawn lying on it)
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    
    if (characterModel) {
        glm::vec3 renderPos = worldPosition;
        renderPos.y -= GetGroundOffset();
        // Seated: the legs swing forward and lift the feet; lower the body so they stay on the ground.
        renderPos.y -= sitAmount * characterModel->GetSeatFit().feetRise * modelScale * worldScale;
        glm::mat4 transform = glm::translate(glm::mat4(1.0f), renderPos);
        transform = glm::rotate(transform, worldRotation, glm::vec3(0.0f, 1.0f, 0.0f));
        // In bed: on the back, face up, the head toward the model's -z (LieDown turns that to the pillow).
        if (inBed) transform = glm::rotate(transform, -glm::half_pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f));
        transform = glm::scale(transform, glm::vec3(modelScale * worldScale));

        // Offset so model's lowest point sits exactly at render position
        glm::vec3 modelMin = characterModel->GetModelMin();
        transform = glm::translate(transform, glm::vec3(0.0f, -modelMin.y, 0.0f));

        const bool preview = !previewAnimation.empty() && characterModel->HasAnimation(previewAnimation);
        vendor::AnimationPlayback playback;
        // Gesture > activity clip > walking variant (running, carrying, tired) > the state's clip.
        std::string clip = StateClip(sm.current);
        double clipTime = animationTime;
        bool loop = true;
        if (sm.current == CharacterState::Walking) {
            const std::string& variant = IsChasing() ? movementClips.run
                : traits.numCrops > 0 ? movementClips.carry
                : needs.value[NeedEnergy] < .2f ? movementClips.tired : std::string();
            if (HasClip(variant)) clip = variant;
        } else if (emoteTimer > 0 && HasClip(emoteClip) && sitAmount == 0 && !clipSeated) {
            clip = emoteClip;
        } else if (HasClip(actionClip)) {
            clip = actionClip; clipTime = actionTime; loop = actionLoop;
        }
        // Every change of clip (walk -> carry walk, idle -> sit down, a gesture, a tool) cross-fades:
        // the old clip keeps playing from where it was and fades out over kClipFade seconds.
        constexpr double kClipFade = .3;
        if (!preview && clip != shownClip) {
            if (!shownClip.empty() && HasClip(shownClip)) {
                fadeClip = shownClip; fadeClipTime = shownClipTime; fadeLoop = shownLoop; fadeStart = animationTime;
            }
            shownClip = clip;
        }
        if (!preview) { shownClipTime = clipTime; shownLoop = loop; }
        std::string previous;
        double previousTime = 0;
        float blend = 1.0f;
        if (!preview && !fadeClip.empty()) {
            const double t = (animationTime - fadeStart) / kClipFade;
            if (t >= 1 || t < 0) fadeClip.clear();
            else {
                previous = fadeClip;
                previousTime = fadeClipTime + (animationTime - fadeStart);
                blend = float(t * t * (3 - 2 * t));
            }
        }
        playback.clip = preview ? previewAnimation : clip;
        playback.previousClip = previous;
        playback.timeSeconds = preview ? previewTime : clipTime;
        playback.previousTimeSeconds = previousTime;
        playback.previousLoop = fadeLoop;
        playback.blend = preview ? 1.0f : blend;
        playback.loop = preview ? previewLoop : loop;
        playback.inPlace = true;
        lastModelTransform = transform; drawn = true;
        characterModel->Render(shader, transform, skeleton, playback, sitAmount);
    } else {
        // Fallback to skeleton rendering
        skeleton.Render(shader, GetWorldTransform());
    }
}

void NPC::LieDown() {
    // The model is drawn 2.5 units tall (see modelScale): feet at the pivot, the head toward bedHead.
    bedReturn = worldPosition; bedReturnYaw = worldRotation;
    const glm::vec2 head = glm::length(bedHead) > 1e-4f ? glm::normalize(bedHead) : glm::vec2(0, -1);
    const float length = 2.4f * worldScale;
    worldPosition = {bedSpot.x - head.x * length * .5f, bedSpot.y + GetGroundOffset() + .12f, bedSpot.z - head.y * length * .5f};
    worldRotation = std::atan2(-head.x, -head.y); // turns the model's -z (the head, lying) toward the pillow
    physics.velocity = glm::vec3(0);
    inBed = true;
    actionClip.clear(); queuedClip.clear(); handProp.clear(); clipSeated = false;
    Idle();
}

void NPC::GetUp() {
    if (!inBed) return;
    inBed = false;
    worldPosition = bedReturn; worldRotation = bedReturnYaw;
    physics.velocity = glm::vec3(0);
}

glm::mat4 NPC::GetWorldTransform() const {
    glm::mat4 transform = glm::translate(glm::mat4(1.0f), worldPosition);
    transform = glm::rotate(transform, worldRotation, glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::scale(transform, glm::vec3(worldScale));
}

void NPC::UpdateAABB() {
    glm::vec3 halfSize = aabbSize * worldScale * 0.5f;
    aabb.min = worldPosition - halfSize;
    aabb.max = worldPosition + halfSize;
}

void NPC::ApplyForce(const glm::vec3& force) {
    physics.ApplyForce(force);
}

void NPC::HandleCollision(const AABB& otherAABB) {
    if (CheckAABBCollision(aabb, otherAABB)) {
        glm::vec3 penetration = GetPenetrationVector(aabb, otherAABB);
        worldPosition += penetration;
        UpdateAABB();
        physics.ResolveCollision(penetration);
    }
}

void NPC::Move(const glm::vec3& targetPosition, float speed, float dt)
{
    previewAnimation.clear();
    glm::vec3 direction = targetPosition - worldPosition;
    direction.y = 0.0f;

    float distance = glm::length(direction);
    const float stopDistance = 0.1f;

    if (distance <= stopDistance) {
        sm.ChangeState(CharacterState::Idle, 0.25f);
        return;
    }

    glm::vec3 dir = direction / distance;

    sm.ChangeState(CharacterState::Walking, 0.15f);
    float step = std::min(speed * dt, distance);
    worldPosition += dir * step;
    float targetRotation = atan2f(dir.x, dir.z);

    float angleDiff = targetRotation - worldRotation;

    while (angleDiff > glm::pi<float>())
        angleDiff -= 2.0f * glm::pi<float>();

    while (angleDiff < -glm::pi<float>())
        angleDiff += 2.0f * glm::pi<float>();

    float rotationSpeed = 10.0f;
    worldRotation += angleDiff *
        (1.0f - expf(-rotationSpeed * dt));
}

void NPC::Listen(const glm::vec3& speaker, float dt) {
    if (hidden) return;
    if (sm.current == CharacterState::Walking) Idle();
    if (sitAmount > 0) return; // a seated guest only looks up; turning would lift them off the stool
    const glm::vec3 d = speaker - worldPosition;
    if (d.x * d.x + d.z * d.z < 1e-4f) return;
    float angleDiff = atan2f(d.x, d.z) - worldRotation;
    while (angleDiff > glm::pi<float>()) angleDiff -= 2.0f * glm::pi<float>();
    while (angleDiff < -glm::pi<float>()) angleDiff += 2.0f * glm::pi<float>();
    worldRotation += angleDiff * (1.0f - expf(-6.0f * dt));
}

void NPC::Idle() {
    previewAnimation.clear();
    sm.ChangeState(CharacterState::Idle, 0.25f);
}

void NPC::ClearJobs() {
    jobs.clear();
    activityHours = 0;
    actionClip.clear(); queuedClip.clear(); handProp.clear(); clipSeated = false;
    if (inBed) GetUp();
    hidden = false;
    route.clear(); routeX = routeZ = -1;
    workTimer = 0;
    planTimer = 0;
    errand.clear();
    Idle();
}

void NPC::FailJob(const std::string& reason) {
    route.clear(); routeX = routeZ = -1;
    if (jobs.empty()) return;
    lastJobResult = std::string(JobName(jobs.front().type)) + " failed: " + reason;
    jobs.pop_front();
    Idle();
}

bool NPC::ReadyToPlan(float dt) {
    if (IsBusy()) { planTimer = 1.0f; return false; }
    planTimer -= dt;
    if (planTimer > 0) return false;
    planTimer = 1.0f; // re-check the field once a second while idle
    errand.clear(); // whatever was asked of them is done; back to their own day
    return true;
}

bool NPC::Holds(JobType type) const {
    if (activityHours > 0 && activity.type == type) return true;
    return std::any_of(jobs.begin(), jobs.end(), [&](const Job& job) { return job.type == type; });
}

bool NPC::HoldsSpot(int spotIndex) const {
    if (spotIndex < 0) return false;
    if (activityHours > 0 && activity.spotIndex == spotIndex) return true;
    return std::any_of(jobs.begin(), jobs.end(), [&](const Job& job) { return job.spotIndex == spotIndex; });
}

int NPC::HeldSpot() const {
    if (activityHours > 0 && activity.spotIndex >= 0) return activity.spotIndex;
    for (const auto& job : jobs) if (job.spotIndex >= 0) return job.spotIndex;
    return -1;
}

void NPC::PlayAction(const std::string& clip, bool loop) {
    if (clip != actionClip || !loop) actionTime = 0;
    actionClip = clip;
    actionLoop = loop;
}

void NPC::Emote(const std::string& clip, float seconds) {
    if (!HasClip(clip) || sm.current == CharacterState::Walking) return;
    emoteClip = clip;
    emoteTimer = std::max(emoteTimer, seconds);
}

bool NPC::BoneTransform(const std::string& bone, glm::mat4& out) const {
    glm::mat4 local;
    if (!drawn || hidden || !characterModel || !characterModel->LastBoneTransform(bone, local)) return false;
    out = lastModelTransform * local;
    for (int i = 0; i < 3; ++i) out[i] = glm::vec4(glm::normalize(glm::vec3(out[i])), 0); // drop the scale
    return true;
}

std::string NPC::CurrentJobText() const {
    char text[128];
    if (activityHours > 0) {
        std::snprintf(text, sizeof text, "%s (%.1f h left)", activity.label.empty() ? JobName(activity.type) : activity.label.c_str(), activityHours);
        return text;
    }
    if (workTimer > 0) return "Working";
    if (jobs.empty()) return "Idle";
    const Job& job = jobs.front();
    if (IsActivity(job.type)) return std::string("Walking: ") + (job.label.empty() ? JobName(job.type) : job.label.c_str());
    std::snprintf(text, sizeof text, "%s tile (%d, %d)", JobName(job.type), job.x, job.z);
    return text;
}

void NPC::UpdateJobs(Farm& farm, float dt, float gameHours, float hourOfDay) {
    if (activityHours > 0) {
        // Keep facing what the activity is about (the water when fishing, the block when chopping):
        // a chat or a nudge from a passer-by may have turned the villager away mid-activity.
        const glm::vec3 look = activity.lookAt - worldPosition;
        if (!hidden && sitAmount == 0 && activity.lookAt != glm::vec3(0) && look.x * look.x + look.z * look.z > 1e-4f) {
            float turn = std::atan2(look.x, look.z) - worldRotation;
            while (turn > glm::pi<float>()) turn -= 2.0f * glm::pi<float>();
            while (turn < -glm::pi<float>()) turn += 2.0f * glm::pi<float>();
            worldRotation += turn * (1.0f - std::exp(-6.0f * dt));
        }
        activityHours -= gameHours;
        if (activityHours <= 0) {
            activityHours = 0;
            if (hidden) lastJobResult = "Woke up";
            needs.Fill(activity.fills);
            if (!activity.chore.empty()) chores.lastDone[activity.chore] = clockNow;
            if (activity.earn > 0) traits.money += activity.earn;
            if (activity.type == JobType::UseSpot || activity.type == JobType::Eat) lastJobResult = "Done: " + activity.label;
            handProp.clear();
            const bool wasSeated = (activity.type == JobType::VisitTavern || activity.seated);
            actionClip.clear(); queuedClip.clear(); clipSeated = false;
            if (wasSeated && HasClip(movementClips.standUp)) {
                // Stand up: hold the job queue while the clip plays.
                PlayAction(movementClips.standUp, false);
                workTimer = float(characterModel->GetAnimationDuration(movementClips.standUp));
            }
            if (activity.type == JobType::VisitTavern) {
                const int paid = std::min(activity.price, traits.money);
                traits.money -= paid;
                tavernPayment += paid;
                lastJobResult = "Paid " + std::to_string(paid) + " coins at the tavern";
            }
            if (inBed) GetUp();
            hidden = false;
            Idle();
        }
        return;
    }
    if (workTimer > 0) {
        workTimer -= dt;
        if (workTimer <= 0) { workTimer = 0; actionClip.clear(); handProp.clear(); Idle(); }
        return;
    }
    if (jobs.empty()) return;
    const Job job = jobs.front();
    glm::vec3 target = job.spot != glm::vec3(0) ? job.spot : TileCenter(farm, job.x, job.z);
    target.y = worldPosition.y;
    glm::vec3 offset = target - worldPosition;
    offset.y = 0;
    if (glm::length(offset) > 0.1f) {
        if (route.empty() || routeX != job.x || routeZ != job.z) {
            route = farm.FindPath(worldPosition, target, .3f * worldScale);
            routeX = job.x; routeZ = job.z;
            if (route.empty()) { routeX = routeZ = -1; FailJob("no path"); return; }
        }
        glm::vec3 waypoint = route.front(); waypoint.y = worldPosition.y;
        if (route.size() > 1 && glm::length(glm::vec2(waypoint.x - worldPosition.x, waypoint.z - worldPosition.z)) < .15f) {
            route.erase(route.begin());
            waypoint = route.front(); waypoint.y = worldPosition.y;
        }
        // Worn out: a slower, tired walk (down to 70% with an empty energy bar).
        const float tired = 1.0f - .3f * needs.Critical(NeedEnergy, .2f);
        Move(waypoint, (job.type == JobType::Chase ? moveSpeed * 2.0f : moveSpeed) * tired, dt);
        return;
    }
    route.clear(); routeX = routeZ = -1;

    jobs.pop_front();
    if (IsActivity(job.type)) {
        // Face the place, then stay for the job's hours. Drawing water and storing crops use the tool clip.
        const glm::vec3 d = job.lookAt - worldPosition;
        if (d.x * d.x + d.z * d.z > 1e-4f) SetTransform(worldPosition, std::atan2(d.x, d.z), worldScale);
        activity = job;
        activityHours = job.endHour >= 0 ? std::fmod(job.endHour - hourOfDay + 24.0f, 24.0f) : job.hours;
        if (activityHours > 12) activityHours = .05f; // arrived after the end hour (no activity lasts 12 h)
        hidden = job.type == JobType::Sleep;
        if (hidden && hasBed) LieDown();
        lastJobResult = JobName(job.type);
        if (job.type == JobType::Store) {
            lastJobResult = "Stored " + std::to_string(traits.numCrops) + " crops at the barn";
            storedCrops += traits.numCrops;
            traits.numCrops = 0;
        }
        if (job.type == JobType::FetchCrops) {
            lastJobResult = "Took " + std::to_string(storedCrops) + " crops from the barn";
            traits.numCrops += storedCrops;
            storedCrops = 0;
        }
        if (job.type == JobType::SellCrops) {
            const int sold = traits.numCrops;
            traits.money += sold * job.price;
            traits.numCrops = 0;
            lastJobResult = "Sold " + std::to_string(sold) + " crops for " + std::to_string(sold * job.price) + " coins";
        }
        if (job.type == JobType::BuySeeds) {
            const int bought = job.price > 0 ? std::min(job.count, traits.money / job.price) : job.count;
            traits.money -= bought * job.price;
            traits.seeds += bought;
            lastJobResult = "Bought " + std::to_string(bought) + " seeds for " + std::to_string(bought * job.price) + " coins";
        }
        previewAnimation.clear();
        handProp = job.prop;
        const bool sit = job.type == JobType::VisitTavern || job.seated;
        clipSeated = sit && HasClip(job.clip);
        if (clipSeated && HasClip(movementClips.sitDown)) {
            PlayAction(movementClips.sitDown, false); // then the seated loop
            queuedClip = job.clip;
        } else PlayAction(job.clip, true);
        if (job.type == JobType::Store || job.type == JobType::FetchCrops) {
            sm.ChangeState(CharacterState::UsingTool, 0.15f);
        } else if (sit) {
            sm.ChangeState(CharacterState::Sitting, 0.4f);
        } else Idle();
        return;
    }
    if (!DoJob(farm, job)) { Idle(); return; }
    previewAnimation.clear();
    sm.ChangeState(CharacterState::UsingTool, 0.15f);
    PlayAction(job.clip, false);
    handProp = job.prop;
    // Long enough for the clip to read (a Mixamo gesture is 2-4 s), short enough to keep farming.
    workTimer = HasClip(job.clip) ? std::clamp(float(characterModel->GetAnimationDuration(job.clip)), 1.2f, 3.0f) : 1.5f;
}

// Recheck the tile on arrival; it may have changed since the job was planned.
bool NPC::DoJob(Farm& farm, const Job& job) {
    const glm::vec3 c = TileCenter(farm, job.x, job.z);
    const TileType type = farm.GetTileTypeAt(c.x, c.z);
    bool valid = false;
    switch (job.type) {
    case JobType::Water: valid = type == TileType::Seeded || type == TileType::Growing; break;
    case JobType::Harvest: valid = type == TileType::Grown; break;
    case JobType::Clear: valid = type == TileType::Withered; break;
    case JobType::Plant: valid = type == TileType::Plot && traits.seeds > 0; break;
    case JobType::Till: valid = type == TileType::Grass && traits.farm.Contains(job.x, job.z); break;
    default: break;
    }
    const std::string name = JobName(job.type);
    if (job.type == JobType::Till) {
        if (!valid || !farm.SetTile(job.x, job.z, TileType::Plot)) { lastJobResult = name + " skipped: tile changed"; return false; }
        lastJobResult = name + " done at (" + std::to_string(job.x) + ", " + std::to_string(job.z) + ")";
        return true;
    }
    if (!valid || !farm.Interact(c.x, c.z).success) {
        lastJobResult = name + " skipped: tile changed";
        return false;
    }
    if (job.type == JobType::Harvest && traits.numCrops < std::numeric_limits<int>::max()) ++traits.numCrops;
    if (job.type == JobType::Plant) --traits.seeds;
    lastJobResult = name + " done at (" + std::to_string(job.x) + ", " + std::to_string(job.z) + ")";
    return true;
}

void NPC::SetTransform(glm::vec3 position, float yaw, float scale) {
    worldPosition = position;
    worldRotation = yaw;
    worldScale = std::clamp(scale, 0.1f, 5.0f);
    physics.velocity = glm::vec3(0);
    UpdateAABB();
}
void NPC::RestoreModel(ModelType type, std::unique_ptr<CharacterModel> loadedModel) noexcept {
    characterModel=std::move(loadedModel); currentModelType=type;
    const float height=characterModel->GetModelHeight();
    modelScale=height>.001f ? 2.5f/height : 1;
    physics=PhysicsComponent{}; physics.mass=70; physics.useGravity=true;
    sm=StateMachine(CharacterState::Idle); animationTime=0;
    previewAnimation.clear(); previewTime=0; previewSpeed=1; previewLoop=true; previewPaused=false;
    skeleton.ResetPose();
}
void NPC::ResolveGround(Farm& farm) {
    if (inBed) { UpdateAABB(); return; }
    farm.ResolveTerrainCollision(worldPosition, physics, GetGroundOffset());
    UpdateAABB();
}
void NPC::StartPreview(const std::string& clip) {
    if (!characterModel || !characterModel->HasAnimation(clip)) return;
    Idle();
    previewAnimation = clip;
    previewTime = 0;
    previewPaused = false;
}
void NPC::AdvancePreview(float dt) {
    if (!previewAnimation.empty() && !previewPaused) previewTime += dt * previewSpeed;
}
