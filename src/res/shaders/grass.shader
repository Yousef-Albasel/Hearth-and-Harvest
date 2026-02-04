#shader vertex
#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec3 aInstancePos;
layout(location = 3) in float aInstanceRotation;
layout(location = 4) in float aInstanceScale;
layout(location = 5) in vec3 aGroundColor;

out vec2 TexCoord;
out float Height;
out vec3 WorldPos;
out vec3 GroundColor;

uniform mat4 view;
uniform mat4 projection;
uniform float time;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

void main() {
    float bladeHeight = 1.0 * aInstanceScale;
    vec3 scaledPos = aPos * vec3(1.0, bladeHeight, 1.0);

    vec2 bladeID = aInstancePos.xz;
    float leanX = (hash(bladeID) - 0.5) * 0.25;
    float leanZ = (hash(bladeID + vec2(1.0, 0.0)) - 0.5) * 0.25;

    float heightFactor = clamp(scaledPos.y / bladeHeight, 0.0, 1.0);

    scaledPos.x += sin(leanX) * scaledPos.y * heightFactor;
    scaledPos.z += sin(leanZ) * scaledPos.y * heightFactor;

    float cosR = cos(aInstanceRotation);
    float sinR = sin(aInstanceRotation);
    vec3 rotatedPos;
    rotatedPos.x = scaledPos.x * cosR - scaledPos.z * sinR;
    rotatedPos.y = scaledPos.y;
    rotatedPos.z = scaledPos.x * sinR + scaledPos.z * cosR;

    float windStrength = 0.15;
    float windSpeed = 1.2;
    float windFreq = 0.4;

    float windVariation = hash(bladeID + vec2(2.0, 3.0)) * 0.5 + 0.5;
    vec2 windOffset = vec2(
        sin(time * windSpeed + aInstancePos.x * windFreq) * windStrength * windVariation,
        cos(time * windSpeed * 0.8 + aInstancePos.z * windFreq) * windStrength * windVariation
    );

    float swayFactor = pow(heightFactor, 1.5);

    rotatedPos.x += windOffset.x * swayFactor;
    rotatedPos.z += windOffset.y * swayFactor;

    WorldPos = rotatedPos + aInstancePos;

    gl_Position = projection * view * vec4(WorldPos, 1.0);

    TexCoord = aTexCoord;
    Height = heightFactor;
    GroundColor = aGroundColor;
}

#shader fragment
#version 330 core

in vec2 TexCoord;
in float Height;
in vec3 WorldPos;
in vec3 GroundColor;

out vec4 FragColor;

uniform vec3 cameraPos;

void main() {
    vec3 bottomColor = GroundColor * 0.9;
    vec3 midColor = GroundColor;
    vec3 topColor = GroundColor * 1.1;

    vec3 color;
    if (Height < 0.5)
        color = mix(bottomColor, midColor, Height * 2.0);
    else
        color = mix(midColor, topColor, (Height - 0.5) * 2.0);

    color *= 0.95;

    float dist = length(WorldPos.xz - cameraPos.xz);
    float alpha = smoothstep(80.0, 40.0, dist);
    if (alpha < 0.01) discard;

    FragColor = vec4(color, alpha);
}
