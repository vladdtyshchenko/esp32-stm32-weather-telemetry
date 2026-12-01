#include "startup_brightness.h"

#include "brightness_slot.h"

namespace brightness {

void StartupBrightness::publish(std::optional<uint8_t> level, uint32_t now) {
    if (!selected_ && !published_ && now - start_ <= kBudgetMs) {
        published_ = level && validLevel(*level) ? *level : 100;
    }
}

std::optional<uint8_t> StartupBrightness::resolve(uint32_t now) {
    if (!selected_) {
        if (published_) {
            selected_ = published_;
        } else if (now - start_ > kBudgetMs) {
            // A publication can arrive at any point in the deadline tick.
            selected_ = 100;
        }
    }
    return selected_;
}

uint32_t StartupBrightness::remaining(uint32_t now) const {
    const uint32_t elapsed = now - start_;
    return elapsed < kBudgetMs ? kBudgetMs - elapsed : 0;
}

}  // namespace brightness
