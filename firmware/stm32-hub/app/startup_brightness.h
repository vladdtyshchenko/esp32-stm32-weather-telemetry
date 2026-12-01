#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void app_startup_brightness_begin(uint32_t start);
void app_startup_brightness_tick(uint32_t now);

#ifdef __cplusplus
}

#include <optional>

namespace brightness {

class StartupBrightness {
public:
    static constexpr uint32_t kBudgetMs = 1000;

    explicit StartupBrightness(uint32_t start = 0) : start_(start) {}
    void publish(std::optional<uint8_t> level, uint32_t now);
    std::optional<uint8_t> resolve(uint32_t now);
    std::optional<uint8_t> selected() const { return selected_; }
    uint32_t remaining(uint32_t now) const;

private:
    uint32_t start_;
    std::optional<uint8_t> published_;
    std::optional<uint8_t> selected_;
};

}  // namespace brightness

void app_startup_brightness_publish(std::optional<uint8_t> level);
uint8_t app_startup_brightness_wait();
#endif
