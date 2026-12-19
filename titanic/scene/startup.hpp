#pragma once

#include <algorithm>
#include <cstdlib>
#include <future>
#include <thread>
#include <utility>

namespace startup {
// Finite batches only. Reserve the calling thread for decoding, uploads
// and window ownership. Travel between cells uses its own smaller budget.
inline unsigned workers() {
    static const unsigned slots=[]{
        const auto cores=std::thread::hardware_concurrency();
        const char* arg=std::getenv("TITANIC_LOAD_THREADS");
        if(arg && arg[0]>='0' && arg[0]<='6' && !arg[1])return unsigned(arg[0]-'0');
        return cores<4 ? 0u : std::min(6u,cores-2u);
    }();
    return slots;
}

// No GL objects on the worker. Captured work lives until its future has
// joined, including exceptional exits. Defer when the OS refuses a thread.
template<class Task>
auto prepare(unsigned slot,Task work) {
    auto policy=slot<workers() ? (std::launch::async | std::launch::deferred)
                               : std::launch::deferred;
    return std::async(policy,std::move(work));
}
} // namespace startup
