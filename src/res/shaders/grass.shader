#shader vertex
#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec3 aInstancePos;
layout(location = 3) in float aInstanceRotation;
layout(location = 4) in float aInstanceScale;
layout(location = 5) in vec3 aGroundColor;
layout(location = 6) in float aDensityThreshold;

out vec2 TexCoord;
out float Height;
out vec3 WorldPos;
out vec3 GroundColor;
out vec3 Normal;

uniform mat4 view;
uniform mat4 projection;
uniform float time;
uniform sampler2D terrainMask;
uniform float worldSize;
// Areas with no blades (house floors): centre x, z and half extents, and cos/sin of each area's yaw.
uniform int clearCount;
uniform vec4 clearBox[64];
uniform vec4 clearRot[64];

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// Interpolated noise gives neighboring blades a shared color patch.
float patchNoise(vec2 p) {
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + vec2(1.0, 0.0)), f.x),
               mix(hash(cell + vec2(0.0, 1.0)), hash(cell + vec2(1.0)), f.x), f.y);
}

void main() {
    // Editing updates this small mask; all blade geometry/instances stay loaded.
    float density = texture(terrainMask, aInstancePos.xz / worldSize + 0.5).r;
    bool cleared = false;
    for (int i = 0; i < clearCount; ++i) {
        vec2 d = aInstancePos.xz - clearBox[i].xy;
        vec2 local = vec2(d.x * clearRot[i].x - d.y * clearRot[i].y, d.x * clearRot[i].y + d.y * clearRot[i].x);
        if (abs(local.x) < clearBox[i].z && abs(local.y) < clearBox[i].w) cleared = true;
    }
    if (density <= aDensityThreshold || cleared) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        TexCoord = vec2(0); Height = 0; WorldPos = vec3(0);
        GroundColor = vec3(0); Normal = vec3(0, 1, 0);
        return;
    }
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
    
    // Broad green/dry patches, with a gradual transition instead of speckling.
    float patch = patchNoise(bladeID * 0.09);
    vec3 variedColor = mix(vec3(0.25, 0.43, 0.09), vec3(0.48, 0.61, 0.16), patch);
    variedColor = mix(variedColor, aGroundColor, 0.15);

    // Traveling gusts share one direction; short blades bend less than tall ones.
    vec2 windDirection = vec2(0.8, 0.6);
    float alongWind = dot(bladeID, windDirection);
    float gust = 0.8 + 0.2 * sin(time * 0.6 - alongWind * 0.12);
    float wave = sin(time * 1.8 - alongWind * 0.45);
    float windVariation = mix(0.9, 1.0, hash(bladeID + vec2(2.0, 3.0)));
    vec2 windOffset = windDirection * (0.32 * bladeHeight * gust * wave * windVariation);
    windOffset += vec2(-windDirection.y, windDirection.x) *
        (0.045 * bladeHeight * sin(time * 2.4 + alongWind * 0.7));

    float swayFactor = pow(heightFactor, 1.5);

    rotatedPos.x += windOffset.x * swayFactor;
    rotatedPos.z += windOffset.y * swayFactor;

    WorldPos = rotatedPos + aInstancePos;
    Normal = normalize(vec3(windOffset.x * swayFactor, 1.0, windOffset.y * swayFactor));

    gl_Position = projection * view * vec4(WorldPos, 1.0);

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
in vec3 Normal;

out vec4 FragColor;

uniform vec3 cameraPos;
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

// ---- Lanterns at night (same block in terrain, grass, flower, model and water shaders) ----
const int MAX_POINT_LIGHTS = 16;
uniform int pointLightCount;
uniform vec4 pointLightPos[MAX_POINT_LIGHTS];   // xyz position, w radius
uniform vec4 pointLightColor[MAX_POINT_LIGHTS]; // rgb color (already scaled for the night)
// Warm light reaching this surface from nearby lanterns: a wide, soft pool fading to zero at each radius,
// wrapped a little around the surface. Steady light, no shadows.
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
        sum += pointLightColor[i].rgb * falloff * facing;
    }
    return sum;
}

void main() {
    // Base gradient color
    vec3 bottomColor = GroundColor * 0.48;
    vec3 midColor = GroundColor;
    vec3 topColor = mix(GroundColor * 1.05, vec3(0.68, 0.72, 0.30), 0.3);

    vec3 albedo;
    if (Height < 0.5)
        albedo = mix(bottomColor, midColor, Height * 2.0);
    else
        albedo = mix(midColor, topColor, (Height - 0.5) * 2.0);

    // Lighting
    vec3 lightDir = normalize(lightDirection);
    vec3 normal = normalize(Normal);

    float diff = max(dot(normal, lightDir), 0.0);
    
    // Subsurface scattering approximation
    float translucency = max(dot(normal, -lightDir), 0.0) * 0.5;
    
    // One hardware-filtered tap is enough for thin blades (and much cheaper than nine).
    float shadow = 1.0;
    if (shadowsOn != 0) {
        vec4 clip = lightSpace * vec4(WorldPos, 1.0);
        vec3 sp = clip.xyz / clip.w * 0.5 + 0.5;
        if (sp.z < 1.0 && all(greaterThan(sp.xy, vec2(0.0))) && all(lessThan(sp.xy, vec2(1.0))))
            shadow = texture(shadowMap, vec3(sp.xy, sp.z - 0.002));
    }
    vec3 ambient = HemisphereAmbient(normal) * albedo;
    vec3 diffuse = (diff + translucency) * lightColor * albedo * shadow;
    
    vec3 finalColor = ApplyFog(ambient + diffuse + albedo * PointLights(WorldPos, normal) * 0.6, WorldPos);
    
    float dist = length(WorldPos.xz - cameraPos.xz);
    
    // Distance fade for alpha
    float fadeEnd = 150.0;
    float alpha = 1.0 - smoothstep(fadeEnd - 20.0, fadeEnd, dist);
    if (alpha < 0.01) discard;

    FragColor = vec4(finalColor, alpha);
}
