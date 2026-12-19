#pragma once
#include "scene/case_layout.hpp"
#include <array>
#include <string>

namespace manifest {
// Independent of the four salvage slots. All three clues can be found in
// any order, and visiting the safe early does not lose any progress.
class Trail {
public:
    enum Keypad { Erase=10, Accept, Cancel };
    // An empty reply leaves E available to the ordinary salvage controller.
    const char* update(float dt, const Camera& cam, bool use, bool atTender, bool clean);
    void press(int key);
    const char* prompt() const;
    const char* objective() const;
    std::array<std::string,5> log() const;
    Target next() const;
    Target focused() const { return m_focus; }
    bool tagged() const { return m_tag; }
    bool hasKey() const { return m_key; }
    bool hasTape() const { return m_tape; }
    bool inspected() const { return m_seen; }
    bool outerOpen() const { return m_outer; }
    bool entering() const { return m_pad; }
    bool rejected() const { return m_rejected; }
    const std::string& digits() const { return m_digits; }
    bool unlocked() const { return m_unlocked; }
    float openAmount() const { return m_swing; }
    bool recovered() const { return m_jewel; }
    bool returning() const { return m_jewel && !m_delivered; }
    bool delivered() const { return m_delivered; }
private:
    Target find(const Camera& cam) const;
    Target m_focus=Target::None;
    bool m_tag=false, m_key=false, m_tape=false, m_seen=false, m_clean=false;
    bool m_outer=false, m_pad=false, m_rejected=false, m_unlocked=false;
    bool m_jewel=false, m_delivered=false;
    float m_swing=0.f;
    std::string m_digits;
};
} // namespace manifest
