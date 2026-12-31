#include "mygl.h"
#include <glm_includes.h>

#include <iostream>
#include <QApplication>
#include <QKeyEvent>
#include <QDateTime>

// Colors the rendered scene is multiplied by when the camera is inside WATER or LAVA
static const glm::vec3 WATER_TINT(0.4f, 0.6f, 1.f);
static const glm::vec3 LAVA_TINT(1.f, 0.35f, 0.2f);
// The light direction and colors now come from m_dayCycle


// Shadow
// Light camera used to render the shadow map. The box is centered on the player.
static const unsigned int SHADOW_MAP_SIZE = 2048;  // Width and height of the depth texture, in texels
static const float SHADOW_HALF_EXTENT = 128.f;      // Half the width of the light's ortho box, in blocks
static const float SHADOW_DISTANCE = 200.f;        // How far the light camera sits from the player, toward the light
static const float SHADOW_NEAR = 1.f;
static const float SHADOW_FAR = 450.f;              // Must reach y = 0 below the player
static const unsigned int SHADOW_TEXTURE_SLOT = 2;
// cos(0.5 deg): re-aim the shadow camera only after the light turns this far.
// Re-aiming every frame rotates the shadow map grid and makes edges shimmer.
static const float SHADOW_DIR_STEP_COS = 0.99996f;

// Distance fog. Its color is the sky's horizon color, from m_dayCycle.
// Zones drawn on each side of the player's zone; must not exceed TERRAIN_GEN_RADIUS
static const int DRAW_RADIUS_ZONES = 2;
static const float FOG_END = static_cast<float>(DRAW_RADIUS_ZONES * ZONE_WIDTH - CHUNK_WIDTH);
static const float FOG_START_RATIO = 0.92f; // Bedrock's default air fog starts at 92% of render distance
static const float FOG_START = FOG_END * FOG_START_RATIO;
static const glm::vec3 CAVE_FOG_COLOR(0.10, 0.14, 0.20);

MyGL::MyGL(QWidget *parent)
    : OpenGLContext(parent),

    m_progLambert(this), m_progFlat(this), m_progPost(this), m_progShadow(this), m_progSky(this),
      m_terrain(this), m_player(glm::vec3(71.5f, 150.f, 27.5f), m_terrain),
      m_blockTexture(this), m_playerTexture(this), m_playerModel(this),
      m_frameBuffer(this, width() * devicePixelRatio(), height() * devicePixelRatio(), 1),
      m_shadowMap(this, SHADOW_MAP_SIZE),
      m_quad(this), m_time(0.f), m_placeBlockType(STONE), m_mouseCaptured(false), m_spawned(false),
      m_lastTickMs(QDateTime::currentMSecsSinceEpoch())
{
    // Connect the timer to a function so that when the timer ticks the function is executed
    connect(&m_timer, SIGNAL(timeout()), this, SLOT(tick()));
    // Tell the timer to redraw 60 times per second
    m_timer.start(16);
    setFocusPolicy(Qt::ClickFocus);

    setMouseTracking(true); // MyGL will track the mouse's movements even if a mouse button is not pressed
    setCursor(Qt::BlankCursor); // Make the cursor invisible
}

MyGL::~MyGL() {
    makeCurrent();
    glDeleteVertexArrays(1, &vao);
    m_blockTexture.destroy();
    m_playerTexture.destroy();
    m_playerModel.destroyVBOdata();
    m_frameBuffer.destroy();
    m_shadowMap.destroy();
}


void MyGL::moveMouseToCenter() {
    QPoint center = this->mapToGlobal(QPoint(width() / 2, height() / 2));
    QCursor::setPos(center);
    // With fractional display scaling the cursor can land a pixel away from
    // where we asked, so measure the next movement from where it really is.
    QPoint actual = QCursor::pos();
    bool landed = (actual - center).manhattanLength() <= 2;
    m_lastCursorPos = landed ? actual : center;
}

void MyGL::initializeGL()
{
    // Create an OpenGL context using Qt's QOpenGLFunctions_3_2_Core class
    // If you were programming in a non-Qt context you might use GLEW (GL Extension Wrangler)instead
    initializeOpenGLFunctions();
    // Print out some information about the current OpenGL context
    debugContextVersion();

    // Set a few settings/modes in OpenGL rendering
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    // Blend each fragment with what's already drawn using its alpha, so
    // WATER (whose texture alpha is < 1) is see-through
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    // Set the color with which the screen is filled at the start of each
    // render call. The sky shader then covers the whole screen.
    glClearColor(0.f, 0.f, 0.f, 1);

    printGLErrorLog();

    // Create a Vertex Attribute Object
    glGenVertexArrays(1, &vao);


    m_quad.createVBOdata();
    m_frameBuffer.create();

    // Create shadow map
    m_shadowMap.create();
    // Create and set up the diffuse shader
    m_progLambert.create(":/glsl/lambert.vert.glsl", ":/glsl/lambert.frag.glsl");
    // Create and set up the flat lighting shader
    m_progFlat.create(":/glsl/flat.vert.glsl", ":/glsl/flat.frag.glsl");
    m_progPost.create(":/glsl/post.vert.glsl", ":/glsl/post.frag.glsl");
    m_progShadow.create(":/glsl/shadow.vert.glsl", ":/glsl/shadow.frag.glsl");
    m_progSky.create(":/glsl/sky.vert.glsl", ":/glsl/sky.frag.glsl");
    // Load the block texture atlas and have the lambert shader's sampler
    // read it from texture unit 0
    m_blockTexture.create(":/textures/minecraft_textures_all.png");
    m_progLambert.setTexture("u_Texture", 0);
    m_progLambert.setTexture("u_ShadowMap", SHADOW_TEXTURE_SLOT);

    // The player model also draws with the lambert shader, reading its skin
    // from texture unit 0 (bound just before it is drawn)
    m_playerTexture.create(":/textures/steve_simple.png");
    m_playerModel.createVBOdata();

    // We have to have a VAO bound in OpenGL 3.2 Core. But if we're not
    // using multiple VAOs, we can just bind one once.
    glBindVertexArray(vao);
}


void MyGL::resizeGL(int w, int h) {
    //This code sets the concatenated view and perspective projection matrices used for
    //our scene's camera view.
    m_player.setCameraWidthHeight(static_cast<unsigned int>(w), static_cast<unsigned int>(h));
    glm::mat4 viewproj = m_player.mcr_camera.getViewProj();

    // Upload the view-projection matrix to our shaders (i.e. onto the graphics card)

    m_progLambert.setUnifMat4("u_ViewProj", viewproj);
    m_progFlat.setUnifMat4("u_ViewProj", viewproj);

    m_frameBuffer.resize(w * devicePixelRatio(), h * devicePixelRatio(), 1);
    m_frameBuffer.destroy();
    m_frameBuffer.create();

    printGLErrorLog();
}


// View-projection of the sun's camera for the shadow pass: an orthographic box
// around the player, moved in whole-texel steps so shadows don't shimmer
glm::mat4 MyGL::computeLightViewProj() const
{
    // Size of one shadow map texel in world units (blocks)
    const float TEXEL_WIDTH = SHADOW_HALF_EXTENT * 2 / SHADOW_MAP_SIZE;

    // Toward the sun by day, the moon by night, updated in small steps in paintGL
    const glm::vec3 lightDir = m_shadowLightDir;

    // lookAt flips when the light is straight overhead, so pick another up then
    glm::vec3 upLight(0, 1, 0);
    if(abs(glm::dot(lightDir, upLight)) > 0.99)
    {
        upLight = glm::vec3(0, 0, 1);
    }

    // The sun's axes only (eye at the origin): x/y here are left/right, up/down in the shadow map
    glm::mat4 viewLight = glm::lookAt({0,0,0}, -lightDir, upLight);
    glm::vec4 lightSpacePlayerPos = viewLight * glm::vec4(m_player.mcr_position, 1);
    // Snap x/y to whole texels so the shadow map grid stays fixed in the world.
    // Without this the grid slides with the player and shadow edges shimmer.
    lightSpacePlayerPos.x = glm::floor(lightSpacePlayerPos.x/ TEXEL_WIDTH) * TEXEL_WIDTH;
    lightSpacePlayerPos.y = glm::floor(lightSpacePlayerPos.y/ TEXEL_WIDTH) * TEXEL_WIDTH;

    // Back to world space: the snapped box center
    lightSpacePlayerPos = glm::inverse(viewLight) * lightSpacePlayerPos;

    glm::vec3 eyeDir = glm::vec3(lightSpacePlayerPos) + lightDir * SHADOW_DISTANCE;
    glm::mat4 view = glm::lookAt(eyeDir, glm::vec3(lightSpacePlayerPos), upLight);
    glm::mat4 proj{glm::ortho(-SHADOW_HALF_EXTENT, SHADOW_HALF_EXTENT, -SHADOW_HALF_EXTENT, SHADOW_HALF_EXTENT, SHADOW_NEAR, SHADOW_FAR)};
    return proj * view;
}

void MyGL::renderShadowPass()
{
    m_shadowMap.bindFrameBuffer();
    glClear(GL_DEPTH_BUFFER_BIT);
    m_progShadow.setUnifMat4("u_LightViewProj", m_lightViewProj);
    m_progShadow.setUnifMat4("u_Model", glm::mat4(1.f));
    glm::ivec2 zone = zoneOriginAt(m_player.mcr_position);
    m_terrain.draw(zone.x - DRAW_RADIUS_ZONES * ZONE_WIDTH, zone.x + (DRAW_RADIUS_ZONES + 1) * ZONE_WIDTH,
                   zone.y - DRAW_RADIUS_ZONES * ZONE_WIDTH, zone.y + (DRAW_RADIUS_ZONES + 1) * ZONE_WIDTH,
                   &m_progShadow, false);

}
// MyGL's constructor links tick() to a timer that fires 60 times per second.
// We're treating MyGL as our game engine class, so we're going to perform
// all per-frame actions here, such as performing physics updates on all
// entities in the scene.
void MyGL::tick() {
    // Elapsed time since the last tick, in seconds
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    float dT = (now - m_lastTickMs) / 1000.f;
    m_lastTickMs = now;
    m_time += dT;
    m_dayCycle.update(m_time);

    m_terrain.expandTerrain(m_player.mcr_position);

    // Worker threads fill in the spawn chunks, so hold the player still until
    // the ground exists, then place them on top of it.
    if (!m_spawned) {
        m_spawned = m_player.snapToGround(m_terrain);
    }
    if (m_spawned) {
        m_player.tick(dT, m_inputs);
    }
    // Advanced even in first person, so switching views shows the right pose
    m_playerModel.updateAnimation(dT, m_player.horizontalSpeed());
    update(); // Calls paintGL() as part of a larger QOpenGLWidget pipeline
    sendPlayerDataToGUI(); // Updates the info in the secondary window displaying player data

}

void MyGL::sendPlayerDataToGUI() const {
    emit sig_sendPlayerPos(m_player.posAsQString());
    emit sig_sendPlayerVel(m_player.velAsQString());
    emit sig_sendPlayerAcc(m_player.accAsQString());
    emit sig_sendPlayerLook(m_player.lookAsQString());
    glm::vec2 pPos(m_player.mcr_position.x, m_player.mcr_position.z);
    glm::ivec2 chunk(16 * glm::ivec2(glm::floor(pPos / 16.f)));
    glm::ivec2 zone(64 * glm::ivec2(glm::floor(pPos / 64.f)));
    emit sig_sendPlayerChunk(QString::fromStdString("( " + std::to_string(chunk.x) + ", " + std::to_string(chunk.y) + " )"));
    emit sig_sendPlayerTerrainZone(QString::fromStdString("( " + std::to_string(zone.x) + ", " + std::to_string(zone.y) + " )"));
}

// This function is called whenever update() is called.
// MyGL's constructor links update() to a timer that fires 60 times per second,
// so paintGL() called at a rate of 60 frames per second.
void MyGL::paintGL() {
    glm::vec3 lightDir = glm::normalize(m_dayCycle.state().lightDir);
    if (glm::dot(lightDir, m_shadowLightDir) < SHADOW_DIR_STEP_COS) {
        m_shadowLightDir = lightDir;
    }
    m_lightViewProj = computeLightViewProj();
    renderShadowPass();
    m_frameBuffer.bindFrameBuffer();
    glViewport(0, 0, width() * devicePixelRatio(), height() * devicePixelRatio());
    // Clear the screen so that we only see newly drawn images
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Done per frame rather than per tick: mouse-look rotates the camera
    // between ticks, and the wall check depends on the look direction.
    if (m_player.mcr_camera.isThirdPerson()) {
        m_player.updateThirdPersonCamera();
    }
    glm::mat4 viewproj = m_player.mcr_camera.getViewProj();
    m_progLambert.setUnifMat4("u_ViewProj", viewproj);
    m_progFlat.setUnifMat4("u_ViewProj", viewproj);

    renderSky(viewproj);
    renderTerrain();
    // First person draws exactly as before; the model only appears in
    // third person, sharing the terrain's view-projection and depth buffer
    // Skipped when a wall has pushed the view back to the eye, or the camera
    // would be inside the model's head
    if (m_player.mcr_camera.usesThirdPersonView()) {
        renderPlayerModel();
    }

    glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    m_frameBuffer.bindToTextureSlot(1);
    m_progPost.setTexture("u_RenderedTexture", m_frameBuffer.getTextureSlot());

    BlockType cameraBlock = m_player.blockAtCamera();
    glm::vec3 tint(1.f);
    if (cameraBlock == WATER) {
        tint = WATER_TINT;
    } else if (cameraBlock == LAVA) {
        tint = LAVA_TINT;
    }
    m_progPost.setUnifVec3("u_Tint", tint);
    m_progPost.draw(m_quad);
}

// Renders the 3 x 3 terrain generation zones surrounding the player
void MyGL::renderTerrain() {
    const glm::mat4 identity(1.f);
    m_progLambert.setUnifMat4("u_Model", identity);
    m_progLambert.setUnifMat4("u_ModelInvTr", identity);
    m_progLambert.setTime(m_time);
    // Light and sky colors for the current time of day
    const SkyState &sky = m_dayCycle.state();
    m_progLambert.setUnifVec3("u_LightDir", sky.lightDir);
    m_progLambert.setUnifVec3("u_LightColor", sky.lightColor);
    m_progLambert.setUnifVec3("u_AmbientColor", sky.ambientColor);
    m_progLambert.setUnifVec3("u_SunDir", sky.sunDir);
    m_progLambert.setUnifVec3("u_ZenithColor", sky.zenithColor);
    m_progLambert.setUnifVec3("u_HorizonColor", sky.horizonColor);
    m_progLambert.setUnifVec3("u_GlowColor", sky.glowColor);
    m_progLambert.setUnifFloat("u_GlowStrength", sky.glowStrength);
    m_progLambert.setUnifMat4("u_LightViewProj", m_lightViewProj);
    // Where the scene is viewed from (3rd person camera when active).
    // Used by the water's Blinn-Phong highlight and the distance fog.
    m_progLambert.setUnifVec3("u_CamPos", m_player.mcr_camera.viewPos());
    m_progLambert.setUnifFloat("u_FogStart", FOG_START);
    m_progLambert.setUnifFloat("u_FogEnd", FOG_END);
    m_progLambert.setUnifInt("u_ShowAODebug", m_showAODebug ? 1 : 0);
    m_progLambert.setUnifVec3("u_CaveFogColor", CAVE_FOG_COLOR);
    m_shadowMap.bindToTextureSlot(SHADOW_TEXTURE_SLOT);
    m_blockTexture.bind(0);

    glm::ivec2 zone = zoneOriginAt(m_player.mcr_position);
    m_terrain.draw(zone.x - DRAW_RADIUS_ZONES * ZONE_WIDTH, zone.x + (DRAW_RADIUS_ZONES + 1) * ZONE_WIDTH,
                   zone.y - DRAW_RADIUS_ZONES * ZONE_WIDTH, zone.y + (DRAW_RADIUS_ZONES + 1) * ZONE_WIDTH,
                   &m_progLambert, true);
}


void MyGL::renderSky(const glm::mat4 &viewproj) {
    const SkyState &sky = m_dayCycle.state();
    // The sky shader un-projects each pixel back into a world-space ray
    m_progSky.setUnifMat4("u_ViewProjInv", glm::inverse(viewproj));
    m_progSky.setUnifVec3("u_SunDir", sky.sunDir);
    m_progSky.setUnifVec3("u_ZenithColor", sky.zenithColor);
    m_progSky.setUnifVec3("u_HorizonColor", sky.horizonColor);
    m_progSky.setUnifVec3("u_GlowColor", sky.glowColor);
    m_progSky.setUnifFloat("u_GlowStrength", sky.glowStrength);
    m_progSky.setUnifFloat("u_NightAmount", sky.nightAmount);

    // Background: no depth test and no depth writes, so the terrain drawn
    // afterwards always covers it
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    m_progSky.draw(m_quad);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void MyGL::renderPlayerModel() {
    // Swap the skin into unit 0; renderTerrain rebinds the block atlas there
    // at the start of the next frame
    m_playerTexture.bind(0);
    m_playerModel.draw(m_progLambert, m_player.mcr_position, m_player.getForward());
}

void MyGL::loadHeightMap(const QString &path) {
    HeightMap map;
    if (!map.load(path)) {
        return;
    }
    glm::ivec3 center(glm::floor(m_player.mcr_position));
    m_terrain.applyHeightMap(center.x - map.width / 2, center.z - map.depth / 2,
                             map.width, map.depth, map.heights, map.types);
    // Put the player back on top of the new ground
    m_spawned = false;
}

void MyGL::keyPressEvent(QKeyEvent *e) {
    float amount = 2.0f;
    if(e->modifiers() & Qt::ShiftModifier){
        amount = 10.0f;
    }
    // http://doc.qt.io/qt-5/qt.html#Key-enum
    // This could all be much more efficient if a switch
    // statement were used, but I really dislike their
    // syntax so I chose to be lazy and use a long
    // chain of if statements instead
    if (e->key() == Qt::Key_Escape) {
        QApplication::quit();
    } else if (e->key() == Qt::Key_Right) {
        m_player.rotateOnUpGlobal(-amount);
    } else if (e->key() == Qt::Key_Left) {
        m_player.rotateOnUpGlobal(amount);
    } else if (e->key() == Qt::Key_Up) {
        m_player.rotateOnRightLocal(-amount);
    } else if (e->key() == Qt::Key_Down) {
        m_player.rotateOnRightLocal(amount);
    } else if (e->key() == Qt::Key_W) {
        m_inputs.wPressed = true;
    } else if (e->key() == Qt::Key_S) {
        m_inputs.sPressed = true;
    } else if (e->key() == Qt::Key_D) {
        m_inputs.dPressed = true;
    } else if (e->key() == Qt::Key_A) {
        m_inputs.aPressed = true;
    } else if (e->key() == Qt::Key_Space) {
        m_inputs.spacePressed = true;
    } else if (e->key() == Qt::Key_Q) {
        m_inputs.qPressed = true;
    } else if (e->key() == Qt::Key_E) {
        m_inputs.ePressed = true;
    } else if (e->key() == Qt::Key_F && !e->isAutoRepeat()) {
        // Only toggle once per physical press, not on key-repeat
        m_player.toggleFlightMode();
    } else if (e->key() == Qt::Key_T && !e->isAutoRepeat()) {
        m_player.toggleThirdPerson();
    } else if (e->key() == Qt::Key_O && !e->isAutoRepeat()) {
        m_showAODebug = !m_showAODebug;
    }
}

void MyGL::keyReleaseEvent(QKeyEvent *e) {
    // Holding a key generates repeated press/release pairs; ignore the
    // synthetic releases so the key stays "held" until actually let go.
    if (e->isAutoRepeat()) {
        return;
    }
    if (e->key() == Qt::Key_W) {
        m_inputs.wPressed = false;
    } else if (e->key() == Qt::Key_S) {
        m_inputs.sPressed = false;
    } else if (e->key() == Qt::Key_D) {
        m_inputs.dPressed = false;
    } else if (e->key() == Qt::Key_A) {
        m_inputs.aPressed = false;
    } else if (e->key() == Qt::Key_Space) {
        m_inputs.spacePressed = false;
    } else if (e->key() == Qt::Key_Q) {
        m_inputs.qPressed = false;
    } else if (e->key() == Qt::Key_E) {
        m_inputs.ePressed = false;
    }
}

void MyGL::focusInEvent(QFocusEvent *e) {
    OpenGLContext::focusInEvent(e);
    m_mouseCaptured = false;
}

void MyGL::mouseMoveEvent(QMouseEvent *) {
    // Only capture the mouse while the game window has focus (click it to
    // focus), so the cursor isn't trapped when using other windows.
    if (!hasFocus()) {
        return;
    }
    const float SENSITIVITY = 0.1f; // degrees per pixel

    // The cursor can be anywhere when the window gains focus, so the first
    // move only re-centers it instead of swinging the view.
    if (!m_mouseCaptured) {
        moveMouseToCenter();
        m_mouseCaptured = true;
        return;
    }

    // How far the cursor moved since we last re-centered it. Uses the cursor's
    // current position rather than the event's: moves queued up before the
    // re-centering would otherwise each be counted again.
    QPoint moved = QCursor::pos() - m_lastCursorPos;
    float dx = static_cast<float>(moved.x());
    float dy = static_cast<float>(moved.y());
    if (dx == 0.f && dy == 0.f) {
        return; // The event generated by our own re-centering
    }

    // Moving right turns right (negative yaw); moving up (dy < 0) looks up
    m_player.rotateCamera(-dx * SENSITIVITY, -dy * SENSITIVITY);

    moveMouseToCenter();
}

void MyGL::mousePressEvent(QMouseEvent *e) {
    if (!m_spawned) {
        return; // Workers may still be writing the blocks around the player
    }
    if (e->button() == Qt::LeftButton) {
        // Right-click then places the type just removed
        BlockType removed;
        if (m_player.removeBlockInView(m_terrain, &removed)) {
            m_placeBlockType = removed;
        }
        // Swing on every click, like Minecraft, even if nothing was in reach
        m_playerModel.startArmSwing();
    } else if (e->button() == Qt::RightButton) {
        m_player.placeBlockInView(m_terrain, m_placeBlockType);
        m_playerModel.startArmSwing();
    }
}
