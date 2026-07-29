#include "sd_logger_task.h"

#include <cstdio>
#include <cstring>

#include "cmsis_os2.h"
#include "fatfs.h"
#include "logger_task.h"
#include "sd_card.h"
#include "sd_disk.h"
#include "telemetry_state.h"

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

// True while the volume is mounted and the log file is open, i.e. while a row
// can actually be written.
bool logging = false;

// What the display shows for the card. Derived from `logging` in one place at
// the end of every iteration, so the panel cannot contradict the file: the two
// can only disagree if this is assigned somewhere else as well.
SdStatus status = SdStatus::kInit;

// docs/spec.md §3.4. Kept here rather than beside kStaleThresholdMs in
// telemetry_state.h, for exactly the reason that header gives for its own
// choice: that constant has two consumers in different tasks, this one has a
// single consumer and no business crossing a task boundary.
constexpr uint32_t kLogIntervalMs = 10000;

// configTICK_RATE_HZ is 1000, so a tick is a millisecond - the same assumption
// TelemetrySnapshot::ageMs() is written against.
constexpr uint32_t kTicksPerSecond = 1000;

// LOG_NNNN.CSV: eight characters, a dot and three, so it survives _USE_LFN
// being 0 without a long-name buffer.
constexpr char kNamePrefix[] = "LOG_";
constexpr char kNameSuffix[] = ".CSV";
constexpr size_t kPrefixLength = sizeof(kNamePrefix) - 1;
constexpr int kNumberDigits = 4;
constexpr unsigned kMaxLogNumber = 9999;
// "LOG_9999.CSV" plus its terminator, rounded up.
constexpr size_t kPathSize = 16;

constexpr char kHeader[] = "uptime_s,temp_c,pressure_pa,seq,age_s\r\n";

// f_mount's "mount now" option. The lazy form defers the real mount to the
// first file operation, which would report the card's failures against
// whichever call happened to touch it first rather than against the mount.
constexpr BYTE kMountNow = 1;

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
// the block over its CRC. That pairing is what stage() and lastByte() are for.
void reportFailure(const char* what, FRESULT res) {
    SdCard& card = sd_disk_card();

    char line[112];
    snprintf(line, sizeof(line), "SD: %s failed - %s (%d), card at %s, byte %02X\r\n",
             what, resultName(res), static_cast<int>(res),
             stageName(card.stage()), card.lastByte());
    app_log(line);
}

// True only for names shaped exactly like a log file, so that whatever else
// lives on the card cannot shift the numbering. Reading past the end is
// impossible: a name that stops early fails the digit test on its terminator.
bool parseLogNumber(const char* name, unsigned& number) {
    if (strncmp(name, kNamePrefix, kPrefixLength) != 0) {
        return false;
    }

    unsigned value = 0;
    for (size_t i = kPrefixLength; i < kPrefixLength + kNumberDigits; ++i) {
        if (name[i] < '0' || name[i] > '9') {
            return false;
        }
        value = value * 10 + static_cast<unsigned>(name[i] - '0');
    }

    if (strcmp(name + kPrefixLength + kNumberDigits, kNameSuffix) != 0) {
        return false;
    }

    number = value;
    return true;
}

// One file per boot (docs/spec.md §3.6), so the number has to be one above the
// highest already on the card. Found in a single pass over the directory
// rather than by asking f_stat about LOG_0001, LOG_0002 and so on: each of
// those is a search of the whole directory, so probing for the first free
// number costs a scan per candidate and grows quadratically with the number of
// boots the card has seen. One f_readdir walk is linear and is what §3.6 means
// by scanning.
bool chooseLogPath(char* path, size_t size) {
    DIR dir;
    FRESULT res = f_opendir(&dir, "/");
    if (res != FR_OK) {
        reportFailure("opendir", res);
        return false;
    }

    unsigned highest = 0;
    FILINFO info;
    for (;;) {
        res = f_readdir(&dir, &info);
        if (res != FR_OK) {
            reportFailure("readdir", res);
            f_closedir(&dir);
            return false;
        }
        // An empty name is how f_readdir reports the end of the directory.
        if (info.fname[0] == '\0') {
            break;
        }

        unsigned number = 0;
        if (parseLogNumber(info.fname, number) && number > highest) {
            highest = number;
        }
    }
    f_closedir(&dir);

    if (highest >= kMaxLogNumber) {
        // Four digits is what the 8.3 name affords, and rolling over would
        // start overwriting the oldest logs - refusing is the honest end.
        app_log("SD: log numbers exhausted, archive the card\r\n");
        return false;
    }

    // The width is written out rather than passed as "%0*u": the build links
    // newlib's nano printf, and there is no reason to depend on which of the
    // full format language that variant implements. It has to agree with
    // kNumberDigits, which is what parseLogNumber reads back.
    snprintf(path, size, "%s%04u%s", kNamePrefix, highest + 1, kNameSuffix);
    return true;
}

bool writeAll(const char* text, UINT length) {
    UINT written = 0;
    const FRESULT res = f_write(&file, text, length, &written);
    if (res != FR_OK) {
        reportFailure("write", res);
        return false;
    }

    // f_write answers FR_OK for a short write as well - how much actually went
    // out is a separate value, and the only one that says the whole line
    // reached the card. A full card fails exactly this way, silently.
    if (written != length) {
        char line[80];
        snprintf(line, sizeof(line), "SD: short write, %lu of %lu bytes - card full?\r\n",
                 static_cast<unsigned long>(written),
                 static_cast<unsigned long>(length));
        app_log(line);
        return false;
    }
    return true;
}

bool startLogging() {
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

    FRESULT res = f_mount(&fs, USERPath, kMountNow);
    if (res != FR_OK) {
        reportFailure("mount", res);
        return false;
    }

    char path[kPathSize];
    if (!chooseLogPath(path, sizeof(path))) {
        return false;
    }

    // FA_CREATE_NEW rather than an append: the number was chosen as one past
    // everything on this card, so an existing file would mean the scan and the
    // card disagree, and appending would bury someone else's rows under ours.
    // It also decides what a card swapped mid-run gets - a new file, because a
    // different card is a different archive, and uptime_s would otherwise jump
    // inside one file.
    res = f_open(&file, path, FA_WRITE | FA_CREATE_NEW);
    if (res != FR_OK) {
        reportFailure("open", res);
        return false;
    }

    if (!writeAll(kHeader, static_cast<UINT>(sizeof(kHeader) - 1))) {
        f_close(&file);
        return false;
    }

    char line[80];
    snprintf(line, sizeof(line), "SD: logging to %s, card type %s\r\n", path,
             typeName(sd_disk_card().type()));
    app_log(line);
    return true;
}

void stopLogging() {
    // The result is deliberately discarded. This runs only after something has
    // already failed, and the next interval remounts from scratch anyway - so
    // there is nothing a close error could change here except to report a
    // second failure for the same event.
    f_close(&file);
    logging = false;
}

bool writeRow() {
    TelemetrySnapshot snapshot;
    app_telemetry_snapshot(snapshot);

    const uint32_t now = osKernelGetTickCount();
    const unsigned long uptimeS = now / kTicksPerSecond;

    char row[80];
    if (snapshot.valid) {
        // temp_c_x100 is hundredths of a degree in an int16_t, and printing it
        // as a decimal needs the sign carried on its own. Dividing a negative
        // by 100 truncates toward zero and leaves a negative remainder, so
        // "%d.%02d" turns -1234 into "-12.-34"; and taking the magnitude first
        // without keeping the sign turns -50 into "0.50", the minus lost along
        // with the integer part. %f is no answer either: float support in
        // newlib's printf has to be linked in deliberately and costs kilobytes
        // for this one field.
        const int hundredths = snapshot.packet.temp_c_x100;
        const char* sign = (hundredths < 0) ? "-" : "";
        const unsigned magnitude =
            static_cast<unsigned>(hundredths < 0 ? -hundredths : hundredths);

        snprintf(row, sizeof(row), "%lu,%s%u.%02u,%lu,%u,%lu\r\n",
                 uptimeS, sign, magnitude / 100, magnitude % 100,
                 static_cast<unsigned long>(snapshot.packet.pressure_pa),
                 static_cast<unsigned>(snapshot.packet.seq),
                 static_cast<unsigned long>(snapshot.ageMs(now) / kTicksPerSecond));
    } else {
        // Nothing has ever been received, and the row says so by leaving the
        // fields empty rather than by not existing. A gap in the file reads as
        // "the hub was off"; an empty row is evidence that it was running and
        // hearing nothing, which is the same honesty §3.6 asks age_s for,
        // taken to its limit.
        snprintf(row, sizeof(row), "%lu,,,,\r\n", uptimeS);
    }

    if (!writeAll(row, static_cast<UINT>(strlen(row)))) {
        return false;
    }

    // f_sync after every row (§3.6). Until it runs, the bytes can be in their
    // clusters while the directory entry still records the old size, which
    // leaves them unreachable - so this is what makes a row survive a power
    // cut, and the cost of one row per ten seconds is nothing.
    const FRESULT res = f_sync(&file);
    if (res != FR_OK) {
        reportFailure("sync", res);
        return false;
    }

    // Echoed verbatim, so what the serial monitor shows is character for
    // character what went onto the card.
    app_log(row);
    return true;
}

} // namespace

void app_sd_logger_task(void) {
    // Anchored rather than delayed: osDelay would add however long a row takes
    // to every period, and that drift would show in uptime_s itself. The first
    // deadline is one whole interval out, which also lets the serial monitor
    // attach before anything is reported.
    static uint32_t nextRow = osKernelGetTickCount() + kLogIntervalMs;

    const uint32_t now = osKernelGetTickCount();
    if (static_cast<int32_t>(nextRow - now) <= 0) {
        // A round that overran its interval resynchronises instead of chasing
        // the schedule: bunched rows help nobody, and osDelayUntil does not
        // wait at all for a deadline already past, which would leave this task
        // spinning through every missed one.
        nextRow = now + kLogIntervalMs;
    }
    osDelayUntil(nextRow);
    nextRow += kLogIntervalMs;

    // Retried here and nowhere else, which is what docs/spec.md §5 asks for:
    // the loop's period already is LOG_INTERVAL, so a card that is absent,
    // swapped or failing gets exactly one attempt per interval without a timer
    // of its own. Whatever happens below, the radio and the display are other
    // tasks and never wait on any of it.
    if (!logging) {
        logging = startLogging();
    }

    if (logging && !writeRow()) {
        stopLogging();
    }

    // After both branches, so it reports what actually happened this interval
    // rather than what was about to be attempted. kInit therefore survives only
    // until the first row is due, which is exactly what it is for.
    status = logging ? SdStatus::kOk : SdStatus::kError;
}

SdStatus app_sd_logger_status() {
    return status;
}
