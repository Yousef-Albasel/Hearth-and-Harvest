#shader vertex
#version 330 core

layout(location = 0) in vec3 aPos;

out vec2 v_UV;

void main() {
    v_UV = aPos.xy * 0.5 + 0.5;
    gl_Position = vec4(aPos, 1.0);
}

#shader fragment
#version 330 core

in vec2 v_UV;
out vec4 FragColor;

uniform mat4 invView;
uniform mat4 invProjection;
uniform float time;
uniform float cirrus;
uniform float cumulus;
uniform vec3 u_SunDirection;
uniform vec3 u_Zenith;  // sky colors for the time of day, from the game clock
uniform vec3 u_Horizon;
uniform float u_Night;  // 0 = day, 1 = night

// Hash and noise functions for clouds
float hash(float n) {
    return fract(sin(n) * 43758.5453123);
}

float noise(vec3 x) {
    vec3 p = floor(x);
    vec3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    float n = p.x + p.y * 57.0 + p.z * 113.0;
    return mix(
        mix(mix(hash(n), hash(n + 1.0), f.x),
            mix(hash(n + 57.0), hash(n + 58.0), f.x), f.y),
        mix(mix(hash(n + 113.0), hash(n + 114.0), f.x),
            mix(hash(n + 170.0), hash(n + 171.0), f.x), f.y),
        f.z);
}

float fbm(vec3 p) {
    float f = 0.0;
    f += 0.5000 * noise(p); p *= 2.02;
    f += 0.2500 * noise(p); p *= 2.03;
    f += 0.1250 * noise(p); p *= 2.01;
    f += 0.0625 * noise(p);
    return f / 0.9375;
}

void main() {
    // Reconstruct world-space ray direction from screen UV
    vec2 ndc = v_UV * 2.0 - 1.0;
    vec4 clipPos = vec4(ndc, 1.0, 1.0);
    vec4 viewPos = invProjection * clipPos;
    viewPos = vec4(viewPos.xy, -1.0, 0.0);
    vec3 rayDir = normalize((invView * viewPos).xyz);
    
    // Use sun direction from uniform
    vec3 sunDir = normalize(u_SunDirection);
    float sunDot = max(dot(rayDir, sunDir), 0.0);
    float y = rayDir.y;
    
    // Gradient driven by the time of day
    vec3 skyTop = u_Zenith;
    vec3 skyMid = mix(u_Horizon, u_Zenith, 0.6);
    vec3 skyHorizon = u_Horizon;
    vec3 skyBottom = u_Horizon * 0.9;
    // Sun effects fade out once the sun is below the horizon
    float sunVisible = smoothstep(-0.12, 0.05, sunDir.y);
    
    // Smooth gradient based on ray direction
    vec3 skyColor;
    if (y > 0.3) {
        skyColor = mix(skyMid, skyTop, clamp((y - 0.3) / 0.7, 0.0, 1.0));
    } else if (y > 0.0) {
        skyColor = mix(skyHorizon, skyMid, y / 0.3);
    } else {
        skyColor = mix(skyHorizon, skyBottom, clamp(-y * 2.0, 0.0, 1.0));
    }
    
    // Sun warmth tinting near the sun
    float sunInfluence = pow(sunDot, 4.0);
    vec3 sunWarmth = vec3(1.0, 0.85, 0.6);
    skyColor = mix(skyColor, sunWarmth, sunInfluence * 0.25 * sunVisible);
    
    // Sun glow layers (outer halo → inner disc)
    float sunGlowOuter = pow(sunDot, 16.0);
    float sunGlowMid = pow(sunDot, 64.0);
    float sunGlowInner = pow(sunDot, 256.0);
    float sunDisc = pow(sunDot, 2048.0);
    
    skyColor += (vec3(1.0, 0.8, 0.5) * sunGlowOuter * 0.2 +   // Warm outer halo
                 vec3(1.0, 0.9, 0.6) * sunGlowMid * 0.4 +     // Mid glow
                 vec3(1.0, 0.95, 0.8) * sunGlowInner * 0.8 +  // Inner glow
                 vec3(1.0, 1.0, 0.95) * sunDisc * 3.0) * sunVisible; // Bright sun disc
    
    // God rays / light shafts effect
    float rayAngle = atan(rayDir.x, rayDir.z);
    float rayNoise = fbm(vec3(rayAngle * 8.0, y * 4.0 + time * 0.02, time * 0.01));
    float godRays = pow(sunDot, 8.0) * rayNoise * 0.15;
    godRays *= smoothstep(0.0, 0.3, y); // Only above horizon
    skyColor += vec3(1.0, 0.9, 0.7) * godRays * sunVisible;

    // Stars: sparse hashed cells, only at night and away from the horizon
    vec3 cell = floor(rayDir * 260.0);
    float star = step(0.9975, hash(dot(cell, vec3(1.0, 57.0, 113.0))));
    skyColor += vec3(0.9, 0.92, 1.0) * star * u_Night * smoothstep(0.05, 0.3, y);
    
    // Horizon glow - warm band at horizon
    float horizonGlow = pow(1.0 - abs(y), 12.0);
    vec3 horizonColor = mix(u_Horizon, vec3(1.0, 0.85, 0.6), sunDot * 0.5 * sunVisible);
    skyColor += horizonColor * horizonGlow * 0.2 * (1.0 - 0.7 * u_Night);
    
    // Clouds
    if (y > 0.0) {
        // Project ray onto cloud plane
        float cloudHeight = 8.0;
        vec2 cloudUV = rayDir.xz / (rayDir.y + 0.1) * cloudHeight;
        
        // Cirrus clouds (high, wispy)
        float cirrusNoise = fbm(vec3(cloudUV * 0.5 + time * 0.01, time * 0.005));
        float cirrusMask = smoothstep(cirrus, 1.0, cirrusNoise);
        cirrusMask *= smoothstep(0.0, 0.2, y); // Fade near horizon
        
        // Sun-lit cloud color
        vec3 cirrusColor = mix(vec3(1.0, 0.98, 0.95), vec3(1.0, 0.95, 0.85), sunDot * 0.4) * mix(1.0, 0.18, u_Night);
        skyColor = mix(skyColor, cirrusColor, cirrusMask * 0.4);
        
        // Cumulus clouds (lower, puffy)
        float cumulusNoise = fbm(vec3(cloudUV * 0.3 + time * 0.005, 0.0));
        float cumulusMask = smoothstep(cumulus, 1.0, cumulusNoise * 1.1);
        cumulusMask *= smoothstep(0.0, 0.15, y);
        
        // Cloud shading with sun direction
        float cloudLit = dot(sunDir, vec3(0.0, 1.0, 0.0)) * 0.3 + 0.7;
        vec3 cloudBright = vec3(1.0, 0.98, 0.95) * cloudLit;
        vec3 cloudDark = vec3(0.7, 0.75, 0.8);
        vec3 cloudColor = mix(cloudDark, cloudBright, cumulusNoise);
        
        // Sun highlighting on clouds
        cloudColor += vec3(1.0, 0.9, 0.7) * sunDot * 0.15;
        
        // Clouds darken at night and pick up the horizon tint at dawn and dusk
        cloudColor = mix(cloudColor, cloudColor * u_Horizon * 1.4, 0.35) * mix(1.0, 0.18, u_Night);
        skyColor = mix(skyColor, cloudColor, cumulusMask * 0.6);
    }
    
    FragColor = vec4(skyColor, 1.0);
}
