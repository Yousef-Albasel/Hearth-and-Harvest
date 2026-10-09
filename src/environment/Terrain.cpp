#include "Terrain.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <vector>

void Terrain::InitializeMap()
{
    map.assign(
        numTiles,
        std::vector<Tile>(numTiles, (Tile)TileType::Grass)
    );
}
bool Terrain::SetTile(int x, int z, TileType type)
{
    Tile* tile = GetTile(x, z);

    if (!tile)
        return false;

    if (tile->type == type)
        return true;

    tile->SetType(type);
    meshDirty = true;

    return true;
}

Tile* Terrain::GetTile(int x, int z)
{
    if (x < 0 || z < 0 ||
        x >= numTiles || z >= numTiles)
        return nullptr;

    return &map[z][x];
}
void Terrain::DisplayMap() const
{
    for (int z = numTiles - 1; z >= 0; --z)
    {
        for (int x = 0; x < numTiles; ++x)
        {
            switch (map[z][x].type)
            {
            case TileType::Grass:    std::cout << "G "; break;
            case TileType::Plot:     std::cout << "P "; break;
            case TileType::Seeded:   std::cout << "S "; break;
            case TileType::Watered:  std::cout << "W "; break;
            case TileType::Growing:  std::cout << "~ "; break;
            case TileType::Grown:    std::cout << "H "; break;
            case TileType::Withered: std::cout << "X "; break;
            }
        }

        std::cout << '\n';
    }
}

Terrain::~Terrain() {
    delete va;
    delete vb;
    delete ib;
}



Terrain::Terrain()
    : numTiles(32), tileSize(2.0f)
{
    InitializeMap();
}

void Terrain::Init(int gridTiles, float ts)
{
    numTiles = gridTiles;
    tileSize = ts;

    InitializeMap();
    BuildMesh();
}

// returns a 2d array describing the entire plot tiles
std::vector<std::vector<Tile>> Terrain::GetMap() const{
    return map;
}

void Terrain::BuildVertexData()
{
    vertices.clear();

    const float halfSize = GetHalfSize();
    const glm::vec3 normal(0.0f, 1.0f, 0.0f);

    vertices.reserve(numTiles * numTiles * 4 * 9);

    for (int z = 0; z < numTiles; ++z)
    {
        for (int x = 0; x < numTiles; ++x)
        {
            const Tile& tile = map[z][x];
            const glm::vec3 color = tile.color;

            const float x0 = -halfSize + x * tileSize;
            const float x1 = x0 + tileSize;
            const float z0 = -halfSize + z * tileSize;
            const float z1 = z0 + tileSize;

            auto addVertex = [&](float px, float pz)
            {
                vertices.insert(vertices.end(), {
                    px, 0.0f, pz,
                    normal.x, normal.y, normal.z,
                    color.r, color.g, color.b
                });
            };

            addVertex(x0, z0);
            addVertex(x0, z1);
            addVertex(x1, z0);
            addVertex(x1, z1);
        }
    }
}

void Terrain::BuildMesh()
{
    BuildVertexData();
    indices.clear();

    indices.reserve(numTiles * numTiles * 6);

    for (int z = 0; z < numTiles; ++z)
    {
        for (int x = 0; x < numTiles; ++x)
        {
            const unsigned int base =
                static_cast<unsigned int>(
                    (z * numTiles + x) * 4
                );

            indices.push_back(base);
            indices.push_back(base + 1);
            indices.push_back(base + 2);

            indices.push_back(base + 2);
            indices.push_back(base + 1);
            indices.push_back(base + 3);
        }
    }

    va = new VertexArray();

    vb = new VertexBuffer(
        vertices.data(),
        static_cast<unsigned int>(
            vertices.size() * sizeof(float)
        )
    );

    VertexBufferLayout layout;
    layout.Push<float>(3);
    layout.Push<float>(3);
    layout.Push<float>(3);

    va->AddBuffer(*vb, layout);

    ib = new ElementBuffer(
        indices.data(),
        static_cast<unsigned int>(
            indices.size() * sizeof(unsigned int)
        )
    );

    indexCount = static_cast<unsigned int>(indices.size());
    meshDirty = false;
}

void Terrain::UpdateMesh()
{
    if (!meshDirty)
        return;

    BuildVertexData();

    vb->UpdateData(
        vertices.data(),
        static_cast<unsigned int>(
            vertices.size() * sizeof(float)
        )
    );

    meshDirty = false;
}

void Terrain::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    UpdateMesh();
    shader.Bind();
    shader.SetUniformMat4f("view", view);
    shader.SetUniformMat4f("projection", projection);
    shader.SetUniformMat4f("model", glm::mat4(1.0f));

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    va->Bind();
    ib->Bind();
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
}

float Terrain::GetHeightAt(float /*worldX*/, float /*worldZ*/) const {
    return 0.0f; // flat terrain
}

glm::vec3 Terrain::GetTerrainColor(float worldX, float worldZ) const {
    float halfSize = numTiles * tileSize * 0.5f;
    int tileX = (int)std::floor((worldX + halfSize) / tileSize);
    int tileZ = (int)std::floor((worldZ + halfSize) / tileSize);

    glm::vec3 baseColor(0.30f, 0.65f, 0.20f);

    // Subtle variation using a simple hash
    float h = std::sin(tileX * 127.1f + tileZ * 311.7f) * 43758.5453f;
    h = h - std::floor(h); // fract
    float variation = h * 0.08f - 0.04f; // ±0.04

    return glm::vec3(
        baseColor.r + variation * 0.5f,
        baseColor.g + variation,
        baseColor.b + variation * 0.3f
    );
}
const Tile* Terrain::GetTile(int x, int z) const
{
    if (x < 0 || z < 0 ||
        x >= numTiles || z >= numTiles)
        return nullptr;

    return &map[z][x];
}

float Terrain::GetGrassDensity(float worldX, float worldZ) const
{
    if (!IsInBounds(worldX, worldZ))
        return 0.0f;

    float halfSize = GetHalfSize();

    int tileX = static_cast<int>(
        std::floor((worldX + halfSize) / tileSize)
    );

    int tileZ = static_cast<int>(
        std::floor((worldZ + halfSize) / tileSize)
    );

    const Tile* t = GetTile(tileX, tileZ);

    if (!t)
        return 0.0f;

    return t->grassDensity;
}

bool Terrain::IsInBounds(float worldX, float worldZ) const {
    float half = GetHalfSize();
    return worldX >= -half && worldX <= half && worldZ >= -half && worldZ <= half;
}

bool Terrain::WorldToTile(float worldX, float worldZ, int& tileX, int& tileZ) const
{
    if (!IsInBounds(worldX, worldZ))
        return false;
    
    float halfSize = GetHalfSize();
    tileX = static_cast<int>(std::floor((worldX + halfSize) / tileSize));
    tileZ = static_cast<int>(std::floor((worldZ + halfSize) / tileSize));
    
    // Clamp to valid range
    if (tileX < 0) tileX = 0;
    if (tileZ < 0) tileZ = 0;
    if (tileX >= numTiles) tileX = numTiles - 1;
    if (tileZ >= numTiles) tileZ = numTiles - 1;
    
    return true;
}
