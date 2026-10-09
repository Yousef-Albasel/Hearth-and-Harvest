#include "Farm.h"
#include <iostream>
#include <cmath>
#include <GL/glew.h>

Farm::~Farm()
{
    delete cropShader;
    delete cropVA;
    delete cropVB;
    delete cropIB;
}

void Farm::Init(int gridTiles, float tileSize)
{
    terrain.Init(gridTiles, tileSize);
    
    // Set up the farm area with centered coordinates
    farmStartX = gridTiles / 2 - farmWidth / 2;
    farmStartZ = gridTiles / 2 - farmHeight / 2;
    
    InitFarmArea();
    
    foliage.Init(&terrain);
    
    // Initialize crop shader
    cropShader = new Shader("../src/res/shaders/crop.shader");
    
    std::cout << "Farm initialized with " << farmWidth << "x" << farmHeight 
              << " plot area at tile (" << farmStartX << "," << farmStartZ << ")" << std::endl;
}

void Farm::InitFarmArea()
{
    // Create a bordered farm area with tilled plots
    for (int z = farmStartZ; z < farmStartZ + farmHeight; ++z)
    {
        for (int x = farmStartX; x < farmStartX + farmWidth; ++x)
        {
            terrain.SetTile(x, z, TileType::Plot);
        }
    }
}

void Farm::Update(float deltaTime)
{
    UpdateCropGrowth(deltaTime);
}

void Farm::UpdateCropGrowth(float deltaTime)
{
    bool anyChanged = false;
    
    for (int z = farmStartZ; z < farmStartZ + farmHeight; ++z)
    {
        for (int x = farmStartX; x < farmStartX + farmWidth; ++x)
        {
            Tile* tile = terrain.GetTile(x, z);
            if (!tile) continue;
            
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
        }
    }
    
    if (anyChanged)
    {
        terrain.UpdateMesh();
        cropMeshDirty = true;
    }
}

InteractionResult Farm::Interact(float playerX, float playerZ)
{
    InteractionResult result;
    
    int tileX, tileZ;
    if (!terrain.WorldToTile(playerX, playerZ, tileX, tileZ))
    {
        result.message = "";
        return result;
    }
    
    // Check if within farm area
    if (tileX < farmStartX || tileX >= farmStartX + farmWidth ||
        tileZ < farmStartZ || tileZ >= farmStartZ + farmHeight)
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
        result.success = true;
        result.message = "Planted seeds!";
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
        cropMeshDirty = true;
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
    
    return (tileX >= farmStartX && tileX < farmStartX + farmWidth &&
            tileZ >= farmStartZ && tileZ < farmStartZ + farmHeight);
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
    const glm::vec3& fogColor,
    float fogDensity,
    float fogStart,
    float fogEnd,
    float time)
{
    terrainShader.Bind();

    terrainShader.SetUniform3v("lightDirection", sunDirection);
    terrainShader.SetUniform3v("lightColor", sunColor);
    terrainShader.SetUniform3v("ambientColor", ambientColor);
    terrainShader.SetUniform3v("viewPos", cameraPosition);
    terrainShader.SetUniform3v("fogColor", fogColor);
    terrainShader.SetUniform1f("fogDensity", fogDensity);
    terrainShader.SetUniform1f("fogStart", fogStart);
    terrainShader.SetUniform1f("fogEnd", fogEnd);
    terrainShader.SetUniform1i("fogType", 1);

    terrain.Render(terrainShader, view, projection);

    foliage.Render(
        view, projection,
        cameraPosition, sunDirection, sunColor, ambientColor,
        fogColor, fogDensity, fogStart, fogEnd, time
    );
    
    // Render crops on plots
    RenderCrops(view, projection, cameraPosition, sunDirection, sunColor, ambientColor,
                fogColor, fogDensity, fogStart, fogEnd, time);
}

void Farm::BuildCropMesh()
{
    std::vector<float> verts;
    std::vector<unsigned int> inds;
    
    float halfSize = terrain.GetHalfSize();
    float ts = terrain.GetTileSize();
    unsigned int baseIdx = 0;
    
    for (int z = farmStartZ; z < farmStartZ + farmHeight; ++z)
    {
        for (int x = farmStartX; x < farmStartX + farmWidth; ++x)
        {
            const Tile* tile = terrain.GetTile(x, z);
            if (!tile) continue;
            
            // Only render crops for tiles that have actual growth
            if (tile->type != TileType::Seeded && tile->type != TileType::Watered &&
                tile->type != TileType::Growing && tile->type != TileType::Grown &&
                tile->type != TileType::Withered)
                continue;
            
            float cx = -halfSize + x * ts + ts * 0.5f;
            float cz = -halfSize + z * ts + ts * 0.5f;
            
            // Crop visual parameters based on state
            float height = 0.0f;
            glm::vec3 cropColor(0.3f, 0.6f, 0.2f);
            float width = ts * 0.15f;
            
            switch (tile->type)
            {
            case TileType::Seeded:
                height = 0.05f;
                cropColor = glm::vec3(0.55f, 0.45f, 0.25f);  // Seed color
                width = ts * 0.08f;
                break;
            case TileType::Watered:
                height = 0.1f + tile->crop.growthStage * 0.15f;
                cropColor = glm::vec3(0.25f, 0.50f, 0.15f);
                width = ts * 0.10f;
                break;
            case TileType::Growing:
                height = 0.2f + tile->crop.growthStage * 0.25f;
                cropColor = glm::vec3(0.30f, 0.55f, 0.18f);
                width = ts * 0.12f + tile->crop.growthStage * 0.03f;
                break;
            case TileType::Grown:
                height = 0.9f;
                cropColor = glm::vec3(0.85f, 0.75f, 0.20f);  // Golden wheat
                width = ts * 0.18f;
                break;
            case TileType::Withered:
                height = 0.3f;
                cropColor = glm::vec3(0.45f, 0.35f, 0.20f);  // Brown/dead
                width = ts * 0.10f;
                break;
            default:
                continue;
            }
            
            // Create cross-shaped billboard crop sprites (two quads crossing)
            // Each plot gets a small grid of crops
            int cropCount = (tile->type == TileType::Seeded) ? 4 : 6;
            float spacing = ts / (float)(cropCount + 1);
            
            for (int czi = 0; czi < cropCount; ++czi)
            {
                for (int cxi = 0; cxi < cropCount; ++cxi)
                {
                    float px = cx - ts * 0.5f + spacing * (cxi + 1);
                    float pz = cz - ts * 0.5f + spacing * (czi + 1);
                    
                    // Slight random offset based on position
                    float hash = std::sin(px * 127.1f + pz * 311.7f) * 43758.5453f;
                    hash = hash - std::floor(hash);
                    float offsetX = (hash - 0.5f) * spacing * 0.3f;
                    float hash2 = std::sin(px * 269.5f + pz * 183.3f) * 43758.5453f;
                    hash2 = hash2 - std::floor(hash2);
                    float offsetZ = (hash2 - 0.5f) * spacing * 0.3f;
                    px += offsetX;
                    pz += offsetZ;
                    
                    float h = height * (0.8f + hash * 0.4f);  // Vary height slightly
                    float w = width * (0.8f + hash2 * 0.4f);
                    
                    // Color variation per crop instance
                    glm::vec3 cc = cropColor;
                    cc.r += (hash - 0.5f) * 0.08f;
                    cc.g += (hash2 - 0.5f) * 0.08f;
                    
                    // Quad 1 (X-aligned)
                    // Bottom-left
                    verts.insert(verts.end(), {px - w, 0.01f, pz, 0.0f, 0.0f, 1.0f, cc.r*0.7f, cc.g*0.7f, cc.b*0.7f});
                    // Bottom-right
                    verts.insert(verts.end(), {px + w, 0.01f, pz, 0.0f, 0.0f, 1.0f, cc.r*0.7f, cc.g*0.7f, cc.b*0.7f});
                    // Top-left
                    verts.insert(verts.end(), {px - w * 0.6f, h, pz, 0.0f, 0.0f, 1.0f, cc.r, cc.g, cc.b});
                    // Top-right
                    verts.insert(verts.end(), {px + w * 0.6f, h, pz, 0.0f, 0.0f, 1.0f, cc.r, cc.g, cc.b});
                    
                    inds.push_back(baseIdx); inds.push_back(baseIdx+1); inds.push_back(baseIdx+2);
                    inds.push_back(baseIdx+1); inds.push_back(baseIdx+3); inds.push_back(baseIdx+2);
                    baseIdx += 4;
                    
                    // Quad 2 (Z-aligned) - crossing
                    verts.insert(verts.end(), {px, 0.01f, pz - w, 1.0f, 0.0f, 0.0f, cc.r*0.7f, cc.g*0.7f, cc.b*0.7f});
                    verts.insert(verts.end(), {px, 0.01f, pz + w, 1.0f, 0.0f, 0.0f, cc.r*0.7f, cc.g*0.7f, cc.b*0.7f});
                    verts.insert(verts.end(), {px, h, pz - w * 0.6f, 1.0f, 0.0f, 0.0f, cc.r, cc.g, cc.b});
                    verts.insert(verts.end(), {px, h, pz + w * 0.6f, 1.0f, 0.0f, 0.0f, cc.r, cc.g, cc.b});
                    
                    inds.push_back(baseIdx); inds.push_back(baseIdx+1); inds.push_back(baseIdx+2);
                    inds.push_back(baseIdx+1); inds.push_back(baseIdx+3); inds.push_back(baseIdx+2);
                    baseIdx += 4;
                }
            }
        }
    }
    
    cropIndexCount = static_cast<unsigned int>(inds.size());
    
    if (cropIndexCount == 0)
    {
        // Clean up if no crops to render
        delete cropVA; cropVA = nullptr;
        delete cropVB; cropVB = nullptr;
        delete cropIB; cropIB = nullptr;
        cropMeshDirty = false;
        return;
    }
    
    // Always recreate buffers since the data size can change
    // (UpdateData uses glBufferSubData which can't resize)
    delete cropVA; cropVA = nullptr;
    delete cropVB; cropVB = nullptr;
    delete cropIB; cropIB = nullptr;
    
    cropVA = new VertexArray();
    cropVB = new VertexBuffer(verts.data(), static_cast<unsigned int>(verts.size() * sizeof(float)));
    
    VertexBufferLayout layout;
    layout.Push<float>(3);  // position
    layout.Push<float>(3);  // normal
    layout.Push<float>(3);  // color
    
    cropVA->AddBuffer(*cropVB, layout);
    
    cropIB = new ElementBuffer(inds.data(), static_cast<unsigned int>(inds.size() * sizeof(unsigned int)));
    
    cropMeshDirty = false;
}

void Farm::UpdateCropMesh()
{
    if (!cropMeshDirty) return;
    BuildCropMesh();
}

void Farm::RenderCrops(
    const glm::mat4& view,
    const glm::mat4& projection,
    const glm::vec3& cameraPosition,
    const glm::vec3& sunDirection,
    const glm::vec3& sunColor,
    const glm::vec3& ambientColor,
    const glm::vec3& fogColor,
    float fogDensity,
    float fogStart,
    float fogEnd,
    float time)
{
    UpdateCropMesh();
    
    if (!cropVA || !cropIB || cropIndexCount == 0)
        return;
    
    cropShader->Bind();
    cropShader->SetUniformMat4f("model", glm::mat4(1.0f));
    cropShader->SetUniformMat4f("view", view);
    cropShader->SetUniformMat4f("projection", projection);
    cropShader->SetUniform3v("lightDirection", sunDirection);
    cropShader->SetUniform3v("lightColor", sunColor);
    cropShader->SetUniform3v("ambientColor", ambientColor);
    cropShader->SetUniform3v("viewPos", cameraPosition);
    cropShader->SetUniform3v("fogColor", fogColor);
    cropShader->SetUniform1f("fogDensity", fogDensity);
    cropShader->SetUniform1f("fogStart", fogStart);
    cropShader->SetUniform1f("fogEnd", fogEnd);
    cropShader->SetUniform1f("time", time);
    
    glDisable(GL_CULL_FACE);
    
    cropVA->Bind();
    cropIB->Bind();
    glDrawElements(GL_TRIANGLES, cropIndexCount, GL_UNSIGNED_INT, nullptr);
    
    glEnable(GL_CULL_FACE);
}

bool Farm::SetTile(int x, int z, TileType type)
{
    return terrain.SetTile(x, z, type);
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