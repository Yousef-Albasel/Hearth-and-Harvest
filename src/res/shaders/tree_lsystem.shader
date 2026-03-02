#shader vertex
#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
// Instance transform matrix (4 vec4s = mat4)
layout(location = 3) in vec4 aInstanceRow0;
layout(location = 4) in vec4 aInstanceRow1;
layout(location = 5) in vec4 aInstanceRow2;
layout(location = 6) in vec4 aInstanceRow3;

out vec3 v_FragPos;
out vec3 v_Normal;
out vec3 v_Color;
out vec4 v_FragPosLightSpace;

uniform mat4 u_View;
uniform mat4 u_Projection;
uniform mat4 u_LightSpaceMatrix;
uniform int u_UseInstancing;
uniform float u_Time;

void main() {
    mat4 instanceModel = mat4(aInstanceRow0, aInstanceRow1, aInstanceRow2, aInstanceRow3);
    
    vec4 worldPos;
    if (u_UseInstancing == 1) {
        worldPos = instanceModel * vec4(aPos, 1.0);
        // Transform normal by the inverse transpose of model matrix (approximation for uniform scale)
        mat3 normalMatrix = mat3(instanceModel);
        v_Normal = normalize(normalMatrix * aNormal);
    } else {
        worldPos = vec4(aPos, 1.0);
        v_Normal = aNormal;
    }
    
    // Wind sway animation - more movement at higher positions
    float height = aPos.y;  // Height in local space
    float swayStrength = height * 0.015;  // Subtle sway
    float windSpeed = 1.5;
    float windOffset = worldPos.x * 0.1 + worldPos.z * 0.1;  // Offset for variety
    float sway = sin(u_Time * windSpeed + windOffset) * swayStrength;
    float sway2 = sin(u_Time * windSpeed * 0.7 + windOffset * 1.3) * swayStrength * 0.5;
    
    worldPos.x += sway;
    worldPos.z += sway2;
    
    v_FragPos = worldPos.xyz;
    v_FragPosLightSpace = u_LightSpaceMatrix * worldPos;
    v_Color = aColor;
    gl_Position = u_Projection * u_View * worldPos;
}

#shader fragment
#version 330 core

in vec3 v_FragPos;
in vec3 v_Normal;
in vec3 v_Color;
in vec4 v_FragPosLightSpace;

out vec4 FragColor;

uniform vec3 u_LightDir;
uniform vec3 u_CameraPos;
uniform sampler2D u_ShadowMap;
uniform vec3 u_LightColor;
uniform vec3 u_AmbientColor;
uniform vec3 fogColor;
uniform float fogDensity;
uniform float fogStart;
uniform float fogEnd;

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
            shadow += currentDepth - bias > pcfDepth ? 0.5 : 1.0;
        }
    }
    shadow /= 9.0;
    return shadow;
}

void main() {
    vec3 normal = normalize(v_Normal);
    vec3 lightDir = normalize(u_LightDir);
    float diff = max(dot(normal, lightDir), 0.0);
    
    float shadow = calculateShadow(v_FragPosLightSpace, normal, lightDir);
    
    vec3 ambient = u_AmbientColor * v_Color;
    vec3 diffuse = u_LightColor * diff * shadow * v_Color;
    vec3 color = ambient + diffuse;
    
    // Fog
    float dist = length(v_FragPos - u_CameraPos);
    float fogFactor = exp(-fogDensity * dist);
    fogFactor = clamp(fogFactor, 0.0, 1.0);
    color = mix(fogColor, color, fogFactor);
    
    // Fade out alpha at far distances
    float alpha = fogFactor;
    if (alpha < 0.01) discard;
    
    FragColor = vec4(color, 1.0);
}
