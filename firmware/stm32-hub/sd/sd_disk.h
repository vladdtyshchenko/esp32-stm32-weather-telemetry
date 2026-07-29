#pragma once

#include <stdbool.h>
#include <stdint.h>

// The card as C can see it, so that the generated FATFS/Target/user_diskio.c -
// which is C and cannot call a C++ method - has something to call. That file
// keeps only its USER CODE sections across a CubeMX regeneration, so as little
// as possible is put in it: it translates to FatFs's own vocabulary and
// nothing else, while the work lives here.
//
// Plain bool rather than DRESULT, deliberately, for two reasons. It keeps
// diskio.h out of sd/, so the block device stays ignorant of which filesystem
// happens to sit on it. And DRESULT draws distinctions the card cannot make -
// SdCard::readBlock() returns a bool because FatFs's "not ready" is answered
// by ready() and everything else is one error to it. Returning DRESULT here
// would mean inventing a mapping, i.e. claiming knowledge this layer does not
// have. The one distinction FatFs needs, RES_NOTRDY, comes from its own Stat,
// which is FatFs state and belongs on FatFs's side of the line.

#ifdef __cplusplus
extern "C" {
#endif

bool sd_disk_init(void);
bool sd_disk_ready(void);

// A run of sectors, not one: FatFs asks for up to 128 at a time. Both return
// false on the first block that fails, having attempted no recovery - see the
// note in sd_disk.cpp for why that matters to the logger's timing.
bool sd_disk_read(uint8_t* dst, uint32_t sector, uint32_t count);
bool sd_disk_write(const uint8_t* src, uint32_t sector, uint32_t count);

#ifdef __cplusplus
}

class SdCard;
// The one card instance, for callers that are C++ anyway and want more than
// the block interface: the bring-up probe now, and the SD:OK/SD:ERR indicator
// of docs/spec.md §4 later, which needs stage() to say why it is not OK.
SdCard& sd_disk_card();
#endif
