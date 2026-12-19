#pragma once
#include "engine/math.hpp"
#include "app/manifest.hpp"
#include "scene/scene.hpp"

#include <functional>
#include <string>

// W4 salvage quest state machine (v2 section 9):
//   mainline: find -> blow the silt away -> grab with the claw (E) -> put in the basket;
//   after all four: hang the basket on the ARGONAUT hook to settle.
// E raycasts 1.8 m through collision::raycast first (no reaching through walls), then
// picks the closest uncollected mainline artifact inside its interaction radius.
class Gameplay {
public:
    struct Item {
        glm::vec3 position{0.0f};
        float radius = 0.4f;
        std::string id;
        std::string name;
        bool sideQuest = false;
        bool collected = false;
    };

    // W4 rule: items registered as silt-buried must be uncovered by the water jet first.
    void setRevealRule(std::function<bool(const std::string&)> revealed) { m_revealed = std::move(revealed); }

    void init(const Scene& scene);
    void update(float dt, const Camera& camera, bool interact, bool scan, bool atArgus);

    manifest::Trail& trail() { return m_trail; }
    const manifest::Trail& trail() const { return m_trail; }
    bool awaitingPickup() const { return (collected()>=4 && !complete()) || trail().returning(); }
    int focusedItem() const { return m_focus; }
    int lastPickup() const { return m_lastPickup; }
    const char* prompt() const;
    int total() const { return m_count; }
    int collected() const;
    bool complete() const { return m_basketHooked; }
    float progress() const;
    bool collectedAt(int index) const {
        return index >= 0 && index < m_count ? m_items[index].collected : false;
    }
    const Item& item(int index) const { return m_items[index]; }
    const char* objective() const;
    const char* lastMessage() const { return m_message.empty() ? nullptr : m_message.c_str(); }
    int scanContacts() const { return m_scanContacts; }
    bool justChanged() {
        const bool c = m_changed;
        m_changed = false;
        return c;
    }

private:
    manifest::Trail m_trail;
    int m_focus=-1,m_lastPickup=-1;
    Item m_items[16];
    int m_count = 0;
    bool m_basketHooked = false;
    int m_scanContacts = 0;
    float m_scanTimer = 0.0f;
    float m_messageTimer = 0.0f;
    std::string m_message;
    bool m_changed = false;
    std::function<bool(const std::string&)> m_revealed;
};
