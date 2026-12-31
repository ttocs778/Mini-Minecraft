#pragma once
#include "glm_includes.h"
#include "scene/entity.h"

//A perspective projection camera
//Receives its eye position and reference point from the scene XML file
class Camera : public Entity {
private:
    float m_fovy;
    unsigned int m_width, m_height;  // Screen dimensions
    float m_near_clip;  // Near clip plane distance
    float m_far_clip;  // Far clip plane distance
    float m_aspect;    // Aspect ratio

    bool m_thirdPerson;         // True when rendering from behind the player
    // How far behind the eye the 3rd person camera currently sits. Normally
    // THIRD_PERSON_MAX_DIST, pulled in by Player when a block is in the way.
    float m_thirdPersonDist;
    // Position of the 3rd person camera. m_position stays at the player's eye
    // (used for picking, underwater checks, etc.); this is only used for the
    // view matrix. Refreshed from m_position/m_forward in getViewProj().
    mutable glm::vec3 m_thirdPersonPos;

public:
    Camera(glm::vec3 pos);
    Camera(unsigned int w, unsigned int h, glm::vec3 pos);
    Camera(const Camera &c);
    void setWidthHeight(unsigned int w, unsigned int h);

    void tick(float dT, InputBundle &input) override;

    static constexpr float THIRD_PERSON_MAX_DIST = 5.f;
    // Closer than this, the 3rd person camera would sit inside the player
    // model's head (it is 0.45 deep), filling the screen with its texture
    static constexpr float THIRD_PERSON_MIN_DIST = 0.6f;

    void toggleThirdPerson();
    void setThirdPersonDist(float d);
    // True when the user picked 3rd person mode (T), even if a wall has
    // forced the view back to first person for now
    bool isThirdPerson() const;
    // True when actually rendering from behind the player: 3rd person mode
    // and enough room behind them. Decides the view matrix and whether the
    // player model is drawn.
    bool usesThirdPersonView() const;
    const glm::vec3& thirdPersonPos() const;
    // Where the scene is actually viewed from: the 3rd person position when
    // rendering from behind the player, else the eye. Valid after getViewProj().
    glm::vec3 viewPos() const;

    glm::mat4 getViewProj() const;
};
