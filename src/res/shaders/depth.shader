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
out vec2 fragTexCoord;

// ---- Wind sway (same in model.shader and depth.shader, so shadows sway with the trees) ----
uniform float sway;          // 0 = rigid (buildings, villagers); ~1 = a tree in the wind
uniform float swayMinY;      // model-space base of the model
uniform float swayInvHeight; // 1 / model-space height
uniform float windTime;
uniform float swayRigid;     // 1 for a mesh that holds still in the wind (a tree's trunk and branches)
// Same wind direction and gust rhythm as the grass. Bends grow with height (none at the base);
// each tree's own position offsets the phase, and leaves add a small fast flutter.
vec3 WindSway(vec3 localPos, vec3 worldPos) {
    if (sway <= 0.0 || swayRigid > 0.5) return vec3(0.0); // only the leaves move, the trunk stays put
    float h = clamp((localPos.y - swayMinY) * swayInvHeight, 0.0, 1.0);
    vec2 dir = normalize(vec2(0.8, 0.6));
    float along = dot(model[3].xz, dir);
    float gust = 0.8 + 0.2 * sin(windTime * 0.6 - along * 0.12);
    float wave = 0.6 * sin(windTime * 1.1 - along * 0.45) + 0.25 * sin(windTime * 2.3 - along * 0.7 + 1.3);
    float worldHeight = length(model[1].xyz) / max(swayInvHeight, 1e-4);
    float bend = sway * 0.035 * worldHeight * h * h * gust * (0.5 + wave);
    float flutter = sway * 0.04 * h * sin(windTime * 7.0 + dot(worldPos, vec3(1.7, 2.3, 1.1)));
    return vec3(dir.x, 0.0, dir.y) * bend + vec3(flutter, 0.5 * flutter, -0.7 * flutter);
}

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

    vec3 world = vec3(model * pos);
    world += WindSway(pos.xyz, world);
    fragPos = world;
    fragTexCoord = texCoord;
    gl_Position = projection * view * vec4(world, 1.0);
}

#shader fragment
#version 330 core

// Depth only (sun shadow map). Leaves keep their alpha-cut shape so tree shadows are lacy.
in vec3 fragPos;
in vec2 fragTexCoord;
uniform bool hasTexture;
uniform sampler2D textureSampler;

void main()
{
    if (hasTexture && texture(textureSampler, fragTexCoord).a < 0.5) discard;
}
