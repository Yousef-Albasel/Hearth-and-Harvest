#shader vertex
#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texCoord;
layout(location = 3) in ivec4 boneIDs;
layout(location = 4) in vec4 boneWeights;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

uniform float time;
uniform float baseY;
uniform float inverseHeight;
uniform bool useBones;
uniform mat4 boneMatrices[100];

out vec3 fragPos;
out vec3 fragNormal;
out vec2 fragTexCoord;

void main()
{
    vec4 pos = vec4(position, 1.0);
    vec3 norm = normal;

    if (useBones)
    {
        mat4 boneTransform = mat4(0.0);
        bool hasBone = false;

        for (int i = 0; i < 4; i++)
        {
            if (boneIDs[i] >= 0 && boneIDs[i] < 100)
            {
                boneTransform += boneMatrices[boneIDs[i]] * boneWeights[i];
                hasBone = true;
            }
        }

        if (hasBone)
        {
            pos = boneTransform * pos;
            norm = mat3(boneTransform) * norm;
        }
    }

    vec4 world = model * pos;
    float height = clamp((position.y - baseY) * inverseHeight, 0.0, 1.0);
    float wave = sin(time * 1.8 - dot(world.xz, vec2(0.8, 0.6)) * 0.45);
    world.xz += vec2(0.8, 0.6) * wave * 0.065 * height * height;
    fragPos = world.xyz;
    fragNormal = mat3(transpose(inverse(model))) * norm;
    fragTexCoord = texCoord;
    gl_Position = projection * view * world;
}

#shader fragment
#version 330 core
in vec3 fragPos;
in vec3 fragNormal;
in vec2 fragTexCoord;
out vec4 FragColor;
uniform vec3 color;
uniform bool hasTexture;
uniform sampler2D textureSampler;
uniform vec3 lightDirection;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform vec3 cameraPos;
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

void main() {
    vec4 texel = hasTexture ? texture(textureSampler, fragTexCoord) : vec4(1.0);
    // Cut out transparent petal cards; no order-dependent alpha blending is needed.
    if (texel.a < 0.4) discard;
    float fade = 1.0 - smoothstep(40.0, 50.0, length(fragPos.xz - cameraPos.xz));
    float dither = fract(sin(dot(floor(gl_FragCoord.xy), vec2(12.9898,78.233))) * 43758.5453);
    if (fade < dither) discard;
    vec3 normal = normalize(fragNormal) * (gl_FrontFacing ? 1.0 : -1.0);
    float diffuse = max(dot(normal, normalize(lightDirection)), 0.0);
    // GLB material factors are linear; embedded base-color images are sRGB.
    vec3 albedo = color * pow(texel.rgb, vec3(2.2));
    float shadow = SunShadow(fragPos, vec3(0.0, 1.0, 0.0), normalize(lightDirection));
    vec3 lit = albedo * (HemisphereAmbient(normal) + lightColor * (0.15 + diffuse * 0.65) * shadow + PointLights(fragPos, normal));
    FragColor = vec4(ApplyFog(pow(max(lit, vec3(0.0)), vec3(1.0 / 2.2)), fragPos), 1.0);
}
