#shader vertex
#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec3 aInstancePos;
layout(location = 3) in vec3 aInstanceNormal;
layout(location = 4) in vec2 aInstanceScale;
layout(location = 5) in float aInstanceRotation;
layout(location = 6) in vec3 aInstanceColor;
// Tree instance transform (mat4 = 4 vec4s at locations 7-10)
layout(location = 7) in vec4 aTreeRow0;
layout(location = 8) in vec4 aTreeRow1;
layout(location = 9) in vec4 aTreeRow2;
layout(location = 10) in vec4 aTreeRow3;

out vec2 v_UV;
out vec3 v_Color;
out vec3 v_Normal;
out vec3 v_WorldPos;

uniform mat4 u_View;
uniform mat4 u_Projection;
uniform mat4 u_Model;
uniform int u_UseInstancing;
uniform float u_Time;
uniform mat4 u_LightSpaceMatrix;

out vec4 v_FragPosLightSpace;

mat3 rotationMatrix(vec3 axis, float angle) {
    float s = sin(angle);
    float c = cos(angle);
    float oc = 1.0 - c;
    return mat3(
        oc * axis.x * axis.x + c,           oc * axis.x * axis.y - axis.z * s,  oc * axis.z * axis.x + axis.y * s,
        oc * axis.x * axis.y + axis.z * s,  oc * axis.y * axis.y + c,           oc * axis.y * axis.z - axis.x * s,
        oc * axis.z * axis.x - axis.y * s,  oc * axis.y * axis.z + axis.x * s,  oc * axis.z * axis.z + c
    );
}

void main() {
    vec3 scaledPos = aPos * vec3(aInstanceScale, 1.0);
    mat3 rot = rotationMatrix(aInstanceNormal, aInstanceRotation);
    vec3 rotatedPos = rot * scaledPos;
    vec3 localPos = aInstancePos + rotatedPos;
    
    vec3 worldPos;
    if (u_UseInstancing == 1) {
        mat4 treeTransform = mat4(aTreeRow0, aTreeRow1, aTreeRow2, aTreeRow3);
        worldPos = (treeTransform * vec4(localPos, 1.0)).xyz;
    } else {
        // Use the uniform model matrix for per-tree rendering
        worldPos = (u_Model * vec4(localPos, 1.0)).xyz;
    }
    
    // Wind sway animation for leaves - gentler movement to match branches
    float height = aInstancePos.y;  // Height in tree local space
    float swayStrength = height * 0.012;  // Reduced sway strength
    float windSpeed = 1.5;  // Same speed as branches
    float windOffset = worldPos.x * 0.1 + worldPos.z * 0.1 + aInstanceRotation * 0.3;
    float sway = sin(u_Time * windSpeed + windOffset) * swayStrength;
    float sway2 = sin(u_Time * windSpeed * 0.7 + windOffset * 1.3) * swayStrength * 0.5;
    float flutter = sin(u_Time * 2.5 + windOffset * 2.0) * 0.008 * height;  // Slower, subtle flutter
    
    worldPos.x += sway + flutter;
    worldPos.z += sway2;
    
    v_UV = aUV;
    v_Color = aInstanceColor;
    v_Normal = aInstanceNormal;
    v_WorldPos = worldPos;
    v_FragPosLightSpace = u_LightSpaceMatrix * vec4(worldPos, 1.0);
    
    gl_Position = u_Projection * u_View * vec4(worldPos, 1.0);
}


#shader fragment
#version 330 core

in vec2 v_UV;
in vec3 v_Color;
in vec3 v_Normal;
in vec3 v_WorldPos;
in vec4 v_FragPosLightSpace;

out vec4 FragColor;

uniform vec3 u_LightDir;
uniform vec3 u_CameraPos;
uniform sampler2D u_Texture;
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
            shadow += currentDepth - bias > pcfDepth ? 0.5 : 1.0;
        }
    }
    shadow /= 9.0;
    return shadow;
}

uniform vec3 u_LightColor;
uniform vec3 u_AmbientColor;

uniform vec3 fogColor;
uniform float fogDensity;
uniform float fogStart;
uniform float fogEnd;

void main() {
    // ... lighting ...
    vec3 lightDir = normalize(u_LightDir);
    float diff = max(dot(normalize(v_Normal), lightDir), 0.0);
    
    float shadow = calculateShadow(v_FragPosLightSpace, normalize(v_Normal), lightDir);
    
    // Use u_LightColor and u_AmbientColor logic
    // But wait, the previous code had:
    // float lighting = 0.5 + diff * 0.5 * shadow;
    // vec3 color = texColor.rgb * v_Color * lighting;
    
    // I should upgrade this to match grass/terrain lighting
    vec3 ambient = u_AmbientColor; // e.g. 0.4
    vec3 diffuse = u_LightColor * diff * shadow;
    vec3 lightingFunc = ambient + diffuse;
    
    vec4 texColor = texture(u_Texture, v_UV);
    if (texColor.a < 0.5) discard;
    
    vec3 color = texColor.rgb * v_Color * lightingFunc;
    
    // Fog
    float dist = length(v_WorldPos - u_CameraPos);
    float fogFactor = exp(-fogDensity * dist);
    fogFactor = clamp(fogFactor, 0.0, 1.0);
    
    color = mix(fogColor, color, fogFactor);
    
    // Distance Alpha Fade
    float alpha = texColor.a * fogFactor; // Fade out with fog
    if (alpha < 0.01) discard;
    
    FragColor = vec4(color, alpha);
}
