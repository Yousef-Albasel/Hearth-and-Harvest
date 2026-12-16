#include "Terrain.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <vector>
#include <stdexcept>
#include <algorithm>
#include <cstdint>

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
    if (tileMap) glDeleteTextures(1, &tileMap);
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

void Terrain::Init(int gridTiles, float ts, const std::vector<Tile>& tiles, const TerrainRelief& shape) {
    if(va || gridTiles<1 || tiles.size()!=size_t(gridTiles)*gridTiles)
        throw std::invalid_argument("Terrain batch initialization needs a fresh terrain and complete tile data");
    numTiles=gridTiles; tileSize=ts; relief=shape;
    map.assign(numTiles,std::vector<Tile>(numTiles));
    for(int z=0;z<numTiles;++z) for(int x=0;x<numTiles;++x) map[z][x]=tiles[z*numTiles+x];
    BuildMesh();
}
void Terrain::Swap(Terrain& other) noexcept {
    using std::swap;
    swap(va,other.va); swap(vb,other.vb); swap(ib,other.ib); swap(indexCount,other.indexCount); swap(tileMap,other.tileMap);
    vertices.swap(other.vertices); indices.swap(other.indices); map.swap(other.map);
    swap(meshDirty,other.meshDirty); swap(numTiles,other.numTiles); swap(tileSize,other.tileSize);
    swap(relief,other.relief);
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
    (void)normal;

    // Each corner takes the average color of the tiles around it. The terrain shader now blends
    // from the tile map (UploadTileMap) instead, keeping soil edges tight; this stays as the vertex color.
    std::vector<glm::vec3> corners(size_t(numTiles + 1) * (numTiles + 1), glm::vec3(0));
    for (int cz = 0; cz <= numTiles; ++cz) for (int cx = 0; cx <= numTiles; ++cx) {
        glm::vec3 sum(0); int count = 0;
        for (int dz = -1; dz <= 0; ++dz) for (int dx = -1; dx <= 0; ++dx) {
            const int tx = cx + dx, tz = cz + dz;
            if (tx < 0 || tz < 0 || tx >= numTiles || tz >= numTiles) continue;
            sum += map[tz][tx].color; ++count;
        }
        corners[size_t(cz) * (numTiles + 1) + cx] = sum / float(std::max(count, 1));
    }

    for (int z = 0; z < numTiles; ++z)
    {
        for (int x = 0; x < numTiles; ++x)
        {
            const float x0 = -halfSize + x * tileSize;
            const float x1 = x0 + tileSize;
            const float z0 = -halfSize + z * tileSize;
            const float z1 = z0 + tileSize;

            auto addVertex = [&](float px, float pz, int cx, int cz)
            {
                const glm::vec3 color = corners[size_t(cz) * (numTiles + 1) + cx];
                const float e = tileSize * .5f;
                const glm::vec3 n = glm::normalize(glm::vec3(GetHeightAt(px - e, pz) - GetHeightAt(px + e, pz), 2 * e,
                    GetHeightAt(px, pz - e) - GetHeightAt(px, pz + e)));
                vertices.insert(vertices.end(), {
                    px, GetHeightAt(px, pz), pz,
                    n.x, n.y, n.z,
                    color.r, color.g, color.b
                });
            };

            addVertex(x0, z0, x, z);
            addVertex(x0, z1, x, z + 1);
            addVertex(x1, z0, x + 1, z);
            addVertex(x1, z1, x + 1, z + 1);
        }
    }
    UploadTileMap();
}

void Terrain::UploadTileMap()
{
    std::vector<float> colors;
    colors.reserve(size_t(numTiles) * numTiles * 3);
    for (int z = 0; z < numTiles; ++z) for (int x = 0; x < numTiles; ++x) {
        const glm::vec3& c = map[z][x].color;
        colors.insert(colors.end(), {c.r, c.g, c.b});
    }
    GLint previous = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    if (!tileMap) {
        glGenTextures(1, &tileMap);
        glBindTexture(GL_TEXTURE_2D, tileMap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        glBindTexture(GL_TEXTURE_2D, tileMap);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB32F, numTiles, numTiles, 0, GL_RGB, GL_FLOAT, colors.data());
    glBindTexture(GL_TEXTURE_2D, GLuint(previous));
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
    constexpr int TileMapUnit = 4; // 3 is the grass mask, 5 the shadow map
    glActiveTexture(GL_TEXTURE0 + TileMapUnit);
    glBindTexture(GL_TEXTURE_2D, tileMap);
    glActiveTexture(GL_TEXTURE0);
    shader.SetUniform1i("tileMap", TileMapUnit);
    shader.SetUniform1i("tileGrid", numTiles);
    shader.SetUniform1f("tileSize", tileSize);
    shader.SetUniform1f("tileOrigin", -GetHalfSize());

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    va->Bind();
    ib->Bind();
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
}

// Smooth value noise in [0, 1].
static float ReliefHash(int x, int z, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(z) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float(h & 0xffffff) / float(0xffffff);
}
static float ReliefNoise(float x, float z, uint32_t seed) {
    const int xi = int(std::floor(x)), zi = int(std::floor(z));
    const float fx = x - xi, fz = z - zi, u = fx * fx * (3 - 2 * fx), v = fz * fz * (3 - 2 * fz);
    const float a = ReliefHash(xi, zi, seed), b = ReliefHash(xi + 1, zi, seed);
    const float c = ReliefHash(xi, zi + 1, seed), d = ReliefHash(xi + 1, zi + 1, seed);
    return (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + d * u) * v;
}

float Terrain::GetHeightAt(float worldX, float worldZ) const {
    float basin = 0;
    for (const auto& pond : relief.ponds) basin += pond.Basin(worldX, worldZ);
    return basin + HillHeight(worldX, worldZ);
}

float Terrain::HillHeight(float worldX, float worldZ) const {
    if (relief.hillHeight <= 0) return 0.0f; // flat terrain
    // Flat village disc, rising smoothly toward the map edges into noisy hills.
    const float distance = std::sqrt(worldX * worldX + worldZ * worldZ);
    const float rise = std::max(GetHalfSize() - relief.flatRadius, 1.0f);
    float t = std::clamp((distance - relief.flatRadius) / rise, 0.0f, 1.0f);
    t = t * t * (3 - 2 * t);
    for (const auto& f : relief.flats) {
        const float dx = worldX - f.x, dz = worldZ - f.y;
        float k = std::clamp((std::sqrt(dx * dx + dz * dz) - f.z) / 12.0f, 0.0f, 1.0f);
        t *= k * k * (3 - 2 * k);
    }
    const float n = .65f * ReliefNoise(worldX * .035f, worldZ * .035f, relief.seed) +
        .35f * ReliefNoise(worldX * .09f, worldZ * .09f, relief.seed + 1);
    return relief.hillHeight * t * (.3f + .7f * n);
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
