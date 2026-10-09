#shader vertex
#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 color;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform float time;

out vec3 fragPos;
out vec3 fragNormal;
out vec3 fragColor;

void main()
{
    vec4 worldPos = model * vec4(position, 1.0);
    
    // Gentle swaying for crops above ground level
    float swayAmount = position.y * 0.03;
    float swaySpeed = 2.0;
    float posHash = sin(position.x * 13.7 + position.z * 27.3) * 0.5 + 0.5;
    worldPos.x += sin(time * swaySpeed + posHash * 6.28) * swayAmount;
    worldPos.z += cos(time * swaySpeed * 0.7 + posHash * 6.28 + 1.0) * swayAmount * 0.6;
    
    fragPos = vec3(worldPos);
    fragNormal = mat3(transpose(inverse(model))) * normal;
    fragColor = color;
    gl_Position = projection * view * worldPos;
}

#shader fragment
#version 330 core

in vec3 fragPos;
in vec3 fragNormal;
in vec3 fragColor;

out vec4 FragColor;

uniform vec3 lightDirection;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform vec3 viewPos;

uniform vec3 fogColor;
uniform float fogDensity;
uniform float fogStart;
uniform float fogEnd;

float calculateFog(float distance) {
    return clamp(exp(-fogDensity * distance), 0.0, 1.0);
}

void main()
{
    vec3 lightDir = normalize(lightDirection);
    vec3 N = normalize(fragNormal);
    vec3 viewDir = normalize(viewPos - fragPos);
    
    // Two-sided lighting for billboard quads
    float NdotL = dot(N, lightDir);
    float diffIntensity = max(abs(NdotL), 0.2);
    
    vec3 albedo = fragColor;
    
    // Subsurface scattering approximation for leaves
    float sss = pow(max(dot(-viewDir, lightDir), 0.0), 3.0) * 0.15;
    
    vec3 ambient = albedo * ambientColor * 0.6;
    vec3 diffuse = albedo * lightColor * diffIntensity * 0.7;
    vec3 scatter = albedo * lightColor * sss;
    
    vec3 result = ambient + diffuse + scatter;
    
    // Fog
    float distance = length(viewPos - fragPos);
    float fogFactor = calculateFog(distance);
    vec3 finalColor = mix(fogColor, result, fogFactor);
    
    FragColor = vec4(finalColor, 1.0);
}
