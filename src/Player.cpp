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

    glm::vec3 fwd = glm::vec3(std::sin(m_yaw), 0.0f, std::cos(m_yaw));
    glm::vec3 rgt = glm::vec3(std::cos(m_yaw), 0.0f, -std::sin(m_yaw));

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

    // Substep the movement so a fast falling jumper cannot tunnel through a
    // thin brush.
    glm::vec3 delta = m_vel * dt;
    int steps = std::max(1, static_cast<int>(std::ceil(glm::length(delta) /
                                                       std::max(0.05f, m_radius * 0.5f))));
    for (int i = 0; i < steps; i++) {
        m_pos += delta / static_cast<float>(steps);
        collideAndSlide(level);
    }
}

void Player::collideAndSlide(const Level& level) {
    // Room shell: the level's outer bounds still define the playable volume.
    m_onGround = false;

    if (m_pos.y <= level.floorY + 0.001f) {
        m_pos.y = level.floorY;
        if (m_vel.y < 0.0f) m_vel.y = 0.0f;
        m_onGround = true;
    }

    if (m_pos.y + m_height > level.ceilingY) {
        m_pos.y = level.ceilingY - m_height;
        if (m_vel.y > 0.0f) m_vel.y = 0.0f;
    }

    if (m_pos.x - m_radius < level.boundsMinX) {
        m_pos.x = level.boundsMinX + m_radius;
        if (m_vel.x < 0.0f) m_vel.x = 0.0f;
    }
    if (m_pos.x + m_radius > level.boundsMaxX) {
        m_pos.x = level.boundsMaxX - m_radius;
        if (m_vel.x > 0.0f) m_vel.x = 0.0f;
    }
    if (m_pos.z - m_radius < level.boundsMinZ) {
        m_pos.z = level.boundsMinZ + m_radius;
        if (m_vel.z < 0.0f) m_vel.z = 0.0f;
    }
    if (m_pos.z + m_radius > level.boundsMaxZ) {
        m_pos.z = level.boundsMaxZ - m_radius;
        if (m_vel.z > 0.0f) m_vel.z = 0.0f;
    }

    // Solid brushes are resolved as expanded AABBs against the player's
    // capsule-ish AABB. The minimum penetration axis is pushed out; four
    // passes let corners settle without jitter.
    const float stepHeight = 0.55f;
    const float skin = 0.001f;

    for (int pass = 0; pass < 4; pass++) {
        bool moved = false;

        for (const SolidBox& box : level.solids) {
            // Ground probe / step-up: if the top of the brush is at or just
            // above the feet and we overlap horizontally, stand on it.
            bool horizontalOverlap =
                m_pos.x + m_radius > box.min.x && m_pos.x - m_radius < box.max.x &&
                m_pos.z + m_radius > box.min.z && m_pos.z - m_radius < box.max.z;
            if (!horizontalOverlap) continue;

            const float brushTop = box.max.y;
            if (m_vel.y <= 0.0f) {
                // Resting on this brush (within a small skin tolerance).
                if (m_pos.y >= brushTop - 0.08f &&
                    m_pos.y <= brushTop + 0.08f) {
                    m_pos.y = brushTop;
                    m_vel.y = 0.0f;
                    m_onGround = true;
                    continue;
                }
                // Step up onto low ledges instead of being blocked by them.
                if (m_pos.y < brushTop && m_pos.y >= brushTop - stepHeight) {
                    m_pos.y = brushTop;
                    m_vel.y = 0.0f;
                    m_onGround = true;
                    moved = true;
                    continue;
                }
            }

            // Expanded player AABB vs brush AABB.
            const glm::vec3 pmin = m_pos + glm::vec3(-m_radius, 0.0f, -m_radius);
            const glm::vec3 pmax = m_pos + glm::vec3(m_radius, m_height, m_radius);
            if (pmax.x <= box.min.x + skin || pmin.x >= box.max.x - skin ||
                pmax.y <= box.min.y + skin || pmin.y >= box.max.y - skin ||
                pmax.z <= box.min.z + skin || pmin.z >= box.max.z - skin) {
                continue;
            }

            const float penPosX = pmax.x - box.min.x;
            const float penNegX = box.max.x - pmin.x;
            const float penPosY = pmax.y - box.min.y;
            const float penNegY = box.max.y - pmin.y;
            const float penPosZ = pmax.z - box.min.z;
            const float penNegZ = box.max.z - pmin.z;

            float best = penPosX;
            int axis = 0;   // 0 +X, 1 -X, 2 +Y, 3 -Y, 4 +Z, 5 -Z
            if (penNegX < best) { best = penNegX; axis = 1; }
            if (penPosY < best) { best = penPosY; axis = 2; }
            if (penNegY < best) { best = penNegY; axis = 3; }
            if (penPosZ < best) { best = penPosZ; axis = 4; }
            if (penNegZ < best) { best = penNegZ; axis = 5; }

            switch (axis) {
                case 0:
                    m_pos.x -= best + skin;
                    if (m_vel.x > 0.0f) m_vel.x = 0.0f;
                    break;
                case 1:
                    m_pos.x += best + skin;
                    if (m_vel.x < 0.0f) m_vel.x = 0.0f;
                    break;
                case 2:
                    m_pos.y -= best + skin;
                    if (m_vel.y > 0.0f) m_vel.y = 0.0f;
                    break;
                case 3:
                    m_pos.y += best + skin;
                    if (m_vel.y < 0.0f) m_vel.y = 0.0f;
                    m_onGround = true;
                    break;
                case 4:
                    m_pos.z -= best + skin;
                    if (m_vel.z > 0.0f) m_vel.z = 0.0f;
                    break;
                default:
                    m_pos.z += best + skin;
                    if (m_vel.z < 0.0f) m_vel.z = 0.0f;
                    break;
            }
            moved = true;
        }

        if (!moved) break;
    }

    // If we are resting exactly on a brush top, keep the grounded flag stable
    // from frame to frame even when gravity is not applied.
    if (!m_onGround) {
        for (const SolidBox& box : level.solids) {
            bool horizontalOverlap =
                m_pos.x + m_radius > box.min.x && m_pos.x - m_radius < box.max.x &&
                m_pos.z + m_radius > box.min.z && m_pos.z - m_radius < box.max.z;
            if (horizontalOverlap &&
                std::abs(m_pos.y - box.max.y) < 0.06f && m_vel.y <= 0.0f) {
                m_pos.y = box.max.y;
                m_onGround = true;
                break;
            }
        }
    }
}
