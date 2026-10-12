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

    fragPos = vec3(model * pos);
    fragNormal = mat3(transpose(inverse(model))) * norm;
    fragTexCoord = texCoord;
    gl_Position = projection * view * model * pos;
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

void main()
{
    vec3 lightDir = normalize(vec3(0.5, 1.0, 0.3));
    vec3 norm = normalize(fragNormal);
    
    // If normals are degenerate, compute from screen-space derivatives
    if (length(norm) < 0.01)
    {
        norm = normalize(cross(dFdx(fragPos), dFdy(fragPos)));
    }
    
    float diffuse = max(dot(norm, lightDir), 0.0);
    
    vec3 baseColor;
    if (hasTexture)
    {
        baseColor = texture(textureSampler, fragTexCoord).rgb;
    }
    else
    {
        baseColor = color;
    }
    
    vec3 ambient = baseColor * 0.35;
    vec3 result = ambient + baseColor * diffuse * 0.65;
    
    // Slight rim light for visual pop
    vec3 viewDir = normalize(-fragPos);
    float rim = 1.0 - max(dot(viewDir, norm), 0.0);
    rim = pow(rim, 3.0) * 0.15;
    result += vec3(rim);
    
    FragColor = vec4(result, 1.0);
}
