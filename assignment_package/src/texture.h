#pragma once
#include "openglcontext.h"
#include <QImage>

// An image loaded into GPU memory as an OpenGL 2D texture.
// Usage: create() once the GL context exists, then bind() to a texture
// slot before drawing; a sampler2D uniform set to that slot reads from it.
class Texture {
private:
    OpenGLContext *mp_context;
    GLuint m_textureHandle;
    bool m_isCreated;

public:
    Texture(OpenGLContext *context);
    ~Texture();

    // Reads the image at imagePath (e.g. a ":/..." Qt resource path) and
    // uploads it to the GPU. Returns false if the image could not be read.
    bool create(const char *imagePath);
    // Makes this texture the one read from texture unit `slot`
    void bind(int slot);
    void destroy();
};
