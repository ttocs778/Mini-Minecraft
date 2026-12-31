#pragma once
#include "entity.h"
#include "camera.h"
#include "terrain.h"

class Player : public Entity {
private:
    glm::vec3 m_velocity, m_acceleration;
    Camera m_camera;
    const Terrain &mcr_terrain;

    // When true, the player ignores gravity and collision and can
    // fly up/down with E/Q. Toggled with the F key.
    bool m_flightMode;

    // Downward acceleration applied when not in flight mode, in blocks / s^2
    float m_gravity;

    // Magnitude of the acceleration applied by WASD, in blocks / s^2
    static constexpr float ACCELERATION = 40.f;
    // Fraction of velocity kept each frame (simulates friction + drag).
    // Must be < 1 so the player slows to a stop when no keys are held.
    static constexpr float VELOCITY_RETENTION = 0.9f;

    // Collision box: the player occupies exactly a 1 x 2 x 1 block column
    // whose bottom-center is m_position.
    static constexpr float PLAYER_HALF_WIDTH = 0.5f;
    static constexpr float PLAYER_HEIGHT = 2.f;
    // Gap kept between the player and a block it collides with, so the
    // player never ends up exactly on (or inside) a block boundary.
    static constexpr float COLLISION_EPSILON = 0.001f;
    // Collision rays start this far inside the box on the axes they are NOT
    // moving along. Without it, a face resting flush against a block (or the
    // 0.001 gap's worth into the next cell) would make the floor or a side
    // wall block motion parallel to it, e.g. the floor stopping you walking.
    static constexpr float CORNER_INSET = 0.01f;
    // Upward speed given by a jump, in blocks / s. With gravity of 30 this
    // reaches a peak of v^2 / (2g) ~= 1.35 blocks, enough to clear one block.
    static constexpr float JUMP_SPEED = 9.f;
    //Fraction of normal acceleration and gravity applied in WATER or LAVA
    static constexpr float LIQUID_SPEED_SCALE = 2.f / 3.f;
    //Upward speed while holding Spacebar in WATER or LAVA, in blocks / s
    static constexpr float SWIM_SPEED = 5.f;

    bool m_swimUp;
    bool isInLiquid() const;

    void processInputs(InputBundle &inputs);
    void computePhysics(float dT, const Terrain &terrain);

    // Moves the player by `displacement`, one world axis at a time, stopping
    // short of any solid block hit by rays cast from the collision box corners.
    void moveWithCollision(glm::vec3 displacement, const Terrain &terrain);

    // True if there is a solid block directly beneath any of the
    // collision box's four bottom corners.
    bool isOnGround(const Terrain &terrain) const;

    // True if the player's collision box overlaps the unit block at `block`
    bool overlapsBlock(glm::ivec3 block) const;

public:
    // Readonly public reference to our camera
    // for easy access from MyGL
    const Camera& mcr_camera;

    Player(glm::vec3 pos, const Terrain &terrain);
    virtual ~Player() override;

    void setCameraWidthHeight(unsigned int w, unsigned int h);

    void tick(float dT, InputBundle &input) override;

    void toggleFlightMode();
    bool isFlightMode() const;
    void toggleThirdPerson() { m_camera.toggleThirdPerson(); }
    // Look direction (shared with the camera), used to orient the player model
    glm::vec3 getForward() const { return m_forward; }
    // Speed over the ground (ignores vertical motion), in blocks / s.
    // Drives the player model's walk animation.
    float horizontalSpeed() const { return glm::length(glm::vec2(m_velocity.x, m_velocity.z)); }
    // Wall check for the 3rd person camera: marches a ray from the eye
    // backwards and pulls the camera in front of the first solid block, so it
    // never ends up inside terrain. Call once per frame, after mouse-look.
    void updateThirdPersonCamera();
    BlockType blockAtCamera() const;

    // Mouse-look: turns left/right by yawDegrees about the world up axis
    // (positive = left) and tilts up/down by pitchDegrees (positive = up).
    // Pitch is clamped to +/- MAX_PITCH so the view never flips upside down.
    void rotateCamera(float yawDegrees, float pitchDegrees);

    // Keeps x and z, and moves the player vertically so it stands on top of
    // the highest non-empty block under any part of its collision box.
    // Returns false, without moving, if those chunks have not been filled yet.
    bool snapToGround(const Terrain &terrain);
    static constexpr float MAX_PITCH = 89.f;

    // Max distance from the camera at which blocks can be removed / placed
    static constexpr float BLOCK_REACH = 3.f;

    // Removes the first solid block the camera is looking at, if it is
    // within BLOCK_REACH. Returns true if a block was removed; if outRemoved
    // is given, it then receives the type of the removed block.
    bool removeBlockInView(Terrain &terrain, BlockType *outRemoved = nullptr);
    // Places a block of type `t` against the face of the first solid block
    // the camera is looking at, if within BLOCK_REACH. Won't place a block
    // inside the player. Returns true if a block was placed.
    bool placeBlockInView(Terrain &terrain, BlockType t);

    // Marches a ray from `origin` along `ray` (its length is the max distance)
    // through the block grid. Returns true if it enters a solid block, writing
    // the distance travelled to *outDist and that block's coords to *outBlockHit.
    // If outFaceNormal is given, it receives the normal of the face the ray
    // entered the block through (pointing back toward the ray origin).
    static bool gridMarch(glm::vec3 origin, glm::vec3 ray, const Terrain &terrain,
                          float *outDist, glm::ivec3 *outBlockHit,
                          glm::ivec3 *outFaceNormal = nullptr);

    // Player overrides all of Entity's movement
    // functions so that it transforms its camera
    // by the same amount as it transforms itself.
    void moveAlongVector(glm::vec3 dir) override;
    void moveForwardLocal(float amount) override;
    void moveRightLocal(float amount) override;
    void moveUpLocal(float amount) override;
    void moveForwardGlobal(float amount) override;
    void moveRightGlobal(float amount) override;
    void moveUpGlobal(float amount) override;
    void rotateOnForwardLocal(float degrees) override;
    void rotateOnRightLocal(float degrees) override;
    void rotateOnUpLocal(float degrees) override;
    void rotateOnForwardGlobal(float degrees) override;
    void rotateOnRightGlobal(float degrees) override;
    void rotateOnUpGlobal(float degrees) override;

    // For sending the Player's data to the GUI
    // for display
    QString posAsQString() const;
    QString velAsQString() const;
    QString accAsQString() const;
    QString lookAsQString() const;
};
