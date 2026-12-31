#include "playermodel.h"
#include <vector>

// Skin texture size, in skin pixels (the PNG itself is 8x larger)
static const float SKIN_W = 64.f;
static const float SKIN_H = 32.f;

BoxPart::BoxPart(OpenGLContext *context, glm::vec3 min, glm::vec3 max, glm::vec2 skinOrigin)
    : Drawable(context), m_min(min), m_max(max), m_skinOrigin(skinOrigin)
{}

// Matches the layout ShaderProgram::drawInterleaved reads
static constexpr GLuint VEC4S_PER_VERTEX = 4;

void BoxPart::createVBOdata() {
    // Interleaved like Chunk, so ShaderProgram::drawInterleaved can draw it:
    // position | normal | (u, v, animated = 0, 0) | (cover = 0, 0, 0, 0)
    std::vector<glm::vec4> verts;
    std::vector<GLuint> idx;

    // Adds one face. Corners are given as seen from outside the box, in the
    // order top-left, top-right, bottom-right, bottom-left, and map onto the
    // skin rectangle starting at pixel (rx, ry) with size rw x rh.
    auto addFace = [&](glm::vec3 tl, glm::vec3 tr, glm::vec3 br, glm::vec3 bl,
                       glm::vec3 nor, float rx, float ry, float rw, float rh) {
        GLuint start = static_cast<GLuint>(verts.size() / VEC4S_PER_VERTEX);
        const glm::vec3 corners[4] = {tl, tr, br, bl};
        // Skin pixel coords of the same corners. The texture is flipped on
        // load, so image row y is at v = 1 - y / height.
        const glm::vec2 px[4] = {{rx, ry}, {rx + rw, ry}, {rx + rw, ry + rh}, {rx, ry + rh}};
        for (int i = 0; i < 4; ++i) {
            verts.push_back(glm::vec4(corners[i], 1.f));
            verts.push_back(glm::vec4(nor, 0.f));
            verts.push_back(glm::vec4(px[i].x / SKIN_W, 1.f - px[i].y / SKIN_H, 0.f, 0.f));
            verts.push_back(glm::vec4(0.f)); // Never under cover: no cave fog
        }
        for (GLuint i : {0u, 1u, 2u, 0u, 2u, 3u}) {
            idx.push_back(start + i);
        }
    };

    const float x0 = m_min.x, y0 = m_min.y, z0 = m_min.z;
    const float x1 = m_max.x, y1 = m_max.y, z1 = m_max.z;
    const float w = x1 - x0, h = y1 - y0, d = z1 - z0;
    const float u = m_skinOrigin.x, v = m_skinOrigin.y;

    // Classic skin layout for a box w wide, h tall, d deep, from (u, v):
    //   row 1:        [top w x d] [bottom w x d]
    //   row 2: [right d x h] [front w x h] [left d x h] [back w x h]
    // "Right" / "left" are the character's own, i.e. -X / +X here.
    addFace({x0, y1, z1}, {x1, y1, z1}, {x1, y0, z1}, {x0, y0, z1}, { 0, 0, 1},
            u + d,         v + d, w, h);                        // front (+Z)
    addFace({x1, y1, z0}, {x0, y1, z0}, {x0, y0, z0}, {x1, y0, z0}, { 0, 0,-1},
            u + 2 * d + w, v + d, w, h);                        // back (-Z)
    addFace({x0, y1, z0}, {x0, y1, z1}, {x0, y0, z1}, {x0, y0, z0}, {-1, 0, 0},
            u,             v + d, d, h);                        // right (-X)
    addFace({x1, y1, z1}, {x1, y1, z0}, {x1, y0, z0}, {x1, y0, z1}, { 1, 0, 0},
            u + d + w,     v + d, d, h);                        // left (+X)
    addFace({x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}, { 0, 1, 0},
            u + d,         v,     w, d);                        // top (+Y)
    addFace({x1, y0, z0}, {x0, y0, z0}, {x0, y0, z1}, {x1, y0, z1}, { 0,-1, 0},
            u + d + w,     v,     w, d);                        // bottom (-Y)

    destroyVBOdata();
    indexCounts[INDEX] = static_cast<int>(idx.size());
    generateBuffer(INDEX);
    bindBuffer(INDEX);
    mp_context->glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(GLuint),
                             idx.data(), GL_STATIC_DRAW);
    generateBuffer(INTERLEAVED);
    bindBuffer(INTERLEAVED);
    mp_context->glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(glm::vec4),
                             verts.data(), GL_STATIC_DRAW);
}

PlayerModel::PlayerModel(OpenGLContext *context)
    : m_walkPhase(0.f), m_swingAmount(0.f), m_armSwingTime(-1.f)
{
    // Box extents are relative to each part's pivot, in skin pixels.
    // Legs: 4x12x4 hanging below the hips. Body: 8x12x4 above the hips.
    // Arms: 4x12x4 hanging from the shoulders. Head: 8x8x8 above the neck.
    const glm::vec3 limbMin(-2, -12, -2), limbMax(2, 0, 2);
    const glm::vec3 armMin(-2, -10, -2), armMax(2, 2, 2);

    m_parts[HEAD]      = std::make_unique<BoxPart>(context, glm::vec3(-4, 0, -4), glm::vec3(4, 8, 4), glm::vec2(0, 0));
    m_parts[BODY]      = std::make_unique<BoxPart>(context, glm::vec3(-4, 0, -2), glm::vec3(4, 12, 2), glm::vec2(16, 16));
    m_parts[RIGHT_ARM] = std::make_unique<BoxPart>(context, armMin, armMax, glm::vec2(40, 16));
    m_parts[LEFT_ARM]  = std::make_unique<BoxPart>(context, armMin, armMax, glm::vec2(40, 16));
    m_parts[RIGHT_LEG] = std::make_unique<BoxPart>(context, limbMin, limbMax, glm::vec2(0, 16));
    m_parts[LEFT_LEG]  = std::make_unique<BoxPart>(context, limbMin, limbMax, glm::vec2(0, 16));

    m_pivots[HEAD]      = glm::vec3( 0, 24, 0); // neck
    m_pivots[BODY]      = glm::vec3( 0, 12, 0); // hips
    m_pivots[RIGHT_ARM] = glm::vec3(-6, 22, 0); // shoulders
    m_pivots[LEFT_ARM]  = glm::vec3( 6, 22, 0);
    m_pivots[RIGHT_LEG] = glm::vec3(-2, 12, 0); // hips
    m_pivots[LEFT_LEG]  = glm::vec3( 2, 12, 0);
}

void PlayerModel::createVBOdata() {
    for (auto &p : m_parts) {
        p->createVBOdata();
    }
}

void PlayerModel::destroyVBOdata() {
    for (auto &p : m_parts) {
        p->destroyVBOdata();
    }
}

void PlayerModel::updateAnimation(float dT, float horizontalSpeed) {
    // Velocity decays toward 0 rather than reaching it, so treat a crawl as
    // standing still instead of letting the limbs twitch forever
    if (horizontalSpeed < 0.1f) {
        horizontalSpeed = 0.f;
    }

    // Phase advances with distance covered, so faster walking = faster steps
    m_walkPhase = glm::mod(m_walkPhase + horizontalSpeed * STRIDE_RATE * dT,
                           2.f * glm::pi<float>());

    // Ease the stride width toward what the current speed calls for, so the
    // limbs swing out when starting and settle back when stopping
    float target = glm::clamp(horizontalSpeed / FULL_STRIDE_SPEED, 0.f, 1.f);
    m_swingAmount += (target - m_swingAmount) * glm::min(1.f, SWING_EASE_RATE * dT);

    // Run the place / remove swing to its end, then stop it
    if (m_armSwingTime >= 0.f) {
        m_armSwingTime += dT;
        if (m_armSwingTime >= ARM_SWING_DURATION) {
            m_armSwingTime = -1.f;
        }
    }
}

void PlayerModel::startArmSwing() {
    // Restarting from 0 lets rapid clicks each show a fresh swing
    m_armSwingTime = 0.f;
}

void PlayerModel::draw(ShaderProgram &prog, glm::vec3 feetPos, glm::vec3 forward) {
    // Walk pose: legs swing opposite each other, and each arm swings opposite
    // the leg on its own side (right arm forward with the left leg)
    float legSwing = glm::sin(m_walkPhase) * MAX_LEG_SWING * m_swingAmount;
    float armSwing = -legSwing * ARM_SWING_RATIO;

    // Place / remove swing: the right arm lifts forward to ARM_SWING_ANGLE
    // and drops back over ARM_SWING_DURATION (half a sine wave, so it starts
    // and ends at rest). Added on top of the walk swing.
    float actionSwing = 0.f;
    if (m_armSwingTime >= 0.f) {
        float t = m_armSwingTime / ARM_SWING_DURATION; // 0 -> 1 over the swing
        actionSwing = glm::sin(t * glm::pi<float>()) * ARM_SWING_ANGLE;
    }

    glm::vec3 f = glm::normalize(forward);
    // Turns model-space +Z (the model's front) to face along f's horizontal part
    float yaw = glm::atan(f.x, f.z);
    float pitch = glm::asin(glm::clamp(f.y, -1.f, 1.f));

    glm::mat4 root = glm::translate(glm::mat4(1.f), feetPos)
                   * glm::rotate(glm::mat4(1.f), yaw, glm::vec3(0, 1, 0))
                   * glm::scale(glm::mat4(1.f), glm::vec3(PIXEL_SCALE));

    // Rotation about each joint's X axis. A positive rotation about +X swings
    // a hanging limb backward (-Z) and tilts the head down, so the angles are
    // negated to make positive mean forward / up.
    float angles[NUM_PARTS] = {};
    angles[HEAD]      = -pitch;
    angles[RIGHT_ARM] = -glm::radians(armSwing + actionSwing);
    angles[LEFT_ARM]  =  glm::radians(armSwing);
    angles[RIGHT_LEG] = -glm::radians(legSwing);
    angles[LEFT_LEG]  =  glm::radians(legSwing);

    for (int i = 0; i < NUM_PARTS; ++i) {
        glm::mat4 model = root
                        * glm::translate(glm::mat4(1.f), m_pivots[i])
                        * glm::rotate(glm::mat4(1.f), angles[i], glm::vec3(1, 0, 0));
        prog.setUnifMat4("u_Model", model);
        prog.setUnifMat4("u_ModelInvTr", glm::inverse(glm::transpose(model)));
        prog.drawInterleaved(*m_parts[i]);
    }
}
