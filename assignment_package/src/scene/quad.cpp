#include "quad.h"

void Quad::createVBOdata()
{
    GLuint idx[6] = {0, 1, 2, 0, 2, 3};
    glm::vec4 pos[4] = {glm::vec4(-1, -1, 0, 1), glm::vec4(1, -1, 0, 1),
                        glm::vec4(1, 1, 0, 1), glm::vec4(-1, 1, 0, 1)};

    indexCounts[INDEX] = 6;

    generateBuffer(INDEX);
    bindBuffer(INDEX);
    mp_context->glBufferData(GL_ELEMENT_ARRAY_BUFFER, 6 * sizeof(GLuint), idx, GL_STATIC_DRAW);
    generateBuffer(POSITION);
    bindBuffer(POSITION);
    mp_context->glBufferData(GL_ARRAY_BUFFER, 4 * sizeof(glm::vec4), pos, GL_STATIC_DRAW);
}
