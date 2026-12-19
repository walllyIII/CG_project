#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>

// Opt-in, interactive only. The clock is the same monotonic GLFW clock used
// for the simulation. Never alter the system timer resolution or busy-spin.
class FramePacer {
public:
    explicit FramePacer(int rate) : m_step(rate > 0 ? 1.0 / rate : 0.0) {
        if (!m_step) return;
        // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION on newer Windows SDKs.
        constexpr DWORD highResolution = 0x2;
        m_timer = CreateWaitableTimerExW(nullptr, nullptr, highResolution,
                                         TIMER_MODIFY_STATE | SYNCHRONIZE);
        if (!m_timer) m_timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }
    ~FramePacer() { if (m_timer) CloseHandle(m_timer); }
    FramePacer(const FramePacer&) = delete;
    FramePacer& operator=(const FramePacer&) = delete;

    // Called before polling input. Anchor to the previous deadline to avoid
    // accumulating wake-up jitter. After a stall, start over instead of
    // submitting a burst of catch-up frames.
    void wait(double now) {
        if (!m_step) return;
        if (m_deadline <= 0.0 || now > m_deadline + .5 * m_step) {
            m_deadline = now + m_step;
            return;
        }
        const double remaining = m_deadline - now;
        m_deadline += m_step;
        if (remaining <= 0.0) return;
        LARGE_INTEGER due;
        due.QuadPart = -std::max<LONGLONG>(1, std::llround(remaining * 1.0e7));
        const DWORD ms = static_cast<DWORD>(std::ceil(remaining * 1000.0));
        if (m_timer && SetWaitableTimer(m_timer, &due, 0, nullptr, nullptr, FALSE)) {
            if (WaitForSingleObject(m_timer, ms + 10) != WAIT_FAILED) return;
        }
        Sleep(ms);
    }

private:
    HANDLE m_timer = nullptr;
    const double m_step;
    double m_deadline = 0.0;
};
