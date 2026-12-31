#include "player.h"
#include <QString>
#include <limits>

Player::Player(glm::vec3 pos, const Terrain &terrain)
    : Entity(pos), m_velocity(0,0,0), m_acceleration(0,0,0),
      m_camera(pos + glm::vec3(0, 1.5f, 0)), mcr_terrain(terrain),
      m_flightMode(true), m_gravity(30.f), m_swimUp(false), mcr_camera(m_camera)
{}

void Player::toggleFlightMode() {
    m_flightMode = !m_flightMode;
}

bool Player::isFlightMode() const {
    return m_flightMode;
}

bool Player::snapToGround(const Terrain &terrain) {
    // Block columns the footprint overlaps (up to 2 x 2). The inset stops a
    // footprint edge lying exactly on a block boundary from counting the
    // column on the far side of it.
    const float hw = PLAYER_HALF_WIDTH - CORNER_INSET;
    int minX = static_cast<int>(glm::floor(m_position.x - hw));
    int maxX = static_cast<int>(glm::floor(m_position.x + hw));
    int minZ = static_cast<int>(glm::floor(m_position.z - hw));
    int maxZ = static_cast<int>(glm::floor(m_position.z + hw));

    // Highest non-empty block across those columns. Water counts, so the
    // player spawns on the water surface rather than at the sea floor.
    int top = -1;
    for (int x = minX; x <= maxX; ++x) {
        for (int z = minZ; z <= maxZ; ++z) {
            // A GENERATING chunk is still being written by a worker thread
            if (!terrain.hasChunkAt(x, z)
                || terrain.getChunkAt(x, z)->getState() == ChunkState::GENERATING) {
                return false;
            }
            for (int y = 255; y > top; --y) {
                if (terrain.getGlobalBlockAt(x, y, z) != EMPTY) {
                    top = y;
                    break;
                }
            }
        }
    }
    if (top < 0) {
        return false; // No terrain here; leave the player where it is
    }

    // Feet rest on top of that block, with the usual collision gap
    float groundY = top + 1.f + COLLISION_EPSILON;
    moveAlongVector(glm::vec3(0.f, groundY - m_position.y, 0.f));
    m_velocity = glm::vec3(0.f);
    return true;
}

void Player::rotateCamera(float yawDegrees, float pitchDegrees) {
    // Yaw about world Y so turning never tilts the horizon
    rotateOnUpGlobal(yawDegrees);

    // Current pitch from how far forward points above/below the horizon
    float currentPitch = glm::degrees(glm::asin(glm::clamp(m_forward.y, -1.f, 1.f)));
    float targetPitch = glm::clamp(currentPitch + pitchDegrees, -MAX_PITCH, MAX_PITCH);
    // Rotating about the local right axis: positive tilts forward upward
    rotateOnRightLocal(targetPitch - currentPitch);
}

Player::~Player()
{}

void Player::tick(float dT, InputBundle &input) {
    processInputs(input);
    computePhysics(dT, mcr_terrain);
}

void Player::processInputs(InputBundle &inputs) {
    // Axes that WASD accelerate along. While flying these are the full
    // local axes; while walking we drop the world Y component and
    // re-normalize so looking up/down doesn't slow or lift the player.
    glm::vec3 forward = m_forward;
    glm::vec3 right = m_right;
    if (!m_flightMode) {
        forward.y = 0.f;
        right.y = 0.f;
        // Guard against looking straight up/down (zero-length after flattening)
        forward = glm::length(forward) > 1e-4f ? glm::normalize(forward) : glm::vec3(0.f);
        right = glm::length(right) > 1e-4f ? glm::normalize(right) : glm::vec3(0.f);
    }

    // Build the acceleration direction from the held keys.
    // Opposing keys cancel out.
    glm::vec3 dir(0.f);
    if (inputs.wPressed) dir += forward;
    if (inputs.sPressed) dir -= forward;
    if (inputs.dPressed) dir += right;
    if (inputs.aPressed) dir -= right;

    // Vertical movement along the up vector is only allowed while flying
    m_swimUp = false;
    if (m_flightMode) {
        if (inputs.ePressed) dir += m_up;
        if (inputs.qPressed) dir -= m_up;
    } else if (inputs.spacePressed && isInLiquid()) {
        m_swimUp = true;
    } else if (inputs.spacePressed && isOnGround(mcr_terrain)) {
        // Jump: an instant upward velocity, which gravity then slows down
        m_velocity.y = JUMP_SPEED;
    }

    // Normalize so diagonal movement isn't faster than straight movement
    if (glm::length(dir) > 0.f) {
        m_acceleration = glm::normalize(dir) * ACCELERATION;
    } else {
        m_acceleration = glm::vec3(0.f);
    }
}

void Player::computePhysics(float dT, const Terrain &terrain) {
    if (m_flightMode) {
        // Friction + drag: shrink velocity before adding this frame's acceleration
        m_velocity *= VELOCITY_RETENTION;
        m_velocity += m_acceleration * dT;
    } else {
        // Friction + drag only on horizontal motion; otherwise drag would
        // cap falling speed at a few blocks per second.
        m_velocity.x *= VELOCITY_RETENTION;
        m_velocity.z *= VELOCITY_RETENTION;
        float speedScale = isInLiquid() ? LIQUID_SPEED_SCALE : 1.f;
        m_velocity += m_acceleration * speedScale * dT;
        if (m_swimUp) {
            m_velocity.y = SWIM_SPEED;
        } else {
            // Gravity pulls along world -Y
            m_velocity.y -= m_gravity * speedScale * dT;
        }
    }

    if (m_flightMode) {
        moveAlongVector(m_velocity * dT);
    } else {
        moveWithCollision(m_velocity * dT, terrain);
    }
}

// Blocks the player can pass through (liquids don't block movement)
static bool isPassable(BlockType t) {
    return t == EMPTY || t == WATER || t == LAVA;
}

static BlockType blockAt(const Terrain &terrain, glm::vec3 p) {
    glm::ivec3 cell = glm::ivec3(glm::floor(p));
    return terrain.hasChunkAt(cell.x, cell.z) ? terrain.getGlobalBlockAt(cell.x, cell.y, cell.z) : EMPTY;
}

static bool isLiquid(BlockType t) {
    return t == WATER || t == LAVA;
}

bool Player::isInLiquid() const {
    return isLiquid(blockAt(mcr_terrain, m_position)) || isLiquid(blockAtCamera());
}

BlockType Player::blockAtCamera() const {
    return blockAt(mcr_terrain, m_camera.mcr_position);
}

bool Player::gridMarch(glm::vec3 origin, glm::vec3 ray, const Terrain &terrain,
                       float *outDist, glm::ivec3 *outBlockHit,
                       glm::ivec3 *outFaceNormal) {
    float maxLen = glm::length(ray);
    if (maxLen <= 0.f) {
        return false;
    }
    glm::vec3 dir = ray / maxLen;
    // The cell the ray starts in. It is never tested itself, so a corner
    // resting exactly on a block face doesn't count as being inside it.
    glm::ivec3 cell = glm::ivec3(glm::floor(origin));

    while (true) {
        // Find which cell face the ray crosses next, and at what distance
        float minT = std::numeric_limits<float>::infinity();
        int axis = -1;
        for (int i = 0; i < 3; ++i) {
            if (dir[i] != 0.f) {
                float face = dir[i] > 0.f ? cell[i] + 1.f : static_cast<float>(cell[i]);
                float t = (face - origin[i]) / dir[i];
                if (t < minT) {
                    minT = t;
                    axis = i;
                }
            }
        }
        if (axis < 0 || minT > maxLen) {
            return false; // Reached the end of the ray without hitting anything
        }

        // Step into the neighboring cell
        int step = dir[axis] > 0.f ? 1 : -1;
        cell[axis] += step;

        // Cells in chunks that don't exist yet count as empty
        if (terrain.hasChunkAt(cell.x, cell.z)
            && !isPassable(terrain.getGlobalBlockAt(cell.x, cell.y, cell.z))) {
            *outDist = minT;
            *outBlockHit = cell;
            if (outFaceNormal) {
                // The face we crossed points opposite to the step direction
                *outFaceNormal = glm::ivec3(0);
                (*outFaceNormal)[axis] = -step;
            }
            return true;
        }
    }
}

void Player::updateThirdPersonCamera() {
    // Keeps the near clip plane (0.1) from cutting into the block face
    const float MARGIN = 0.3f;
    const float maxDist = Camera::THIRD_PERSON_MAX_DIST;

    glm::vec3 back = -glm::normalize(m_forward) * maxDist;
    float hitDist;
    glm::ivec3 hit;
    float camDist = maxDist;
    // Passable blocks (empty, water, lava) don't stop the camera
    if (gridMarch(m_camera.mcr_position, back, mcr_terrain, &hitDist, &hit)) {
        camDist = glm::max(hitDist - MARGIN, 0.f);
    }
    m_camera.setThirdPersonDist(camDist);
}

// Rebuilds the mesh of the chunk containing block (x, z) so an edit becomes
// visible. Neighboring chunks cull faces against this one, so if the block
// sits on a chunk border, the chunk across that border is rebuilt too.
static void rebuildMeshesAround(Terrain &terrain, int x, int z) {
    const glm::ivec2 offsets[5] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int chunkX = static_cast<int>(glm::floor(x / 16.f)) * 16;
    int chunkZ = static_cast<int>(glm::floor(z / 16.f)) * 16;
    for (const glm::ivec2 &o : offsets) {
        int nx = x + o.x, nz = z + o.y;
        int nChunkX = static_cast<int>(glm::floor(nx / 16.f)) * 16;
        int nChunkZ = static_cast<int>(glm::floor(nz / 16.f)) * 16;
        bool isOwnChunk = (o.x == 0 && o.y == 0);
        bool crossesBorder = (nChunkX != chunkX || nChunkZ != chunkZ);
        if ((isOwnChunk || crossesBorder) && terrain.hasChunkAt(nx, nz)) {
            terrain.getChunkAt(nx, nz)->createVBOdata();
        }
    }
}

bool Player::removeBlockInView(Terrain &terrain, BlockType *outRemoved) {
    // The player rotates in lockstep with its camera, so m_forward is
    // also the camera's look direction (the center of the screen).
    glm::vec3 ray = glm::normalize(m_forward) * BLOCK_REACH;
    float dist;
    glm::ivec3 hit;
    if (gridMarch(m_camera.mcr_position, ray, terrain, &dist, &hit)
        && terrain.getGlobalBlockAt(hit.x, hit.y, hit.z) != BEDROCK) {
        if (outRemoved) {
            *outRemoved = terrain.getGlobalBlockAt(hit.x, hit.y, hit.z);
        }
        terrain.setGlobalBlockAt(hit.x, hit.y, hit.z, EMPTY);
        rebuildMeshesAround(terrain, hit.x, hit.z);
        return true;
    }
    return false;
}

bool Player::placeBlockInView(Terrain &terrain, BlockType t) {
    glm::vec3 ray = glm::normalize(m_forward) * BLOCK_REACH;
    float dist;
    glm::ivec3 hit, normal;
    if (!gridMarch(m_camera.mcr_position, ray, terrain, &dist, &hit, &normal)) {
        return false;
    }
    // The new block goes in the cell on the other side of the face we hit
    glm::ivec3 target = hit + normal;
    if (target.y < 0 || target.y >= 256
        || !terrain.hasChunkAt(target.x, target.z)
        || overlapsBlock(target)) {
        return false;
    }
    terrain.setGlobalBlockAt(target.x, target.y, target.z, t);
    rebuildMeshesAround(terrain, target.x, target.z);
    return true;
}

bool Player::overlapsBlock(glm::ivec3 block) const {
    glm::vec3 boxMin = m_position - glm::vec3(PLAYER_HALF_WIDTH, 0.f, PLAYER_HALF_WIDTH);
    glm::vec3 boxMax = m_position + glm::vec3(PLAYER_HALF_WIDTH, PLAYER_HEIGHT, PLAYER_HALF_WIDTH);
    glm::vec3 blockMin = glm::vec3(block);
    glm::vec3 blockMax = blockMin + glm::vec3(1.f);
    return boxMin.x < blockMax.x && boxMax.x > blockMin.x
        && boxMin.y < blockMax.y && boxMax.y > blockMin.y
        && boxMin.z < blockMax.z && boxMax.z > blockMin.z;
}

bool Player::isOnGround(const Terrain &terrain) const {
    // When standing, the feet rest COLLISION_EPSILON above the block below,
    // so a short downward ray from each bottom corner will hit it.
    const glm::vec3 down(0.f, -2.f * COLLISION_EPSILON, 0.f);
    const float hw = PLAYER_HALF_WIDTH - CORNER_INSET;
    for (float x : {-hw, hw}) {
        for (float z : {-hw, hw}) {
            float dist;
            glm::ivec3 hit;
            if (gridMarch(m_position + glm::vec3(x, 0.f, z), down, terrain, &dist, &hit)) {
                return true;
            }
        }
    }
    return false;
}

void Player::moveWithCollision(glm::vec3 displacement, const Terrain &terrain) {
    // Resolve X, Y and Z separately, moving after each one so the next
    // axis is tested from the updated position. This lets the player
    // slide along walls instead of sticking to them.
    for (int axis = 0; axis < 3; ++axis) {
        float d = displacement[axis];
        if (d == 0.f) {
            continue;
        }
        float sign = glm::sign(d);
        float allowed = glm::abs(d);

        // Each ray starts BACKOFF behind the box face it leaves from. If that
        // face sits exactly on a block boundary, flooring the start point
        // would otherwise pick the cell beyond the face, which gridMarch never
        // tests, letting the player walk into it.
        const float BACKOFF = 1e-4f;
        glm::vec3 ray(0.f);
        ray[axis] = sign * (allowed + BACKOFF);

        // Corner offsets along each axis. The moving axis uses the exact box
        // faces; the other two are pulled in by CORNER_INSET.
        float hwMove = PLAYER_HALF_WIDTH;
        float hwSide = PLAYER_HALF_WIDTH - CORNER_INSET;
        float hw[3] = {axis == 0 ? hwMove : hwSide, 0.f, axis == 2 ? hwMove : hwSide};
        float yLow  = axis == 1 ? 0.f : CORNER_INSET;
        float yHigh = axis == 1 ? PLAYER_HEIGHT : PLAYER_HEIGHT - CORNER_INSET;

        // Cast a ray from each of the 12 corners of the collision box:
        // 4 around the footprint, at the feet, middle and head heights.
        const float heights[3] = {yLow, 1.f, yHigh};
        for (float y : heights) {
            for (float x : {-hw[0], hw[0]}) {
                for (float z : {-hw[2], hw[2]}) {
                    glm::vec3 corner = m_position + glm::vec3(x, y, z);
                    corner[axis] -= sign * BACKOFF;
                    float dist;
                    glm::ivec3 hit;
                    if (gridMarch(corner, ray, terrain, &dist, &hit)) {
                        float distFromFace = dist - BACKOFF;
                        allowed = glm::min(allowed, glm::max(0.f, distFromFace - COLLISION_EPSILON));
                    }
                }
            }
        }

        if (allowed < glm::abs(d)) {
            // Hit something: stop moving along this axis
            m_velocity[axis] = 0.f;
        }
        glm::vec3 step(0.f);
        step[axis] = sign * allowed;
        moveAlongVector(step);
    }
}

void Player::setCameraWidthHeight(unsigned int w, unsigned int h) {
    m_camera.setWidthHeight(w, h);
}

void Player::moveAlongVector(glm::vec3 dir) {
    Entity::moveAlongVector(dir);
    m_camera.moveAlongVector(dir);
}
void Player::moveForwardLocal(float amount) {
    Entity::moveForwardLocal(amount);
    m_camera.moveForwardLocal(amount);
}
void Player::moveRightLocal(float amount) {
    Entity::moveRightLocal(amount);
    m_camera.moveRightLocal(amount);
}
void Player::moveUpLocal(float amount) {
    Entity::moveUpLocal(amount);
    m_camera.moveUpLocal(amount);
}
void Player::moveForwardGlobal(float amount) {
    Entity::moveForwardGlobal(amount);
    m_camera.moveForwardGlobal(amount);
}
void Player::moveRightGlobal(float amount) {
    Entity::moveRightGlobal(amount);
    m_camera.moveRightGlobal(amount);
}
void Player::moveUpGlobal(float amount) {
    Entity::moveUpGlobal(amount);
    m_camera.moveUpGlobal(amount);
}
void Player::rotateOnForwardLocal(float degrees) {
    Entity::rotateOnForwardLocal(degrees);
    m_camera.rotateOnForwardLocal(degrees);
}
void Player::rotateOnRightLocal(float degrees) {
    Entity::rotateOnRightLocal(degrees);
    m_camera.rotateOnRightLocal(degrees);
}
void Player::rotateOnUpLocal(float degrees) {
    Entity::rotateOnUpLocal(degrees);
    m_camera.rotateOnUpLocal(degrees);
}
void Player::rotateOnForwardGlobal(float degrees) {
    Entity::rotateOnForwardGlobal(degrees);
    m_camera.rotateOnForwardGlobal(degrees);
}
void Player::rotateOnRightGlobal(float degrees) {
    Entity::rotateOnRightGlobal(degrees);
    m_camera.rotateOnRightGlobal(degrees);
}
void Player::rotateOnUpGlobal(float degrees) {
    Entity::rotateOnUpGlobal(degrees);
    m_camera.rotateOnUpGlobal(degrees);
}

QString Player::posAsQString() const {
    std::string str("( " + std::to_string(m_position.x) + ", " + std::to_string(m_position.y) + ", " + std::to_string(m_position.z) + ")");
    return QString::fromStdString(str);
}
QString Player::velAsQString() const {
    std::string str("( " + std::to_string(m_velocity.x) + ", " + std::to_string(m_velocity.y) + ", " + std::to_string(m_velocity.z) + ")");
    return QString::fromStdString(str);
}
QString Player::accAsQString() const {
    std::string str("( " + std::to_string(m_acceleration.x) + ", " + std::to_string(m_acceleration.y) + ", " + std::to_string(m_acceleration.z) + ")");
    return QString::fromStdString(str);
}
QString Player::lookAsQString() const {
    std::string str("( " + std::to_string(m_forward.x) + ", " + std::to_string(m_forward.y) + ", " + std::to_string(m_forward.z) + ")");
    return QString::fromStdString(str);
}
