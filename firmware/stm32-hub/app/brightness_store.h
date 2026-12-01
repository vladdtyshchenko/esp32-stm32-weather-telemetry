#pragma once

#include "brightness_slot.h"

#include <cstddef>

namespace brightness {

enum class WriteResult { kWritten, kShort, kError };
enum class SaveResult { kSaved, kSettingsFailure, kStorageFailure };

class SlotStorage {
public:
    virtual ~SlotStorage() = default;
    virtual bool size(std::size_t& bytes) = 0;
    virtual bool reset() = 0;
    virtual bool read(unsigned index, Slot& bytes) = 0;
    virtual WriteResult write(unsigned index, const Slot& bytes) = 0;
    virtual bool sync() = 0;
};

class Store {
public:
    explicit Store(SlotStorage& storage) : storage_(storage) {}

    std::optional<uint8_t> restore();
    SaveResult save(uint8_t level);

private:
    bool scan(Record& record, int& index);

    SlotStorage& storage_;
    Slot buffer_{};
};

}  // namespace brightness
