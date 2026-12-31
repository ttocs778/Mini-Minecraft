#pragma once
#include "drawable.h"
#include "shaderprogram.h"
#include "glm_includes.h"
#include <array>
#include <memory>

// One textured box of the player model: the head, body, an arm or a leg.
// Its geometry is in skin-pixel units (the player is 32 pixels tall) and is
// placed relative to the part's pivot (neck, shoulder or hip), so rotating
// the part's model matrix swings it about that joint.
class BoxPart : public Drawable {
private:
    glm::vec3 m_min, m_max;  // Box corners relative to the pivot, in skin pixels
    glm::vec2 m_skinOrigin;  // Top-left corner of this part's region in the 64 x 32 skin

public:
    BoxPart(OpenGLContext *context, glm::vec3 min, glm::vec3 max, glm::vec2 skinOrigin);
    void createVBOdata() override;
};

// A Minecraft-style player made of six boxes, textured with a classic
// 64 x 32 skin layout (textures/steve_simple.png, stored at 8x that size).
// Model space: feet at the origin, facing +Z, character's right toward -X.
class PlayerModel {
public:
    enum Part { HEAD, BODY, RIGHT_ARM, LEFT_ARM, RIGHT_LEG, LEFT_LEG, NUM_PARTS };

    PlayerModel(OpenGLContext *context);

    void createVBOdata();
    void destroyVBOdata();

    // Advances the walk cycle. horizontalSpeed is the player's speed over the
    // ground in blocks / s: the limbs swing faster and wider the faster it
    // moves, and ease back to hanging straight when it stops.
    void updateAnimation(float dT, float horizontalSpeed);

    // Starts (or restarts) the right arm's swing for placing / removing a block
    void startArmSwing();

    // Draws the model with `prog` (lambert) in its current walk pose. The
    // skin texture must already be bound to the slot prog's u_Texture reads.
    //   feetPos:  bottom-center of the player (Player::m_position)
    //   forward:  look direction. The body turns with its yaw only, the head
    //             also tilts with its pitch.
    void draw(ShaderProgram &prog, glm::vec3 feetPos, glm::vec3 forward);

private:
    std::array<std::unique_ptr<BoxPart>, NUM_PARTS> m_parts;
    std::array<glm::vec3, NUM_PARTS> m_pivots; // Joint positions in skin pixels

    float m_walkPhase;   // Radians into the walk cycle; advances with distance walked
    float m_swingAmount; // 0 = limbs hanging still, 1 = full stride
    float m_armSwingTime; // Seconds into the block place / remove swing; < 0 when not swinging

    static constexpr float MAX_LEG_SWING = 40.f;     // Degrees, at full stride
    static constexpr float ARM_SWING_RATIO = 0.8f;   // Arms swing a bit less than legs
    static constexpr float STRIDE_RATE = 1.6f;       // Walk-cycle radians per block walked
    static constexpr float FULL_STRIDE_SPEED = 4.f;  // Speed (blocks / s) at which the stride is full
    static constexpr float SWING_EASE_RATE = 10.f;   // How quickly the stride follows speed changes (1 / s)
    static constexpr float ARM_SWING_DURATION = 0.3f; // Seconds for one place / remove swing
    static constexpr float ARM_SWING_ANGLE = 80.f;    // Degrees the right arm lifts forward at the swing's peak

    // World size of one skin pixel: 32 pixels tall -> 1.8 blocks
    static constexpr float PIXEL_SCALE = 1.8f / 32.f;
};
