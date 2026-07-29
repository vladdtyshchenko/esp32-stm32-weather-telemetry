#include "sd_disk.h"

#include "main.h"
#include "sd_card.h"
#include "spi.h"

namespace {

// The single card, owned here rather than by the task that logs to it. FatFs
// reaches the card through this file and has no notion of a task, so the
// instance has to outlive any one caller; and the task that reads its state in
// step 5 is not the one that writes to it.
SdCard card(&hspi3, { SD_CS_GPIO_Port, SD_CS_Pin });

} // namespace

SdCard& sd_disk_card() {
    return card;
}

bool sd_disk_init(void) {
    return card.init();
}

bool sd_disk_ready(void) {
    return card.ready();
}

// One command carries one block (CMD17/CMD24 - the multi-block forms are
// deliberately not implemented, see sd_card.h), so a run of sectors is a loop
// here rather than one transfer below.
//
// Neither loop retries or re-initialises, and that is a timing decision rather
// than an omission. The first failed block withdraws the card's readiness, so
// every later block of the same run is refused outright and the whole call
// fails in microseconds instead of grinding through the driver's ~1.75 s
// transfer ceiling once per sector. A bring-up attempt per sector would
// multiply that ceiling by the sector count and push a single f_write past the
// LOG_INTERVAL the logger retries on (docs/spec.md §3.4, §5). The remount
// belongs at the logger, once per interval, on a failed FatFs call.
bool sd_disk_read(uint8_t* dst, uint32_t sector, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        if (!card.readBlock(sector + i, dst + i * SdCard::kBlockSize)) {
            return false;
        }
    }
    return true;
}

// The write side of the note above.
bool sd_disk_write(const uint8_t* src, uint32_t sector, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        if (!card.writeBlock(sector + i, src + i * SdCard::kBlockSize)) {
            return false;
        }
    }
    return true;
}
