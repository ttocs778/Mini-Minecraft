#version 150
// Draws the sky on a quad covering the whole screen. The fragment shader
// turns each pixel into a ray through the world and colors it.

in vec4 vs_Pos;   // Quad corner, already in normalized device coordinates (-1 to 1)

out vec2 fs_NDC;  // This pixel's position on screen, -1 to 1 on both axes

void main()
{
    fs_NDC = vs_Pos.xy;
    gl_Position = vs_Pos;
}
