#version 150


// This shader's purpose is transform the vert to the light(sun)'s space

uniform mat4 u_Model;
uniform mat4 u_LightViewProj;

in vec4 vs_Pos;

void main()
{
    gl_Position = u_LightViewProj * u_Model * vs_Pos;
}
