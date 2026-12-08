#include "render/Lighting.h"
#include "Farm.h"
#include "Pathfinding.h"
#include <iostream>
#include <cmath>
#include <GL/glew.h>
#include <stdexcept>
#include "GridNavigation.h"

Farm::~Farm() = default;

// Every crop change gets a new, globally unique number, so a renderer caching crop
// instances notices edits and also a whole farm swapped in by a world load.
void Farm::CropsChanged() {
    static unsigned next = 0;
    cropRevision = ++next;
}

void Farm::Init(int gridTiles, float tileSize)
{
    if(gridTiles<4) throw std::invalid_argument("Farm needs at least four tiles per side");
    FarmState state;
    state.gridSize=gridTiles; state.tileSize=tileSize;
    const PlotBounds plot{gridTiles/2-2,gridTiles/2-2,4,4};
    state.tiles.assign(size_t(gridTiles)*gridTiles,Tile(TileType::Grass));
    for(int z=plot.z;z<plot.z+4;++z) for(int x=plot.x;x<plot.x+4;++x)
        state.tiles[z*gridTiles+x]=Tile(TileType::Plot);
    Init(state);

}

void Farm::Init(const FarmState& state) {
    if(initialized) throw std::logic_error("Use a fresh Farm for batch initialization");
    initialized=true;
    terrain.Init(state.gridSize,state.tileSize,state.tiles,state.relief);
    foliageSettings=state.foliage;
    foliage.Init(&terrain,foliageSettings);
    CropsChanged();
}
FarmState Farm::CaptureState() const {
    FarmState state;
    state.gridSize=terrain.GetNumTiles(); state.tileSize=terrain.GetTileSize();
    state.foliage=foliageSettings;
    state.relief=terrain.GetRelief();
    state.tiles.reserve(size_t(state.gridSize)*state.gridSize);
    for(int z=0;z<state.gridSize;++z) for(int x=0;x<state.gridSize;++x) state.tiles.push_back(*terrain.GetTile(x,z));
    return state;
}
void Farm::Swap(Farm& other) noexcept {
    using std::swap;
    terrain.Swap(other.terrain); foliage.Swap(other.foliage);
    swap(initialized,other.initialized);
    CropsChanged(); other.CropsChanged();
    swap(foliageDirty,other.foliageDirty);
    swap(foliageSettings,other.foliageSettings);
}

bool Farm::PaintTile(int x, int z, bool add) {
    auto* tile=terrain.GetTile(x,z);
    if(!tile || !tile->IsWalkable() || tile->IsFarm()==add) return false;
    return SetTile(x,z,add ? TileType::Plot : TileType::Grass);
}
PlotBounds Farm::GetPlotBounds() const {
    const int n=terrain.GetNumTiles();
    int minX=n,minZ=n,maxX=-1,maxZ=-1;
    for(int z=0;z<n;++z) for(int x=0;x<n;++x) if(terrain.GetTile(x,z)->IsFarm()) {
        minX=std::min(minX,x); minZ=std::min(minZ,z); maxX=std::max(maxX,x); maxZ=std::max(maxZ,z);
    }
    return maxX<0 ? PlotBounds{0,0,0,0} : PlotBounds{minX,minZ,maxX-minX+1,maxZ-minZ+1};
}

void Farm::Update(float gameHours)
{
    UpdateCropGrowth(gameHours);
}

void Farm::UpdateCropGrowth(float deltaTime)
{
    bool anyChanged = false;
    bool cropsChanged = false; // a crop changed type or stage (soil color alone doesn't count)
    
    for (int z = 0; z < terrain.GetNumTiles(); ++z)
    {
        for (int x = 0; x < terrain.GetNumTiles(); ++x)
        {
            Tile* tile = terrain.GetTile(x, z);
            if (!tile) continue;
            const TileType typeBefore = tile->type;
            const int stageBefore = tile->crop.growthStage;
            
            switch (tile->type)
            {
            case TileType::Seeded:
                // Seeds need watering - track time without water
                tile->crop.timeSinceWatered += deltaTime;
                if (tile->crop.timeSinceWatered >= tile->crop.witherTime)
                {
                    tile->SetType(TileType::Withered);
                    anyChanged = true;
                }
                break;
                
            case TileType::Watered:
                // Watered: water slowly drains, growth progresses
                tile->crop.waterLevel -= tile->crop.waterDecayRate * deltaTime;
                tile->crop.growthTimer += deltaTime;
                tile->crop.timeSinceWatered = 0.0f;
                
                if (tile->crop.waterLevel <= 0.0f)
                {
                    tile->crop.waterLevel = 0.0f;
                    // Transition to growing (needs water again soon)
                    tile->type = TileType::Growing;
                    tile->color = glm::vec3(0.28f, 0.20f, 0.09f);
                    tile->crop.growthStage = 1;
                    anyChanged = true;
                }
                
                // Blend color based on water level
                {
                    float w = tile->crop.waterLevel;
                    glm::vec3 wet(0.20f, 0.15f, 0.06f);
                    glm::vec3 dry(0.35f, 0.22f, 0.10f);
                    tile->color = wet * w + dry * (1.0f - w);
                    anyChanged = true;
                }
                break;
                
            case TileType::Growing:
                // Growing: still advancing growth, but needs water
                tile->crop.growthTimer += deltaTime;
                tile->crop.timeSinceWatered += deltaTime;
                
                // Advance growth stages
                if (tile->crop.growthTimer >= tile->crop.growthTime)
                {
                    tile->crop.growthStage++;
                    tile->crop.growthTimer = 0.0f;
                    
                    if (tile->crop.growthStage >= 3)
                    {
                        // Fully grown!
                        tile->type = TileType::Grown;
                        tile->color = glm::vec3(0.45f, 0.55f, 0.15f);
                        anyChanged = true;
                    }
                }
                
                // Wither check
                if (tile->crop.timeSinceWatered >= tile->crop.witherTime)
                {
                    tile->SetType(TileType::Withered);
                    anyChanged = true;
                }
                
                // Color reflects growth stage
                {
                    float progress = (float)tile->crop.growthStage / 3.0f;
                    glm::vec3 soil(0.28f, 0.20f, 0.09f);
                    glm::vec3 green(0.35f, 0.45f, 0.12f);
                    tile->color = soil * (1.0f - progress * 0.3f) + green * (progress * 0.3f);
                    anyChanged = true;
                }
                break;
                
            case TileType::Grown:
                // Fully grown crops just sit ready to harvest
                // Slight color pulsing to indicate readiness
                break;
                
            case TileType::Withered:
                // Dead crops - no change, player must clear
                break;
                
            default:
                break;
            }
            if (tile->type != typeBefore || tile->crop.growthStage != stageBefore) cropsChanged = true;
        }
    }
    
    if (anyChanged) terrain.UpdateMesh();
    if (cropsChanged) CropsChanged();
}

int Farm::CropTypeAt(int x, int z) const {
    const Tile* tile = terrain.GetTile(x, z);
    if (tile && tile->crop.kind >= 0 && tile->crop.kind < CropTypeCount) return tile->crop.kind;
    const int area = FindCrop(CropAt(x, z));
    return area >= 0 ? area : CropCorn;
}

InteractionResult Farm::Interact(float playerX, float playerZ, int seed)
{
    InteractionResult result;
    
    int tileX, tileZ;
    if (!terrain.WorldToTile(playerX, playerZ, tileX, tileZ))
    {
        result.message = "";
        return result;
    }
    
    // The tile type is the source of truth, including disconnected painted plots.
    if (!IsOnFarmPlot(playerX, playerZ))
    {
        result.message = "";
        return result;
    }
    
    Tile* tile = terrain.GetTile(tileX, tileZ);
    if (!tile)
    {
        result.message = "";
        return result;
    }
    
    switch (tile->type)
    {
    case TileType::Plot:
        // Plant seeds
        tile->type = TileType::Seeded;
        tile->color = glm::vec3(0.38f, 0.25f, 0.12f);
        tile->crop = CropState();
        tile->crop.growthStage = 0;
        tile->crop.kind = seed >= 0 && seed < CropTypeCount ? seed : CropTypeAt(tileX, tileZ);
        tile->crop.growthTime = cropInfo[tile->crop.kind].stageHours;
        result.success = true;
        result.message = std::string("Planted ") + CropName(tile->crop.kind) + " seeds!";
        result.newState = TileType::Seeded;
        break;
        
    case TileType::Seeded:
        // Water the seeds
        tile->type = TileType::Watered;
        tile->color = glm::vec3(0.20f, 0.15f, 0.06f);
        tile->crop.waterLevel = 1.0f;
        tile->crop.timeSinceWatered = 0.0f;
        result.success = true;
        result.message = "Watered the seeds!";
        result.newState = TileType::Watered;
        break;
        
    case TileType::Growing:
        // Water growing crops
        tile->type = TileType::Watered;
        tile->crop.waterLevel = 1.0f;
        tile->crop.timeSinceWatered = 0.0f;
        tile->color = glm::vec3(0.20f, 0.15f, 0.06f);
        result.success = true;
        result.message = "Watered the crops!";
        result.newState = TileType::Watered;
        break;
        
    case TileType::Watered:
        result.message = "Already watered. Let it grow!";
        break;
        
    case TileType::Grown:
        // Harvest!
        tile->SetType(TileType::Plot);
        result.success = true;
        result.message = "Harvested the crops!";
        result.newState = TileType::Plot;
        break;
        
    case TileType::Withered:
        // Clear withered crops
        tile->SetType(TileType::Plot);
        result.success = true;
        result.message = "Cleared withered crops.";
        result.newState = TileType::Plot;
        break;
        
    default:
        result.message = "";
        break;
    }
    
    if (result.success)
    {
        terrain.UpdateMesh();
        CropsChanged();
    }
    
    return result;
}

TileType Farm::GetTileTypeAt(float worldX, float worldZ) const
{
    int tileX, tileZ;
    if (!terrain.WorldToTile(worldX, worldZ, tileX, tileZ))
        return TileType::Grass;
    
    const Tile* tile = terrain.GetTile(tileX, tileZ);
    if (!tile) return TileType::Grass;
    return tile->type;
}

bool Farm::IsOnFarmPlot(float worldX, float worldZ) const
{
    int tileX, tileZ;
    if (!terrain.WorldToTile(worldX, worldZ, tileX, tileZ))
        return false;
    
    return terrain.GetTile(tileX,tileZ)->IsFarm();
}

std::string Farm::GetTileStatusText(float worldX, float worldZ) const
{
    if (!IsOnFarmPlot(worldX, worldZ))
        return "";
    
    TileType type = GetTileTypeAt(worldX, worldZ);
    switch (type)
    {
    case TileType::Plot:     return "Empty Plot";
    case TileType::Seeded:   return "Seeds Planted - Needs Water!";
    case TileType::Watered:  return "Watered - Growing...";
    case TileType::Growing:  return "Growing - Needs Water!";
    case TileType::Grown:    return "Ready to Harvest!";
    case TileType::Withered: return "Withered - Clear it";
    default:                 return "";
    }
}

std::string Farm::GetInteractionHint(float worldX, float worldZ) const
{
    if (!IsOnFarmPlot(worldX, worldZ))
        return "";
    
    TileType type = GetTileTypeAt(worldX, worldZ);
    switch (type)
    {
    case TileType::Plot:     return "[E] Plant Seeds";
    case TileType::Seeded:   return "[E] Water";
    case TileType::Watered:  return "Let it grow...";
    case TileType::Growing:  return "[E] Water";
    case TileType::Grown:    return "[E] Harvest";
    case TileType::Withered: return "[E] Clear";
    default:                 return "";
    }
}

void Farm::Render(
    Shader& terrainShader,
    const glm::mat4& view,
    const glm::mat4& projection,
    const glm::vec3& cameraPosition,
    const glm::vec3& sunDirection,
    const glm::vec3& sunColor,
    const glm::vec3& ambientColor,
    float time)
{
    if(foliageDirty) { foliage.Refresh(&terrain); foliageDirty=false; }

    terrainShader.Bind();

    terrainShader.SetUniform3v("lightDirection", sunDirection);
    terrainShader.SetUniform3v("lightColor", sunColor);
    terrainShader.SetUniform3v("ambientColor", ambientColor);
    terrainShader.SetUniform3v("viewPos", cameraPosition);
    render::ApplyLighting(terrainShader);

    terrain.Render(terrainShader, view, projection);

    foliage.Render(
        view, projection,
        cameraPosition, sunDirection, sunColor, ambientColor,
        time
    );
    // Crops are drawn by the Renderer as instanced models (see environment/CropVisuals.h).
}

bool Farm::SetTile(int x, int z, TileType type)
{
    const auto* tile=terrain.GetTile(x,z);
    if(!tile || tile->type==type) return false;
    if(!terrain.SetTile(x,z,type)) return false;
    terrain.GetTile(x,z)->crop=CropState();
    CropsChanged(); foliageDirty=true;
    return true;
}
bool Farm::RestoreTile(int x, int z, TileType type, const CropState& crop)
{
    const auto* tile=terrain.GetTile(x,z);
    if(!tile || tile->type==TileType::Blocked || type==TileType::Blocked) return false;
    if(tile->type!=type && !terrain.SetTile(x,z,type)) return false;
    terrain.GetTile(x,z)->crop=crop;
    CropsChanged(); foliageDirty=true;
    return true;
}
bool Farm::SetTraversalCost(int x, int z, float cost) {
    auto* tile=terrain.GetTile(x,z);
    if(!tile || !std::isfinite(cost) || cost<.1f || cost>1000 || tile->traversalCost==cost) return false;
    tile->traversalCost=cost;
    return true;
}
bool Farm::CanTraverse(glm::vec3 from, glm::vec3 to, float radius) const {
    return navigation::CanTraverse(terrain.GetNumTiles(),terrain.GetTileSize(),
        [&](int x,int z) { return terrain.GetTile(x,z); },from,to,radius);
}

float Farm::GetHeightAt(float worldX, float worldZ) const
{
    return terrain.GetHeightAt(worldX, worldZ);
}

float Farm::GetGrassDensity(float worldX, float worldZ) const
{
    return terrain.GetGrassDensity(worldX, worldZ);
}

bool Farm::IsInBounds(float worldX, float worldZ) const
{
    return terrain.IsInBounds(worldX, worldZ);
}

float Farm::GetWorldSize() const
{
    return terrain.GetWorldSize();
}

void Farm::ResolveTerrainCollision(glm::vec3& position, PhysicsComponent& physics, float heightOffset) const
{
    float terrainHeight = GetHeightAt(position.x, position.z);
    float feetY = position.y - heightOffset;

    if (feetY < terrainHeight) {
        position.y = terrainHeight + heightOffset;
        physics.velocity.y = 0.0f;
        physics.isGrounded = true;
    } else {
        if (physics.velocity.y <= 0.0f) {
            physics.isGrounded = false;
        }
    }
}

void Farm::SetOccupancy(const std::vector<world::Prop>& props) {
    const int n=terrain.GetNumTiles();
    for(int z=0;z<n;++z) for(int x=0;x<n;++x) terrain.GetTile(x,z)->occupied=false;
    for(const auto& prop:props) world::ForEachPropTile(prop,n,terrain.GetTileSize(),[&](int x,int z) {
        auto* tile=terrain.GetTile(x,z);
        if(!tile->IsFarm()) tile->occupied=true;
    });
}
std::vector<glm::vec3> Farm::FindPath(glm::vec3 from, glm::vec3 to, float radius) const {
    int sx,sz,gx,gz;
    if(!terrain.WorldToTile(from.x,from.z,sx,sz) || !terrain.WorldToTile(to.x,to.z,gx,gz)) return {};
    const auto lookup=[&](int x,int z) { return terrain.GetTile(x,z); };
    // A goal beside a building (a stall counter, a seat) may sit on a blocked tile: route to the
    // walkable tile closest to the goal point instead; the last step still walks to the exact point.
    if(!terrain.GetTile(gx,gz)->IsWalkable()) {
        const float size=terrain.GetTileSize(), half=terrain.GetHalfSize();
        float best=1e9f; int bx=-1, bz=-1;
        for(int dz=-2;dz<=2;++dz) for(int dx=-2;dx<=2;++dx) {
            const auto* tile=terrain.GetTile(gx+dx,gz+dz);
            if(!tile || !tile->IsWalkable()) continue;
            const glm::vec2 center(-half+(gx+dx+.5f)*size,-half+(gz+dz+.5f)*size);
            const float d=glm::length(center-glm::vec2(to.x,to.z));
            if(d<best) { best=d; bx=gx+dx; bz=gz+dz; }
        }
        if(bx<0) return {};
        gx=bx; gz=bz;
    }
    const auto tiles=navigation::FindTilePath(terrain.GetNumTiles(),terrain.GetTileSize(),lookup,{sx,sz},{gx,gz});
    if(tiles.empty()) return {};
    const float size=terrain.GetTileSize(), half=terrain.GetHalfSize();
    std::vector<glm::vec3> points;
    for(size_t i=1;i+1<tiles.size();++i) points.push_back({-half+(tiles[i].x+.5f)*size,to.y,-half+(tiles[i].y+.5f)*size});
    points.push_back(to);
    // Smooth: from each point, jump to the furthest later waypoint reachable in a straight line.
    std::vector<glm::vec3> route;
    glm::vec3 at=from;
    for(size_t i=0;i<points.size();) {
        size_t next=i;
        for(size_t j=points.size();j-->i+1;) if(CanTraverse(at,points[j],radius)) { next=j; break; }
        route.push_back(points[next]); at=points[next]; i=next+1;
    }
    return route;
}
std::vector<char> Farm::ReachableFrom(glm::vec3 from) const {
    int x,z;
    const int n=terrain.GetNumTiles();
    if(!terrain.WorldToTile(from.x,from.z,x,z)) return std::vector<char>(size_t(n)*n,0);
    return navigation::ReachableTiles(n,[&](int tx,int tz) { return terrain.GetTile(tx,tz); },{x,z});
}
