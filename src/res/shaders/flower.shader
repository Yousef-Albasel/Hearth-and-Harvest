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
    vec3 lit = albedo * (ambientColor + lightColor * (0.15 + diffuse * 0.65));
    FragColor = vec4(pow(max(lit, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
}
