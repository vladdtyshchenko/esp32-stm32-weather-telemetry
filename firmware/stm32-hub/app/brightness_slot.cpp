#include "brightness_slot.h"

#include <algorithm>
#include <cstddef>

namespace brightness {
namespace {

constexpr std::array<uint8_t, 4> kMagic{'B', 'K', 'L', 'T'};
constexpr uint8_t kVersion = 1;
constexpr std::size_t kGenerationOffset = 8;
constexpr std::size_t kCrcOffset = 12;

uint32_t readLittleEndian(const Slot& bytes, std::size_t offset) {
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) {
        value |= uint32_t{bytes[offset + i]} << (8 * i);
    }
    return value;
}

void writeLittleEndian(Slot& bytes, std::size_t offset, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        bytes[offset + i] = static_cast<uint8_t>(value >> (8 * i));
    }
}

uint32_t crc32(const Slot& bytes) {
    uint32_t crc = UINT32_MAX;
    for (std::size_t i = 0; i < kCrcOffset; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            const uint32_t polynomial = (crc & 1u) ? 0xedb88320u : 0;
            crc = (crc >> 1) ^ polynomial;
        }
    }
    return ~crc;
}

}  // namespace

Slot encode(Record record) {
    Slot bytes{};
    std::copy(kMagic.begin(), kMagic.end(), bytes.begin());
    bytes[4] = kVersion;
    bytes[5] = record.level;
    writeLittleEndian(bytes, kGenerationOffset, record.generation);
    writeLittleEndian(bytes, kCrcOffset, crc32(bytes));
    return bytes;
}

std::optional<Record> decode(const Slot& bytes) {
    if (!std::equal(kMagic.begin(), kMagic.end(), bytes.begin()) ||
        bytes[4] != kVersion || !validLevel(bytes[5]) ||
        bytes[6] != 0 || bytes[7] != 0 ||
        readLittleEndian(bytes, kCrcOffset) != crc32(bytes)) {
        return std::nullopt;
    }
    return Record{bytes[5], readLittleEndian(bytes, kGenerationOffset)};
}

int latest(const std::optional<Record>& first, const std::optional<Record>& second) {
    if (!first) {
        return second ? 1 : -1;
    }
    if (!second) {
        return 0;
    }
    const uint32_t distance = second->generation - first->generation;
    return distance != 0 && distance < 0x80000000u ? 1 : 0;
}

}  // namespace brightness
