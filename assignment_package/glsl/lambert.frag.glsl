#version 150
// ^ Change this to version 130 if you have compatibility issues

// This is a fragment shader. If you've opened this file first, please
// open and read lambert.vert.glsl before reading on.
// Unlike the vertex shader, the fragment shader actually does compute
// the shading of geometry. For every pixel in your program's output
// screen, the fragment shader is run for every bit of geometry that
// particular pixel overlaps. By implicitly interpolating the position
// data passed into the fragment shader by the vertex shader, the fragment shader
// can compute what color to apply to its pixel based on things like vertex
// position, light position, and vertex color.

uniform vec4 u_Color; // The color with which to render this instance of geometry.
uniform sampler2D u_Texture; // The block texture atlas (16 x 16 squares)
uniform float u_Time; // Seconds since the game started. Animates WATER / LAVA UVs.
uniform sampler2DShadow u_ShadowMap; // Import shadow map
uniform vec3 u_CamPos; // World position the scene is viewed from (Blinn-Phong view vector)

// Day / night cycle (from DayCycle)
uniform vec3 u_LightColor;     // Color * intensity of the sun (by day) or moon (by night)
uniform vec3 u_AmbientColor;   // Light reaching faces turned away from it
uniform vec3 u_SunDir;         // Toward the sun; the fog glows toward it like the sky
uniform vec3 u_ZenithColor;    // Sky color straight up
uniform vec3 u_HorizonColor;   // Sky color at the horizon away from the sun
uniform vec3 u_GlowColor;      // Sky color at the horizon toward the sun
uniform float u_GlowStrength;  // How strongly the glow takes over near the sun

// Distance fog
uniform vec3 u_FogColor;
uniform vec3 u_CaveFogColor;
uniform float u_FogStart;
uniform float u_FogEnd;
uniform int u_ShowAODebug; // 1: draw only the AO values (white = open, black = 3 solid cells)
// These are the interpolated values out of the rasterizer, so you can't know
// their specific values without knowing the vertices that contributed to them
in vec4 fs_Pos; // World-space position
in vec4 fs_Nor;
in vec4 fs_LightVec;
in vec4 fs_UV; // xy: atlas UV. z: 1 if this face animates, else 0. w: > 0.5 on WATER.
in vec4 fs_LightSpacePos; //from vert shader
in float fs_AO;
in float fs_Cover;
in vec3 fs_GrassColor; // Zero except on the top and sides of GRASS
out vec4 out_Col; // This is the final output color that you will see on your
// screen for the pixel that is currently being processed.



const float ATLAS_CELL = 1.0 / 16.0; // Width of one block face in the atlas
const float ANIM_CELLS = 2.0;        // The animated rows are 3 squares wide, so a face can slide 2 squares
const float ANIM_SPEED = 0.5;        // Squares per second
const float SHADOW_BIAS_MIN = 0.0005;
const float SHADOW_BIAS_MAX = 0.005;
const int PCF_RADIUS = 2;
// Scales sunlight so bright blocks (SNOW) don't clip to flat white at noon
const float DIRECT_LIGHT_STRENGTH = 0.8;
// The fog takes the sky's color in the same direction, so these and skyGradient()
// must match sky.frag.glsl exactly
const float GLOW_FALLOFF = 6.0;
const float ZENITH_HEIGHT = 0.5;      // Ray height (dir.y) at which the sky reaches the zenith color
const float BELOW_HORIZON_DIM = 0.4;  // Below the horizon the sky fades to this fraction of the horizon color
const float BELOW_HORIZON_FADE = 0.4; // ...over this much ray height
const float WATER_SHININESS = 32.0;   // Blinn-Phong exponent: higher = smaller, sharper highlight
const float WATER_SPECULAR = 0.35;     // Brightness of the water's highlight
const float WATER_SPEC_OPACITY = 0.4;  // How much the highlight makes the water more opaque
const float AO_MAX_OCCLUSION = 3.0;  // Most blocks that can block one vertex
const float AO_DARKEST = 0.4;        // Brightness at full occlusion (vanilla: each solid cell -0.2)
const float AO_DIRECT_WEIGHT = 1.0;  // How much AO also darkens direct sunlight
// Two light sources, each with its own color: warm sun, cool sky
const vec3 SUN_COLOR = vec3(1.0, 0.93, 0.80);
const float SUN_STRENGTH = 0.75; // Keeps sun + sky near 1 so light textures don't wash out
const vec3 SKY_LIGHT_COLOR = vec3(0.55, 0.70, 1.00); // Light scattered from the sky; fills shadows
const float SKY_LIGHT_STRENGTH = 0.45;
const float CAVE_SKY_LIGHT = 0.3;    // Fraction of sky light left on fully covered faces
const float CAVE_FOG_EDGE_START = 0.7;
const float CAVE_FOG_STRENGTH = 0.7;
// The grey grass tiles average this bright, so dividing by it makes the
// grass come out in the biome's color
const float GRASS_GREY_LEVEL = 0.57;
// From the GRASS SIDE square to the grass overlay square, three columns
// right and two rows down in the atlas
const vec2 GRASS_OVERLAY_OFFSET = vec2(3.0, -2.0) * ATLAS_CELL;
const vec3 LUMINANCE = vec3(0.299, 0.587, 0.114);

// Sky color seen along a unit direction, without sun, moon or stars.
// Same gradient as sky.frag.glsl, so fully fogged terrain matches the sky behind it.
vec3 skyGradient(vec3 dir)
{
    float glow = clamp(pow(max(dot(dir, u_SunDir), 0.0), GLOW_FALLOFF) * u_GlowStrength, 0.0, 1.0);
    vec3 horizon = mix(u_HorizonColor, u_GlowColor, glow);
    if (dir.y >= 0.0) {
        return mix(horizon, u_ZenithColor, smoothstep(0.0, ZENITH_HEIGHT, dir.y));
    }
    return mix(horizon, u_HorizonColor * BELOW_HORIZON_DIM, smoothstep(0.0, -BELOW_HORIZON_FADE, dir.y));
}

float shadowFactor(float NdotL)
{
    if (NdotL <= 0.0) {
        return 1.0;
    }
    float bias = max(SHADOW_BIAS_MAX * (1.0 - NdotL), SHADOW_BIAS_MIN);
    vec3 pos = fs_LightSpacePos.xyz / fs_LightSpacePos.w;
    pos = pos * 0.5 + 0.5;
    vec2 texelSize = 1.0 / vec2(textureSize(u_ShadowMap, 0));


    float lit = 0.0;
    for (int x = -PCF_RADIUS; x <= PCF_RADIUS; ++x) {
        for (int y = -PCF_RADIUS; y <= PCF_RADIUS; ++y) {

        lit += texture(u_ShadowMap, vec3(pos.xy + vec2(x, y) * texelSize, pos.z - bias));
        }
    }
    float sampleCount = float((2 * PCF_RADIUS + 1) * (2 * PCF_RADIUS + 1));
    return lit / sampleCount;
}

void main()
{
    vec2 uv = fs_UV.xy;
    // Animated faces start on the first square of their row; slide them
    // along the row over time, wrapping back to the start.
    if(fs_UV.z > 0.5) {
        uv.x += mod(u_Time * ANIM_SPEED * ATLAS_CELL, ANIM_CELLS * ATLAS_CELL);
    }

    // Material base color (before shading). Its alpha comes from the
    // texture, which is what makes WATER see-through.
    vec4 diffuseColor = texture(u_Texture, uv);
    if (diffuseColor.a < 0.05) {
        discard;
    }
    if (dot(fs_GrassColor, vec3(1.0)) > 0.0) {
        vec3 grassColor = fs_GrassColor / GRASS_GREY_LEVEL;
        if (abs(fs_Nor.y) > 0.5) {
            // Grey GRASS TOP
            diffuseColor.rgb *= grassColor;
        } else {
            // GRASS SIDE: recolor only the pixels the overlay square covers
            vec4 overlay = texture(u_Texture, uv + GRASS_OVERLAY_OFFSET);
            diffuseColor.rgb = mix(diffuseColor.rgb, dot(overlay.rgb, LUMINANCE) * grassColor, overlay.a);
        }
    }

    // Calculate the diffuse term for Lambert shading
    float diffuseTerm = dot(normalize(fs_Nor), normalize(fs_LightVec));
    // Avoid negative lighting values
    diffuseTerm = clamp(diffuseTerm, 0, 1);

    float shadow = shadowFactor(diffuseTerm); // 1 = fully lit, 0 = fully in shadow
    float ao = mix(1.0, AO_DARKEST, fs_AO / AO_MAX_OCCLUSION);
    // Less sky light reaches faces under cover (caves, overhangs)
    float skyAccess = mix(1.0, CAVE_SKY_LIGHT, fs_Cover);

    // Direct light follows the day/night sun or moon color and is blocked by
    // the shadow map. AO darkens direct light slightly and ambient light fully.
    vec3 directLight = u_LightColor * DIRECT_LIGHT_STRENGTH * diffuseTerm * shadow
                     * mix(1.0, ao, AO_DIRECT_WEIGHT);
    vec3 ambientLight = u_AmbientColor * skyAccess * ao;
    vec3 lightIntensity = directLight + ambientLight;

    // Compute final shaded color
    vec3 color = diffuseColor.rgb * lightIntensity;
    float alpha = diffuseColor.a;

    // Blinn-Phong specular highlight, on WATER only (w = 1 or 2; interpolates
    // between those across a side face, so test > 0.5). The wave-distorted
    // normal from the vertex shader makes the highlight ripple.
    if (fs_UV.w > 0.5) {
        vec3 N = normalize(fs_Nor.xyz);
        vec3 L = normalize(fs_LightVec.xyz);               // Toward the light
        vec3 V = normalize(u_CamPos - fs_Pos.xyz);         // Toward the camera
        vec3 H = normalize(L + V);                         // Halfway between them
        float specular = pow(max(dot(N, H), 0.0), WATER_SHININESS) * WATER_SPECULAR;
        specular *= shadow;                                // No highlight where shadowed
        color += u_LightColor * specular;                  // Highlight takes the light's color
        // Water is see-through; make the highlight itself more opaque so it
        // isn't washed out by the blending
        alpha = min(1.0, alpha + specular * WATER_SPEC_OPACITY);
    }

    // Distance fog, applied last so it also covers the highlight
    float fogDist = length(fs_Pos.xz - u_CamPos.xz);
    float fog = smoothstep(u_FogStart, u_FogEnd, fogDist);
    float caveWeight = fs_Cover * CAVE_FOG_STRENGTH
                     * (1.0 - smoothstep(CAVE_FOG_EDGE_START, 1.0, fog));
    // Outdoor fog takes the color of the sky right behind this fragment (full
    // 3D view direction, not just the horizon), so distant mountains fade into
    // the sky without leaving a silhouette. Then blend toward cave fog under cover.
    vec3 toFrag = fs_Pos.xyz - u_CamPos;
    float toFragLen = length(toFrag);
    vec3 viewDir = toFragLen > 0.0 ? toFrag / toFragLen : vec3(0.0, 0.0, 1.0);
    vec3 skyFogColor = skyGradient(viewDir);
    vec3 fogCol = mix(skyFogColor, u_CaveFogColor, caveWeight);
    out_Col = vec4(mix(color, fogCol, fog), alpha);

    if (u_ShowAODebug != 0) {
        out_Col = vec4(vec3(1.0 - fs_AO / AO_MAX_OCCLUSION), 1.0);
    }
}

