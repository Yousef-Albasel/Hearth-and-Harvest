#shader vertex
#version 330 core

layout(location = 0) in vec3 aPos;
// Instance transform for trees
layout(location = 3) in vec4 aInstanceRow0;
layout(location = 4) in vec4 aInstanceRow1;
layout(location = 5) in vec4 aInstanceRow2;
layout(location = 6) in vec4 aInstanceRow3;

uniform mat4 u_LightSpaceMatrix;
uniform mat4 u_Model;
uniform int u_UseInstancing;

void main() {
    vec4 worldPos;
    if (u_UseInstancing == 1) {
        mat4 instanceModel = mat4(aInstanceRow0, aInstanceRow1, aInstanceRow2, aInstanceRow3);
        worldPos = instanceModel * vec4(aPos, 1.0);
    } else {
        worldPos = u_Model * vec4(aPos, 1.0);
    }
    gl_Position = u_LightSpaceMatrix * worldPos;
}

#shader fragment
#version 330 core

void main() {
    // Depth is written automatically
}
