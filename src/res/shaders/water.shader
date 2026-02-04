#shader vertex
#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 uv;

uniform mat4 model, view, projection;
uniform float time;

out vec3 vPos; // World position
out vec2 vUV;
out float vWave; // Wave height for foam

void main() {
    // Compact wave math: dot product handles the sum of two sines
    vec2 w = sin(position.xz * vec2(0.5, 0.7) + time * vec2(1.0, 1.3));
    float h = dot(w, vec2(0.3, 0.2));
    
    vWave = abs(h);
    vPos = vec3(model * vec4(position.x, position.y + h, position.z, 1.0));
    vUV = uv;
    gl_Position = projection * view * vec4(vPos, 1.0);
}

#shader fragment
#version 330 core

in vec3 vPos;
in vec2 vUV;
in float vWave;

out vec4 FragColor;

uniform float time, waterHeight;
uniform vec3 cameraPos;

// --- Compact Noise Functions ---
vec2 hash(vec2 p) {
    p = vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)));
    return fract(sin(p) * 43758.5453);
}

// Smooth noise (Value noise)
float sNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = fract(sin(dot(i, vec2(12.99, 78.23))) * 43758.54);
    float b = fract(sin(dot(i + vec2(1,0), vec2(12.99, 78.23))) * 43758.54);
    float c = fract(sin(dot(i + vec2(0,1), vec2(12.99, 78.23))) * 43758.54);
    float d = fract(sin(dot(i + vec2(1,1), vec2(12.99, 78.23))) * 43758.54);
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Voronoi for foam
float voronoi(vec2 p) {
    vec2 n = floor(p), f = fract(p);
    float md = 1.0;
    for(int j=-1; j<=1; j++) 
        for(int i=-1; i<=1; i++) {
            vec2 g = vec2(i,j);
            vec2 o = hash(n + g);
            vec2 r = g + (0.5 + 0.5 * sin(time * 0.5 + 6.28 * o)) - f;
            md = min(md, length(r));
        }
    return md;
}

// FBM (Fractal Brownian Motion)
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for(int i=0; i<3; i++, p*=2.0, a*=0.5) v += a * voronoi(p);
    return v;
}

void main() {
    // 1. Shore Estimation (Inlined from previous function)
    vec2 tUV = vPos.xz * 0.05;
    float terrain = sNoise(tUV * 2.0) + sNoise(tUV * 4.0) * 0.5 + sNoise(tUV * 8.0) * 0.25;
    float shoreProx = smoothstep(-5.0, 2.0, (-25.0 + terrain * 35.0) - waterHeight);

    // 2. Foam Logic (Regular + Shore)
    float foamBase = fbm(vPos.xz * 0.3 + time * 0.05) * 0.6 + fbm(vPos.xz * 0.5 - time * 0.08) * 0.4;
    float regFoam = clamp((smoothstep(0.3, 0.5, vWave) * 0.5 + pow(sNoise(vPos.xz * 2.0 + time * vec2(0.3, 0.1)), 3.0) * 0.3) * smoothstep(0.4, 0.6, foamBase) * (1.0 - shoreProx * 0.7), 0.0, 1.0);
    
    float shoreWave = pow(sin(dot(vPos.xz, vec2(0.3, 0.4)) + time * 2.0) * 0.5 + 0.5, 2.0);
    float shoreFoam = smoothstep(0.3, 0.8, shoreProx * (fbm(vPos.xz * 1.5 + time * vec2(0.2, 0.15)) * 0.6 + shoreWave * 0.4) * smoothstep(0.3, 0.7, foamBase));

    // 3. Lighting & Normals
    vec2 wUV = vUV * 10.0 + time * 0.1;
    vec3 norm = normalize(vec3(sNoise(wUV) - 0.5, 1.0, sNoise(wUV * 2.0 + time * 0.15) - 0.5));
    vec3 viewDir = normalize(cameraPos - vPos);
    
    // Fresnel & Specular
    float fresnel = pow(1.0 - max(dot(viewDir, vec3(0,1,0)), 0.0), 3.0);
    float spec = pow(max(dot(viewDir, reflect(-normalize(vec3(0.5, 1.0, 0.3)), norm)), 0.0), 32.0) * (1.0 - max(shoreFoam, regFoam) * 0.7);

    // 4. Mixing Colors
    vec3 col = mix(mix(vec3(0.15, 0.4, 0.6), vec3(0.05, 0.25, 0.5), fresnel * 0.4), vec3(0.25, 0.6, 0.8), sNoise(vPos.xz * 0.5) * 0.3);
    col = mix(mix(col, vec3(0.95, 0.98, 1.0), shoreFoam), vec3(0.85, 0.95, 1.0), regFoam * 0.8);
    
    // Final output with AO and Alpha
    float diffuse = max(dot(norm, normalize(vec3(0.5, 1.0, 0.3))), 0.0);
    FragColor = vec4(col * (0.5 + diffuse * 0.5) + spec * 0.3, clamp(0.6 + fresnel * 0.3 + regFoam * 0.2 + shoreFoam * 0.35, 0.5, 0.98));
    FragColor.rgb *= (1.0 - fresnel * 0.2 * (1.0 - shoreFoam)); // Apply AO
}