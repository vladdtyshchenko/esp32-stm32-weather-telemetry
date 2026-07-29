#pragma once

#include "gpio_pin.h"
#include "main.h"

// An SD/SDHC card as a plain block device over SPI: fixed-size blocks
// addressed by index, nothing above that. It owns the card-level protocol
// (SD Physical Layer specification, chapter 7 "SPI Mode") and knows nothing
// about partitions, FAT or files - that layer lives in FatFs and reaches this
// class through the diskio glue in FATFS/Target.
class SdCard {
public:
    // Every card transfers exactly this much per block in SPI mode, whatever
    // its capacity class. ffconf.h pins FatFs to the same number
    // (_MIN_SS/_MAX_SS), so one sector there is one block here.
    static constexpr uint32_t kBlockSize = 512;

    // Diagnostic only - nothing in the read/write path branches on this. The
    // one protocol difference that matters is captured in blockAddressing_
    // below; this exists so the UART log can say which kind of card came up.
    enum class Type : uint8_t { kUnknown, kSdV1, kSdV2, kSdhc };

    // Where the last operation stopped. A failure is never one condition: a
    // card that never answers CMD0 says the bus or the wiring is wrong, while
    // one that answers but never leaves idle in ACMD41 says the bus works and
    // the card does not. Recording the step keeps those apart without the
    // driver logging anything itself - it stays free of the app layer, like
    // the radio and panel drivers.
    //
    // kReady means the last operation finished, so the value is only worth
    // reading after one of the public calls returned false. Commands and their
    // data phases are separate steps throughout: a command the card refuses
    // and a command it accepts before failing to move data are different
    // faults, and one bool cannot say which happened.
    enum class Stage : uint8_t {
        kBusIdle, kGoIdle, kIfCond, kOpCond, kReadOcr, kSetBlockLen,
        kReadCommand, kReadData,
        // Waiting for the card to finish programming is its own step in both
        // directions: a write can fail before its data is sent and after the
        // card has accepted it, and those are different faults.
        kWriteCommand, kWriteBusy, kWriteData,
        // The operation never started, because the card is not up. Its own
        // value so that a refused call cannot report the stage of whatever
        // failed last.
        kNotReady,
        // The operation ran out of its wall-clock budget. Its own value
        // because the step it stopped inside proves nothing: past the deadline
        // the bus is not touched at all, so whatever that step was judging was
        // an idle byte and not the card. spiFaults() tells the two ways to get
        // here apart - a peripheral timing out on every transfer, or a card
        // that is merely slower than the budget allows.
        kBudgetSpent,
        kReady
    };

    SdCard(SPI_HandleTypeDef* hspi, GpioPin cs);

    // Full power-up sequence: 74+ idle clocks with CS high, CMD0, CMD8,
    // ACMD41 until the card leaves idle, CMD58 for the capacity class, then
    // the bus moves from the init rate to the working one. Idempotent by
    // design - it drops back to the slow clock on entry, so the logger can
    // call it again on every remount attempt (docs/spec.md §5) without a
    // separate reset path.
    bool init();

    // One block per call. Multi-block transfers (CMD18/CMD25) are deliberately
    // not implemented: the logger appends one short row per LOG_INTERVAL, so
    // the streaming forms would add a second state machine (their own data
    // tokens, a stop token, mid-stream error recovery) for throughput nothing
    // here needs. The diskio glue loops over these instead.
    //
    // Both return false for every failure alike, and that loses nothing here:
    // the only caller is the diskio glue, and FatFs distinguishes just "not
    // ready" - which ready() already answers - from "error". Anything finer a
    // human needs is in stage() and lastByte() below.
    bool readBlock(uint32_t lba, uint8_t* dst);
    bool writeBlock(uint32_t lba, const uint8_t* src);

    // True while the last operation succeeded, so the card is believed usable.
    // Believed, not known - and that distinction decides how the logger must
    // be written: the remount retry docs/spec.md §5 asks for belongs on a
    // failed FatFs call, never on this flag. A card pulled out mid-run leaves
    // a bus that looks perfectly idle, because the module's pull-up holds MISO
    // high with nothing in the socket, so nothing here can notice a removal
    // before an operation actually fails against it.
    //
    // That retry also belongs on the LOG_INTERVAL the logger already runs on,
    // and not inside the diskio glue: FatFs turns one f_write into several
    // disk_write calls, and a bring-up attempt inside each of them would
    // multiply the budget below by the number of sectors a row touches.
    bool ready() const { return ready_; }
    Type type() const { return type_; }
    Stage stage() const { return stage_; }
    // The byte the step named by stage() judged: an R1 for a command, a data
    // token for a transfer, the bus level for the idle check. Deliberately one
    // field rather than three - they are never meaningful at the same time,
    // and stage() already says which one this is. Written only where a failure
    // is recorded, so like stage() it describes the last failure rather than
    // the last thing that happened. 0xFF means the card produced nothing at
    // all, which is both the loudest diagnostic there is and what a spent
    // budget leaves behind, since nothing is exchanged past the deadline.
    uint8_t lastByte() const { return lastByte_; }
    // Transfers the SPI peripheral itself refused, counted since the last
    // init(). A silent card and a bus that never clocked a single byte look
    // identical from the outside - both leave 0xFF behind - so the two are
    // separated here rather than left to guesswork.
    uint32_t spiFaults() const { return spiFaults_; }

private:
    SPI_HandleTypeDef* hspi_;
    GpioPin cs_;
    bool ready_ = false;
    Type type_ = Type::kUnknown;
    // Nothing has run yet, which is exactly what kNotReady says elsewhere.
    Stage stage_ = Stage::kNotReady;
    uint8_t lastByte_ = 0xFF;
    uint32_t spiFaults_ = 0;
    uint32_t opStart_ = 0;
    uint32_t opBudgetMs_ = 0;
    bool budgetBlown_ = false;
    // Taken from the CCS bit of the OCR (CMD58) at the end of init(). Cards
    // above 2 GB take a block index in the command argument; older SDSC cards
    // take a byte offset, which is exactly what caps them at 4 GB. The whole
    // difference costs one multiplication in readBlock()/writeBlock().
    bool blockAddressing_ = false;

    // Records a failure and returns false, so that every failing path reads
    // `return fail(step, byte)` and cannot express stopping without saying
    // why. Four review passes found the same defect - an operation returning
    // false while stage_ and lastByte_ still described the last step that had
    // *succeeded*, so the log offered a success token as the cause of a
    // failure - and it came back each time because stopping and naming the
    // cause were separate statements that a new exit path could get one of.
    // This is the only writer of lastByte_ anywhere in the class.
    //
    // A spent budget outranks the caller's own diagnosis: past the deadline
    // exchange() hands back idle bytes without touching the bus, so the step
    // calling this was judging something that never came from the card.
    bool fail(Stage stage, uint8_t byte);

    // The verdict for one finished transfer, shared by readBlock() and
    // writeBlock() because both reach it the same way: the budget first, the
    // steps' own conclusion only if there was time for it to mean anything.
    bool concludeTransfer(bool ok);

    // CS high plus the idle clocks the card counts only while deselected, and
    // the bus level they left behind, which is what init()'s idle-line check
    // judges - the same bytes serve both purposes without a second loop.
    // Repeated before every CMD0 retry, not just once at power-up: a card that
    // missed the first attempt has to be met with the same conditions the
    // first one had, not with whatever state the failed attempt left behind.
    uint8_t warmUp();

    // The shared tail of a failed transfer: drain the bus, then stop claiming
    // the card is usable. Both halves belong together - the drain without the
    // withdrawal leaves ready() overstating what is known, and the withdrawal
    // without the drain leaves the next bring-up talking over a card that is
    // still sending.
    void drainAndWithdraw();

    // A whole block's worth of clocks with CS low, given unconditionally at
    // the start of init(). A card interrupted mid-block is still in the middle
    // of it after an MCU reset - its own supply never dropped, only ours
    // restarted - and the two directions look nothing alike from here: an
    // interrupted read keeps driving MISO, while an interrupted write is
    // receiving, drives nothing, and would swallow the bring-up's own commands
    // as the rest of its data. Only the first can be detected, so both are
    // treated: these clocks finish either one.
    void finishOpenBlock();

    // Clocks a card that is still driving MISO until it lets go, stopping as
    // soon as it does. The bounded, opportunistic form of the above, used
    // after a failed transfer: it quietens the bus at once instead of leaving
    // a card streaming until the next remount, which is where finishOpenBlock()
    // does the thorough job.
    bool recoverBus();

    // The command sequence itself, with CS already held low by init() for its
    // whole duration. Split out so init() has exactly one place that releases
    // CS and one that decides what a failure means, instead of repeating both
    // at every step that can go wrong.
    bool bringUp();

    // Byte offset for SDSC, block index for SDHC/SDXC - see blockAddressing_.
    // Shared by readBlock() and writeBlock() so the rule lives in one place.
    uint32_t blockArgument(uint32_t lba) const;

    // Wall-clock budget for one public operation. Per-byte timeouts cannot
    // bound a call on their own: they have to stay generous enough to survive
    // this task being preempted mid-transfer by displayTask's ~9 ms panel
    // refresh, and several hundred of them still add up past the LOG_INTERVAL
    // the logger retries on. One deadline for the whole operation bounds it
    // whatever it is made of, and lets the per-byte value stay preemption-safe.
    //
    // The budget is not the whole bound: loops that were already running go on
    // spinning through their own timeouts on the idle bytes that follow, which
    // puts the real ceiling near 3 s for init() and 1.75 s for a transfer
    // rather than the 2 s and 1 s the constants name. Both leave the worst
    // remount-and-write cycle inside LOG_INTERVAL, which is what the numbers
    // are chosen for.
    void beginOperation(uint32_t budgetMs);

    // One byte out, one byte in - the only place the SPI peripheral is
    // touched, and therefore the only place the budget can be spent, which is
    // why the deadline is latched here. Receiving means sending 0xFF: the card
    // requires MOSI held high while it drives MISO, so HAL_SPI_Receive (which
    // clocks out zeros) must not be used here, unlike in nrf24_receiver.cpp.
    // Past the budget it stops touching the peripheral at all and answers
    // 0xFF, which every loop above already reads as "the card said nothing" -
    // so they unwind on their own terms instead of each needing a bail-out
    // branch. What those loops conclude on the way out is not believed:
    // fail() and concludeTransfer() give the spent budget priority over it.
    uint8_t exchange(uint8_t out);

    void select();
    // CS high plus one more 0xFF byte: the card needs eight further clocks to
    // let go of MISO after being deselected.
    void deselect();

    // Sends a 6-byte command frame (index, 32-bit argument, CRC) and returns
    // R1, or 0xFF if the card never answered. R1 comes back raw rather than as
    // a bool because init() branches on its individual bits: 0x01 idle, 0x00
    // ready, bit 2 illegal command - which is how a v1 card answers CMD8, a
    // branch rather than a failure. It records nothing itself: only the step
    // that asked knows what a given answer means there, so only that step is
    // in a position to call an answer a failure.
    uint8_t sendCommand(uint8_t index, uint32_t arg, uint8_t crc);

    // Reads a bounded number of bytes waiting for the first one with the top
    // bit clear, which is what marks the start of any R1.
    uint8_t waitResponse();

    // The four bytes that follow R1 in an R3 or R7, assembled most significant
    // first. Both responses carry exactly one 32-bit register behind the same
    // shape, so the shape is named once.
    uint32_t readResponseTail();

    // Polls until the card stops holding MISO low, i.e. finishes programming
    // the previous write, and returns the level the line settled at: 0xFF
    // means the card let go, anything else is what it was still stuck at when
    // the time ran out - which is the byte such a failure has to report.
    // Bounded, so a card that never releases the line surfaces as an error
    // rather than as a stalled task.
    uint8_t waitReady(uint32_t timeoutMs);

    // Waits for the 0xFE start token, then kBlockSize bytes followed by the
    // two CRC bytes, which are read and dropped (CRC checking stays off in SPI
    // mode unless CMD59 turns it on).
    bool readData(uint8_t* dst);

    // Start token, kBlockSize bytes, two dummy CRC bytes, then the one-byte
    // data response in which the card says whether it accepted the block. The
    // token is fixed rather than a parameter: the only other one in the
    // specification (0xFC) belongs to the multi-block writes readBlock's
    // comment rules out.
    bool writeData(const uint8_t* src);

    // MX_SPI3_Init() leaves SPI3 at the rate a card requires before it accepts
    // SPI mode; init() raises it once the card is up, and puts it back on
    // every re-entry. Reconfiguring the peripheral mid-run needs no
    // arbitration because the bus is the card's alone - docs/spec.md §2.2
    // leaves the topology to the milestone that implements it, and this one
    // gave SD its own SPI rather than sharing the radio's.
    void setClock(uint32_t prescaler);
    void setSlowClock();
    void setFastClock();
};
