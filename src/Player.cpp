#include "Player.h"
#include <SDL2/SDL.h>
#include <algorithm>
#include <cmath>

Player::Player() = default;

void Player::spawn(const glm::vec3& pos, float yaw) {
    m_pos = pos;
    m_yaw = yaw;
    m_pitch = 0.0f;
    m_vel = glm::vec3(0.0f);
    m_onGround = false;
}

void Player::addMouseMotion(float dx, float dy) {
    m_yaw += dx * m_mouseSensitivity;
    m_pitch -= dy * m_mouseSensitivity;
    m_pitch = std::clamp(m_pitch, -glm::radians(89.0f), glm::radians(89.0f));
}

glm::vec3 Player::forward() const {
    return glm::vec3(
        std::sin(m_yaw) * std::cos(m_pitch),
        std::sin(m_pitch),
        std::cos(m_yaw) * std::cos(m_pitch)
    );
}

glm::vec3 Player::right() const {
    return glm::vec3(
        std::cos(m_yaw),
        0.0f,
        -std::sin(m_yaw)
    );
}

void Player::update(float dt, const Level& level, const uint8_t* keys) {
    dt = std::min(dt, 0.05f);

    glm::vec3 moveDir(0.0f);
    if (keys[SDL_SCANCODE_W]) moveDir.z += 1.0f;
    if (keys[SDL_SCANCODE_S]) moveDir.z -= 1.0f;
    if (keys[SDL_SCANCODE_A]) moveDir.x -= 1.0f;
    if (keys[SDL_SCANCODE_D]) moveDir.x += 1.0f;

    if (glm::length(moveDir) > 0.0f) {
        moveDir = glm::normalize(moveDir);
    }

    glm::vec3 fwd = glm::vec3(
        std::sin(m_yaw), 0.0f, std::cos(m_yaw)
    );
    glm::vec3 rgt = glm::vec3(
        std::cos(m_yaw), 0.0f, -std::sin(m_yaw)
    );

    glm::vec3 wishDir = fwd * moveDir.z + rgt * moveDir.x;
    if (glm::length(wishDir) > 0.0f) {
        wishDir = glm::normalize(wishDir);
        m_vel.x = wishDir.x * m_speed;
        m_vel.z = wishDir.z * m_speed;
    } else {
        m_vel.x = 0.0f;
        m_vel.z = 0.0f;
    }

    if (m_onGround && keys[SDL_SCANCODE_SPACE]) {
        m_vel.y = m_jumpSpeed;
        m_onGround = false;
    }

    if (!m_onGround) {
        m_vel.y -= m_gravity * dt;
    }

    m_pos += m_vel * dt;

    collideAndSlide(level);
}

void Player::collideAndSlide(const Level& level) {
    // Floor collision
    if (m_pos.y < level.floorY) {
        m_pos.y = level.floorY;
        m_vel.y = 0.0f;
        m_onGround = true;
    }

    // Ceiling collision
    if (m_pos.y + m_height > level.ceilingY) {
        m_pos.y = level.ceilingY - m_height;
        if (m_vel.y > 0.0f) m_vel.y = 0.0f;
    }

    // Wall collision - X bounds
    if (m_pos.x - m_radius < level.boundsMinX) {
        m_pos.x = level.boundsMinX + m_radius;
        if (m_vel.x < 0.0f) m_vel.x = 0.0f;
    }
    if (m_pos.x + m_radius > level.boundsMaxX) {
        m_pos.x = level.boundsMaxX - m_radius;
        if (m_vel.x > 0.0f) m_vel.x = 0.0f;
    }

    // Wall collision - Z bounds
    if (m_pos.z - m_radius < level.boundsMinZ) {
        m_pos.z = level.boundsMinZ + m_radius;
        if (m_vel.z < 0.0f) m_vel.z = 0.0f;
    }
    if (m_pos.z + m_radius > level.boundsMaxZ) {
        m_pos.z = level.boundsMaxZ - m_radius;
        if (m_vel.z > 0.0f) m_vel.z = 0.0f;
    }

    // Solid objects collision (pillars, crates)
    for (const auto& surf : level.surfaces) {
        if (surf.materialId != 3 && surf.materialId != 4) continue;

        glm::vec3 n = surf.normal;
        float e1l = glm::length(surf.edge1);
        float e2l = glm::length(surf.edge2);
        if (e1l < 0.001f || e2l < 0.001f) continue;
        glm::vec3 e1n = surf.edge1 / e1l;
        glm::vec3 e2n = surf.edge2 / e2l;

        glm::vec3 toPlayer = m_pos - surf.position;
        float dist = glm::dot(toPlayer, n);

        if (dist < -m_radius || dist > m_radius + 0.3f) continue;

        glm::vec3 proj = toPlayer - n * dist;
        float u = glm::dot(proj, e1n);
        float v = glm::dot(proj, e2n);

        float margin = m_radius + 0.05f;
        if (u >= -margin && u <= e1l + margin &&
            v >= -margin && v <= e2l + margin) {
            if (dist < m_radius) {
                m_pos += n * (m_radius - dist);
                float velAlong = glm::dot(m_vel, n);
                if (velAlong < 0.0f) {
                    m_vel -= n * velAlong;
                }
            }
        }
    }
}
