#include "Vendor/Model/Model.h"
#include "character/CharacterAssets.h"
#include "character/CharacterModel.h"
#include "character/Skeleton.h"
#include "Vendor/Shader.h"
#include "Vendor/Texture.h"
#include "Vendor/stb_image.h"
#include <GLFW/glfw3.h>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <cmath>
#include <iostream>
#include <stdexcept>

static void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    if (!glfwInit()) return 77;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    auto* window = glfwCreateWindow(64, 64, "Texture checks", nullptr, nullptr);
    if (!window) { glfwTerminate(); return 77; }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) { glfwDestroyWindow(window); glfwTerminate(); return 77; }
    while (glGetError() != GL_NO_ERROR) {}
    int result = 0;
    try {
        vendor::Model model;
        CharacterModel character;
        Skeleton proceduralPose;
        Shader shader("../src/res/shaders/model.shader");
        GLint linked = 0;
        glGetProgramiv(shader.GetID(), GL_LINK_STATUS, &linked);
        Require(linked == GL_TRUE, "Model shader did not link");
        for (int type = 0; type < static_cast<int>(ModelType::COUNT); ++type) {
            const auto path = GetModelPath(static_cast<ModelType>(type));
            Require(model.LoadModel(path), "Model did not load");
            Assimp::Importer importer;
            const auto* scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_GenNormals |
                aiProcess_CalcTangentSpace | aiProcess_LimitBoneWeights | aiProcess_JoinIdenticalVertices);
            Require(scene && scene->mNumMeshes > 0, "Reference mesh did not load");
            const auto* mesh = scene->mMeshes[scene->mNumMeshes - 1];
            Require(mesh->HasTextureCoords(0), "Character is missing UVs");
            // LoadModel leaves the last uploaded vertex buffer bound. Compare
            // actual GPU UV data to the authored FBX values to catch double flips.
            GLint bytes = 0;
            glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &bytes);
            Require(bytes == mesh->mNumVertices * sizeof(vendor::ModelVertex), "Unexpected vertex buffer");
            std::vector<vendor::ModelVertex> vertices(mesh->mNumVertices);
            glGetBufferSubData(GL_ARRAY_BUFFER, 0, bytes, vertices.data());
            for (unsigned v = 0; v < mesh->mNumVertices; ++v) {
                Require(std::abs(vertices[v].texCoord.x - mesh->mTextureCoords[0][v].x) < 0.000001f &&
                        std::abs(vertices[v].texCoord.y - mesh->mTextureCoords[0][v].y) < 0.000001f,
                        "GPU UVs differ from the FBX palette coordinates");
            }
            model.SetTexture(LoadCharacterTexture(path));
            model.BindTexture();
            GLint minFilter, magFilter, wrapS, wrapT, width, height;
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minFilter);
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magFilter);
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
            Require(minFilter == GL_NEAREST && magFilter == GL_NEAREST, "Palette filtering blends swatches");
            Require(wrapS == GL_CLAMP_TO_EDGE && wrapT == GL_CLAMP_TO_EDGE, "Palette wraps at edges");
            Require(width == 64 && height == 64, "Palette image not uploaded");
            std::vector<unsigned char> pixels(width * height * 4);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            int sourceWidth, sourceHeight, channels;
            stbi_set_flip_vertically_on_load(0);
            auto* source = stbi_load("../assets/texture/people_texture_map.png", &sourceWidth, &sourceHeight, &channels, 4);
            Require(source && sourceWidth == width && sourceHeight == height, "Reference palette failed");
            bool matches = true;
            for (int y = 0; y < height; ++y) for (int x = 0; x < width * 4; ++x)
                matches &= pixels[y * width * 4 + x] == source[(height - 1 - y) * width * 4 + x];
            stbi_image_free(source);
            Require(matches, "Uploaded palette colors/orientation differ from source");
            shader.Bind();
            shader.SetUniformMat4f("view", glm::mat4(1.0f));
            shader.SetUniformMat4f("projection", glm::mat4(1.0f));
            model.Render(shader, glm::mat4(1.0f));
            model.RenderWithBones(shader, glm::mat4(1.0f), model.GetBindPoseTransforms());
            Require(glGetError() == GL_NO_ERROR, "OpenGL rendering error");
            // Exercise the actual game adapter too: selection, discovery,
            // per-model rebinding, procedural fallback, playback, and reload.
            Require(character.LoadModel(static_cast<ModelType>(type)), "Character adapter failed to load");
            Require(character.HasAnimation("Walking"), "Automatic clip discovery failed");
            vendor::AnimationPlayback playback;
            playback.clip = "Walking";
            playback.timeSeconds = 0.25;
            character.Render(shader, glm::mat4(1.0f), proceduralPose, playback);
            playback.previousClip = "Walking";
            playback.previousTimeSeconds = 0.25;
            playback.clip = "MissingClip";
            playback.blend = 0.5f;
            proceduralPose.leftThigh.rotation.x = 0.2f;
            character.Render(shader, glm::mat4(1.0f), proceduralPose, playback);
            character.ReloadAnimations();
            Require(character.HasAnimation("Walking"), "Reload lost walking clip");
            Require(glGetError() == GL_NO_ERROR, "Character adapter rendering error");
        }
        Texture missing("../assets/texture/nonexistent-test-texture.png");
        Require(!missing.IsLoaded(), "Missing texture reported success");
        std::cout << "PASS: all 14 models preserve authored UVs and exact palette colors.\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        result = 1;
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return result;
}
