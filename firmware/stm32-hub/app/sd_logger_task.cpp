#include "sd_logger_task.h"

#include <cstdio>
#include <cstring>

#include "cmsis_os2.h"
#include "fatfs.h"
#include "logger_task.h"
#include "sd_card.h"
#include "sd_disk.h"

namespace {

// FatFs's own objects, kept at namespace scope rather than on the stack
// because they would not fit on it: sdLoggerTask is given 512 * 4 bytes, while
// a FATFS and a FIL carry a 512-byte sector window each and measure 560 bytes
// apiece - more than half that stack between the two. Living outside a
// function also puts them in the linker's RAM report, where asking for too
// much is a number at build time rather than a corrupted neighbour at run
// time, which is all an overflowed stack leaves behind on a part with no MMU.
FATFS fs;
FIL file;

// f_mount's "mount now" option. The lazy form defers the real mount to the
// first file operation, which would report the card's failures against
// whichever call happened to touch it first rather than against the mount.
constexpr BYTE kMountNow = 1;

// _USE_LFN is 0, so names are 8.3 and this is exactly the shape LOG_NNNN.CSV
// will be in step 4.
constexpr char kTestPath[] = "TEST.TXT";

// A quarter of the task's stack in one buffer, so it lives here rather than
// inside the probe. Only one function ever touches it.
uint8_t block[SdCard::kBlockSize];

// Every partitioned or formatted card ends its first sector with 0x55 0xAA.
// Checking it is the cheapest proof that a real block came back instead of a
// buffer full of idle bytes - a card that answers nothing would leave 0xFF
// here, and one that answers wrongly would leave something else. Counted
// separately from the read's own verdict, because "readBlock said yes" and
// "the bytes are the ones on the card" are two different claims.
constexpr uint32_t kSignatureOffset = 510;
constexpr uint8_t kSignatureLow  = 0x55;
constexpr uint8_t kSignatureHigh = 0xAA;

// One read says little about a fault that comes and goes, and this one did:
// the count is what turned "sometimes fails" into evidence. Kept as the smoke
// test that the block layer still works underneath the filesystem now sitting
// on it.
constexpr int kReadSamples = 20;
constexpr uint32_t kReadSpacingMs = 100;

// Spacing between whole rounds, and the head start before the first.
constexpr uint32_t kRoundPauseMs = 5000;

// No default here either, for the same reason stageName() has none: a new card
// class should stop the build rather than quietly print as an existing one.
const char* typeName(SdCard::Type type) {
    switch (type) {
        case SdCard::Type::kUnknown: return "unknown";
        case SdCard::Type::kSdV1:    return "SD v1";
        case SdCard::Type::kSdV2:    return "SD v2";
        case SdCard::Type::kSdhc:    return "SDHC/SDXC";
    }
    return "unrecognised";
}

// Named after the command that failed rather than the phase, so the message
// points straight at a row in the specification's command table.
const char* stageName(SdCard::Stage stage) {
    switch (stage) {
        case SdCard::Stage::kBusIdle:     return "idle-line (MISO low)";
        case SdCard::Stage::kGoIdle:      return "CMD0 go-idle";
        case SdCard::Stage::kIfCond:      return "CMD8 if-cond";
        case SdCard::Stage::kOpCond:      return "ACMD41 op-cond";
        case SdCard::Stage::kReadOcr:     return "CMD58 read-ocr";
        case SdCard::Stage::kSetBlockLen: return "CMD16 set-blocklen";
        case SdCard::Stage::kReadCommand:  return "CMD17 command";
        case SdCard::Stage::kReadData:     return "CMD17 data token";
        case SdCard::Stage::kWriteCommand: return "CMD24 command";
        case SdCard::Stage::kWriteBusy:    return "CMD24 busy wait";
        case SdCard::Stage::kWriteData:    return "CMD24 data response";
        case SdCard::Stage::kNotReady:     return "card not ready";
        case SdCard::Stage::kBudgetSpent:  return "budget spent";
        case SdCard::Stage::kReady:        return "ready";
    }
    // No default above, so -Wall reports the next stage added to the enum
    // instead of letting it print as something misleading. This line is only
    // here because the compiler cannot know the switch is exhaustive.
    return "unknown";
}

// FatFs's whole result set, not only the values reachable from here: an
// unexpected one is exactly the case worth seeing spelled out, and without a
// default the compiler checks that none was missed.
const char* resultName(FRESULT res) {
    switch (res) {
        case FR_OK:                  return "ok";
        case FR_DISK_ERR:            return "disk error";
        case FR_INT_ERR:             return "internal error";
        case FR_NOT_READY:           return "drive not ready";
        case FR_NO_FILE:             return "no such file";
        case FR_NO_PATH:             return "no such path";
        case FR_INVALID_NAME:        return "invalid name";
        case FR_DENIED:              return "denied";
        case FR_EXIST:               return "already exists";
        case FR_INVALID_OBJECT:      return "invalid object";
        case FR_WRITE_PROTECTED:     return "write protected";
        case FR_INVALID_DRIVE:       return "invalid drive";
        case FR_NOT_ENABLED:         return "no work area";
        case FR_NO_FILESYSTEM:       return "no FAT volume";
        case FR_MKFS_ABORTED:        return "mkfs aborted";
        case FR_TIMEOUT:             return "timeout";
        case FR_LOCKED:              return "locked";
        case FR_NOT_ENOUGH_CORE:     return "not enough core";
        case FR_TOO_MANY_OPEN_FILES: return "too many open files";
        case FR_INVALID_PARAMETER:   return "invalid parameter";
    }
    return "unrecognised";
}

// Every FatFs failure is reported with the driver's own verdict beside it,
// because FR_DISK_ERR alone says no more than "something underneath me
// failed". Next to "CMD24 data response, byte 0B" it says the card rejected
// the block over its CRC. That pairing is what stage() and lastByte() are for,
// and this step is the first that can produce it: CMD24 has been written and
// reviewed, but never once executed against real hardware.
void reportFailure(const char* what, FRESULT res) {
    SdCard& card = sd_disk_card();

    char line[112];
    snprintf(line, sizeof(line), "SD: %s failed - %s (%d), card at %s, byte %02X\r\n",
             what, resultName(res), static_cast<int>(res),
             stageName(card.stage()), card.lastByte());
    app_log(line);
}

bool mount() {
    // CubeMX's diskio.c calls disk_initialize once and latches the result:
    // after the first success every later call answers "already initialised"
    // without reaching USER_initialize at all. A card swapped while the hub
    // runs is therefore never brought up, and FatFs goes on to read a card
    // still in its native SD mode - which fails, and keeps failing until the
    // board is reset, because only MX_FATFS_Init() clears that latch.
    //
    // So the bring-up happens here, where the retry of docs/spec.md §5 lives.
    // Not a workaround bolted onto the retry: it is what a remount has to
    // mean, and the wrapper's latch is only what made its absence visible.
    if (!sd_disk_ready()) {
        sd_disk_init();
    }

    const FRESULT res = f_mount(&fs, USERPath, kMountNow);
    if (res != FR_OK) {
        reportFailure("mount", res);
        return false;
    }

    char line[64];
    snprintf(line, sizeof(line), "SD: mounted, card type %s\r\n",
             typeName(sd_disk_card().type()));
    app_log(line);
    return true;
}

void sampleReads() {
    SdCard& card = sd_disk_card();

    // Only the last failure is kept: they have all looked alike so far, and one
    // line per failed read would bury the count that the run is actually for.
    char failure[112] = "";
    int reads = 0;
    int signatures = 0;

    for (int i = 0; i < kReadSamples; ++i) {
        // Reading block 0 under a mounted volume is safe - it is a read, and
        // FatFs holds no state about it. Nothing brings the card back between
        // samples any more: the first failure withdraws readiness and the rest
        // of the run is refused at once, which is what the diskio glue does
        // too. The count therefore reads "how far it got" rather than "how
        // often it fails" - the fault that needed the second measurement was
        // the module, and that module is gone.
        if (card.readBlock(0, block)) {
            ++reads;
            if (block[kSignatureOffset] == kSignatureLow &&
                block[kSignatureOffset + 1] == kSignatureHigh) {
                ++signatures;
            }
        } else {
            snprintf(failure, sizeof(failure), "SD: last failure at %s, byte %02X\r\n",
                     stageName(card.stage()), card.lastByte());
        }
        osDelay(kReadSpacingMs);
    }

    char line[80];
    snprintf(line, sizeof(line), "SD: reads ok %d/%d, signature ok %d, faults %lu\r\n",
             reads, kReadSamples, signatures,
             static_cast<unsigned long>(card.spiFaults()));
    app_log(line);

    if (failure[0] != '\0') {
        app_log(failure);
    }
}

void writeTestFile() {
    FRESULT res = f_open(&file, kTestPath, FA_WRITE | FA_CREATE_ALWAYS);
    if (res != FR_OK) {
        reportFailure("open", res);
        return;
    }

    char text[64];
    snprintf(text, sizeof(text), "milestone 10 step 3, tick %lu\r\n",
             static_cast<unsigned long>(osKernelGetTickCount()));
    // Measured rather than taken from snprintf's return value, which is the
    // length the text *would* have had: a truncated line would otherwise send
    // f_write past the end of the buffer.
    const UINT length = static_cast<UINT>(strlen(text));

    UINT written = 0;
    res = f_write(&file, text, length, &written);
    if (res != FR_OK) {
        reportFailure("write", res);
        f_close(&file);
        return;
    }

    // f_write answers FR_OK for a short write as well - how much actually went
    // out is a separate value, and the only one that says the whole line
    // reached the card. Worth its own message rather than a silent success,
    // because a full card fails exactly this way.
    if (written != length) {
        char line[80];
        snprintf(line, sizeof(line), "SD: short write, %lu of %lu bytes\r\n",
                 static_cast<unsigned long>(written),
                 static_cast<unsigned long>(length));
        app_log(line);
    }

    // f_close is what finally puts the directory entry and the FAT on the card,
    // and where CTRL_SYNC reaches the diskio glue for the first time. Its
    // failure means the data is not on the medium however well the write went,
    // so it is reported rather than discarded.
    res = f_close(&file);
    if (res != FR_OK) {
        reportFailure("close", res);
        return;
    }

    char line[64];
    snprintf(line, sizeof(line), "SD: wrote %s, %lu bytes\r\n", kTestPath,
             static_cast<unsigned long>(written));
    app_log(line);
}

} // namespace

void app_sd_logger_task(void) {
    // Delay first, work second: the same pause that spaces the rounds also
    // gives the serial monitor time to attach before the first one, with no
    // "have I run yet" flag to carry. Repeating rather than running once is
    // what lets a card be swapped without resetting the board - every round
    // mounts again from scratch, which is the remount of docs/spec.md §5 in
    // miniature.
    //
    // The pause is still a probe's, not the logger's: §5 puts the retry on
    // LOG_INTERVAL (10 s, §3.4), and step 4 is where that constant arrives.
    osDelay(kRoundPauseMs);

    if (!mount()) {
        return;
    }

    sampleReads();
    writeTestFile();
}
