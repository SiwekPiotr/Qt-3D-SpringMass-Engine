#version 330 core

in vec3 FragPos;
in vec3 Normal;
in vec4 VertexColor;

out vec4 FragColor;

uniform vec3 lightPos;
uniform vec3 lightAmbient;
uniform vec3 lightDiffuse;

uniform vec4 objectColor;

uniform bool useLighting;
uniform bool useVertexColor;

void main(){
    vec4 baseColor = useVertexColor ? VertexColor : objectColor;

    if(!useLighting){
        FragColor = baseColor;
        return;
    }

    vec3 ambient = lightAmbient * baseColor.rgb;

    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(lightPos - FragPos);
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = lightDiffuse * (diff * baseColor.rgb);

    FragColor = vec4(ambient + diffuse, baseColor.a);
}