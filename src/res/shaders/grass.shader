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
out vec4 FragPosLightSpace;
out vec3 Normal;

uniform mat4 view;
uniform mat4 projection;
uniform float time;
uniform mat4 u_LightSpaceMatrix;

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
    
    // Color variation based on position
    float noiseVal = hash(aInstancePos.xz * 0.1); // Low freq noise
    // Shift color slightly for variety
    vec3 baseColor = aGroundColor;
    baseColor *= mix(0.8, 1.2, noiseVal); // Brightness var
    // Slight hue shift/earthiness
    if(noiseVal > 0.7) baseColor = mix(baseColor, vec3(0.5, 0.45, 0.3), 0.3); // Dried grass patches
    
    // Pass to fragment
    // We were passing aGroundColor directly. Now we need to pass this varied color.
    // The "GroundColor" out variable is used in main. 
    // Wait, GroundColor is set at the end of main. I should modify that assignment.
    // I'll calculate `variedColor` here and assign it later.
    vec3 variedColor = baseColor;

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
    
    // Approximate normal: Mostly up, but bent by sway
    // For simple grass, pointing strict UP (0,1,0) often looks better/fluffier
    // than trying to follow the blade geometry which causes harsh shading.
    // We'll blend it slightly with the sway direction.
    Normal = normalize(vec3(windOffset.x * swayFactor, 1.0, windOffset.y * swayFactor));

    gl_Position = projection * view * vec4(WorldPos, 1.0);
    FragPosLightSpace = u_LightSpaceMatrix * vec4(WorldPos, 1.0);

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
in vec4 FragPosLightSpace;
in vec3 Normal;

out vec4 FragColor;

uniform vec3 cameraPos;
uniform vec3 lightDirection;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform sampler2D u_ShadowMap;

// Shadow calculation with PCF
float calculateShadow(vec4 fragPosLightSpace, vec3 normal, vec3 lightDir) {
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;
    
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0)
        return 1.0;
        
    float closestDepth = texture(u_ShadowMap, projCoords.xy).r;
    float currentDepth = projCoords.z;
    float bias = max(0.005 * (1.0 - dot(normal, lightDir)), 0.002);
    
    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(u_ShadowMap, 0);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(u_ShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += currentDepth - bias > pcfDepth ? 0.3 : 1.0; // Soften shadow darkness
        }
    }
    shadow /= 9.0;
    return shadow;
}

uniform vec3 fogColor;
uniform float fogDensity;
uniform float fogStart;
uniform float fogEnd;

void main() {
    // Base gradient color
    vec3 bottomColor = GroundColor * 0.8; // Slightly darker bottom
    vec3 midColor = GroundColor;
    vec3 topColor = GroundColor * 1.1;

    vec3 albedo;
    if (Height < 0.5)
        albedo = mix(bottomColor, midColor, Height * 2.0);
    else
        albedo = mix(midColor, topColor, (Height - 0.5) * 2.0);

    // Apply lighting
    vec3 lightDir = normalize(lightDirection);
    vec3 normal = normalize(Normal);

    // Diffuse
    float diff = max(dot(normal, lightDir), 0.0);
    
    // Shadows
    float shadow = calculateShadow(FragPosLightSpace, normal, lightDir);
    
    // Subsurface Scattering approximation - translucent grass
    float translucency = max(dot(normal, -lightDir), 0.0) * 0.5;
    
    // Combine lighting: Ambient + (Diffuse + Translucency) * Shadow * LightColor
    vec3 ambient = ambientColor * albedo;
    vec3 diffuse = (diff + translucency) * lightColor * shadow * albedo;
    
    vec3 finalColor = ambient + diffuse;
    
    // Fog Calculation (Exponential)
    float dist = length(WorldPos.xz - cameraPos.xz);
    float fogFactor = exp(-fogDensity * dist);
    fogFactor = clamp(fogFactor, 0.0, 1.0);
    
    finalColor = mix(fogColor, finalColor, fogFactor);
    
    // Distance Fade for alpha clipping (separate from fog color mixing)
    float alpha = smoothstep(fogEnd, fogEnd - 20.0, dist); // Start fading before max distance
    if (alpha < 0.01) discard;

    FragColor = vec4(finalColor, alpha);
}
