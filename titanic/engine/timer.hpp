#pragma once
#include <chrono>
#include <cstdint>

class Timer {
public:
    Timer() : m_start(Clock::now()) {}

    double nowSeconds() const {
        return std::chrono::duration<double>(Clock::now() - m_start).count();
    }
    void reset() { m_start = Clock::now(); }

    // Fixed timestep accumulator helper: returns number of fixed steps to run.
    struct Accumulator {
        double step = 1.0 / 120.0;
        double accumulator = 0.0;
        double total = 0.0;
        int steps(double dt, int maxSteps = 8) {
            if (dt > 0.25) dt = 0.25; // avoid death spiral after hitch
            accumulator += dt;
            int n = 0;
            while (accumulator >= step && n < maxSteps) {
                accumulator -= step;
                total += step;
                ++n;
            }
            if (n == maxSteps) accumulator = 0.0;
            return n;
        }
    };

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point m_start;
};

// Wall clock millisecond timestamp for benchmarking.
inline double wallSeconds() {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}
