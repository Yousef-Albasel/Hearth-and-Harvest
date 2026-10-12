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
out vec3 Normal;

uniform mat4 view;
uniform mat4 projection;
uniform float time;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// Interpolated noise gives neighboring blades a shared color patch.
float patchNoise(vec2 p) {
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + vec2(1.0, 0.0)), f.x),
               mix(hash(cell + vec2(0.0, 1.0)), hash(cell + vec2(1.0)), f.x), f.y);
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
    
    // Broad green/dry patches, with a gradual transition instead of speckling.
    float patch = patchNoise(bladeID * 0.09);
    vec3 variedColor = mix(vec3(0.25, 0.43, 0.09), vec3(0.48, 0.61, 0.16), patch);
    variedColor = mix(variedColor, aGroundColor, 0.15);

    // Traveling gusts share one direction; short blades bend less than tall ones.
    vec2 windDirection = vec2(0.8, 0.6);
    float alongWind = dot(bladeID, windDirection);
    float gust = 0.8 + 0.2 * sin(time * 0.6 - alongWind * 0.12);
    float wave = sin(time * 1.8 - alongWind * 0.45);
    float windVariation = mix(0.9, 1.0, hash(bladeID + vec2(2.0, 3.0)));
    vec2 windOffset = windDirection * (0.32 * bladeHeight * gust * wave * windVariation);
    windOffset += vec2(-windDirection.y, windDirection.x) *
        (0.045 * bladeHeight * sin(time * 2.4 + alongWind * 0.7));

    float swayFactor = pow(heightFactor, 1.5);

    rotatedPos.x += windOffset.x * swayFactor;
    rotatedPos.z += windOffset.y * swayFactor;

    WorldPos = rotatedPos + aInstancePos;
    Normal = normalize(vec3(windOffset.x * swayFactor, 1.0, windOffset.y * swayFactor));

    gl_Position = projection * view * vec4(WorldPos, 1.0);

    TexCoord = aTexCoord;
    Height = heightFactor;
    GroundColor = variedColor;
}

#shader fragment
#version 330 core

in vec2 TexCoord;
in float Height;
in vec3 WorldPos;
in vec3 GroundColor;
in vec3 Normal;

out vec4 FragColor;

uniform vec3 cameraPos;
uniform vec3 lightDirection;
uniform vec3 lightColor;
uniform vec3 ambientColor;


void main() {
    // Base gradient color
    vec3 bottomColor = GroundColor * 0.48;
    vec3 midColor = GroundColor;
    vec3 topColor = mix(GroundColor * 1.05, vec3(0.68, 0.72, 0.30), 0.3);

    vec3 albedo;
    if (Height < 0.5)
        albedo = mix(bottomColor, midColor, Height * 2.0);
    else
        albedo = mix(midColor, topColor, (Height - 0.5) * 2.0);

    // Lighting
    vec3 lightDir = normalize(lightDirection);
    vec3 normal = normalize(Normal);

    float diff = max(dot(normal, lightDir), 0.0);
    
    // Subsurface scattering approximation
    float translucency = max(dot(normal, -lightDir), 0.0) * 0.5;
    
    vec3 ambient = ambientColor * albedo;
    vec3 diffuse = (diff + translucency) * lightColor * albedo;
    
    vec3 finalColor = ambient + diffuse;
    
    float dist = length(WorldPos.xz - cameraPos.xz);
    
    // Distance fade for alpha
    float fadeEnd = 150.0;
    float alpha = 1.0 - smoothstep(fadeEnd - 20.0, fadeEnd, dist);
    if (alpha < 0.01) discard;

    FragColor = vec4(finalColor, alpha);
}
