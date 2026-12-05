#pragma once
#include "environment/Prop.h"
#include "Vendor/Model/Model.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

class Shader;

// Loads each prop model once (by asset path) and draws props with the model shader.
// Needs a current OpenGL context.
class PropModels {
public:
    // Returns null (and remembers the failure) when the file cannot be loaded.
    const vendor::Model* Get(const std::string& model);
    // World transform: the footprint center sits on prop.position, rotated by yaw.
    glm::mat4 Transform(const world::Prop& prop);
    // Horizontal half-extents (x, z) of the scaled, unrotated model; zero if unavailable.
    glm::vec2 HalfExtents(const std::string& model, float scale);
    // Absolute scale that makes the model this wide along x (or this tall if width <= 0).
    float ScaleToFit(const std::string& model, float width, float height);
    // Props grouped by model with their transforms; rebuild only when the props change.
    struct Batch {
        const vendor::Model* model = nullptr;
        float sway = 0, minY = 0, invHeight = 1;
        glm::vec3 tint{1};  // multiplies the model's colors (crops: greener young corn, brown withered)
        float glow = 0;     // light props (lanterns): how brightly their warm parts shine at night
        std::vector<glm::mat4> transforms;
    };
    std::vector<Batch> BuildBatches(const std::vector<world::Prop>& props);
    // Draws the batches; with cullRadius > 0 only copies within that distance (x, z) of cullCenter.
    // Sets the shader's sway (and, with tint, the "tint") uniforms per batch, then leaves sway at 0
    // and tint at 1. The depth pass has no tint uniform and passes tint = false.
    void Render(Shader& shader, const std::vector<Batch>& batches, glm::vec3 cullCenter = glm::vec3(0), float cullRadius = 0,
        bool tint = true);
    void SetSway(const std::string& model, float sway) { swayByModel[model] = sway; }
    void SetGlow(const std::string& model, float glow) { glowByModel[model] = glow; }
private:
    std::map<std::string, float> swayByModel, glowByModel;
    std::map<std::string, std::unique_ptr<vendor::Model>> models;
};
