#include "shadowmap.h"

static const GLfloat BORDER_COLOR[4]{1,1,1,1};


ShadowMap::ShadowMap(OpenGLContext *context, unsigned int size) :
    mp_context(context),
    m_frameBuffer(0),
    m_depthTexture(0),
    m_size(size),
    m_created(false),
    m_textureSlot(0)
{

}

void ShadowMap::create()
{
    // Initialize the frame buffers and depth texture
    mp_context->glGenFramebuffers(1, &m_frameBuffer);
    mp_context->glGenTextures(1, &m_depthTexture);

    mp_context->glBindFramebuffer(GL_FRAMEBUFFER, m_frameBuffer);
    // Bind our depth texture so that all functions that deal with textures will interact with this one
    mp_context->glBindTexture(GL_TEXTURE_2D, m_depthTexture);
    mp_context->glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, m_size, m_size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);

    // Pick the nearest value instead of lerp cause its depth
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    // Clamp the depth at the border of our texture to 1 so that outside of shadowmap won't treat as shadow
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);

    mp_context->glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, BORDER_COLOR);

    // Set m_depthTexture as the depth output of our frame buffer
    mp_context->glFramebufferTexture(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, m_depthTexture, 0);


    // FBO only store depth instead of color
    GLenum drawBuffers[1] = {GL_NONE};
    mp_context->glDrawBuffers(1, drawBuffers); // "1" is the size of drawBuffers
    mp_context->glReadBuffer(GL_NONE);
    m_created = true;
    if(mp_context->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        m_created = false;
        std::cout << "Frame buffer did not initialize correctly..." << std::endl;
        mp_context->printGLErrorLog();
    }

   mp_context->glBindFramebuffer(GL_FRAMEBUFFER, mp_context->defaultFramebufferObject());
}

void ShadowMap::destroy()
{
    if(m_created) {
        m_created = false;
        mp_context->glDeleteFramebuffers(1, &m_frameBuffer);
        mp_context->glDeleteTextures(1, &m_depthTexture);
    }
}

void ShadowMap::bindFrameBuffer()
{
    mp_context->glBindFramebuffer(GL_FRAMEBUFFER, m_frameBuffer);
    mp_context->glViewport(0, 0, m_size, m_size);
}

void ShadowMap::bindToTextureSlot(unsigned int slot)
{
    m_textureSlot = slot;
    mp_context->glActiveTexture(GL_TEXTURE0 + slot);
    mp_context->glBindTexture(GL_TEXTURE_2D, m_depthTexture);
}

unsigned int ShadowMap::getTextureSlot() const
{
    return m_textureSlot;
}

