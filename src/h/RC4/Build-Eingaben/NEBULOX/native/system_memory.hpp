#pragma once

#include <limits>
#include <switch.h>

namespace system_memory {

struct Sample {
    u64 total = 0, used = 0;
    Result result = 0;
    unsigned pool = 0;

    float fraction() const { return total ? static_cast<float>(used) / total : 0.0f; }
};

template<class Query>
Sample sample(Query query) {
    Sample sample;
    constexpr u64 Max = std::numeric_limits<u64>::max();
    for (unsigned pool = 0; pool < 4; ++pool) {
        u64 total = 0, used = 0;
        auto result = query(&total, false, pool);
        if (R_SUCCEEDED(result)) result = query(&used, true, pool);
        if (R_FAILED(result)) return {0, 0, result, pool};
        if (used > total || total > Max - sample.total)
            return {0, 0, MAKERESULT(Module_Libnx, LibnxError_BadInput), pool};
        sample.total += total;
        sample.used += used;
    }
    if (!sample.total) sample.result = MAKERESULT(Module_Libnx, LibnxError_BadInput);
    return sample;
}

Sample read();

} // namespace system_memory
