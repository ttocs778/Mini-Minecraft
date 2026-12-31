#include "daycycle.h"
#include <cmath>

namespace {

// The sky and light at one moment of the day
struct Keyframe {
    float time;            // Time of day, 0 - 1
    glm::vec3 zenith, horizon, glow;
    float glowStrength;
    glm::vec3 light, ambient;
};

// Hard-coded keyframes, in time order. Between two keyframes every value is
// blended smoothly; the last segment wraps from 1.0 back to the first.
// At sunrise and sunset the horizon is a dusky purple while the glow
// (the sky near the sun) is orange-red. The light dims to almost nothing
// exactly at sunrise / sunset, which hides the switch between sun and moon.
const Keyframe KEYS[] = {
    // time    zenith                  horizon                 glow                    glowStr  light                   ambient
    {0.00f, {0.20f, 0.25f, 0.45f}, {0.55f, 0.45f, 0.55f}, {1.00f, 0.50f, 0.20f}, 1.00f, {0.10f, 0.06f, 0.04f}, {0.20f, 0.18f, 0.22f}}, // sunrise
    {0.05f, {0.30f, 0.48f, 0.80f}, {0.85f, 0.70f, 0.60f}, {1.00f, 0.70f, 0.40f}, 0.70f, {0.90f, 0.65f, 0.45f}, {0.25f, 0.24f, 0.26f}}, // early morning
    {0.12f, {0.22f, 0.50f, 0.95f}, {0.62f, 0.80f, 1.00f}, {1.00f, 0.95f, 0.85f}, 0.25f, {1.00f, 0.97f, 0.90f}, {0.28f, 0.30f, 0.34f}}, // day
    {0.38f, {0.22f, 0.50f, 0.95f}, {0.62f, 0.80f, 1.00f}, {1.00f, 0.95f, 0.85f}, 0.25f, {1.00f, 0.97f, 0.90f}, {0.28f, 0.30f, 0.34f}}, // day
    {0.45f, {0.28f, 0.45f, 0.80f}, {0.90f, 0.70f, 0.55f}, {1.00f, 0.60f, 0.30f}, 0.70f, {0.95f, 0.60f, 0.40f}, {0.25f, 0.23f, 0.25f}}, // late afternoon
    {0.50f, {0.18f, 0.20f, 0.40f}, {0.55f, 0.38f, 0.45f}, {1.00f, 0.35f, 0.12f}, 1.00f, {0.10f, 0.05f, 0.03f}, {0.18f, 0.15f, 0.20f}}, // sunset
    {0.56f, {0.05f, 0.06f, 0.15f}, {0.18f, 0.14f, 0.25f}, {0.60f, 0.20f, 0.15f}, 0.50f, {0.10f, 0.12f, 0.20f}, {0.10f, 0.10f, 0.15f}}, // dusk
    {0.65f, {0.01f, 0.015f, 0.05f}, {0.04f, 0.05f, 0.11f}, {0.05f, 0.05f, 0.10f}, 0.00f, {0.18f, 0.22f, 0.35f}, {0.06f, 0.07f, 0.11f}}, // night (moonlight)
    {0.85f, {0.01f, 0.015f, 0.05f}, {0.04f, 0.05f, 0.11f}, {0.05f, 0.05f, 0.10f}, 0.00f, {0.18f, 0.22f, 0.35f}, {0.06f, 0.07f, 0.11f}}, // night
    {0.94f, {0.06f, 0.08f, 0.20f}, {0.25f, 0.20f, 0.32f}, {0.70f, 0.35f, 0.25f}, 0.50f, {0.10f, 0.12f, 0.20f}, {0.10f, 0.10f, 0.15f}}, // pre-dawn
};
const int NUM_KEYS = sizeof(KEYS) / sizeof(KEYS[0]);

// The sun's orbit is tilted toward +Z so it never passes exactly overhead
const float SUN_TILT = 0.35f;
// The terrain's light is kept at least this high (as the y of a unit vector).
// A light grazing the horizon would throw endless shadow streaks across the
// shadow map; by then the light is dim anyway.
const float MIN_LIGHT_ELEVATION = 0.2f;

glm::vec3 lerp(const glm::vec3 &a, const glm::vec3 &b, float t) {
    return a + (b - a) * t;
}

} // namespace

DayCycle::DayCycle() {
    update(0.f);
}

const SkyState& DayCycle::state() const {
    return m_state;
}

void DayCycle::update(float gameSeconds) {
    float t = std::fmod(gameSeconds / DAY_LENGTH + START_TIME, 1.f);
    m_state.timeOfDay = t;

    // Sun: one full circle per day, rising in +X (t = 0), overhead at
    // t = 0.25, setting in -X (t = 0.5) and lowest at midnight (t = 0.75)
    float angle = t * 2.f * glm::pi<float>();
    m_state.sunDir = glm::normalize(glm::vec3(std::cos(angle), std::sin(angle), SUN_TILT));

    // Light the terrain with the sun by day and the moon (opposite) by night
    glm::vec3 light = m_state.sunDir.y >= 0.f ? m_state.sunDir : -m_state.sunDir;
    if (light.y < MIN_LIGHT_ELEVATION) {
        // Keep the horizontal heading, raise it to the minimum elevation
        glm::vec3 flat = glm::normalize(glm::vec3(light.x, 0.f, light.z));
        float horizontalLen = std::sqrt(1.f - MIN_LIGHT_ELEVATION * MIN_LIGHT_ELEVATION);
        light = flat * horizontalLen + glm::vec3(0.f, MIN_LIGHT_ELEVATION, 0.f);
    }
    m_state.lightDir = light;

    // Find the keyframes on either side of t (wrapping past the last one)
    int i = NUM_KEYS - 1;
    for (int k = 0; k < NUM_KEYS - 1; ++k) {
        if (t < KEYS[k + 1].time) {
            i = k;
            break;
        }
    }
    const Keyframe &a = KEYS[i];
    const Keyframe &b = KEYS[(i + 1) % NUM_KEYS];
    float endTime = (i + 1 < NUM_KEYS) ? b.time : 1.f;
    float f = (t - a.time) / (endTime - a.time);
    // Smoothstep the blend so colors ease in and out of each keyframe
    // instead of changing speed abruptly at it
    f = f * f * (3.f - 2.f * f);

    m_state.zenithColor  = lerp(a.zenith,  b.zenith,  f);
    m_state.horizonColor = lerp(a.horizon, b.horizon, f);
    m_state.glowColor    = lerp(a.glow,    b.glow,    f);
    m_state.glowStrength = a.glowStrength + (b.glowStrength - a.glowStrength) * f;
    m_state.lightColor   = lerp(a.light,   b.light,   f);
    m_state.ambientColor = lerp(a.ambient, b.ambient, f);

    // Stars and moon fade in once the sun is well below the horizon
    m_state.nightAmount = glm::smoothstep(0.f, -0.25f, m_state.sunDir.y);
}
