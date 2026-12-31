#include "texture.h"
#include <QTransform>
#include <iostream>

Texture::Texture(OpenGLContext *context)
    : mp_context(context), m_textureHandle(0), m_isCreated(false)
{}

Texture::~Texture() {
    // GL objects are freed through destroy(), which needs a current context
}

bool Texture::create(const char *imagePath) {
    QImage img(imagePath);
    if (img.isNull()) {
        std::cerr << "Texture: could not load image " << imagePath << std::endl;
        return false;
    }
    // OpenGL puts v = 0 at the bottom of a texture while QImage stores the
    // top row first, so flip it vertically. ARGB32 is laid out as B, G, R, A
    // bytes on little-endian machines, which matches GL_BGRA below.
    img = img.convertToFormat(QImage::Format_ARGB32)
             .transformed(QTransform().scale(1, -1));

    destroy();
    mp_context->glGenTextures(1, &m_textureHandle);
    mp_context->glBindTexture(GL_TEXTURE_2D, m_textureHandle);

    // Nearest-neighbor filtering keeps the pixel-art look and stops a face
    // from blending in texels of the neighboring atlas squares.
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    mp_context->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    mp_context->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, img.width(), img.height(), 0,
                             GL_BGRA, GL_UNSIGNED_BYTE, img.constBits());
    mp_context->printGLErrorLog();
    m_isCreated = true;
    return true;
}

void Texture::bind(int slot) {
    mp_context->glActiveTexture(GL_TEXTURE0 + slot);
    mp_context->glBindTexture(GL_TEXTURE_2D, m_textureHandle);
}

void Texture::destroy() {
    if (m_isCreated) {
        mp_context->glDeleteTextures(1, &m_textureHandle);
        m_isCreated = false;
    }
}
