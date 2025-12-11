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
    // The normal matrix transforms the normals from model space to world space.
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
uniform vec3 viewPos;        // Camera Position (for Specular)

// --- Noise Functions ---
// Hash function for pseudo-random number generation
vec2 hash(vec2 p) {
    p = vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)));
    return fract(sin(p) * 43758.5453);
}

// Basic Value Noise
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

// FBM (Fractal Brownian Motion)
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 3; i++) {
        v += a * noise(p);
        p *= 2.0;
        a *= 0.5;
    }
    return v;
}

void main()
{
    // 1. Setup Vectors
    // The lightDirection uniform should already be normalized from the CPU side.
    vec3 lightDir = normalize(lightDirection);
    vec3 baseNormal = normalize(fragNormal);
    vec3 viewDir = normalize(viewPos - fragPos);

    // 2. Subtle Noise & Bump Map
    vec2 noiseUV = fragPos.xz * 2.0; 
    float nVal = fbm(noiseUV);
    
    // Calculate slopes for bump mapping
    float eps = 0.05; 
    float nX = fbm(noiseUV + vec2(eps, 0.0));
    float nZ = fbm(noiseUV + vec2(0.0, eps));
    vec3 bump = normalize(vec3(nVal - nX, eps * 8.0, nVal - nZ)); 
    
    // Use the perturbed normal for lighting
    vec3 N = normalize(mix(baseNormal, bump, 0.05));

    // 3. Color Mixing (Albedo)
    // Subtle color variation applied to the incoming vertex color
    vec3 albedo = fragColor * mix(0.85, 1.05, nVal); 
    
    // 4. Lighting Calculation (Ambient, Diffuse, Specular)
    
    // Ambient: Light is always present, low intensity (e.g., 40% of albedo)
    vec3 ambient = albedo * vec3(0.4);

    // Diffuse (Lambertian reflectance)
    float diffIntensity = max(dot(N, lightDir), 0.0);
    // Diffuse light = (Albedo * Light Color) * Intensity
    vec3 diffuse = albedo * lightColor * diffIntensity * 0.8; // 0.8 is diffuse strength factor
    
    // Specular (Blinn-Phong)
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float specIntensity = pow(max(dot(N, halfwayDir), 0.0), 32.0); 
    // Specular light = (Light Color) * Intensity
    vec3 specular = lightColor * vec3(0.4) * specIntensity; // 0.2 is specular strength factor

    // Combine all components
    vec3 result = ambient + diffuse + specular;

    FragColor = vec4(result, 1.0);
}