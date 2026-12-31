#pragma once
#include "openglcontext.h"
#include "glm_includes.h"
#include <iostream>
// The shadow texture map rendered from the light source
// Provide for lambert to check the shadow for certain fragment
class ShadowMap {
private:
    OpenGLContext *mp_context;
    GLuint m_frameBuffer;
    GLuint m_depthTexture;

    unsigned int m_size;
    bool m_created;

    unsigned int m_textureSlot;

public:

    ShadowMap(OpenGLContext *context, unsigned int size);

    // Initialize all GPU-side data required
    void create();
    // Deallocate all GPU-side data
    void destroy();
    void bindFrameBuffer();
    // Associate our output texture with the indicated texture slot
    void bindToTextureSlot(unsigned int slot);
    unsigned int getTextureSlot() const;
};