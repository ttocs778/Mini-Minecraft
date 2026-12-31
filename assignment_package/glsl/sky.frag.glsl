#version 150
// Procedural sky, drawn with the raycast method: every pixel builds the
// world-space ray the camera sees through it, and the sky's color is a
// function of that ray's direction (its height above the horizon and its
// angle to the sun). The colors come from DayCycle and change over the day.

uniform mat4 u_ViewProjInv;    // Inverse of the camera's view-projection: screen -> world
uniform vec3 u_SunDir;         // Unit vector toward the sun
uniform vec3 u_ZenithColor;    // Sky straight up
uniform vec3 u_HorizonColor;   // Sky at the horizon away from the sun (dusky at sunrise / sunset)
uniform vec3 u_GlowColor;      // Sky at the horizon toward the sun
uniform float u_GlowStrength;  // How strongly the glow color takes over near the sun
uniform float u_NightAmount;   // 0 by day, 1 at night: fades in stars and the moon

in vec2 fs_NDC;                // This pixel's position on screen, -1 to 1

out vec4 out_Col;

// GLOW_FALLOFF, ZENITH_HEIGHT and steps 2-3 below must match skyGradient() in
// lambert.frag.glsl: the fog uses the same gradient so terrain fades into the sky
const float GLOW_FALLOFF = 6.0;     // Higher = glow hugs the sun more tightly
const float ZENITH_HEIGHT = 0.5;    // Ray height (dir.y) at which the sky reaches the zenith color
const float SUN_COS_RADIUS = 0.9992;   // cos of the sun disc's angular radius (~2.3 degrees)
const float MOON_COS_RADIUS = 0.9990;  // The moon is drawn a little larger
const float STAR_DENSITY = 0.9985;  // Fraction of star cells left empty (higher = fewer stars)
const float STAR_CELLS = 300.0;     // Star grid resolution over the unit sphere of directions

// Pseudo-random number in [0, 1) for a 3D grid cell
float hash(vec3 p)
{
    return fract(sin(dot(p, vec3(12.9898, 78.233, 45.164))) * 43758.5453);
}

void main()
{
    // ---- 1. Build the ray through this pixel ----
    // A screen point is the projection of a whole line of world points.
    // Un-project it at the near plane (depth -1) and the far plane (depth 1);
    // the line between them is the ray this pixel sees.
    vec4 nearPoint = u_ViewProjInv * vec4(fs_NDC, -1.0, 1.0);
    vec4 farPoint  = u_ViewProjInv * vec4(fs_NDC,  1.0, 1.0);
    // Divide by w to undo the perspective projection's homogeneous scaling
    vec3 dir = normalize(farPoint.xyz / farPoint.w - nearPoint.xyz / nearPoint.w);

    float height = dir.y;                  // -1 straight down, 0 at the horizon, 1 straight up
    float sunDot = dot(dir, u_SunDir);     // 1 looking right at the sun, -1 directly away

    // ---- 2. Horizon color: dusky, but glowing toward the sun ----
    // pow() of the cosine makes a soft blob of glow centered on the sun.
    // At sunrise / sunset u_GlowStrength is 1, so the sky near the sun turns
    // orange while the rest of the horizon keeps the dusky u_HorizonColor.
    float glow = clamp(pow(max(sunDot, 0.0), GLOW_FALLOFF) * u_GlowStrength, 0.0, 1.0);
    vec3 horizon = mix(u_HorizonColor, u_GlowColor, glow);

    // ---- 3. Gradient from the horizon up to the zenith ----
    vec3 color;
    if (height >= 0.0) {
        color = mix(horizon, u_ZenithColor, smoothstep(0.0, ZENITH_HEIGHT, height));
    } else {
        // Below the horizon (only seen past the edge of the terrain): fade
        // to a darker haze rather than mirroring the sky
        color = mix(horizon, u_HorizonColor * 0.4, smoothstep(0.0, -0.4, height));
    }

    // ---- 4. Stars (night only) ----
    // Split directions into small cells and light a few random ones.
    // Fade them out near the horizon, where the sky is brighter.
    float star = step(STAR_DENSITY, hash(floor(dir * STAR_CELLS)));
    color += vec3(star) * u_NightAmount * smoothstep(0.0, 0.15, height);

    // Sun and moon are hidden below the horizon
    float aboveHorizon = smoothstep(-0.02, 0.02, height);

    // ---- 5. Sun: a bright disc plus a tight halo ----
    // The disc takes on the glow color when the sun is low, so it looks
    // orange at sunrise / sunset and nearly white at noon.
    vec3 sunColor = mix(vec3(1.0, 0.98, 0.92), u_GlowColor, u_GlowStrength * 0.6);
    float sunDisc = smoothstep(SUN_COS_RADIUS - 0.0003, SUN_COS_RADIUS, sunDot);
    float sunHalo = pow(max(sunDot, 0.0), 400.0) * 0.5;
    color += sunColor * (sunDisc + sunHalo) * aboveHorizon;

    // ---- 6. Moon: opposite the sun, visible at night ----
    float moonDot = dot(dir, -u_SunDir);
    float moonDisc = smoothstep(MOON_COS_RADIUS - 0.0003, MOON_COS_RADIUS, moonDot);
    color = mix(color, vec3(0.85, 0.88, 0.95), moonDisc * u_NightAmount * aboveHorizon);

    out_Col = vec4(color, 1.0);
}
