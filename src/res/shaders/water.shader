#shader vertex
#version 330 core

layout(location = 0) in vec2 disc; // unit disc (x, z)

uniform mat4 view;
uniform mat4 projection;
uniform vec3 pondCenter;   // (x, 0, z)
uniform float pondRadius;
uniform float pondBank;
uniform float waterLevel;

out vec3 fragPos;

void main()
{
    // Cover the whole basin; the fragment shader cuts the surface off where the ground rises above it.
    vec2 xz = pondCenter.xz + disc * (pondRadius + pondBank);
    fragPos = vec3(xz.x, waterLevel, xz.y);
    gl_Position = projection * view * vec4(fragPos, 1.0);
}

#shader fragment
#version 330 core

in vec3 fragPos;
out vec4 FragColor;

uniform vec3 lightDirection;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform vec3 skyZenith;
uniform vec3 skyHorizon;
uniform vec3 pondCenter;
uniform float pondRadius;
uniform float pondDepth;
uniform float pondBank;
uniform float waterLevel;
uniform float time;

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

// Same basin as Pond::Basin in FarmState.h: the ground under the water.
float GroundHeight(vec2 xz) {
    float t = clamp((pondRadius + pondBank - length(xz - pondCenter.xz)) / (pondBank * 1.5), 0.0, 1.0);
    return -pondDepth * t * t * (3.0 - 2.0 * t);
}

// Slope of a few travelling sine waves plus fine ripples: the surface normal.
vec3 WaterNormal(vec2 p) {
    vec2 slope = vec2(0.0);
    const int count = 5;
    vec2 dirs[count] = vec2[](vec2(1.0, 0.3), vec2(-0.4, 1.0), vec2(0.7, -0.8), vec2(-1.0, -0.2), vec2(0.2, 1.0));
    float freq[count] = float[](0.9, 1.4, 2.3, 3.7, 5.9);
    float amp[count] = float[](0.040, 0.030, 0.018, 0.010, 0.006);
    float speed[count] = float[](0.8, 1.1, 1.6, 2.2, 3.0);
    for (int i = 0; i < count; ++i) {
        vec2 d = normalize(dirs[i]);
        slope += d * freq[i] * amp[i] * cos(dot(d, p) * freq[i] + time * speed[i]);
    }
    return normalize(vec3(-slope.x, 1.0, -slope.y));
}

void main()
{
    float depth = waterLevel - GroundHeight(fragPos.xz);
    if (depth <= 0.0) discard;

    vec3 L = normalize(lightDirection);
    vec3 V = normalize(viewPos - fragPos);
    vec3 N = WaterNormal(fragPos.xz);
    float shadow = SunShadow(fragPos, vec3(0.0, 1.0, 0.0), L);

    // Reflection of the sky, stronger at grazing angles (Schlick Fresnel).
    float fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 R = reflect(-V, N);
    vec3 sky = mix(skyHorizon, skyZenith, sqrt(clamp(R.y, 0.0, 1.0)));

    // The water body: greener and clearer in the shallows, dark teal in the middle.
    vec3 shallow = vec3(0.20, 0.33, 0.27), deep = vec3(0.04, 0.15, 0.19);
    vec3 body = mix(shallow, deep, clamp(depth / 0.9, 0.0, 1.0));
    body *= HemisphereAmbient(vec3(0.0, 1.0, 0.0)) + lightColor * max(L.y, 0.0) * 0.6 * shadow;

    vec3 color = mix(body, sky, fresnel);
    // Lanterns: a soft warm sheen on the water, brighter where the ripples tilt toward them.
    vec3 lamp = PointLights(fragPos + vec3(0.0, 0.3, 0.0), N);
    color += lamp * (0.12 + 0.5 * fresnel);
    // Sun glint on the ripples.
    color += lightColor * pow(max(dot(R, L), 0.0), 220.0) * 2.5 * shadow;
    // A faint lighter line where the water meets the shore.
    float shore = 1.0 - smoothstep(0.0, 0.08, depth);
    color = mix(color, vec3(0.75, 0.78, 0.72) * (ambientColor + lightColor * 0.5), shore * 0.35);

    float alpha = mix(0.55, 0.92, clamp(depth * 1.6, 0.0, 1.0));
    alpha = max(alpha, fresnel);
    alpha *= smoothstep(0.0, 0.05, depth); // soft shore: fade out where the water gets thin
    FragColor = vec4(ApplyFog(color, fragPos), alpha);
}
