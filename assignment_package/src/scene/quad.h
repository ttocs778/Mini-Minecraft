#pragma once
#include "drawable.h"

class Quad : public Drawable
{
public:
    Quad(OpenGLContext* context) : Drawable(context){}
    void createVBOdata() override;
};
