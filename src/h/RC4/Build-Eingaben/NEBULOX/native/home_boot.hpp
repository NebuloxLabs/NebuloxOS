#pragma once
#include "localization.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace native_home::boot {

enum class Outcome { Ok, Failed, Info, Deferred };
enum class CodeKind { None, Horizon, Native };

struct Step {
    const char* phase;
    const char* function;
    Outcome outcome;
    CodeKind codeKind;
    std::uint32_t code;
    bool required;
};

constexpr unsigned resultModule(std::uint32_t result) { return result & 0x1FF; }
constexpr unsigned resultDescription(std::uint32_t result) { return (result >> 9) & 0x1FFF; }

struct Journal {
    std::array<Step, 48> steps{};
    std::size_t count = 0;

    void add(Step step) {
        if (count < steps.size()) steps[count++] = step;
    }
    const Step* failure() const {
        for (std::size_t i = 0; i < count; ++i)
            if (steps[i].required && steps[i].outcome == Outcome::Failed) return &steps[i];
        return nullptr;
    }
};

void result(const char* phase, const char* function, std::uint32_t code, bool required = true);
void native(const char* phase, const char* function, int code, bool okay, bool required = true);
void note(const char* phase, const char* function, Outcome outcome = Outcome::Info);
void saveReport();
void printFailure(localization::Language language, bool rendererHeapReady);

} // namespace native_home::boot
