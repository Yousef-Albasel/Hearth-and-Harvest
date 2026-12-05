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



// ---- Shared lighting (same block in terrain, grass, crop, flower, model and water shaders) ----
uniform vec3 groundAmbient;      // light bounced up from the ground; ambientColor is the sky above
uniform vec3 fogColor;           // the sky's horizon color
uniform float fogDensity;
uniform vec3 viewPos;
uniform mat4 lightSpace;
uniform int shadowsOn;
uniform sampler2DShadow shadowMap;

// 1 = fully lit by the sun, 0 = in shadow. 3x3 hardware-filtered taps give soft edges.
float SunShadow(vec3 worldPos, vec3 normal, vec3 lightDir) {
    if (shadowsOn == 0) return 1.0;
    float facing = dot(normal, lightDir);
    vec4 clip = lightSpace * vec4(worldPos + normal * 0.06, 1.0);
    vec3 p = clip.xyz / clip.w * 0.5 + 0.5;
    if (p.z >= 1.0 || p.x <= 0.0 || p.y <= 0.0 || p.x >= 1.0 || p.y >= 1.0) return 1.0;
    float bias = mix(0.0012, 0.0003, clamp(abs(facing), 0.0, 1.0));
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            lit += texture(shadowMap, vec3(p.xy + vec2(x, y) * texel, p.z - bias));
    lit /= 9.0;
    // Fade out toward the edge of the shadowed area instead of a hard border.
    vec2 edge = min(p.xy, 1.0 - p.xy);
    return mix(1.0, lit, smoothstep(0.0, 0.08, min(edge.x, edge.y)));
}
// Sky light from above, ground bounce from below.
vec3 HemisphereAmbient(vec3 normal) {
    return mix(groundAmbient, ambientColor, clamp(normal.y * 0.5 + 0.5, 0.0, 1.0));
}
// Aerial perspective: distant things fade toward the horizon color.
vec3 ApplyFog(vec3 color, vec3 worldPos) {
    float d = max(length(worldPos - viewPos) - 35.0, 0.0) * fogDensity;
    return mix(color, fogColor, 1.0 - exp(-d * d));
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
    
    float shadow = SunShadow(fragPos, vec3(0.0, 1.0, 0.0), lightDir);
    vec3 ambient = albedo * HemisphereAmbient(N) * 0.6;
    vec3 diffuse = albedo * lightColor * diffIntensity * 0.7 * shadow;
    vec3 scatter = albedo * lightColor * sss * shadow;
    
    vec3 result = ambient + diffuse + scatter;
    
    FragColor = vec4(ApplyFog(result, fragPos), 1.0);
}
