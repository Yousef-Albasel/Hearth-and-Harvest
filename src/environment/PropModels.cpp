#include "PropModels.h"
#include <GL/glew.h>
#include <algorithm>
#include "Vendor/Shader.h"
#include <glm/gtc/matrix_transform.hpp>

const vendor::Model* PropModels::Get(const std::string& model) {
    auto it = models.find(model);
    if (it == models.end()) {
        std::unique_ptr<vendor::Model> loaded;
        if (world::ValidPropModel(model)) {
            loaded = std::make_unique<vendor::Model>();
            if (!loaded->LoadModel("../assets/" + model, true)) loaded.reset();
        }
        it = models.emplace(model, std::move(loaded)).first; // a failure is cached as null
    }
    return it->second.get();
}

glm::mat4 PropModels::Transform(const world::Prop& prop) {
    glm::mat4 transform = glm::translate(glm::mat4(1), prop.position) *
        glm::rotate(glm::mat4(1), prop.yaw, glm::vec3(0, 1, 0)) * glm::scale(glm::mat4(1), glm::vec3(prop.scale));
    if (const auto* model = Get(prop.model)) {
        const auto lo = model->GetModelMin(), hi = model->GetModelMax();
        transform = glm::translate(transform, glm::vec3(-(lo.x + hi.x) * .5f, -lo.y, -(lo.z + hi.z) * .5f));
    }
    return transform;
}

glm::vec2 PropModels::HalfExtents(const std::string& model, float scale) {
    const auto* m = Get(model);
    if (!m) return glm::vec2(0);
    const auto size = (m->GetModelMax() - m->GetModelMin()) * scale * .5f;
    return {size.x, size.z};
}

float PropModels::ScaleToFit(const std::string& model, float width, float height) {
    const auto* m = Get(model);
    if (!m) return 1;
    const auto size = m->GetModelMax() - m->GetModelMin();
    if (width > 0 && size.x > 1e-6f) return width / size.x;
    if (height > 0 && size.y > 1e-6f) return height / size.y;
    return 1;
}

std::vector<PropModels::Batch> PropModels::BuildBatches(const std::vector<world::Prop>& props) {
    // Group by model so each mesh binds its material once for all copies.
    std::map<std::string, size_t> index;
    std::vector<Batch> batches;
    for (const auto& prop : props) {
        const auto* model = Get(prop.model);
        if (!model) continue;
        auto it = index.find(prop.model);
        if (it == index.end()) {
            Batch batch;
            batch.model = model;
            const auto sway = swayByModel.find(prop.model);
            batch.sway = sway != swayByModel.end() ? sway->second : 0;
            const auto glow = glowByModel.find(prop.model);
            batch.glow = glow != glowByModel.end() ? glow->second : 0;
            const auto lo = model->GetModelMin(), hi = model->GetModelMax();
            batch.minY = lo.y;
            batch.invHeight = 1.0f / std::max(hi.y - lo.y, 1e-4f);
            it = index.emplace(prop.model, batches.size()).first;
            batches.push_back(std::move(batch));
        }
        batches[it->second].transforms.push_back(Transform(prop));
    }
    return batches;
}

void PropModels::Render(Shader& shader, const std::vector<Batch>& batches, glm::vec3 cullCenter, float cullRadius, bool tint) {
    glDisable(GL_CULL_FACE); // tree leaves are single quads seen from both sides
    std::vector<glm::mat4> visible;
    for (const auto& batch : batches) {
        const std::vector<glm::mat4>* transforms = &batch.transforms;
        if (cullRadius > 0) {
            visible.clear();
            for (const auto& t : batch.transforms) {
                const float dx = t[3].x - cullCenter.x, dz = t[3].z - cullCenter.z;
                if (dx * dx + dz * dz < cullRadius * cullRadius) visible.push_back(t);
            }
            transforms = &visible;
        }
        if (transforms->empty()) continue;
        shader.SetUniform1f("sway", batch.sway);
        shader.SetUniform1f("swayMinY", batch.minY);
        shader.SetUniform1f("swayInvHeight", batch.invHeight);
        if (tint) { shader.SetUniform3v("tint", batch.tint); shader.SetUniform1f("glow", batch.glow); }
        batch.model->RenderMany(shader, *transforms);
    }
    shader.SetUniform1f("sway", 0);
    if (tint) { shader.SetUniform3v("tint", glm::vec3(1)); shader.SetUniform1f("glow", 0); }
    glEnable(GL_CULL_FACE);
}
