#shader vertex
#version 330 core
// The play HUD (ui/UiPainter): text from the glyph atlas, rounded boxes and soft shadows
// from a signed distance, and triangles (speech bubble tails) with smoothed edges.
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec4 aShape;  // box: half size, corner radius, edge softness; triangle: edge weights
layout(location = 4) in vec3 aLocal;  // box: position from its centre; z: 0 text, 1 box, 2 triangle

uniform mat4 projection;
out vec2 vUV;
out vec4 vColor;
out vec4 vShape;
out vec3 vLocal;

void main() {
    vUV = aUV; vColor = aColor; vShape = aShape; vLocal = aLocal;
    gl_Position = projection * vec4(aPos, 0.0, 1.0);
}

#shader fragment
#version 330 core
in vec2 vUV;
in vec4 vColor;
in vec4 vShape;
in vec3 vLocal;
out vec4 FragColor;
uniform sampler2D atlas;

void main() {
    float coverage;
    if (vLocal.z < 0.5) {
        coverage = texture(atlas, vUV).r;
    } else if (vLocal.z < 1.5) {
        vec2 q = abs(vLocal.xy) - vShape.xy + vShape.z;
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vShape.z;
        float soft = max(vShape.w, 0.6);
        coverage = 1.0 - smoothstep(-soft, soft, d);
    } else {
        float m = min(vShape.x, min(vShape.y, vShape.z));
        coverage = clamp(m / max(fwidth(m), 1e-5) + 0.5, 0.0, 1.0);
    }
    FragColor = vec4(vColor.rgb, vColor.a * coverage);
}
