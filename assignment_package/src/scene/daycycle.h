#pragma once
#include "glm_includes.h"

// Everything that changes over a day, for the sky shader and the terrain's
// lighting. Directions point from the world toward the light / sun.
struct SkyState {
    float timeOfDay;        // 0 = sunrise, 0.25 = noon, 0.5 = sunset, 0.75 = midnight
    glm::vec3 sunDir;       // Toward the sun (below the horizon at night)
    glm::vec3 lightDir;     // Toward the light the terrain is lit by: the sun by
                            // day, the moon (opposite the sun) by night
    glm::vec3 lightColor;   // Color * intensity of that light
    glm::vec3 ambientColor; // Light that reaches faces turned away from it
    glm::vec3 zenithColor;  // Sky straight up
    glm::vec3 horizonColor; // Sky at the horizon, away from the sun ("dusky" at sunrise / sunset)
    glm::vec3 glowColor;    // Sky at the horizon toward the sun
    float glowStrength;     // How strongly glowColor takes over near the sun (0 - 1)
    float nightAmount;      // 0 by day, 1 at night: fades in the stars and moon
};

// Advances the time of day, moves the sun along its orbit and blends the
// hard-coded color keyframes for the current moment.
class DayCycle {
public:
    DayCycle();

    // gameSeconds: seconds since the game started
    void update(float gameSeconds);
    const SkyState& state() const;

    static constexpr float DAY_LENGTH = 180.f;   // Real seconds per full day / night cycle
    static constexpr float START_TIME = 0.08f;  // Time of day when the game starts (mid-morning)

private:
    SkyState m_state;
};
