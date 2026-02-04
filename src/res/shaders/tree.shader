#shader vertex
#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoords;

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;
out float FragHeight;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main() {
    FragPos = vec3(model * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(model))) * aNormal;
    TexCoords = aTexCoords;
    FragHeight = FragPos.y;
    
    gl_Position = projection * view * vec4(FragPos, 1.0);
}

#shader fragment
#version 330 core

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;
in float FragHeight;

out vec4 FragColor;

uniform vec3 lightDirection;
uniform vec3 lightColor;
uniform vec3 viewPos;

// Material textures
struct Material {
    sampler2D texture_diffuse1;
    sampler2D texture_specular1;
};
uniform Material material;
uniform bool hasTexture; // Add this to your C++ code to indicate if textures are loaded

// Fog uniforms
uniform vec3 fogColor;
uniform float fogDensity;
uniform float fogStart;
uniform float fogEnd;
uniform int fogType;

void main() {
    // Base color
    vec3 baseColor;
    
    if (hasTexture) {
        baseColor = texture(material.texture_diffuse1, TexCoords).rgb;
    } else {
        // Fallback color (brownish-green for trees)
        baseColor = vec3(0.3, 0.5, 0.2);
        
        // Slightly darker color for lower parts (trunk)
        if (FragHeight < 2.0) {
            baseColor = mix(vec3(0.4, 0.3, 0.2), baseColor, FragHeight / 2.0);
        }
    }
    
    // Normalize normal
    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(-lightDirection);
    
    // Ambient
    vec3 ambient = 0.4 * lightColor;
    
    // Diffuse
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = diff * lightColor;
    
    // Specular (subtle for trees)
    vec3 viewDir = normalize(viewPos - FragPos);
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(norm, halfwayDir), 0.0), 8.0);
    vec3 specular = spec * lightColor * 0.1;
    
    // Combine lighting
    vec3 result = (ambient + diffuse + specular) * baseColor;
    
    // Fog calculation
    float dist = length(viewPos - FragPos);
    float fogFactor = 0.0;
    
    if (fogType == 0) {
        fogFactor = (fogEnd - dist) / (fogEnd - fogStart);
    } else if (fogType == 1) {
        fogFactor = exp(-fogDensity * dist);
    } else if (fogType == 2) {
        fogFactor = exp(-pow(fogDensity * dist, 2.0));
    }
    
    fogFactor = clamp(fogFactor, 0.0, 1.0);
    result = mix(fogColor, result, fogFactor);
    
    FragColor = vec4(result, 1.0);
}