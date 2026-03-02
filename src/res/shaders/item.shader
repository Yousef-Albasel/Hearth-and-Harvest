#shader vertex
#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

out vec3 fragPos;
out vec3 fragNormal;

void main()
{
    vec4 worldPos = model * vec4(position, 1.0);
    fragPos = vec3(worldPos);
    fragNormal = mat3(transpose(inverse(model))) * normal;
    gl_Position = projection * view * worldPos;
}

#shader fragment
#version 330 core

in vec3 fragPos;
in vec3 fragNormal;
out vec4 FragColor;

uniform vec3 u_Color;
uniform vec3 viewPos;
uniform int u_RimEnabled;  // 1 = show rim outline, 0 = no rim

void main()
{
    vec3 norm = normalize(fragNormal);
    vec3 lightDir = normalize(vec3(0.5, 0.8, -0.5));
    vec3 viewDir = normalize(viewPos - fragPos);
    
    // Brighten dark MTL colors
    vec3 baseColor = u_Color * 2.5 + vec3(0.1);
    baseColor = clamp(baseColor, 0.0, 1.0);
    
    // Lighting
    vec3 ambient = baseColor * 0.45;
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = baseColor * diff * 0.7;
    
    // Specular
    vec3 reflectDir = reflect(-lightDir, norm);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 16.0);
    vec3 specular = vec3(0.3) * spec;
    
    vec3 result = ambient + diffuse + specular;
    
    // Fresnel rim outline (only for world items, not held)
    if (u_RimEnabled == 1) {
        float rim = 1.0 - max(dot(viewDir, norm), 0.0);
        rim = pow(rim, 2.0);
        result += vec3(1.0) * rim * 0.8;
    }
    
    FragColor = vec4(result, 1.0);
}
