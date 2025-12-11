#shader vertex
#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec3 aInstancePos;
layout(location = 3) in float aInstanceRotation;
layout(location = 4) in float aInstanceScale;

out vec2 TexCoord;
out float Height;
out vec3 WorldPos;

uniform mat4 view;
uniform mat4 projection;
uniform float time;

void main() {
    // Apply instance scale (mainly affects height)
    vec3 scaledPos = aPos;
    scaledPos.y *= aInstanceScale;
    
    // Apply rotation around Y axis
    float cosR = cos(aInstanceRotation);
    float sinR = sin(aInstanceRotation);
    vec3 rotatedPos;
    rotatedPos.x = scaledPos.x * cosR - scaledPos.z * sinR;
    rotatedPos.y = scaledPos.y;
    rotatedPos.z = scaledPos.x * sinR + scaledPos.z * cosR;
    
    // Wind animation (only affects upper portion)
    float windStrength = 0.2;
    float windSpeed = 1.5;
    float windFreq = 0.4;
    
    // Wind waves based on world position
    vec2 windOffset = vec2(
        sin(time * windSpeed + aInstancePos.x * windFreq) * windStrength,
        cos(time * windSpeed * 0.8 + aInstancePos.z * windFreq) * windStrength
    );
    
    // Apply wind - stronger at the top
    float windInfluence = smoothstep(0.0, 1.0, aPos.y);
    windInfluence = windInfluence * windInfluence; // Squared for more dramatic top movement
    
    rotatedPos.x += windOffset.x * windInfluence;
    rotatedPos.z += windOffset.y * windInfluence;
    
    // World position
    WorldPos = rotatedPos + aInstancePos;
    
    gl_Position = projection * view * vec4(WorldPos, 1.0);
    
    TexCoord = aTexCoord;
    Height = aPos.y; // 0 at bottom, 1 at top (before scaling)
}

#shader fragment
#version 330 core

in vec2 TexCoord;
in float Height;
in vec3 WorldPos;

out vec4 FragColor;

uniform vec3 cameraPos;

void main() {
    // Golden/wheat color gradient
    vec3 grassColorBottom = vec3(0.6, 0.5, 0.25);  // Darker golden brown
    vec3 grassColorMid = vec3(0.85, 0.75, 0.45);   // Golden
    vec3 grassColorTop = vec3(0.95, 0.88, 0.6);    // Light wheat/straw
    
    // Three-color gradient
    vec3 grassColor;
    if (Height < 0.5) {
        float t = Height * 2.0;
        grassColor = mix(grassColorBottom, grassColorMid, t);
    } else {
        float t = (Height - 0.5) * 2.0;
        grassColor = mix(grassColorMid, grassColorTop, t);
    }
    
    // Base alpha
    float alpha = 1.0;
    
    // Fade out at tip for softer look
    alpha *= smoothstep(1.0, 0.7, Height);
    
    // Distance fade
    float dist = length(WorldPos.xz - cameraPos.xz);
    alpha *= smoothstep(120.0, 60.0, dist);
    
    grassColor *= 0.9;
    
    if (alpha < 0.1) discard;
    
    FragColor = vec4(grassColor, alpha);
}