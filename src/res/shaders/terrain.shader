#shader vertex
#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 color;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

out vec3 fragPos;
out vec3 fragNormal;
out vec3 fragColor;

void main()
{
    vec4 worldPos = model * vec4(position, 1.0);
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

// --- Noise Functions ---
vec2 hash(vec2 p) {
    p = vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)));
    return fract(sin(p) * 43758.5453);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = dot(hash(i + vec2(0,0)), vec2(1));
    float b = dot(hash(i + vec2(1,0)), vec2(1));
    float c = dot(hash(i + vec2(0,1)), vec2(1));
    float d = dot(hash(i + vec2(1,1)), vec2(1));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}


// Detect if this fragment is a farm plot (brown soil) vs grass (green)
bool isFarmPlot(vec3 col) {
    // Farm plots have low green channel relative to red, and low blue
    return (col.g < 0.4 && col.r > 0.15);
}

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

// ---- Lanterns at night (same block in terrain, grass, flower, model and water shaders) ----
const int MAX_POINT_LIGHTS = 16;
uniform int pointLightCount;
uniform vec4 pointLightPos[MAX_POINT_LIGHTS];   // xyz position, w radius
uniform vec4 pointLightColor[MAX_POINT_LIGHTS]; // rgb color (already scaled for the night), w flicker phase
uniform float lightTime;
// Warm light reaching this surface from nearby lanterns: a wide, soft pool fading to zero at each radius,
// wrapped a little around the surface, with a gentle flame flicker. No shadows.
vec3 PointLights(vec3 worldPos, vec3 normal) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < pointLightCount; ++i) {
        vec3 d = pointLightPos[i].xyz - worldPos;
        float dist = length(d);
        float radius = pointLightPos[i].w;
        if (dist >= radius) continue;
        // Soft window: broad and gentle near the lantern, easing smoothly to zero at the radius.
        float x = dist / radius;
        float falloff = (1.0 - x * x) * (1.0 - x * x);
        float facing = max(dot(normal, d / max(dist, 0.001)) * 0.7 + 0.3, 0.0);
        float phase = pointLightColor[i].w;
        float flicker = 1.0 + 0.07 * sin(lightTime * 8.0 + phase) + 0.04 * sin(lightTime * 21.0 + phase * 2.7);
        sum += pointLightColor[i].rgb * falloff * facing * flicker;
    }
    return sum;
}

void main()
{
    vec3 lightDir = normalize(lightDirection);
    vec3 viewDir = normalize(viewPos - fragPos);
    vec3 N = normalize(fragNormal);

    vec2 uv = fragPos.xz;
    vec3 albedo;
    
    if (isFarmPlot(fragColor)) {
        // === FARM PLOT RENDERING ===
        // Tilled soil with furrow lines
        float furrows = sin(uv.x * 12.0) * 0.5 + 0.5;
        furrows = pow(furrows, 3.0); // Sharpen the furrow lines
        
        // Soil texture noise
        float soilNoise1 = noise(uv * 15.0);
        float soilNoise2 = noise(uv * 30.0 + vec2(100.0));
        float soilDetail = soilNoise1 * 0.6 + soilNoise2 * 0.4;
        
        // Pebble-like details
        float pebbles = noise(uv * 50.0);
        pebbles = smoothstep(0.6, 0.7, pebbles);
        
        // Base soil color with variation
        vec3 darkSoil = fragColor * 0.8;
        vec3 lightSoil = fragColor * 1.15;
        vec3 pebblyColor = fragColor * vec3(1.1, 1.05, 0.95);
        
        albedo = mix(darkSoil, lightSoil, soilDetail);
        albedo = mix(albedo, darkSoil * 0.85, furrows * 0.4); // Furrow shadows
        albedo = mix(albedo, pebblyColor, pebbles * 0.2);
        
        // Moisture shimmer for wet soil (darker colors indicate wet)
        if (fragColor.r < 0.28) {
            // Wet soil - add slight sheen
            float wetShimmer = pow(max(dot(N, normalize(lightDir + viewDir)), 0.0), 16.0);
            albedo += vec3(0.03) * wetShimmer;
            albedo *= 0.92; // Darken slightly when wet
        }
        
        // Withered plot indicator (higher red, brownish)
        if (fragColor.r > 0.38 && fragColor.g < 0.35) {
            // Add cracked earth pattern
            float crackNoise = noise(uv * 8.0);
            float cracks = smoothstep(0.45, 0.5, crackNoise);
            albedo = mix(albedo, albedo * 0.7, cracks * 0.5);
        }
        
        // Grown plot (greenish tint)
        if (fragColor.g > 0.45) {
            // Rich fertile look
            float fertility = noise(uv * 10.0) * 0.15;
            albedo += vec3(-0.02, fertility, -0.01);
        }
    }
    else {
        // === GRASS RENDERING ===
        // Procedural grass leaf detail on the ground
        float blade1 = noise(uv * 8.0 + vec2(0.0, fragPos.x * 0.3));
        float blade2 = noise(uv * 12.0 + vec2(fragPos.z * 0.5, 0.0));
        float blade3 = noise(uv * 20.0 + vec2(fragPos.x * 0.2, fragPos.z * 0.4));
        float grassDetail = blade1 * 0.5 + blade2 * 0.3 + blade3 * 0.2;

        float leafShape = noise(vec2(uv.x * 15.0 + uv.y * 3.0, uv.y * 6.0));
        float leafShape2 = noise(vec2(uv.x * 4.0 - uv.y * 10.0, uv.x * 8.0));
        float leaves = max(leafShape, leafShape2);

        // Color mixing
        vec3 darkGreen = fragColor * 0.85;
        vec3 lightGreen = fragColor * 1.1;
        vec3 warmGreen = fragColor * vec3(1.05, 1.0, 0.9);
        
        albedo = mix(darkGreen, lightGreen, grassDetail);
        float leafHighlight = smoothstep(0.55, 0.7, leaves);
        albedo = mix(albedo, warmGreen, leafHighlight * 0.3);
        float gaps = smoothstep(0.3, 0.35, grassDetail);
        albedo = mix(albedo * 0.9, albedo, gaps);
    }

    // Lighting: hemisphere ambient + sun with shadows
    float shadow = SunShadow(fragPos, N, lightDir);
    vec3 ambient = albedo * HemisphereAmbient(N);
    float diffIntensity = max(dot(N, lightDir), 0.0) * shadow;
    vec3 diffuse = albedo * lightColor * diffIntensity * 0.8;
    
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float specIntensity = pow(max(dot(N, halfwayDir), 0.0), 32.0); 
    vec3 specular = lightColor * vec3(0.4) * specIntensity * shadow;

    vec3 result = ambient + diffuse + specular + albedo * PointLights(fragPos, N);

    FragColor = vec4(ApplyFog(result, fragPos), 1.0);
}
