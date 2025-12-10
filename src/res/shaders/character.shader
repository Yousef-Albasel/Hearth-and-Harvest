#shader vertex
#version 330 core

layout(location = 0) in vec3 position;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

out vec3 fragPos;

void main()
{
    fragPos = vec3(model * vec4(position, 1.0));
    gl_Position = projection * view * model * vec4(position, 1.0);
}

#shader fragment
#version 330 core

in vec3 fragPos;
out vec4 FragColor;

uniform vec3 color;

void main()
{
    vec3 lightDir = normalize(vec3(0.5, 1.0, 0.3));
    vec3 normal = normalize(cross(dFdx(fragPos), dFdy(fragPos)));
    
    float diffuse = max(dot(normal, lightDir), 0.0);
    vec3 ambient = color * 0.3;
    vec3 result = ambient + color * diffuse * 0.7;
    
    FragColor = vec4(result, 1.0);
}