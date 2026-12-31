#include "camera.h"
#include "glm_includes.h"

Camera::Camera(glm::vec3 pos)
    : Camera(400, 400, pos)
{}

Camera::Camera(unsigned int w, unsigned int h, glm::vec3 pos)
    : Entity(pos), m_fovy(45), m_width(w), m_height(h),
      m_near_clip(0.1f), m_far_clip(1000.f), m_aspect(w / static_cast<float>(h)),
      m_thirdPerson(false), m_thirdPersonDist(THIRD_PERSON_MAX_DIST), m_thirdPersonPos(pos)
{}

Camera::Camera(const Camera &c)
    : Entity(c),
      m_fovy(c.m_fovy),
      m_width(c.m_width),
      m_height(c.m_height),
      m_near_clip(c.m_near_clip),
      m_far_clip(c.m_far_clip),
      m_aspect(c.m_aspect),
      m_thirdPerson(c.m_thirdPerson),
      m_thirdPersonDist(c.m_thirdPersonDist),
      m_thirdPersonPos(c.m_thirdPersonPos)
{}


void Camera::setWidthHeight(unsigned int w, unsigned int h) {
    m_width = w;
    m_height = h;
    m_aspect = w / static_cast<float>(h);
}


void Camera::tick(float dT, InputBundle &input) {
    // Do nothing
}

void Camera::toggleThirdPerson() {
    m_thirdPerson = !m_thirdPerson;
}

void Camera::setThirdPersonDist(float d) {
    m_thirdPersonDist = d;
}

bool Camera::isThirdPerson() const {
    return m_thirdPerson;
}

bool Camera::usesThirdPersonView() const {
    return m_thirdPerson && m_thirdPersonDist >= THIRD_PERSON_MIN_DIST;
}

glm::vec3 Camera::viewPos() const {
    return usesThirdPersonView() ? m_thirdPersonPos : m_position;
}

const glm::vec3& Camera::thirdPersonPos() const {
    return m_thirdPersonPos;
}

glm::mat4 Camera::getViewProj() const {
    glm::mat4 proj = glm::perspective(glm::radians(m_fovy), m_aspect, m_near_clip, m_far_clip);
    // Third person: back the camera up along the look direction, still facing
    // where the player faces.
    m_thirdPersonPos = m_position - m_forward * m_thirdPersonDist;
    // Not enough room behind the player (backed against a wall): view from
    // the eye instead, as in first person
    if (usesThirdPersonView()) {
        return proj * glm::lookAt(m_thirdPersonPos, m_thirdPersonPos + m_forward, m_up);
    }
    return proj * glm::lookAt(m_position, m_position + m_forward, m_up);
}
