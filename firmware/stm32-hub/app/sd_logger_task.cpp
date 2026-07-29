#include "sd_logger_task.h"

#include <cstdio>

#include "cmsis_os2.h"
#include "logger_task.h"
#include "sd_card.h"
#include "sd_disk.h"

namespace {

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
// the count is what turned "sometimes fails" into evidence. Kept until the
// real logger replaces this probe, as the smoke test for every later step.
constexpr int kReadSamples = 20;
constexpr uint32_t kReadSpacingMs = 100;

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

// Bring-up is retried here rather than only once, because an intermittent
// contact or a sagging supply shows up as a different failure on each attempt
// - which is information, and it takes several attempts in one boot to see it
// instead of several resets by hand.
constexpr int kProbeAttempts = 5;
constexpr uint32_t kProbePauseMs = 200;
// Spacing between whole probe rounds, and the head start before the first.
constexpr uint32_t kProbeRoundPauseMs = 5000;

void sampleReads() {
    // Borrowed, not owned: the card belongs to the diskio glue, which is what
    // FatFs calls. Taken here rather than at namespace scope so that nothing
    // depends on which translation unit runs its static initialisers first.
    SdCard& card = sd_disk_card();

    // Only the last failure is kept: they have all looked alike so far, and one
    // line per failed read would bury the count that the run is actually for.
    char failure[80] = "";
    int reads = 0;
    int signatures = 0;

    for (int i = 0; i < kReadSamples; ++i) {
        // A failed transfer withdraws readiness, so the sample after it would
        // be refused outright and the run would measure "reads until the first
        // failure" instead of how often reads fail. Bringing the card back is
        // also what the real logger will do - though it will decide from a
        // failed FatFs call rather than from ready(), which cannot see a card
        // leave the socket.
        if (!card.ready()) {
            card.init();
        }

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

void probe() {
    SdCard& card = sd_disk_card();   // see sampleReads()
    char line[80];

    bool up = false;
    for (int attempt = 1; attempt <= kProbeAttempts && !up; ++attempt) {
        up = card.init();
        if (!up) {
            snprintf(line, sizeof(line), "SD: try %d failed at %s, byte %02X, SPI faults %lu\r\n",
                     attempt, stageName(card.stage()), card.lastByte(),
                     static_cast<unsigned long>(card.spiFaults()));
            app_log(line);
            osDelay(kProbePauseMs);
        }
    }

    if (!up) {
        return;
    }

    snprintf(line, sizeof(line), "SD: init ok, card type %s\r\n", typeName(card.type()));
    app_log(line);

    sampleReads();
}

} // namespace

void app_sd_logger_task(void) {
    // Delay first, probe second: the same pause that spaces the rounds also
    // gives the serial monitor time to attach before the first one, with no
    // "have I run yet" flag to carry. Repeating rather than blocking is what
    // lets the card be reset by ejecting it, instead of by power-cycling the
    // whole board.
    //
    // The pause is a probe's, not the logger's: docs/spec.md §5 puts the
    // remount retry on LOG_INTERVAL (10 s, §3.4), and nothing here should be
    // read as that constant arriving early.
    osDelay(kProbeRoundPauseMs);
    probe();
}
