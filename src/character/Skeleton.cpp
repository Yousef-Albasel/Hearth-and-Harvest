#include "Skeleton.h"
#include <GL/glew.h>

void Skeleton::Init() {
    // Torso - wider shoulders, defined chest
    CreateBoxMesh(pelvis, 0.5f, 0.35f, 0.25f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(chest, 0.65f, 0.55f, 0.28f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(neck, 0.18f, 0.12f, 0.18f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(head, 0.35f, 0.42f, 0.38f, glm::vec3(0.9f, 0.75f, 0.65f));
    
    // Arms - more muscular proportions
    CreateBoxMesh(leftUpperArm, 0.16f, 0.48f, 0.16f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(leftForearm, 0.14f, 0.42f, 0.14f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(leftHand, 0.12f, 0.18f, 0.08f, glm::vec3(0.9f, 0.75f, 0.65f));
    
    CreateBoxMesh(rightUpperArm, 0.16f, 0.48f, 0.16f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(rightForearm, 0.14f, 0.42f, 0.14f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(rightHand, 0.12f, 0.18f, 0.08f, glm::vec3(0.9f, 0.75f, 0.65f));
    
    // Legs - athletic proportions with proper thigh/calf ratio
    CreateBoxMesh(leftThigh, 0.22f, 0.65f, 0.22f, glm::vec3(0.3f, 0.3f, 0.3f)); // Dark shorts
    CreateBoxMesh(leftShin, 0.18f, 0.62f, 0.18f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(leftFoot, 0.16f, 0.12f, 0.32f, glm::vec3(0.95f, 0.9f, 0.4f)); // Yellow shoes
    
    CreateBoxMesh(rightThigh, 0.22f, 0.65f, 0.22f, glm::vec3(0.3f, 0.3f, 0.3f)); // Dark shorts
    CreateBoxMesh(rightShin, 0.18f, 0.62f, 0.18f, glm::vec3(0.9f, 0.75f, 0.65f));
    CreateBoxMesh(rightFoot, 0.16f, 0.12f, 0.32f, glm::vec3(0.95f, 0.9f, 0.4f)); // Yellow shoes
    
    SetupHierarchy();
}

void Skeleton::SetupHierarchy() {
    // Chest connection - slightly higher
    chest.parent = &pelvis;
    chest.position = glm::vec3(0.0f, 0.45f, 0.0f);
    chest.pivotPoint = glm::vec3(0.0f, -0.275f, 0.0f);
    
    neck.parent = &chest;
    neck.position = glm::vec3(0.0f, 0.335f, 0.0f);
    
    head.parent = &neck;
    head.position = glm::vec3(0.0f, 0.27f, 0.0f);
    
    // Arms - positioned at shoulder width
    leftUpperArm.parent = &chest;
    leftUpperArm.position = glm::vec3(-0.405f, 0.18f, 0.0f);
    leftUpperArm.pivotPoint = glm::vec3(0.0f, 0.24f, 0.0f);
    
    leftForearm.parent = &leftUpperArm;
    leftForearm.position = glm::vec3(0.0f, -0.48f, 0.0f);
    leftForearm.pivotPoint = glm::vec3(0.0f, 0.21f, 0.0f);
    
    leftHand.parent = &leftForearm;
    leftHand.position = glm::vec3(0.0f, -0.33f, 0.0f);
    
    rightUpperArm.parent = &chest;
    rightUpperArm.position = glm::vec3(0.405f, 0.18f, 0.0f);
    rightUpperArm.pivotPoint = glm::vec3(0.0f, 0.24f, 0.0f);
    
    rightForearm.parent = &rightUpperArm;
    rightForearm.position = glm::vec3(0.0f, -0.48f, 0.0f);
    rightForearm.pivotPoint = glm::vec3(0.0f, 0.21f, 0.0f);
    
    rightHand.parent = &rightForearm;
    rightHand.position = glm::vec3(0.0f, -0.33f, 0.0f);
    
    // Legs - hip width spacing
    leftThigh.parent = &pelvis;
    leftThigh.position = glm::vec3(-0.14f, -0.25f, 0.0f);
    leftThigh.pivotPoint = glm::vec3(0.0f, 0.325f, 0.0f);
    
    leftShin.parent = &leftThigh;
    leftShin.position = glm::vec3(0.0f, -0.65f, 0.0f);
    leftShin.pivotPoint = glm::vec3(0.0f, 0.31f, 0.0f);
    
    leftFoot.parent = &leftShin;
    leftFoot.position = glm::vec3(0.0f, -0.37f, 0.12f);
    
    rightThigh.parent = &pelvis;
    rightThigh.position = glm::vec3(0.14f, -0.25f, 0.0f);
    rightThigh.pivotPoint = glm::vec3(0.0f, 0.325f, 0.0f);
    
    rightShin.parent = &rightThigh;
    rightShin.position = glm::vec3(0.0f, -0.65f, 0.0f);
    rightShin.pivotPoint = glm::vec3(0.0f, 0.31f, 0.0f);
    
    rightFoot.parent = &rightShin;
    rightFoot.position = glm::vec3(0.0f, -0.37f, 0.12f);
}

void Skeleton::ResetPose() {
    pelvis.rotation = glm::vec3(0.0f);
    pelvis.position = glm::vec3(0.0f);
    chest.rotation = glm::vec3(0.0f);
    neck.rotation = glm::vec3(0.0f);
    head.rotation = glm::vec3(0.0f);
    
    leftUpperArm.rotation = glm::vec3(0.0f);
    leftForearm.rotation = glm::vec3(0.0f);
    leftHand.rotation = glm::vec3(0.0f);
    
    rightUpperArm.rotation = glm::vec3(0.0f);
    rightForearm.rotation = glm::vec3(0.0f);
    rightHand.rotation = glm::vec3(0.0f);
    
    leftThigh.rotation = glm::vec3(0.0f);
    leftShin.rotation = glm::vec3(0.0f);
    leftFoot.rotation = glm::vec3(0.0f);
    
    rightThigh.rotation = glm::vec3(0.0f);
    rightShin.rotation = glm::vec3(0.0f);
    rightFoot.rotation = glm::vec3(0.0f);
}

void Skeleton::CreateBoxMesh(BodyPart& part, float width, float height, float depth, glm::vec3 color) {
    float w = width / 2.0f;
    float h = height / 2.0f;
    float d = depth / 2.0f;
    
    float vertices[] = {
        -w, -h,  d, w, -h,  d, w,  h,  d, -w,  h,  d,
        -w, -h, -d, w, -h, -d, w,  h, -d, -w,  h, -d
    };
    
    unsigned int indices[] = {
        0, 1, 2,  2, 3, 0,
        5, 4, 7,  7, 6, 5,
        4, 0, 3,  3, 7, 4,
        1, 5, 6,  6, 2, 1,
        3, 2, 6,  6, 7, 3,
        4, 5, 1,  1, 0, 4
    };
    
    part.scale = glm::vec3(width, height, depth);
    part.mesh.color = color;
    part.mesh.indexCount = 36;
    
    part.mesh.va = new VertexArray();
    part.mesh.vb = new VertexBuffer(vertices, sizeof(vertices));
    part.mesh.ib = new ElementBuffer(indices, sizeof(indices));
    
    VertexBufferLayout layout;
    layout.Push<float>(3);
    part.mesh.va->AddBuffer(*part.mesh.vb, layout);
}

void Skeleton::Render(Shader& shader, const glm::mat4& worldTransform) {
    RenderBodyPart(pelvis, worldTransform, shader);
}

void Skeleton::RenderBodyPart(BodyPart& part, glm::mat4 parentTransform, Shader& shader) {
    glm::mat4 localTransform = glm::translate(parentTransform, part.position);
    localTransform = glm::translate(localTransform, part.pivotPoint);
    localTransform = glm::rotate(localTransform, part.rotation.x, glm::vec3(1.0f, 0.0f, 0.0f));
    localTransform = glm::rotate(localTransform, part.rotation.y, glm::vec3(0.0f, 1.0f, 0.0f));
    localTransform = glm::rotate(localTransform, part.rotation.z, glm::vec3(0.0f, 0.0f, 1.0f));
    localTransform = glm::translate(localTransform, -part.pivotPoint);
    
    // Cache this transform for external use (e.g., item attachment)
    part.cachedWorldTransform = localTransform;
    
    shader.SetUniformMat4f("model", localTransform);
    shader.SetUniform3f("color", part.mesh.color.r, part.mesh.color.g, part.mesh.color.b);
    
    part.mesh.va->Bind();
    part.mesh.ib->Bind();
    glDrawElements(GL_TRIANGLES, part.mesh.indexCount, GL_UNSIGNED_INT, nullptr);
    
    if (&part == &pelvis) {
        RenderBodyPart(chest, localTransform, shader);
        RenderBodyPart(leftThigh, localTransform, shader);
        RenderBodyPart(rightThigh, localTransform, shader);
    }
    else if (&part == &chest) {
        RenderBodyPart(neck, localTransform, shader);
        RenderBodyPart(leftUpperArm, localTransform, shader);
        RenderBodyPart(rightUpperArm, localTransform, shader);
    }
    else if (&part == &neck) RenderBodyPart(head, localTransform, shader);
    else if (&part == &leftUpperArm) RenderBodyPart(leftForearm, localTransform, shader);
    else if (&part == &leftForearm) RenderBodyPart(leftHand, localTransform, shader);
    else if (&part == &rightUpperArm) RenderBodyPart(rightForearm, localTransform, shader);
    else if (&part == &rightForearm) RenderBodyPart(rightHand, localTransform, shader);
    else if (&part == &leftThigh) RenderBodyPart(leftShin, localTransform, shader);
    else if (&part == &leftShin) RenderBodyPart(leftFoot, localTransform, shader);
    else if (&part == &rightThigh) RenderBodyPart(rightShin, localTransform, shader);
    else if (&part == &rightShin) RenderBodyPart(rightFoot, localTransform, shader);
}

void Skeleton::Cleanup() {
    CleanupMesh(pelvis.mesh);
    CleanupMesh(chest.mesh);
    CleanupMesh(neck.mesh);
    CleanupMesh(head.mesh);
    CleanupMesh(leftUpperArm.mesh);
    CleanupMesh(leftForearm.mesh);
    CleanupMesh(leftHand.mesh);
    CleanupMesh(rightUpperArm.mesh);
    CleanupMesh(rightForearm.mesh);
    CleanupMesh(rightHand.mesh);
    CleanupMesh(leftThigh.mesh);
    CleanupMesh(leftShin.mesh);
    CleanupMesh(leftFoot.mesh);
    CleanupMesh(rightThigh.mesh);
    CleanupMesh(rightShin.mesh);
    CleanupMesh(rightFoot.mesh);
}

void Skeleton::CleanupMesh(Mesh& mesh) {
    if (mesh.va) {
        delete mesh.va;
        delete mesh.vb;
        delete mesh.ib;
        mesh.va = nullptr;
        mesh.vb = nullptr;
        mesh.ib = nullptr;
    }
}