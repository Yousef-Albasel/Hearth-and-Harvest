#include "LSystemTree.h"
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/constants.hpp>
#include <glm/gtx/rotate_vector.hpp>
#include <iostream>
#include <cmath>
#include "stb_image.h"

LSystemTree::LSystemTree()
    : branchAngle(25.0f), lengthScale(0.90f), radiusScale(0.68f),
      initialLength(4.0f), initialRadius(0.65f), radialSegments(8),
      angleRandomness(0.15f), lengthRandomness(0.10f),
      tropism(0.0f, -0.20f, 0.0f), leafSize(0.89f),
      divergenceAngle1(137.5f), divergenceAngle2(90.0f),
      branchVAO(0), branchVBO(0), branchNBO(0), branchCBO(0), branchEBO(0),
      leafVAO(0), leafVBO(0), leafUVBO(0), leafEBO(0), leafInstanceVBO(0),
      leafTexture(0),
      branchBuffersInitialized(false), leafBuffersInitialized(false),
      position(glm::vec3(0.0f)), minLeafDepth(2),
      leafDensityMultiplier(1.0f)
{
    lsystem.SetAxiom("X");
    lsystem.AddRule('X', "FTF[+XL][-XL][&XL][^XXL]FXL");
    srand(time(nullptr));
}

LSystemTree::~LSystemTree() {
    Clean();
}

void LSystemTree::Init(const glm::vec3& pos) {
    position = pos;
    
    // Load leaf texture if not already loaded
    if (leafTexture == 0) {
        int width, height, nrChannels;
        stbi_set_flip_vertically_on_load(true);
        unsigned char* data = stbi_load("../src/res/assets/leaf.png", &width, &height, &nrChannels, 0);
        if (data) {
            // Convert to RGBA with proper alpha (white = visible, black = transparent)
            int pixelCount = width * height;
            unsigned char* rgbaData = new unsigned char[pixelCount * 4];
            
            for (int i = 0; i < pixelCount; i++) {
                unsigned char luminance;
                if (nrChannels == 1) {
                    luminance = data[i];
                } else if (nrChannels == 3) {
                    luminance = (data[i * 3] + data[i * 3 + 1] + data[i * 3 + 2]) / 3;
                } else {
                    luminance = data[i * 4];  // Use R channel for RGBA
                }
                
                // White leaves get green tint, black background becomes transparent
                rgbaData[i * 4 + 0] = 60;   // R - dark green
                rgbaData[i * 4 + 1] = 120;  // G - green
                rgbaData[i * 4 + 2] = 40;   // B - dark
                rgbaData[i * 4 + 3] = luminance;  // Alpha from luminance
            }
            
            glGenTextures(1, &leafTexture);
            glBindTexture(GL_TEXTURE_2D, leafTexture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaData);
            glGenerateMipmap(GL_TEXTURE_2D);
            
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            
            delete[] rgbaData;
            stbi_image_free(data);
            std::cout << "Loaded leaf texture: src/res/assets/leaf.png (" << width << "x" << height << ", " << nrChannels << " channels, converted to RGBA)" << std::endl;
        } else {
            std::cout << "Failed to load leaf texture" << std::endl;
        }
    }
    
    // Standard quad for texture
    leafQuadVertices = {
        glm::vec3(-0.5f, -0.5f, 0.0f), glm::vec3(0.5f, -0.5f, 0.0f),
        glm::vec3(0.5f, 0.5f, 0.0f), glm::vec3(-0.5f, 0.5f, 0.0f)
    };
    // Proper UVs for full texture usage
    leafQuadUVs = { glm::vec2(0,0), glm::vec2(1,0), glm::vec2(1,1), glm::vec2(0,1) };
    leafQuadIndices = { 0, 1, 2, 0, 2, 3 };
    
    glGenVertexArrays(1, &branchVAO);
    glGenBuffers(1, &branchVBO);
    glGenBuffers(1, &branchNBO);
    glGenBuffers(1, &branchCBO);
    glGenBuffers(1, &branchEBO);
    
    glGenVertexArrays(1, &leafVAO);
    glGenBuffers(1, &leafVBO);
    glGenBuffers(1, &leafUVBO);
    glGenBuffers(1, &leafEBO);
    glGenBuffers(1, &leafInstanceVBO);
    
    SetupLeafBuffers();
    branchBuffersInitialized = true;
    leafBuffersInitialized = true;
}

float LSystemTree::RandomFloat(float min, float max) {
    return min + static_cast<float>(rand()) / (static_cast<float>(RAND_MAX / (max - min)));
}

float LSystemTree::ApplyRandomness(float value, float randomness) {
    return value * (1.0f + RandomFloat(-randomness, randomness));
}

void LSystemTree::Generate(int iterations) {
    branchSegments.clear();
    leafInstances.clear();
    branchVertices.clear();
    branchNormals.clear();
    branchColors.clear();
    branchIndices.clear();
    while (!segmentIndexStack.empty()) segmentIndexStack.pop();
    
    std::string lstring = lsystem.Generate(iterations);
    InterpretLSystem(lstring);
    GenerateContinuousMesh();
    GenerateLeaves();
    
    if (branchBuffersInitialized) SetupBranchBuffers();
    if (leafBuffersInitialized) UpdateLeafInstanceBuffer();
}

void LSystemTree::InterpretLSystem(const std::string& str) {
    TurtleState turtle;
    turtle.position = position;
    turtle.direction = glm::vec3(0.0f, 1.0f, 0.0f);
    turtle.right = glm::vec3(1.0f, 0.0f, 0.0f);
    turtle.up = glm::vec3(0.0f, 0.0f, 1.0f);
    turtle.length = initialLength;
    turtle.radius = initialRadius;
    turtle.depth = 0;
    
    std::stack<TurtleState> stack;
    int segmentIndex = -1;
    
    for (char c : str) {
        InterpretSymbol(c, turtle, stack, segmentIndex);
    }
}

void LSystemTree::InterpretSymbol(char c, TurtleState& turtle, std::stack<TurtleState>& stack, int& segmentIndex) {
    switch (c) {
        case 'F': {
            if (turtle.length < 0.02f || turtle.radius < 0.005f) break;
            
            float actualLength = ApplyRandomness(turtle.length, lengthRandomness);
            glm::vec3 endPos = turtle.position + turtle.direction * actualLength;
            float endRadius = turtle.radius * radiusScale;
            if (endRadius < 0.01f) endRadius = 0.01f;
            
            BranchSegment seg;
            seg.startPos = turtle.position;
            seg.endPos = endPos;
            seg.startRadius = turtle.radius;
            seg.endRadius = endRadius;
            seg.depth = turtle.depth;
            seg.parentIndex = segmentIndex;
            
            if (segmentIndex >= 0 && segmentIndex < (int)branchSegments.size()) {
                branchSegments[segmentIndex].childIndices.push_back(branchSegments.size());
            }
            
            segmentIndex = branchSegments.size();
            branchSegments.push_back(seg);
            
            turtle.position = endPos;
            turtle.radius = endRadius;
            turtle.length *= lengthScale;
            turtle.depth++;
            break;
        }
        case 'X': {
            // X is replaced by rules, no direct action
            break;
        }
        case 'T': {
            // Apply tropism - bend toward tropism direction
            glm::vec3 tropismDir = turtle.direction + tropism;
            if (glm::length(tropismDir) > 0.001f) {
                turtle.direction = glm::normalize(tropismDir);
            }
            break;
        }
        case 'L': {
            // Add leaf at current position if deep enough
            if (turtle.depth >= minLeafDepth) {
                int leafCount = (int)((2 + (rand() % 3)) * leafDensityMultiplier); // Cluster of leaves
                for (int i = 0; i < leafCount; i++) {
                    LeafInstance inst;
                    inst.position = turtle.position;
                    inst.normal = glm::normalize(turtle.direction + glm::vec3(RandomFloat(-0.5f, 0.5f), 0.5f, RandomFloat(-0.5f, 0.5f)));
                    inst.scale = glm::vec2(leafSize * RandomFloat(0.8f, 1.4f));
                    inst.rotation = RandomFloat(0.0f, 360.0f) * glm::pi<float>() / 180.0f;
                    inst.color = glm::vec3(0.2f, 0.6f, 0.15f) * RandomFloat(0.85f, 1.15f);
                    leafInstances.push_back(inst);
                }
            }
            break;
        }
        case '+': {
            float angle = ApplyRandomness(branchAngle, angleRandomness);
            turtle.direction = glm::rotate(turtle.direction, glm::radians(angle), turtle.up);
            turtle.right = glm::rotate(turtle.right, glm::radians(angle), turtle.up);
            break;
        }
        case '-': {
            float angle = ApplyRandomness(branchAngle, angleRandomness);
            turtle.direction = glm::rotate(turtle.direction, glm::radians(-angle), turtle.up);
            turtle.right = glm::rotate(turtle.right, glm::radians(-angle), turtle.up);
            break;
        }
        case '&': {
            float angle = ApplyRandomness(branchAngle, angleRandomness);
            turtle.direction = glm::rotate(turtle.direction, glm::radians(angle), turtle.right);
            turtle.up = glm::rotate(turtle.up, glm::radians(angle), turtle.right);
            break;
        }
        case '^': {
            float angle = ApplyRandomness(branchAngle, angleRandomness);
            turtle.direction = glm::rotate(turtle.direction, glm::radians(-angle), turtle.right);
            turtle.up = glm::rotate(turtle.up, glm::radians(-angle), turtle.right);
            break;
        }
        case '\\': {
            float angle = ApplyRandomness(branchAngle, angleRandomness);
            turtle.right = glm::rotate(turtle.right, glm::radians(angle), turtle.direction);
            turtle.up = glm::rotate(turtle.up, glm::radians(angle), turtle.direction);
            break;
        }
        case '/': {
            float angle = ApplyRandomness(branchAngle, angleRandomness);
            turtle.right = glm::rotate(turtle.right, glm::radians(-angle), turtle.direction);
            turtle.up = glm::rotate(turtle.up, glm::radians(-angle), turtle.direction);
            break;
        }
        case '[': {
            stack.push(turtle);
            segmentIndexStack.push(segmentIndex);
            break;
        }
        case ']': {
            if (!stack.empty()) { turtle = stack.top(); stack.pop(); }
            if (!segmentIndexStack.empty()) { segmentIndex = segmentIndexStack.top(); segmentIndexStack.pop(); }
            break;
        }
    }
}

void LSystemTree::CreateVertexRing(const glm::vec3& center, const glm::vec3& direction, float radius,
                                   std::vector<glm::vec3>& outVerts, std::vector<glm::vec3>& outNormals) {
    glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 right;
    if (std::abs(glm::dot(direction, up)) > 0.999f) {
        right = glm::vec3(1.0f, 0.0f, 0.0f);
    } else {
        right = glm::normalize(glm::cross(direction, glm::vec3(0.0f, 0.0f, 1.0f)));
        if (glm::length(right) < 0.01f) right = glm::normalize(glm::cross(direction, glm::vec3(1.0f, 0.0f, 0.0f)));
    }
    glm::vec3 newUp = glm::cross(right, direction);
    
    for (int i = 0; i <= radialSegments; i++) {
        float theta = (float)i / radialSegments * 2.0f * glm::pi<float>();
        glm::vec3 offset = right * cos(theta) + newUp * sin(theta);
        outVerts.push_back(center + offset * radius);
        outNormals.push_back(glm::normalize(offset));
    }
}

void LSystemTree::ConnectRings(int startRing, int endRing, std::vector<unsigned int>& indices) {
    int vertsPerRing = radialSegments + 1;
    for (int i = 0; i < radialSegments; i++) {
        unsigned int bl = startRing + i, br = startRing + i + 1;
        unsigned int tl = endRing + i, tr = endRing + i + 1;
        indices.push_back(bl); indices.push_back(br); indices.push_back(tl);
        indices.push_back(tl); indices.push_back(br); indices.push_back(tr);
    }
}

glm::vec3 LSystemTree::CalculateBranchColor(int depth, float radiusRatio) {
    float depthFactor = glm::clamp(1.0f - depth * 0.05f, 0.5f, 1.0f);
    return glm::vec3(0.4f, 0.25f, 0.15f) * depthFactor;
}

void LSystemTree::GenerateContinuousMesh() {
    if (branchSegments.empty()) return;
    
    std::vector<int> startRings(branchSegments.size(), -1);
    std::vector<int> endRings(branchSegments.size(), -1);
    
    for (size_t i = 0; i < branchSegments.size(); i++) {
        const auto& seg = branchSegments[i];
        glm::vec3 dir = glm::normalize(seg.endPos - seg.startPos);
        
        startRings[i] = branchVertices.size();
        CreateVertexRing(seg.startPos, dir, seg.startRadius, branchVertices, branchNormals);
        glm::vec3 startColor = CalculateBranchColor(seg.depth, seg.startRadius / initialRadius);
        for (int j = 0; j <= radialSegments; j++) branchColors.push_back(startColor);
        
        endRings[i] = branchVertices.size();
        CreateVertexRing(seg.endPos, dir, seg.endRadius, branchVertices, branchNormals);
        glm::vec3 endColor = CalculateBranchColor(seg.depth + 1, seg.endRadius / initialRadius);
        for (int j = 0; j <= radialSegments; j++) branchColors.push_back(endColor);
    }
    
    for (size_t i = 0; i < branchSegments.size(); i++) {
        ConnectRings(startRings[i], endRings[i], branchIndices);
    }
}

void LSystemTree::GenerateLeaves() {
    // Leaves are now generated by L symbol in InterpretSymbol
    // This function can add additional leaves at branch endpoints if needed
    for (const auto& seg : branchSegments) {
        if (seg.depth >= minLeafDepth && seg.endRadius < initialRadius * 0.25f) {
            // Add a few extra leaves at thin branch endpoints
            int extraLeaves = (int)((2 + (rand() % 3)) * leafDensityMultiplier);
            for (int i = 0; i < extraLeaves; i++) {
                float offsetDist = leafSize * 0.5f;
                glm::vec3 offset(RandomFloat(-offsetDist, offsetDist), RandomFloat(-offsetDist, offsetDist), RandomFloat(-offsetDist, offsetDist));
                
                LeafInstance inst;
                inst.position = seg.endPos + offset;
                inst.normal = glm::normalize(inst.position - (position + glm::vec3(0, initialLength * 2, 0)));
                inst.scale = glm::vec2(leafSize * RandomFloat(0.8f, 1.2f));
                inst.rotation = RandomFloat(0.0f, 360.0f) * glm::pi<float>() / 180.0f;
                inst.color = glm::vec3(0.2f, 0.6f, 0.15f) * RandomFloat(0.85f, 1.15f);
                leafInstances.push_back(inst);
            }
        }
    }
}

void LSystemTree::SetupBranchBuffers() {
    glBindVertexArray(branchVAO);
    
    glBindBuffer(GL_ARRAY_BUFFER, branchVBO);
    glBufferData(GL_ARRAY_BUFFER, branchVertices.size() * sizeof(glm::vec3), branchVertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
    glEnableVertexAttribArray(0);
    
    glBindBuffer(GL_ARRAY_BUFFER, branchNBO);
    glBufferData(GL_ARRAY_BUFFER, branchNormals.size() * sizeof(glm::vec3), branchNormals.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
    glEnableVertexAttribArray(1);
    
    glBindBuffer(GL_ARRAY_BUFFER, branchCBO);
    glBufferData(GL_ARRAY_BUFFER, branchColors.size() * sizeof(glm::vec3), branchColors.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
    glEnableVertexAttribArray(2);
    
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, branchEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, branchIndices.size() * sizeof(unsigned int), branchIndices.data(), GL_STATIC_DRAW);
    
    glBindVertexArray(0);
}

void LSystemTree::SetupLeafBuffers() {
    glBindVertexArray(leafVAO);
    
    glBindBuffer(GL_ARRAY_BUFFER, leafVBO);
    glBufferData(GL_ARRAY_BUFFER, leafQuadVertices.size() * sizeof(glm::vec3), leafQuadVertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
    glEnableVertexAttribArray(0);
    
    glBindBuffer(GL_ARRAY_BUFFER, leafUVBO);
    glBufferData(GL_ARRAY_BUFFER, leafQuadUVs.size() * sizeof(glm::vec2), leafQuadUVs.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), (void*)0);
    glEnableVertexAttribArray(1);
    
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, leafEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, leafQuadIndices.size() * sizeof(unsigned int), leafQuadIndices.data(), GL_STATIC_DRAW);
    
    glBindBuffer(GL_ARRAY_BUFFER, leafInstanceVBO);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(LeafInstance), (void*)offsetof(LeafInstance, position));
    glEnableVertexAttribArray(2); glVertexAttribDivisor(2, 1);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(LeafInstance), (void*)offsetof(LeafInstance, normal));
    glEnableVertexAttribArray(3); glVertexAttribDivisor(3, 1);
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(LeafInstance), (void*)offsetof(LeafInstance, scale));
    glEnableVertexAttribArray(4); glVertexAttribDivisor(4, 1);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, sizeof(LeafInstance), (void*)offsetof(LeafInstance, rotation));
    glEnableVertexAttribArray(5); glVertexAttribDivisor(5, 1);
    glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, sizeof(LeafInstance), (void*)offsetof(LeafInstance, color));
    glEnableVertexAttribArray(6); glVertexAttribDivisor(6, 1);
    
    glBindVertexArray(0);
}

void LSystemTree::UpdateLeafInstanceBuffer() {
    if (leafInstances.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, leafInstanceVBO);
    glBufferData(GL_ARRAY_BUFFER, leafInstances.size() * sizeof(LeafInstance), leafInstances.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void LSystemTree::Render(Shader& shader, const glm::mat4& view, const glm::mat4& projection) {
    if (!branchBuffersInitialized || branchVertices.empty()) return;
    
    shader.Bind();
    shader.SetUniformMat4f("u_View", view);
    shader.SetUniformMat4f("u_Projection", projection);
    shader.SetUniform3f("u_LightDir", 0.5f, 0.8f, -0.5f);
    
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);
    
    glBindVertexArray(branchVAO);
    glDrawElements(GL_TRIANGLES, branchIndices.size(), GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
    
    glDisable(GL_POLYGON_OFFSET_FILL);
}

void LSystemTree::RenderLeaves(Shader& leafShader, const glm::mat4& view, const glm::mat4& projection) {
    if (!leafBuffersInitialized || leafInstances.empty()) return;
    
    leafShader.Bind();
    leafShader.SetUniformMat4f("u_View", view);
    leafShader.SetUniformMat4f("u_Projection", projection);
    leafShader.SetUniform3f("u_LightDir", 0.5f, 0.8f, -0.5f);
    
    // Bind leaf texture
    if (leafTexture != 0) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, leafTexture);
        leafShader.SetUniform1i("u_Texture", 0);
    }
    
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    glBindVertexArray(leafVAO);
    glDrawElementsInstanced(GL_TRIANGLES, leafQuadIndices.size(), GL_UNSIGNED_INT, 0, leafInstances.size());
    glBindVertexArray(0);
    
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
}

void LSystemTree::Clean() {
    if (branchBuffersInitialized) {
        glDeleteVertexArrays(1, &branchVAO);
        glDeleteBuffers(1, &branchVBO);
        glDeleteBuffers(1, &branchNBO);
        glDeleteBuffers(1, &branchCBO);
        glDeleteBuffers(1, &branchEBO);
        branchBuffersInitialized = false;
    }
    if (leafBuffersInitialized) {
        glDeleteVertexArrays(1, &leafVAO);
        glDeleteBuffers(1, &leafVBO);
        glDeleteBuffers(1, &leafUVBO);
        glDeleteBuffers(1, &leafEBO);
        glDeleteBuffers(1, &leafInstanceVBO);
        leafBuffersInitialized = false;
    }
    branchSegments.clear();
    branchVertices.clear();
    branchNormals.clear();
    branchColors.clear();
    branchIndices.clear();
    leafInstances.clear();
}

void LSystemTree::RenderInstanced(Shader& shader, const glm::mat4& view, const glm::mat4& projection, int instanceCount) {
    if (!branchBuffersInitialized || branchVertices.empty() || instanceCount == 0) return;
    
    shader.Bind();
    
    // Check if uniforms exist before setting (silences warnings for shadow pass)
    GLint locView = glGetUniformLocation(shader.GetID(), "u_View");
    if (locView != -1) shader.SetUniformMat4f("u_View", view);
    
    GLint locProj = glGetUniformLocation(shader.GetID(), "u_Projection");
    if (locProj != -1) shader.SetUniformMat4f("u_Projection", projection);
    
    GLint locLight = glGetUniformLocation(shader.GetID(), "u_LightDir");
    if (locLight != -1) shader.SetUniform3f("u_LightDir", 0.5f, 0.8f, -0.5f);
    
    GLint locInst = glGetUniformLocation(shader.GetID(), "u_UseInstancing");
    if (locInst != -1) shader.SetUniform1i("u_UseInstancing", 1);
    
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);
    
    glBindVertexArray(branchVAO);
    glDrawElementsInstanced(GL_TRIANGLES, branchIndices.size(), GL_UNSIGNED_INT, 0, instanceCount);
    glBindVertexArray(0);
    
    glDisable(GL_POLYGON_OFFSET_FILL);
}

void LSystemTree::RenderLeavesInstanced(Shader& leafShader, const glm::mat4& view, const glm::mat4& projection, int instanceCount) {
    if (!leafBuffersInitialized || leafInstances.empty() || instanceCount == 0) return;
    
    leafShader.Bind();
    
    GLint locView = glGetUniformLocation(leafShader.GetID(), "u_View");
    if (locView != -1) leafShader.SetUniformMat4f("u_View", view);
    
    GLint locProj = glGetUniformLocation(leafShader.GetID(), "u_Projection");
    if (locProj != -1) leafShader.SetUniformMat4f("u_Projection", projection);
    
    GLint locLight = glGetUniformLocation(leafShader.GetID(), "u_LightDir");
    if (locLight != -1) leafShader.SetUniform3f("u_LightDir", 0.5f, 0.8f, -0.5f);
    
    GLint locInst = glGetUniformLocation(leafShader.GetID(), "u_UseInstancing");
    if (locInst != -1) leafShader.SetUniform1i("u_UseInstancing", 1);
    
    if (leafTexture != 0) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, leafTexture);
        leafShader.SetUniform1i("u_Texture", 0);
    }
    
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    glBindVertexArray(leafVAO);
    glDrawElementsInstanced(GL_TRIANGLES, leafQuadIndices.size(), GL_UNSIGNED_INT, 0, 
                           leafInstances.size());
    glBindVertexArray(0);
    
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
}
