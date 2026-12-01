#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void app_backlight_controller_task(void);

#ifdef __cplusplus
}

#include <cstdint>
#include <optional>

namespace brightness {

class BacklightController {
public:
    BacklightController(uint8_t level, bool pressed, uint32_t tick);

    template<typename Apply, typename Publish>
    void sample(bool pressed, uint32_t tick, Apply apply, Publish publish) {
        if (const auto level = update(pressed, tick)) {
            apply(*level);
            publish(*level);
        }
    }

private:
    std::optional<uint8_t> update(bool pressed, uint32_t tick);

    enum class Phase { kWaitForIdle, kWaitForPress, kWaitForRelease };
    Phase phase_ = Phase::kWaitForIdle;
    uint8_t level_;
    bool candidate_;
    uint32_t candidateSince_;
};

}  // namespace brightness

void app_backlight_controller_enable(uint8_t level);
#endif
