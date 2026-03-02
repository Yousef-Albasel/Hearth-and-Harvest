#shader vertex
#version 330 core

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

void main() {
    TexCoords = aTexCoords;
    gl_Position = vec4(aPos, 0.0, 1.0);
}

#shader fragment
#version 330 core

in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D screenTexture;
uniform float vignetteStrength;
uniform float aspectRatio;
uniform float contrast;
uniform float saturation;

void main() {
    vec3 color = texture(screenTexture, TexCoords).rgb;
    
    // Contrast adjustment
    color = ((color - 0.5) * contrast) + 0.5;
    
    // Saturation adjustment
    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luminance), color, saturation);
    
    // Vignette effect
    vec2 uv = TexCoords * 2.0 - 1.0;
    uv.x *= aspectRatio;
    float vignette = 1.0 - dot(uv, uv) * vignetteStrength;
    vignette = clamp(vignette, 0.0, 1.0);
    color *= vignette;
    
    // Clamp final output
    color = clamp(color, 0.0, 1.0);
    
    FragColor = vec4(color, 1.0);
}
