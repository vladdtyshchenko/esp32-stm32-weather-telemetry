#include "brightness_store.h"

namespace brightness {
namespace {

constexpr std::size_t kFileSize = 2 * Slot{}.size();

}  // namespace

bool Store::scan(Record& record, int& index) {
    if (!storage_.read(0, buffer_)) {
        return false;
    }
    const auto first = decode(buffer_);
    if (!storage_.read(1, buffer_)) {
        return false;
    }
    const auto second = decode(buffer_);
    index = latest(first, second);
    if (index >= 0) {
        record = index == 0 ? *first : *second;
    }
    return true;
}

std::optional<uint8_t> Store::restore() {
    std::size_t size = 0;
    if (!storage_.size(size) || size != kFileSize) {
        return std::nullopt;
    }
    const auto first = storage_.read(0, buffer_) ? decode(buffer_) : std::nullopt;
    const auto second = storage_.read(1, buffer_) ? decode(buffer_) : std::nullopt;
    const int index = latest(first, second);
    if (index < 0) {
        return std::nullopt;
    }
    return index == 0 ? first->level : second->level;
}

bool Store::save(uint8_t level) {
    std::size_t size = 0;
    if (!validLevel(level) || !storage_.size(size)) {
        return false;
    }

    Record previous{};
    int latestIndex = -1;
    if (size == kFileSize) {
        if (!scan(previous, latestIndex)) {
            return false;
        }
    } else {
        buffer_.fill(0);
        if (!storage_.reset() || !storage_.write(0, buffer_) ||
            !storage_.write(1, buffer_) || !storage_.sync()) {
            return false;
        }
    }

    const unsigned target = latestIndex == 0 ? 1 : 0;
    const uint32_t generation = latestIndex < 0 ? 0 : previous.generation + 1;
    buffer_ = encode({level, generation});
    if (!storage_.write(target, buffer_) || !storage_.sync() ||
        !storage_.read(target, buffer_)) {
        return false;
    }
    const auto confirmed = decode(buffer_);
    return confirmed && confirmed->level == level && confirmed->generation == generation;
}

}  // namespace brightness
