#version 150
// ^ Change this to version 130 if you have compatibility issues

//This is a vertex shader. While it is called a "shader" due to outdated conventions, this file
//is used to apply matrix transformations to the arrays of vertex data passed to it.
//Since this code is run on your GPU, each vertex is transformed simultaneously.
//If it were run on your CPU, each vertex would have to be processed in a FOR loop, one at a time.
//This simultaneous transformation allows your program to run much faster, especially when rendering
//geometry with millions of vertices.

uniform mat4 u_Model;       // The matrix that defines the transformation of the
                            // object we're rendering. In this assignment,
                            // this will be the result of traversing your scene graph.

uniform mat4 u_ModelInvTr;  // The inverse transpose of the model matrix.
                            // This allows us to transform the object's normals properly
                            // if the object has been non-uniformly scaled.

uniform mat4 u_ViewProj;    // The matrix that defines the camera's transformation.
                            // We've written a static matrix for you to use for HW2,
                            // but in HW3 you'll have to generate one yourself

uniform vec4 u_Color;       // When drawing the cube instance, we'll set our uniform color to represent different block types.

uniform mat4 u_LightViewProj;
                            // Light Matrix

in vec4 vs_Pos;             // The array of vertex positions passed to the shader

in vec4 vs_Nor;             // The array of vertex normals passed to the shader

in vec4 vs_UV;              // xy: texture atlas UV. z: 1 if this face's UVs animate (WATER / LAVA), else 0.
                            // w: 0 = not water, 1 = water, 2 = water surface vertex (moved by the waves)
in vec4 vs_Cover;           // x: cover from the sky. yzw: grass color on GRASS tops and sides, zero elsewhere
uniform float u_Time;       // Seconds since the game started. Animates the water waves.

out vec4 fs_Pos;            // World-space position (after wave displacement)
out vec4 fs_Nor;            // The array of normals that has been transformed by u_ModelInvTr. This is implicitly passed to the fragment shader.
out vec4 fs_LightVec;       // The direction in which our virtual light lies, relative to each vertex. This is implicitly passed to the fragment shader.
out vec4 fs_UV;             // UV + animate flag, passed through to the fragment shader.
out vec4 fs_LightSpacePos;  // Vert pos in light space
out float fs_AO; // AO
out float fs_Cover;
out vec3 fs_GrassColor;
uniform vec3 u_LightDir; // The direction of our virtual light, which is used to compute the shading of
                                        // the geometry in the fragment shader.

// ---- Water waves ----
// The surface height is a sum of sine waves travelling in different
// directions over the world's XZ plane:
//     h(p, t) = sum_i A_i * sin(f_i * dot(D_i, p) + s_i * t)
// Its exact partial derivatives give the displaced surface's normal:
//     dh/dx = sum_i A_i * f_i * D_i.x * cos(...)   (likewise dh/dz with D_i.y)
//     N = normalize(-dh/dx, 1, -dh/dz)
const int NUM_WAVES = 3;
const vec2  WAVE_DIRS[NUM_WAVES]   = vec2[](vec2(1.0, 0.3), vec2(-0.4, 1.0), vec2(0.7, -0.8)); // Travel directions (normalized below)
const float WAVE_AMPS[NUM_WAVES]   = float[](0.05, 0.035, 0.02); // Heights, in blocks
const float WAVE_FREQS[NUM_WAVES]  = float[](0.6, 0.9, 1.4);     // Radians per block (wavelengths ~10, 7, 4.5 blocks)
const float WAVE_SPEEDS[NUM_WAVES] = float[](1.2, 1.7, 2.3);     // Radians per second
const float WAVE_MAX = 0.105;                                    // Sum of WAVE_AMPS

// Returns (h, dh/dx, dh/dz) at world XZ position p
vec3 waveHeight(vec2 p, float t)
{
    vec3 result = vec3(0.0);
    for (int i = 0; i < NUM_WAVES; ++i) {
        vec2 dir = normalize(WAVE_DIRS[i]);
        float phase = WAVE_FREQS[i] * dot(dir, p) + WAVE_SPEEDS[i] * t;
        result.x  += WAVE_AMPS[i] * sin(phase);
        result.yz += WAVE_AMPS[i] * WAVE_FREQS[i] * dir * cos(phase);
    }
    return result;
}

void main()
{
    fs_UV = vs_UV;                           // Pass the UVs to the fragment shader for interpolation
    fs_Cover = vs_Cover.x;
    fs_GrassColor = vs_Cover.yzw;
    fs_AO = vs_Nor.w;
    vec4 pos = vs_Pos;
    vec3 normal = vec3(vs_Nor);
    if (vs_UV.w > 1.5) {
        // Water surface vertex. The wave shifted down by its max height
        // keeps the surface between 2 * WAVE_MAX below the block top and the
        // top itself, so it never pokes into the block above. Vertices on
        // block corners are shared by neighboring faces and get the same
        // offset, so the surface stays crack-free.
        vec3 wave = waveHeight(pos.xz, u_Time);
        pos.y += wave.x - WAVE_MAX;
        // Only the top face takes the wave's normal; side faces keep theirs
        if (normal.y > 0.5) {
            normal = normalize(vec3(-wave.y, 1.0, -wave.z));
        }
    }

    mat3 invTranspose = mat3(u_ModelInvTr);
    fs_Nor = vec4(invTranspose * normal, 0);                // Pass the vertex normals to the fragment shader for interpolation.
                                                            // Transform the geometry's normals by the inverse transpose of the
                                                            // model matrix. This is necessary to ensure the normals remain
                                                            // perpendicular to the surface after the surface is transformed by
                                                            // the model matrix.


    vec4 modelposition = u_Model * pos;      // Temporarily store the transformed vertex positions for use below
    fs_Pos = modelposition;                  // World position, for the water's view vector in Blinn-Phong

    fs_LightSpacePos = u_LightViewProj * modelposition;

    fs_LightVec = normalize(vec4(u_LightDir, 0));  // Compute the direction in which the light source lies

    gl_Position = u_ViewProj * modelposition;// gl_Position is a built-in variable of OpenGL which is
                                             // used to render the final positions of the geometry's vertices
}
