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


// Detect if a tile color is a farm plot (brown soil) vs grass (green)
bool isFarmPlot(vec3 col) {
    // Farm plots have low green channel relative to red, and low blue
    return (col.g < 0.4 && col.r > 0.15);
}

// ---- Tile colors, one texel per tile (Terrain::UploadTileMap) ----
uniform sampler2D tileMap;
uniform int tileGrid;      // tiles per side
uniform float tileSize;    // world units per tile
uniform float tileOrigin;  // world x/z of the map's first tile corner

vec3 TileColor(ivec2 t) {
    return texelFetch(tileMap, clamp(t, ivec2(0), ivec2(tileGrid - 1)), 0).rgb;
}

// Ground color at a point, from the tile under it and the three tiles around its nearest corner.
// Grass, paths and other ground blend broadly into each other over half a tile, as before.
// Soil keeps its own shape: it meets everything else over a thin, slightly uneven soft edge,
// so a field reads as tilled tiles instead of a smudge, and grass color stays off the soil.
//   soilMask:   how much of this point is soil (0..1)
//   soilColor:  the color of the soil here
//   groundColor: the color of the non-soil ground here
void GroundAt(vec2 worldXZ, out float soilMask, out vec3 soilColor, out vec3 groundColor) {
    vec2 p = (worldXZ - tileOrigin) / tileSize;
    vec2 cell = floor(p);
    vec2 f = p - cell;
    ivec2 own = ivec2(cell);
    ivec2 side = ivec2(f.x < 0.5 ? -1 : 1, f.y < 0.5 ? -1 : 1);
    vec2 d = min(f, 1.0 - f); // distance to the nearest x and z tile edges, in tiles (0..0.5)

    vec3 c[4];
    c[0] = TileColor(own);
    c[1] = TileColor(own + ivec2(side.x, 0));
    c[2] = TileColor(own + ivec2(0, side.y));
    c[3] = TileColor(own + side);
    float s[4];
    for (int i = 0; i < 4; ++i) s[i] = isFarmPlot(c[i]) ? 1.0 : 0.0;

    // Broad blend (a tent over each tile): this tile's weight goes from 1 in its middle to 0.5 at its edge.
    vec2 wide = 0.5 + d;
    // Thin blend for soil edges: full weight until just short of the edge. The band wobbles a little
    // along the edge so it doesn't look ruled; it is a function of world position, so both tiles agree.
    float band = 0.13 * (0.6 + 0.4 * noise(worldXZ * 1.7)); // noise is 0..2: band 0.08..0.18 tiles
    vec2 thin = 0.5 + 0.5 * vec2(smoothstep(0.0, band, d.x), smoothstep(0.0, band, d.y));

    vec4 ww = vec4(wide.x * wide.y, (1.0 - wide.x) * wide.y, wide.x * (1.0 - wide.y), (1.0 - wide.x) * (1.0 - wide.y));
    vec4 wt = vec4(thin.x * thin.y, (1.0 - thin.x) * thin.y, thin.x * (1.0 - thin.y), (1.0 - thin.x) * (1.0 - thin.y));

    soilMask = 0.0; soilColor = vec3(0.0);
    float groundWeight = 0.0; groundColor = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        soilMask += wt[i] * s[i];
        soilColor += wt[i] * s[i] * c[i];
        groundWeight += ww[i] * (1.0 - s[i]);
        groundColor += ww[i] * (1.0 - s[i]) * c[i];
    }
    soilColor = soilMask > 0.0 ? soilColor / soilMask : c[0];
    groundColor = groundWeight > 0.0 ? groundColor / groundWeight : c[0];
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

void main()
{
    vec3 lightDir = normalize(lightDirection);
    vec3 viewDir = normalize(viewPos - fragPos);
    vec3 N = normalize(fragNormal);

    vec2 uv = fragPos.xz;
    float soilMask; vec3 soilColor, groundColor;
    GroundAt(uv, soilMask, soilColor, groundColor);

    vec3 soilAlbedo = vec3(0.0);
    if (soilMask > 0.0) {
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
        vec3 darkSoil = soilColor * 0.8;
        vec3 lightSoil = soilColor * 1.15;
        vec3 pebblyColor = soilColor * vec3(1.1, 1.05, 0.95);
        
        soilAlbedo = mix(darkSoil, lightSoil, soilDetail);
        soilAlbedo = mix(soilAlbedo, darkSoil * 0.85, furrows * 0.4); // Furrow shadows
        soilAlbedo = mix(soilAlbedo, pebblyColor, pebbles * 0.2);
        
        // Moisture shimmer for wet soil (darker colors indicate wet)
        if (soilColor.r < 0.28) {
            // Wet soil - add slight sheen
            float wetShimmer = pow(max(dot(N, normalize(lightDir + viewDir)), 0.0), 16.0);
            soilAlbedo += vec3(0.03) * wetShimmer;
            soilAlbedo *= 0.92; // Darken slightly when wet
        }
        
        // Withered plot indicator (higher red, brownish)
        if (soilColor.r > 0.38 && soilColor.g < 0.35) {
            // Add cracked earth pattern
            float crackNoise = noise(uv * 8.0);
            float cracks = smoothstep(0.45, 0.5, crackNoise);
            soilAlbedo = mix(soilAlbedo, soilAlbedo * 0.7, cracks * 0.5);
        }
        
        // Grown plot (greenish tint)
        if (soilColor.g > 0.45) {
            // Rich fertile look
            float fertility = noise(uv * 10.0) * 0.15;
            soilAlbedo += vec3(-0.02, fertility, -0.01);
        }
    }
    vec3 grassAlbedo = vec3(0.0);
    if (soilMask < 1.0) {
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
        vec3 darkGreen = groundColor * 0.85;
        vec3 lightGreen = groundColor * 1.1;
        vec3 warmGreen = groundColor * vec3(1.05, 1.0, 0.9);
        
        grassAlbedo = mix(darkGreen, lightGreen, grassDetail);
        float leafHighlight = smoothstep(0.55, 0.7, leaves);
        grassAlbedo = mix(grassAlbedo, warmGreen, leafHighlight * 0.3);
        float gaps = smoothstep(0.3, 0.35, grassDetail);
        grassAlbedo = mix(grassAlbedo * 0.9, grassAlbedo, gaps);
    }
    vec3 albedo = mix(grassAlbedo, soilAlbedo, soilMask);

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
