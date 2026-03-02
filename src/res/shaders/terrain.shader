#shader vertex
#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 color;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat4 u_LightSpaceMatrix;

out vec3 fragPos;
out vec3 fragNormal;
out vec3 fragColor;
out vec4 fragPosLightSpace;

void main()
{
    vec4 worldPos = model * vec4(position, 1.0);
    fragPos = vec3(worldPos);
    
    // Normal matrix to handle scaling correctly
    fragNormal = mat3(transpose(inverse(model))) * normal;
    
    fragColor = color;
    fragPosLightSpace = u_LightSpaceMatrix * worldPos;
    gl_Position = projection * view * worldPos;
}

#shader fragment
#version 330 core

in vec3 fragPos;
in vec3 fragNormal;
in vec3 fragColor;
in vec4 fragPosLightSpace;

out vec4 FragColor;

uniform vec3 lightDirection; // Direction of the sun/directional light
uniform vec3 lightColor;     // Color/Intensity of the sun
uniform vec3 ambientColor;   // Ambient light color
uniform vec3 viewPos;        // Camera Position (for Specular and fog)

// Shadow mapping
uniform sampler2D u_ShadowMap;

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

// Shadow calculation with PCF (Percentage Closer Filtering)
float calculateShadow(vec4 fragPosLightSpace, vec3 normal, vec3 lightDir) {
    // Perform perspective divide
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    // Transform to [0,1] range
    projCoords = projCoords * 0.5 + 0.5;
    
    // Check if outside shadow map bounds
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0)
        return 1.0;
    
    // Get closest depth from light's perspective
    float closestDepth = texture(u_ShadowMap, projCoords.xy).r;
    float currentDepth = projCoords.z;
    
    // Calculate bias based on surface angle to light
    float bias = max(0.005 * (1.0 - dot(normal, lightDir)), 0.002);
    
    // PCF - sample neighboring texels for soft shadows
    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(u_ShadowMap, 0);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(u_ShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += currentDepth - bias > pcfDepth ? 0.5 : 1.0;
        }
    }
    shadow /= 9.0;
    
    return shadow;
}

void main()
{
    // 1. Setup Vectors
    vec3 lightDir = normalize(lightDirection);
    vec3 viewDir = normalize(viewPos - fragPos);

    // 2. Flat shading: Compute face normal from position derivatives for low-poly look
    vec3 N = normalize(cross(dFdx(fragPos), dFdy(fragPos)));

    // 3. Procedural grass leaf detail
    // Fine-scale directional strokes to simulate small grass blades on the ground
    vec2 grassUV = fragPos.xz;
    
    // Multiple scales of grass blade patterns
    float blade1 = noise(grassUV * 8.0 + vec2(0.0, fragPos.x * 0.3));
    float blade2 = noise(grassUV * 12.0 + vec2(fragPos.z * 0.5, 0.0));
    float blade3 = noise(grassUV * 20.0 + vec2(fragPos.x * 0.2, fragPos.z * 0.4));
    
    // Combine blades at different scales for a natural look
    float grassDetail = blade1 * 0.5 + blade2 * 0.3 + blade3 * 0.2;
    
    // Create small directional grass leaf shapes
    float leafShape = noise(vec2(grassUV.x * 15.0 + grassUV.y * 3.0, grassUV.y * 6.0));
    float leafShape2 = noise(vec2(grassUV.x * 4.0 - grassUV.y * 10.0, grassUV.x * 8.0));
    float leaves = max(leafShape, leafShape2);
    
    // Subtle normal perturbation from grass detail (very gentle)
    float eps = 0.05;
    float gX = noise((grassUV + vec2(eps, 0.0)) * 12.0);
    float gZ = noise((grassUV + vec2(0.0, eps)) * 12.0);
    vec3 bump = normalize(vec3((grassDetail - gX) * 0.5, 1.0, (grassDetail - gZ) * 0.5));
    N = normalize(mix(N, bump, 0.02));

    // 4. Color Mixing (Albedo) - Grass leaf tones
    // Base color with subtle warm/cool green variation
    vec3 darkGreen = fragColor * 0.85;
    vec3 lightGreen = fragColor * 1.1;
    vec3 warmGreen = fragColor * vec3(1.05, 1.0, 0.9); // Slightly yellow-warm
    
    // Mix based on grass blade detail
    vec3 albedo = mix(darkGreen, lightGreen, grassDetail);
    
    // Add individual leaf highlights
    float leafHighlight = smoothstep(0.55, 0.7, leaves);
    albedo = mix(albedo, warmGreen, leafHighlight * 0.3);
    
    // Very subtle darker gaps between grass blades
    float gaps = smoothstep(0.3, 0.35, grassDetail);
    albedo = mix(albedo * 0.9, albedo, gaps);
    
    // 5. Calculate shadow
    float shadow = calculateShadow(fragPosLightSpace, N, lightDir);
    
    // 6. Lighting Calculation (Ambient, Diffuse, Specular)
    vec3 ambient = albedo * ambientColor;

    float diffIntensity = max(dot(N, lightDir), 0.0);
    vec3 diffuse = albedo * lightColor * diffIntensity * 0.8 * shadow;
    
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float specIntensity = pow(max(dot(N, halfwayDir), 0.0), 32.0); 
    vec3 specular = lightColor * vec3(0.4) * specIntensity * shadow;

    // Combine lighting
    vec3 result = ambient + diffuse + specular;

    // 7. Apply Fog
    float distance = length(viewPos - fragPos);
    float fogFactor = calculateFog(distance);
    
    vec3 finalColor = mix(fogColor, result, fogFactor);

    FragColor = vec4(finalColor, 1.0);
}
