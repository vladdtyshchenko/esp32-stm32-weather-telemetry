#include "backlight_controller.h"

namespace brightness {
namespace {

constexpr uint32_t kDebounceTicks = 20;

}  // namespace

BacklightController::BacklightController(uint8_t level, bool pressed, uint32_t tick)
    : level_(level), candidate_(pressed), candidateSince_(tick) {}

std::optional<uint8_t> BacklightController::update(bool pressed, uint32_t tick) {
    if (pressed != candidate_) {
        candidate_ = pressed;
        candidateSince_ = tick;
    }
    if (tick - candidateSince_ < kDebounceTicks) {
        return std::nullopt;
    }

    switch (phase_) {
        case Phase::kWaitForIdle:
            if (!pressed) {
                phase_ = Phase::kWaitForPress;
            }
            break;
        case Phase::kWaitForPress:
            if (pressed) {
                phase_ = Phase::kWaitForRelease;
            }
            break;
        case Phase::kWaitForRelease:
            if (!pressed) {
                phase_ = Phase::kWaitForPress;
                switch (level_) {
                    case 100: level_ = 50; break;
                    case 50: level_ = 20; break;
                    default: level_ = 100; break;
                }
                return level_;
            }
            break;
    }
    return std::nullopt;
}

}  // namespace brightness
