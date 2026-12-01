#include "sd_logger_arbitration.h"

#include <utility>

SdLoggerOperation SdLoggerArbitration::begin(bool canWriteRows) {
    ScheduledRow row{};
    if (canWriteRows && rows_.peek(row)) {
        return row;
    }
    const auto level = std::exchange(pendingBrightness_, std::nullopt);
    if (level) {
        return *level;
    }
    return std::monostate{};
}
