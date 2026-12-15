#include "app/gameplay.hpp"
#include "engine/log.hpp"
#include "scene/collision.hpp"

#include <algorithm>
#include <cmath>

void Gameplay::init(const Scene& scene) {
    m_count = std::min(scene.pickupCount(), 16);
    for (int i = 0; i < m_count; ++i) {
        const PickupInfo& info = scene.pickupInfo(i);
        m_items[i].position = info.position;
        m_items[i].radius = info.radius;
        m_items[i].id = info.id;
        m_items[i].name = info.name;
        m_items[i].sideQuest = info.sideQuest;
        m_items[i].collected = false;
    }
    logger::info("gameplay: %d artifacts registered (%d mainline)", m_count,
                 std::min(m_count, 4));
}

int Gameplay::collected() const {
    int n = 0;
    for (int i = 0; i < m_count; ++i) {
        if (!m_items[i].sideQuest && m_items[i].collected) ++n;
    }
    return n;
}

float Gameplay::progress() const {
    return m_basketHooked ? 1.0f : (float)collected() / 4.0f;
}

void Gameplay::update(float dt, const Camera& camera, bool interact, bool scan, bool atArgus) {
    m_messageTimer = std::max(0.0f, m_messageTimer - dt);
    if (m_messageTimer <= 0.0f) m_message.clear();

    if (scan && m_scanTimer <= 0.0f) {
        m_scanTimer = 2.0f;
        m_scanContacts = 0;
        for (int i = 0; i < m_count; ++i) {
            if (m_items[i].collected) continue;
            if (glm::length(m_items[i].position - camera.position) < 22.0f) ++m_scanContacts;
        }
        m_message = "SONAR: " + std::to_string(m_scanContacts) + " CONTACTS";
        m_messageTimer = 2.0f;
    }
    m_scanTimer = std::max(0.0f, m_scanTimer - dt);

    if (interact && !m_basketHooked) {
        const glm::vec3 dir = camera.forward();
        const glm::vec3 origin = camera.position;
        int best = -1;
        float bestDist = 1.0e9f;
        bool buriedHit = false;
        for (int i = 0; i < m_count; ++i) {
            if (m_items[i].collected || m_items[i].sideQuest) continue;
            if (m_revealed && !m_revealed(m_items[i].name)) {
                buriedHit = true;
                continue;   // still under the silt: the claw cannot reach it yet
            }
            const glm::vec3 to = m_items[i].position - origin;
            const float dist = glm::length(to);
            if (dist > 1.8f + m_items[i].radius) continue;
            const float aim = glm::dot(to / std::max(dist, 1.0e-4f), dir);
            if (aim < 0.55f) continue;
            glm::vec3 normal;
            const float hit = collision::raycast(origin, to / std::max(dist, 1.0e-4f), dist - m_items[i].radius * 0.5f, &normal);
            if (hit > 0.0f) continue;
            if (dist < bestDist) { bestDist = dist; best = i; }
        }
        if (best >= 0) {
            m_items[best].collected = true;
            m_changed = true;
            m_message = "RECOVERED: " + m_items[best].name + " (" + std::to_string(collected()) + "/4)";
            m_messageTimer = 3.0f;
            logger::info("gameplay: recovered '%s' (%d/4)", m_items[best].name.c_str(), collected());
        } else if (buriedHit) {
            m_message = "BURIED - BLAST THE SILT AWAY (RMB)";
            m_messageTimer = 1.6f;
        } else {
            m_message = "NO ARTIFACT IN REACH";
            m_messageTimer = 1.2f;
        }
    }

    if (atArgus && collected() >= 4 && !m_basketHooked) {
        m_basketHooked = true;
        m_changed = true;
        m_message = "BASKET HOOKED - MISSION COMPLETE";
        m_messageTimer = 8.0f;
        logger::info("gameplay: basket hooked on the ARGONAUT - mainline complete");
    }
}

const char* Gameplay::objective() const {
    if (m_basketHooked) return "MISSION COMPLETE - SAFE TO SURFACE";
    if (collected() >= 4) return "ALL 4 ARTIFACTS RECOVERED - RETURN TO THE ARGONAUT HOOK";
    if (collected() == 0) return "RECOVER THE SHIP'S BELL - GRAND STAIRCASE";
    if (collected() == 1) return "RECOVER THE BOILER NAMEPLATE - BOILER ROOM";
    if (collected() == 2) return "RECOVER THE TELEGRAPH COIL - MARCONI ROOM";
    return "RECOVER THE COMPASS BINNACLE - COMPASS PLATFORM";
}
