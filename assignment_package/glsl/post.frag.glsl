#version 150

uniform sampler2D u_RenderedTexture;
uniform vec3 u_Tint;

in vec2 fs_UV;

out vec4 out_Col;

void main()
{
    out_Col = vec4(texture(u_RenderedTexture, fs_UV).rgb * u_Tint, 1.0);
}
