#version 330 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec4 aVertexColor;
layout (location = 3) in vec3 aInstancePos;
layout (location = 4) in vec4 aInstanceColor;

out vec3 FragPos;
out vec3 Normal;
out vec4 VertexColor;

uniform mat4 projection;
uniform mat4 view;
uniform bool useInstancing;
uniform bool useVertexColor;

void main(){
    vec3 worldPos = useInstancing ? (aPos + aInstancePos) : aPos;
    FragPos = worldPos;
    Normal = aNormal;
    VertexColor = useInstancing ? aInstanceColor : (useVertexColor ? aVertexColor : vec4(1.0));

    gl_Position = projection * view * vec4(worldPos, 1.0);
}