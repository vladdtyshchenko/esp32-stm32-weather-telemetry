#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace brightness {

using Slot = std::array<uint8_t, 512>;

struct Record {
    uint8_t level;
    uint32_t generation;
};

constexpr bool validLevel(uint8_t level) {
    return level == 20 || level == 50 || level == 100;
}

Slot encode(Record record);
std::optional<Record> decode(const Slot& bytes);
int latest(const std::optional<Record>& first, const std::optional<Record>& second);

}  // namespace brightness
