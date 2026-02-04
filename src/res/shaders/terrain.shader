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
    
    // Normal matrix to handle scaling correctly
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

uniform vec3 lightDirection; // Direction of the sun/directional light
uniform vec3 lightColor;     // Color/Intensity of the sun
uniform vec3 viewPos;        // Camera Position (for Specular and fog)

// Fog parameters
uniform vec3 fogColor;       // Color of the fog (e.g., light blue/gray)
uniform float fogDensity;    // Density of the fog (controls falloff)
uniform float fogStart;      // Distance where fog starts (linear fog)
uniform float fogEnd;        // Distance where fog is fully opaque (linear fog)
uniform int fogType;         // 0 = linear, 1 = exponential, 2 = exponential squared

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

float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 3; i++) {
        v += a * noise(p);
        p *= 2.0;
        a *= 0.5;
    }
    return v;
}

// Fog calculation functions
float calculateFog(float distance) {
    float fogFactor = 0.0;
    
    if (fogType == 0) {
        // Linear fog
        fogFactor = (fogEnd - distance) / (fogEnd - fogStart);
    }
    else if (fogType == 1) {
        // Exponential fog
        fogFactor = exp(-fogDensity * distance);
    }
    else if (fogType == 2) {
        // Exponential squared fog (more realistic)
        fogFactor = exp(-pow(fogDensity * distance, 2.0));
    }
    
    return clamp(fogFactor, 0.0, 1.0);
}

void main()
{
    // 1. Setup Vectors
    vec3 lightDir = normalize(lightDirection);
    vec3 viewDir = normalize(viewPos - fragPos);

    // 2. Flat shading: Compute face normal from position derivatives for low-poly look
    vec3 N = normalize(cross(dFdx(fragPos), dFdy(fragPos)));

    // 3. Very subtle noise for minimal bump and color variation
    vec2 noiseUV = fragPos.xz * 1.0;  // Reduced scale for larger, subtler features
    float nVal = fbm(noiseUV);
    
    // Minimal bump mapping
    float eps = 0.05; 
    float nX = fbm(noiseUV + vec2(eps, 0.0));
    float nZ = fbm(noiseUV + vec2(0.0, eps));
    vec3 bump = normalize(vec3(nVal - nX, eps * 8.0, nVal - nZ)); 
    
    // Blend with face normal for tiny bump effect
    N = normalize(mix(N, bump, 0.01));  // Reduced from 0.05 to 0.01 for subtlety

    // 4. Color Mixing (Albedo) - very narrow variation
    vec3 albedo = fragColor * mix(0.98, 1.02, nVal * 0.1);  // Narrowed range and reduced influence
    
    // 5. Lighting Calculation (Ambient, Diffuse, Specular)
    vec3 ambient = albedo * vec3(0.4);

    float diffIntensity = max(dot(N, lightDir), 0.0);
    vec3 diffuse = albedo * lightColor * diffIntensity * 0.8;
    
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float specIntensity = pow(max(dot(N, halfwayDir), 0.0), 32.0); 
    vec3 specular = lightColor * vec3(0.4) * specIntensity;

    // Combine lighting
    vec3 result = ambient + diffuse + specular;

    // 6. Apply Fog
    float distance = length(viewPos - fragPos);
    float fogFactor = calculateFog(distance);
    
    vec3 finalColor = mix(fogColor, result, fogFactor);

    FragColor = vec4(finalColor, 1.0);
}