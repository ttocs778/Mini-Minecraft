#ifndef MYGL_H
#define MYGL_H

#include "openglcontext.h"
#include "shaderprogram.h"
#include "scene/camera.h"
#include "scene/terrain.h"
#include "scene/player.h"
#include "scene/playermodel.h"
#include "texture.h"
#include "framebuffer.h"
#include "scene/quad.h"
#include "shadowmap.h"
#include "scene/daycycle.h"
#include "scene/heightmap.h"
#include <QOpenGLVertexArrayObject>
#include <QOpenGLShaderProgram>
#include <smartpointerhelp.h>


class MyGL : public OpenGLContext
{
    Q_OBJECT
private:
    ShaderProgram m_progLambert;// A shader program that uses lambertian reflection
    ShaderProgram m_progFlat;// A shader program that uses "flat" reflection (no shadowing at all)
    ShaderProgram m_progPost;
    ShaderProgram m_progShadow;
    ShaderProgram m_progSky; // Procedural sky, raycast per pixel on a fullscreen quad
    GLuint vao; // A handle for our vertex array object. This will store the VBOs created in our geometry classes.
                // Don't worry too much about this. Just know it is necessary in order to render geometry.

    Terrain m_terrain; // All of the Chunks that currently comprise the world.
    Player m_player; // The entity controlled by the user. Contains a camera to display what it sees as well.
    InputBundle m_inputs; // A collection of variables to be updated in keyPressEvent, mouseMoveEvent, mousePressEvent, etc.

    Texture m_blockTexture; // The block texture atlas, read by lambert.frag.glsl's u_Texture
    Texture m_playerTexture; // The player's skin (classic 64 x 32 layout)
    PlayerModel m_playerModel; // Drawn only in third person mode
    FrameBuffer m_frameBuffer;

    // create shadowmap member variable
    ShadowMap m_shadowMap;
    Quad m_quad;
    float m_time; // Seconds since the game started; sent to shaders as u_Time
    DayCycle m_dayCycle; // Time of day: sun position, sky colors, terrain light
    BlockType m_placeBlockType; // Block placed by right-click: the type last removed (STONE until then)
    bool m_mouseCaptured; // False until the first mouse move after gaining focus has re-centered the cursor
    QPoint m_lastCursorPos; // Where the cursor rested after it was last re-centered, in screen coordinates
    bool m_spawned; // False until the player has been placed on the generated ground
    bool m_showAODebug = false; // Press O: draw only the AO values, as grayscale

    QTimer m_timer; // Timer linked to tick(). Fires approximately 60 times per second.
    qint64 m_lastTickMs; // Timestamp (ms since epoch) of the previous tick(), used to compute dT.


    glm::mat4 m_lightViewProj;
    glm::vec3 m_shadowLightDir = glm::vec3(0.f); // Light direction the shadow camera uses; follows the day cycle in small steps
    void moveMouseToCenter(); // Forces the mouse position to the screen's center. You should call this
                              // from within a mouse move event after reading the mouse movement so that
                              // your mouse stays within the screen bounds and is always read.

    void sendPlayerDataToGUI() const;


public:
    explicit MyGL(QWidget *parent = nullptr);
    ~MyGL();

    // Called once when MyGL is initialized.
    // Once this is called, all OpenGL function
    // invocations are valid (before this, they
    // will cause segfaults)
    void initializeGL() override;
    // Called whenever MyGL is resized.
    void resizeGL(int w, int h) override;
    // Called whenever MyGL::update() is called.
    // In the base code, update() is called from tick().
    void paintGL() override;

    // Called from paintGL().
    // Calls Terrain::draw().
    void renderTerrain();
    // Draws the player's model at its position (third person only)
    void renderPlayerModel();
    // Draws the procedural sky behind everything. viewproj: the camera's.
    void renderSky(const glm::mat4 &viewproj);

    // As functrion name
    glm::mat4 computeLightViewProj() const;

    // input shadowmap
    void renderShadowPass();

    // Reshapes the terrain around the player from an image file: each pixel
    // is one column, grey value = height, color = block type
    void loadHeightMap(const QString &path);
protected:
    // Automatically invoked when the user
    // presses a key on the keyboard
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    // Automatically invoked when the user
    // moves the mouse
    void mouseMoveEvent(QMouseEvent *e) override;
    // Restarts mouse capture, so that clicking back in doesn't jerk the view
    void focusInEvent(QFocusEvent *e) override;
    // Automatically invoked when the user
    // presses a mouse button
    void mousePressEvent(QMouseEvent *e) override;

private slots:
    void tick(); // Slot that gets called ~60 times per second by m_timer firing.

signals:
    void sig_sendPlayerPos(QString) const;
    void sig_sendPlayerVel(QString) const;
    void sig_sendPlayerAcc(QString) const;
    void sig_sendPlayerLook(QString) const;
    void sig_sendPlayerChunk(QString) const;
    void sig_sendPlayerTerrainZone(QString) const;
};


#endif // MYGL_H
