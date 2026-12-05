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

uniform bool useBones;
uniform mat4 boneMatrices[100];

out vec3 fragPos;
out vec3 fragNormal;
out vec2 fragTexCoord;

// ---- Wind sway (same in model.shader and depth.shader, so shadows sway with the trees) ----
uniform float sway;          // 0 = rigid (buildings, villagers); ~1 = a tree in the wind
uniform float swayMinY;      // model-space base of the model
uniform float swayInvHeight; // 1 / model-space height
uniform float windTime;
// Same wind direction and gust rhythm as the grass. Bends grow with height (none at the base);
// each tree's own position offsets the phase, and leaves add a small fast flutter.
vec3 WindSway(vec3 localPos, vec3 worldPos) {
    if (sway <= 0.0) return vec3(0.0);
    float h = clamp((localPos.y - swayMinY) * swayInvHeight, 0.0, 1.0);
    vec2 dir = normalize(vec2(0.8, 0.6));
    float along = dot(model[3].xz, dir);
    float gust = 0.8 + 0.2 * sin(windTime * 0.6 - along * 0.12);
    float wave = 0.6 * sin(windTime * 1.1 - along * 0.45) + 0.25 * sin(windTime * 2.3 - along * 0.7 + 1.3);
    float worldHeight = length(model[1].xyz) / max(swayInvHeight, 1e-4);
    float bend = sway * 0.035 * worldHeight * h * h * gust * (0.5 + wave);
    float flutter = sway * 0.04 * h * sin(windTime * 7.0 + dot(worldPos, vec3(1.7, 2.3, 1.1)));
    return vec3(dir.x, 0.0, dir.y) * bend + vec3(flutter, 0.5 * flutter, -0.7 * flutter);
}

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

    vec3 world = vec3(model * pos);
    world += WindSway(pos.xyz, world);
    fragPos = world;
    fragNormal = mat3(transpose(inverse(model))) * norm;
    fragTexCoord = texCoord;
    gl_Position = projection * view * vec4(world, 1.0);
}

#shader fragment
#version 330 core

in vec3 fragPos;
in vec3 fragNormal;
in vec2 fragTexCoord;

out vec4 FragColor;

uniform vec3 color;
uniform vec3 tint; // per batch color multiplier (1 = as authored)
uniform float glow;      // per batch: light props (lanterns) only, 0 for everything else
uniform float nightGlow; // 0 by day .. 1 at night
uniform bool hasTexture;
uniform sampler2D textureSampler;
uniform vec3 lightDirection; // towards the sun; follows the game clock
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
    vec3 norm = normalize(fragNormal);
    
    // If normals are degenerate, compute from screen-space derivatives
    if (length(norm) < 0.01)
    {
        norm = normalize(cross(dFdx(fragPos), dFdy(fragPos)));
    }
    // Leaf cards are drawn double-sided: light the back face with the flipped normal.
    if (!gl_FrontFacing) norm = -norm;
    
    float diffuse = max(dot(norm, lightDir), 0.0);
    
    vec3 baseColor;
    if (hasTexture)
    {
        vec4 texel = texture(textureSampler, fragTexCoord);
        if (texel.a < 0.5) discard; // alpha-cut leaves
        baseColor = texel.rgb;
    }
    else
    {
        baseColor = color;
    }
    baseColor *= tint;
    
    float shadow = SunShadow(fragPos, norm, lightDir);
    vec3 ambient = baseColor * HemisphereAmbient(norm);
    vec3 result = ambient + baseColor * diffuse * 0.65 * lightColor * shadow + baseColor * PointLights(fragPos, norm);
    // Lantern glass shines at night: the light prop's pale parts glow warm (glow > 0 only for light props).
    float pale = smoothstep(0.55, 0.85, dot(baseColor, vec3(0.3, 0.5, 0.2)));
    result += glow * nightGlow * (baseColor * 0.15 + vec3(1.0, 0.72, 0.42) * 0.9 * pale);
    
    vec3 viewDir = normalize(viewPos - fragPos);
    float rim = 1.0 - max(dot(viewDir, norm), 0.0);
    rim = pow(rim, 3.0) * 0.15 * max(lightColor.g, 0.25);
    result += vec3(rim);
    
    FragColor = vec4(ApplyFog(result, fragPos), 1.0);
}
