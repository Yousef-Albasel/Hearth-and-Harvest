#include "Model.h"
#include "Vendor/Shader.h"
#include "Vendor/Texture.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <filesystem>

namespace vendor {
// ---- Helper: convert Assimp matrix to glm ----
static glm::mat4 AiToGlm(const aiMatrix4x4& m) {
    return glm::mat4(
        m.a1, m.b1, m.c1, m.d1,
        m.a2, m.b2, m.c2, m.d2,
        m.a3, m.b3, m.c3, m.d3,
        m.a4, m.b4, m.c4, m.d4
    );
}

// ---- Constructor / Destructor ----
Model::Model() : m_boundsMin(FLT_MAX), m_boundsMax(-FLT_MAX) {}

Model::~Model() {
    Cleanup();
}

void Model::Cleanup() {
    for (auto& mesh : m_meshes) {
        if (mesh.VAO) { glDeleteVertexArrays(1, &mesh.VAO); mesh.VAO = 0; }
        if (mesh.VBO) { glDeleteBuffers(1, &mesh.VBO); mesh.VBO = 0; }
        if (mesh.EBO) { glDeleteBuffers(1, &mesh.EBO); mesh.EBO = 0; }
    }
    m_meshes.clear();
    m_bones.clear();
    m_boneNameToIndex.clear();
    m_rig = AnimationRig{};
    m_clips.clear();
    m_texture.reset();
    m_boundsMin = glm::vec3(FLT_MAX);
    m_boundsMax = glm::vec3(-FLT_MAX);
}

// ---- Load Model ----
bool Model::LoadModel(const std::string& filepath, bool staticAsset) {
    if (onLoadStep) onLoadStep();
    Assimp::Importer importer;

    const aiScene* scene = importer.ReadFile(filepath,
        aiProcess_Triangulate |
        aiProcess_GenNormals |
        // Texture already flips image rows for OpenGL. Preserve the FBX UVs;
        // flipping both selects the wrong rows in the shared color palette.
        aiProcess_CalcTangentSpace |
        aiProcess_LimitBoneWeights |
        aiProcess_JoinIdenticalVertices |
        (staticAsset ? aiProcess_PreTransformVertices : 0)
    );

    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        std::cerr << "[Model] Failed to load: " << filepath
                  << " - " << importer.GetErrorString() << std::endl;
        return false;
    }

    std::cout << "[Model] Loading: " << filepath << std::endl;
    std::cout << "  Meshes: " << scene->mNumMeshes << std::endl;
    std::cout << "  Materials: " << scene->mNumMaterials << std::endl;
    Cleanup();
    m_rig.Initialize(*scene);

    std::vector<std::shared_ptr<Texture>> materialTextures(scene->mNumMaterials);
    if (staticAsset) {
        std::map<std::string, std::shared_ptr<Texture>> cache;
        for (unsigned i = 0; i < scene->mNumMaterials; ++i) {
            aiString path;
            auto* material = scene->mMaterials[i];
            if (material->GetTexture(aiTextureType_BASE_COLOR, 0, &path) != AI_SUCCESS &&
                material->GetTexture(aiTextureType_DIFFUSE, 0, &path) != AI_SUCCESS) continue;
            auto& texture = cache[path.C_Str()];
            if (!texture) {
                if (const auto* embedded = scene->GetEmbeddedTexture(path.C_Str())) {
                    if (embedded->mHeight == 0)
                        texture = std::make_shared<Texture>(reinterpret_cast<const unsigned char*>(embedded->pcData),
                            static_cast<int>(embedded->mWidth));
                } else {
                    const auto file = std::filesystem::path(filepath).parent_path() / path.C_Str();
                    texture = std::make_shared<Texture>(file.string().c_str());
                }
            }
            materialTextures[i] = texture;
        }
    }

    // --- Extract bones from all meshes first ---
    for (unsigned int mi = 0; mi < scene->mNumMeshes; mi++) {
        aiMesh* mesh = scene->mMeshes[mi];
        for (unsigned int bi = 0; bi < mesh->mNumBones; bi++) {
            aiBone* bone = mesh->mBones[bi];
            std::string boneName(bone->mName.C_Str());
            if (m_boneNameToIndex.find(boneName) == m_boneNameToIndex.end()) {
                int idx = (int)m_bones.size();
                BoneInfo info;
                info.name = boneName;
                info.offsetMatrix = AiToGlm(bone->mOffsetMatrix);
                info.nodeIndex = m_rig.FindNode(boneName);
                m_bones.push_back(info);
                m_boneNameToIndex[boneName] = idx;
            }
        }
    }

    // --- Process each mesh ---
    for (unsigned int mi = 0; mi < scene->mNumMeshes; mi++) {
        aiMesh* mesh = scene->mMeshes[mi];

        std::vector<ModelVertex> vertices;
        std::vector<unsigned int> indices;

        bool hasUV = mesh->mTextureCoords[0] != nullptr;

        // Vertices
        for (unsigned int vi = 0; vi < mesh->mNumVertices; vi++) {
            ModelVertex v;
            v.position = glm::vec3(mesh->mVertices[vi].x, mesh->mVertices[vi].y, mesh->mVertices[vi].z);
            
            if (mesh->mNormals) {
                v.normal = glm::vec3(mesh->mNormals[vi].x, mesh->mNormals[vi].y, mesh->mNormals[vi].z);
            }

            if (hasUV) {
                v.texCoord = glm::vec2(mesh->mTextureCoords[0][vi].x, mesh->mTextureCoords[0][vi].y);
            }

            // Update bounds
            m_boundsMin = glm::min(m_boundsMin, v.position);
            m_boundsMax = glm::max(m_boundsMax, v.position);

            vertices.push_back(v);
        }

        // Indices
        for (unsigned int fi = 0; fi < mesh->mNumFaces; fi++) {
            aiFace& face = mesh->mFaces[fi];
            for (unsigned int ii = 0; ii < face.mNumIndices; ii++) {
                indices.push_back(face.mIndices[ii]);
            }
        }

        // Bone weights
        for (unsigned int bi = 0; bi < mesh->mNumBones; bi++) {
            aiBone* bone = mesh->mBones[bi];
            std::string boneName(bone->mName.C_Str());
            int boneIdx = m_boneNameToIndex[boneName];

            for (unsigned int wi = 0; wi < bone->mNumWeights; wi++) {
                unsigned int vertexId = bone->mWeights[wi].mVertexId;
                float weight = bone->mWeights[wi].mWeight;

                if (vertexId < vertices.size()) {
                    // Find an empty slot in this vertex's bone data
                    for (int slot = 0; slot < 4; slot++) {
                        if (vertices[vertexId].boneWeights[slot] == 0.0f) {
                            vertices[vertexId].boneIDs[slot] = boneIdx;
                            vertices[vertexId].boneWeights[slot] = weight;
                            break;
                        }
                    }
                }
            }
        }

        // Get diffuse color from material
        glm::vec3 diffuseColor(0.8f);
        bool woody = false;
        if (mesh->mMaterialIndex < scene->mNumMaterials) {
            aiMaterial* mat = scene->mMaterials[mesh->mMaterialIndex];
            // Trunks by material name: "Bark_NormalTree", "Wood", "Tree_Wood", and the birch's
            // white and black bark. Leaves and everything else sway.
            aiString materialName;
            if (mat->Get(AI_MATKEY_NAME, materialName) == AI_SUCCESS) {
                std::string name = materialName.C_Str();
                for (auto& c : name) c = char(std::tolower((unsigned char)c));
                woody = name.find("bark") != std::string::npos || name.find("wood") != std::string::npos ||
                    name.find("trunk") != std::string::npos || name == "white" || name == "black";
            }
            aiColor4D color;
            if (aiGetMaterialColor(mat, AI_MATKEY_COLOR_DIFFUSE, &color) == AI_SUCCESS) {
                diffuseColor = glm::vec3(color.r, color.g, color.b);
            }
        }

        // --- Upload to GPU ---
        Mesh loadedMesh;
        loadedMesh.indexCount = (unsigned int)indices.size();
        loadedMesh.diffuseColor = diffuseColor;
        loadedMesh.woody = woody;
        loadedMesh.hasTexCoords = hasUV;
        if (mesh->mMaterialIndex < materialTextures.size()) loadedMesh.texture = materialTextures[mesh->mMaterialIndex];

        glGenVertexArrays(1, &loadedMesh.VAO);
        glGenBuffers(1, &loadedMesh.VBO);
        glGenBuffers(1, &loadedMesh.EBO);

        glBindVertexArray(loadedMesh.VAO);

        glBindBuffer(GL_ARRAY_BUFFER, loadedMesh.VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(ModelVertex), vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, loadedMesh.EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

        // Position
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, position));

        // Normal
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, normal));

        // TexCoord
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, texCoord));

        // Bone IDs
        glEnableVertexAttribArray(3);
        glVertexAttribIPointer(3, 4, GL_INT, sizeof(ModelVertex), (void*)offsetof(ModelVertex, boneIDs));

        // Bone Weights
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, boneWeights));

        glBindVertexArray(0);

        m_meshes.push_back(loadedMesh);
    }

    std::cout << "[Model] Model loaded. Bounds: ("
              << m_boundsMin.x << "," << m_boundsMin.y << "," << m_boundsMin.z << ") to ("
              << m_boundsMax.x << "," << m_boundsMax.y << "," << m_boundsMax.z << ")" << std::endl;
    std::cout << "  Height: " << GetModelHeight() << std::endl;

    return true;
}

bool Model::HasAnimation(const std::string& name) const {
    return m_clips.find(name) != m_clips.end();
}

std::vector<std::string> Model::GetAnimationNames() const {
    std::vector<std::string> names;
    for (const auto& entry : m_clips) names.push_back(entry.first);
    return names;
}

bool Model::LoadAnimation(const std::string& name, const std::string& filepath,
    const AnimationBinding& binding) {
    if (name.empty() || !HasBones()) return false;
    AnimationRig clip = m_rig;
    if (!clip.LoadClip(filepath, binding)) return false;
    m_clips[name] = std::move(clip);
    return true;
}

void Model::SetTexture(std::shared_ptr<Texture> texture) {
    m_texture = std::move(texture);
}

void Model::Render(Shader& shader, const glm::mat4& worldTransform) const {
    RenderWithBones(shader, worldTransform, {});
}

// ---- Render with bone transforms ----
void Model::RenderWithBones(Shader& shader, const glm::mat4& worldTransform,
                                   const std::vector<glm::mat4>& boneTransforms) const {
    shader.SetUniformMat4f("model", worldTransform);

    if (!boneTransforms.empty() && HasBones()) {
        shader.SetUniform1i("useBones", 1);
        // Upload bone matrices (limited to 100 bones max)
        int count = std::min((int)boneTransforms.size(), 100);
        for (int i = 0; i < count; i++) {
            std::string name = "boneMatrices[" + std::to_string(i) + "]";
            shader.SetUniformMat4f(name, boneTransforms[i]);
        }
    } else {
        shader.SetUniform1i("useBones", 0);
    }

    for (auto& mesh : m_meshes) {
        const auto& texture = m_texture ? m_texture : mesh.texture;
        const bool textured = texture && texture->IsLoaded() && mesh.hasTexCoords;
        shader.SetUniform1i("hasTexture", textured ? 1 : 0);
        shader.SetUniform3v("color", mesh.diffuseColor);
        if (textured) {
            texture->Bind(0);
            shader.SetUniform1i("textureSampler", 0);
        }
        
        glBindVertexArray(mesh.VAO);
        glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
    }

    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Model::RenderMany(Shader& shader, const std::vector<glm::mat4>& worldTransforms) const {
    if (worldTransforms.empty()) return;
    shader.SetUniform1i("useBones", 0);
    shader.SetUniform1i("textureSampler", 0);
    const int modelLocation = glGetUniformLocation(shader.GetID(), "model");
    const int rigidLocation = glGetUniformLocation(shader.GetID(), "swayRigid");
    for (auto& mesh : m_meshes) {
        if (rigidLocation >= 0) glUniform1f(rigidLocation, mesh.woody ? 1.0f : 0.0f);
        const auto& texture = m_texture ? m_texture : mesh.texture;
        const bool textured = texture && texture->IsLoaded() && mesh.hasTexCoords;
        shader.SetUniform1i("hasTexture", textured ? 1 : 0);
        shader.SetUniform3v("color", mesh.diffuseColor);
        if (textured) texture->Bind(0);
        glBindVertexArray(mesh.VAO);
        for (const auto& transform : worldTransforms) {
            glUniformMatrix4fv(modelLocation, 1, GL_FALSE, &transform[0][0]);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
        }
    }
    if (rigidLocation >= 0) glUniform1f(rigidLocation, 0.0f);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Model::BindTexture(unsigned int slot) const {
    if (m_texture) {
        m_texture->Bind(slot);
    }
}

std::vector<glm::mat4> Model::SkinningMatrices(const std::vector<glm::mat4>& globals) const {
    std::vector<glm::mat4> result(m_bones.size(), glm::mat4(1.0f));
    for (size_t i = 0; i < m_bones.size(); ++i)
        if (m_bones[i].nodeIndex >= 0)
            result[i] = globals[m_bones[i].nodeIndex] * m_bones[i].offsetMatrix;
    return result;
}

std::vector<glm::mat4> Model::GetBindPoseTransforms() const {
    return SkinningMatrices(m_rig.ToModelSpace({}));
}

std::vector<glm::mat4> Model::EvaluatePose(const AnimationPlayback& playback,
    const NodeRotations& rotations, const NodeRotations& overlay) const {
    std::vector<glm::mat4> localPose;
    for (const auto& node : m_rig.Nodes()) localPose.push_back(node.local);
    for (const auto& rotation : rotations) {
        const int node = m_rig.FindNode(rotation.first);
        if (node >= 0) localPose[node] *= glm::mat4_cast(rotation.second);
    }
    const auto current = m_clips.find(playback.clip);
    const auto previous = m_clips.find(playback.previousClip);
    const float blend = glm::clamp(playback.blend, 0.0f, 1.0f);
    if (previous != m_clips.end())
        localPose = previous->second.EvaluateLocal(playback.previousTimeSeconds,
            current != m_clips.end() ? 1.0f : 1.0f - blend, localPose,
            playback.previousLoop, playback.inPlace);
    if (current != m_clips.end())
        localPose = current->second.EvaluateLocal(playback.timeSeconds, blend, localPose,
            playback.loop, playback.inPlace);
    for (const auto& rotation : overlay) {
        const int node = m_rig.FindNode(rotation.first);
        if (node >= 0) localPose[node] *= glm::mat4_cast(rotation.second);
    }
    return SkinningMatrices(m_rig.ToModelSpace(localPose));
}
} // namespace vendor
