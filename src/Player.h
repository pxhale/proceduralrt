#pragma once

#include <glm/glm.hpp>
#include "Scene.h"

class Player {
public:
    Player();

    void spawn(const glm::vec3& pos, float yaw);
    void update(float dt, const Level& level, const uint8_t* keys);
    void addMouseMotion(float dx, float dy);

    glm::vec3 position() const { return m_pos; }
    glm::vec3 velocity() const { return m_vel; }
    bool onGround() const { return m_onGround; }
    glm::vec3 eyePosition() const { return m_pos + glm::vec3(0, m_eyeHeight, 0); }
    float yaw() const { return m_yaw; }
    float pitch() const { return m_pitch; }
    bool flashlightOn() const { return m_flashlightOn; }
    void toggleFlashlight() { m_flashlightOn = !m_flashlightOn; }

    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::vec3 up() const { return glm::vec3(0, 1, 0); }

private:
    void collideAndSlide(const Level& level);

    glm::vec3 m_pos{0.0f};
    glm::vec3 m_vel{0.0f};
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;

    float m_speed = 8.0f;
    float m_jumpSpeed = 7.0f;
    float m_gravity = 25.0f;
    float m_eyeHeight = 1.6f;
    float m_height = 1.7f;
    float m_radius = 0.35f;
    bool m_onGround = false;
    bool m_flashlightOn = true;

    float m_mouseSensitivity = 0.002f;
};
