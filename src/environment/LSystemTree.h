#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>
#include <string>
#include <map>
#include <stack>
#include <tuple>
#include "LSystem.h"
#include "../Vendor/Shader.h"

struct LeafInstance {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 scale;
    float rotation;
    glm::vec3 color;
};

struct TurtleState {
    glm::vec3 position;
    glm::vec3 direction;
    glm::vec3 right;
    glm::vec3 up;
    float length;
    float radius;
    int depth;
};

struct BranchSegment {
    glm::vec3 startPos;
    glm::vec3 endPos;
    float startRadius;
    float endRadius;
    int depth;
    int parentIndex;
    std::vector<int> childIndices;
};

class LSystemTree {
public:
    LSystemTree();
    ~LSystemTree();

    void Init(const glm::vec3& position = glm::vec3(0.0f));
    void Generate(int iterations = 4);
    void Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection);
    void RenderLeaves(Shader& leafShader, const glm::mat4& view, const glm::mat4& projection);
    void Clean();
    
    void SetPosition(const glm::vec3& pos) { position = pos; }
    void SetAngle(float angle) { branchAngle = angle; }
    void SetLengthScale(float scale) { lengthScale = scale; }
    void SetRadiusScale(float scale) { radiusScale = scale; }
    void SetInitialLength(float length) { initialLength = length; }
    void SetInitialRadius(float radius) { initialRadius = radius; }
    void SetRadialSegments(int segments) { radialSegments = segments; }
    void SetAngleRandomness(float r) { angleRandomness = r; }
    void SetLengthRandomness(float r) { lengthRandomness = r; }
    void SetTropism(const glm::vec3& t) { tropism = t; }
    void SetLeafSize(float size) { leafSize = size; }
    void SetLeafDensity(float d) { leafDensityMultiplier = d; }
    
    LSystem& GetLSystem() { return lsystem; }
    int GetBranchCount() const { return branchSegments.size(); }
    int GetLeafCount() const { return leafInstances.size(); }
    
    // For instanced rendering
    GLuint GetBranchVAO() const { return branchVAO; }
    GLuint GetLeafVAO() const { return leafVAO; }
    void RenderInstanced(Shader& shader, const glm::mat4& view, const glm::mat4& projection, int instanceCount);
    void RenderLeavesInstanced(Shader& leafShader, const glm::mat4& view, const glm::mat4& projection, int instanceCount);
    
private:
    void InterpretLSystem(const std::string& str);
    void InterpretSymbol(char c, TurtleState& turtle, std::stack<TurtleState>& stack, int& segmentIndex);
    void GenerateContinuousMesh();
    void CreateVertexRing(const glm::vec3& center, const glm::vec3& direction, float radius,
                          std::vector<glm::vec3>& outVerts, std::vector<glm::vec3>& outNormals);
    void ConnectRings(int startRing, int endRing, std::vector<unsigned int>& indices);
    glm::vec3 CalculateBranchColor(int depth, float radiusRatio);
    void GenerateLeaves();
    void SetupBranchBuffers();
    void SetupLeafBuffers();
    void UpdateLeafInstanceBuffer();
    
    float RandomFloat(float min, float max);
    float ApplyRandomness(float value, float randomness);
    
    LSystem lsystem;
    glm::vec3 position;
    float branchAngle;
    float lengthScale;
    float radiusScale;
    float initialLength;
    float initialRadius;
    int radialSegments;
    float angleRandomness;
    float lengthRandomness;
    glm::vec3 tropism;
    float leafSize;
    float leafDensityMultiplier;
    float divergenceAngle1;
    float divergenceAngle2;
    int minLeafDepth;
    
    std::vector<BranchSegment> branchSegments;
    std::vector<glm::vec3> branchVertices;
    std::vector<glm::vec3> branchNormals;
    std::vector<glm::vec3> branchColors;
    std::vector<unsigned int> branchIndices;
    
    std::vector<glm::vec3> leafQuadVertices;
    std::vector<glm::vec2> leafQuadUVs;
    std::vector<unsigned int> leafQuadIndices;
    std::vector<LeafInstance> leafInstances;
    
    GLuint branchVAO, branchVBO, branchNBO, branchCBO, branchEBO;
    GLuint leafVAO, leafVBO, leafUVBO, leafEBO, leafInstanceVBO;
    GLuint leafTexture;
    bool branchBuffersInitialized;
    bool leafBuffersInitialized;
    
    std::stack<int> segmentIndexStack;
};
