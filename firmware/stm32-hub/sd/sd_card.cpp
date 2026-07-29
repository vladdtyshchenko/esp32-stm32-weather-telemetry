#include "sd_card.h"

namespace {

// Per byte. It cannot be tight: this task is the lowest-priority one on the
// system, and displayTask can preempt it mid-transfer for the ~9 ms a panel
// refresh takes, which a smaller value would report as a peripheral fault on a
// perfectly healthy bus. Bounding the total is the operation budget's job
// below, not this one's.
constexpr uint32_t kSpiTimeoutMs = 50;

// Wall-clock ceilings for one public operation, chosen so that even a
// peripheral that answers nothing cannot hold the task past the LOG_INTERVAL
// the logger retries on (docs/spec.md §5, §3.4). Bring-up gets the largest
// because ACMD41 alone is allowed a second.
constexpr uint32_t kInitBudgetMs = 2000;
constexpr uint32_t kTransferBudgetMs = 1000;
// The drain after a failure runs on its own budget rather than the remains of
// the one that just ran out - otherwise the recovery a failed operation needs
// most would be the one guaranteed to be skipped.
constexpr uint32_t kRecoveryBudgetMs = 250;

// Command indices. The 0x40 start bits are added in sendCommand(), so these
// read the same way as the tables in the SD Physical Layer specification.
constexpr uint8_t kCmdGoIdle      = 0;    // CMD0  - reset, and enter SPI mode
constexpr uint8_t kCmdSendIfCond  = 8;    // CMD8  - voltage + version probe
constexpr uint8_t kCmdSetBlockLen = 16;   // CMD16 - block length (SDSC only)
constexpr uint8_t kCmdReadSingle  = 17;   // CMD17 - read one block
constexpr uint8_t kCmdWriteSingle = 24;   // CMD24 - write one block
constexpr uint8_t kCmdAppCmd      = 55;   // CMD55 - next command is an ACMD
constexpr uint8_t kCmdReadOcr     = 58;   // CMD58 - read OCR (capacity class)
constexpr uint8_t kAcmdSendOpCond = 41;   // ACMD41 - run initialisation

// Only CMD0 and CMD8 need a real CRC7: they are sent before the card settles
// into SPI mode, where CRC checking is off by default. Everything after them
// takes any byte with the frame's stop bit set.
constexpr uint8_t kCrcGoIdle     = 0x95;
constexpr uint8_t kCrcSendIfCond = 0x87;
constexpr uint8_t kCrcIgnored    = 0xFF;

// R1 flags. 0x00 is the "no flags at all" case, i.e. the card is up.
constexpr uint8_t kR1Ready          = 0x00;
constexpr uint8_t kR1Idle           = 0x01;
constexpr uint8_t kR1IllegalCommand = 0x04;

constexpr uint8_t kTokenStartBlock = 0xFE;
// The card answers a written block with xxx0sss1; only the low five bits carry
// the verdict.
constexpr uint8_t kDataResponseMask = 0x1F;
constexpr uint8_t kDataAccepted     = 0x05;

// A released bus line reads as all ones, which is also what we clock out while
// listening. It therefore means both "nothing to send" and "no answer yet".
constexpr uint8_t kIdleByte = 0xFF;

// CMD8 argument: 2.7-3.6 V in the voltage nibble, plus 0xAA as a check pattern
// the card must echo back.
constexpr uint32_t kIfCondArg = 0x000001AA;
// Only the pattern is judged, deliberately - one byte wide, exactly as wide as
// the byte a failure can report. Judging the voltage nibble too would mean
// deciding on twelve bits while naming eight of them, so a card echoing the
// right pattern at the wrong voltage would fail while the log showed the value
// success requires. Nothing is lost by leaving it out: a card that cannot run
// at the offered voltage does not answer CMD8 at all, and silence is caught
// before this point.
constexpr uint32_t kIfCondPatternMask = 0x000000FF;
// Bit 30 in both directions: in the ACMD41 argument it is HCS, telling the
// card this host understands high capacity; in the OCR that comes back from
// CMD58 it is CCS, the card saying it is one.
constexpr uint32_t kHostCapacitySupport = 0x40000000;
constexpr uint32_t kCardCapacityStatus  = 0x40000000;

// Bytes clocked with CS high before anything else: the card needs at least 74
// clocks to finish its own power-up, and it only counts them while deselected.
constexpr int kWarmUpBytes = 10;
// Recovery budget: one block, its token and CRC, plus slack.
constexpr int kRecoveryBytes = 1024;
// Enough to finish a block in either direction: the start token, the data and
// the CRC, plus the write's one-byte data response and a little slack.
constexpr int kOpenBlockBytes = static_cast<int>(SdCard::kBlockSize) + 8;
// Idle bytes in a row that mean the line is genuinely released. A card still
// streaming a block can emit a lone 0xFF as ordinary payload, so a single one
// proves nothing.
constexpr int kRecoveryIdleRun = 16;
// Some cards miss the very first CMD0 after power-up.
constexpr int kGoIdleAttempts = 8;
// An R1 arrives within a few bytes; past that the card is not answering.
constexpr int kResponseAttempts = 10;

// The specification allows a card one second to complete initialisation, so a
// slower one is genuinely broken rather than merely unhurried.
constexpr uint32_t kInitTimeoutMs = 1000;
// Nac: the specification caps the wait for a read data token at 100 ms. The
// margin is deliberate and costs nothing - it is only ever spent on a read
// that is failing anyway, in the lowest-priority task on the system.
constexpr uint32_t kReadTokenTimeoutMs = 500;
// Nbusy: programming a block, plus margin for a card doing wear levelling.
constexpr uint32_t kBusyTimeoutMs = 500;

// Deadlines are always measured as (now - start), never as (now < start + d):
// the subtraction is what stays correct across the tick counter's wraparound.
bool expired(uint32_t start, uint32_t timeoutMs) {
    return HAL_GetTick() - start >= timeoutMs;
}

} // namespace

SdCard::SdCard(SPI_HandleTypeDef* hspi, GpioPin cs)
    : hspi_(hspi), cs_(cs) {}

void SdCard::beginOperation(uint32_t budgetMs) {
    opStart_ = HAL_GetTick();
    opBudgetMs_ = budgetMs;
    budgetBlown_ = false;
}

bool SdCard::fail(Stage stage, uint8_t byte) {
    // The budget outranks what the caller was about to report. Past the
    // deadline exchange() answers without touching the bus, so the step
    // calling this reached its conclusion by reading idle bytes: its verdict
    // is right about nothing except that the operation is over.
    if (budgetBlown_) {
        stage_ = Stage::kBudgetSpent;
        lastByte_ = kIdleByte;
        return false;
    }

    stage_ = stage;
    lastByte_ = byte;
    return false;
}

uint8_t SdCard::exchange(uint8_t out) {
    // Deliberately not counted as an SPI fault: nothing was asked of the
    // peripheral, so it refused nothing. Stage::kBudgetSpent names this case,
    // and a fault count of zero beside it is the useful reading - it says the
    // card was slow rather than the bus wedged.
    if (budgetBlown_) {
        return kIdleByte;
    }
    // Zero-initialised members make this expire immediately if an exchange
    // ever happens before a beginOperation(), which is the safe direction: the
    // operation reports a spent budget instead of running unbounded.
    if (expired(opStart_, opBudgetMs_)) {
        budgetBlown_ = true;
        return kIdleByte;
    }

    uint8_t in = kIdleByte;
    // A failed transfer leaves `in` at 0xFF, which every caller already reads
    // as "the card said nothing" - so SPI errors need no separate path through
    // the protocol code. They are counted rather than dropped, because "the
    // peripheral never moved a byte" and "the card stayed silent" are the same
    // 0xFF to everything above and completely different faults to a human.
    if (HAL_SPI_TransmitReceive(hspi_, &out, &in, 1, kSpiTimeoutMs) != HAL_OK) {
        ++spiFaults_;
    }
    return in;
}

void SdCard::select() {
    cs_.write(false);
}

void SdCard::deselect() {
    cs_.write(true);
    // Eight more clocks: the card releases MISO only after them, and without
    // this the next transaction starts against a still-driven line.
    exchange(kIdleByte);
}

void SdCard::setClock(uint32_t prescaler) {
    hspi_->Init.BaudRatePrescaler = prescaler;
    // Re-initialising an already-running handle only rewrites the control
    // registers. A failure here needs no branch of its own: every transfer
    // afterwards would time out, which init() already reports.
    HAL_SPI_Init(hspi_);
}

void SdCard::setSlowClock() {
    setClock(SPI_BAUDRATEPRESCALER_128);   // 42 MHz / 128 = 328 kHz
}

void SdCard::setFastClock() {
    // Measured, not guessed: block reads ran 20/20 at every rate from 328 kHz
    // to 10.5 MHz on this harness. Two steps below the top of that sweep, not
    // the top itself - twenty reads on jumper wires are a snapshot of one
    // arrangement, and moving a wire or adding a device eats a margin that
    // costs nothing to keep. The logger writes one short row per LOG_INTERVAL,
    // so nothing above notices the difference.
    setClock(SPI_BAUDRATEPRESCALER_8);     // 42 MHz / 8 = 5.25 MHz
}

uint8_t SdCard::warmUp() {
    cs_.write(true);
    uint8_t level = kIdleByte;
    for (int i = 0; i < kWarmUpBytes; ++i) {
        level = exchange(kIdleByte);
    }
    // The last one clocked: init()'s idle-line check judges the bus at the
    // moment the warm-up ended, which is the moment its first command starts.
    return level;
}

void SdCard::finishOpenBlock() {
    select();
    for (int i = 0; i < kOpenBlockBytes; ++i) {
        exchange(kIdleByte);
    }
    deselect();
}

bool SdCard::recoverBus() {
    select();
    int idleRun = 0;
    for (int i = 0; i < kRecoveryBytes && idleRun < kRecoveryIdleRun; ++i) {
        idleRun = (exchange(kIdleByte) == kIdleByte) ? idleRun + 1 : 0;
    }
    deselect();
    return idleRun >= kRecoveryIdleRun;
}

void SdCard::drainAndWithdraw() {
    // Its own budget, because the one that just failed may be exactly what ran
    // out. The drain still matters then: it is what a card left mid-block
    // needs before anything else will be heard. Starting one also clears the
    // spent-budget flag, which is why every caller records the failure before
    // getting here rather than after.
    beginOperation(kRecoveryBudgetMs);
    recoverBus();

    // Withdrawn regardless of whether the drain looked successful. Judging the
    // card by whether the bus went quiet answers the wrong question in both
    // directions: a card pulled out of the socket leaves a bus that is quiet
    // because nothing is driving it, while one still programming a block is
    // noisy and perfectly healthy. What is actually known here is only that an
    // operation failed, so that is what ready() should reflect - and the cost
    // of being wrong is one bring-up, a few milliseconds once per retry.
    ready_ = false;
}

uint32_t SdCard::blockArgument(uint32_t lba) const {
    return blockAddressing_ ? lba : lba * kBlockSize;
}

uint8_t SdCard::sendCommand(uint8_t index, uint32_t arg, uint8_t crc) {
    // One idle byte of separation before the frame; cards are entitled to a
    // gap between the previous transaction and the next command.
    exchange(kIdleByte);

    exchange(static_cast<uint8_t>(0x40 | index));
    exchange(static_cast<uint8_t>(arg >> 24));
    exchange(static_cast<uint8_t>(arg >> 16));
    exchange(static_cast<uint8_t>(arg >> 8));
    exchange(static_cast<uint8_t>(arg));
    exchange(crc);

    return waitResponse();
}

uint32_t SdCard::readResponseTail() {
    uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
        value = (value << 8) | exchange(kIdleByte);
    }
    return value;
}

uint8_t SdCard::waitResponse() {
    for (int i = 0; i < kResponseAttempts; ++i) {
        const uint8_t r1 = exchange(kIdleByte);
        // Bit 7 is zero in every R1 the card can produce, which is exactly
        // what separates a real answer from the idle line.
        if ((r1 & 0x80) == 0) {
            return r1;
        }
    }
    return kIdleByte;
}

uint8_t SdCard::waitReady(uint32_t timeoutMs) {
    const uint32_t start = HAL_GetTick();
    uint8_t level = kIdleByte;
    do {
        level = exchange(kIdleByte);
    } while (level != kIdleByte && !expired(start, timeoutMs));

    return level;
}

bool SdCard::readData(uint8_t* dst) {
    const uint32_t start = HAL_GetTick();
    uint8_t token = kIdleByte;
    do {
        token = exchange(kIdleByte);
    } while (token == kIdleByte && !expired(start, kReadTokenTimeoutMs));

    if (token != kTokenStartBlock) {
        // Reported whatever it turned out to be: 0xFF means the token never
        // came at all, while a byte with the top four bits zero is an error
        // token whose low bits name the reason. FatFs has no use for the
        // distinction - a person reading the log has.
        return fail(Stage::kReadData, token);
    }

    // Byte at a time rather than one bulk transfer: a block moves in about two
    // milliseconds either way, and the logger touches the card once per
    // LOG_INTERVAL, so the loop that mirrors the protocol wins over the
    // version that needs a 512-byte block of 0xFF to clock out.
    for (uint32_t i = 0; i < kBlockSize; ++i) {
        dst[i] = exchange(kIdleByte);
    }

    // The card always appends CRC16, whether or not checking is enabled; the
    // bytes still have to be clocked out of the way.
    exchange(kIdleByte);
    exchange(kIdleByte);
    return true;
}

bool SdCard::writeData(const uint8_t* src) {
    // A card still programming an earlier block ignores new data, so the wait
    // comes first rather than after the failure.
    const uint8_t busy = waitReady(kBusyTimeoutMs);
    if (busy != kIdleByte) {
        return fail(Stage::kWriteBusy, busy);
    }

    exchange(kTokenStartBlock);
    for (uint32_t i = 0; i < kBlockSize; ++i) {
        exchange(src[i]);
    }
    // CRC placeholders: sent because the frame has the field, not checked.
    exchange(kIdleByte);
    exchange(kIdleByte);

    const uint8_t response = exchange(kIdleByte);
    if ((response & kDataResponseMask) != kDataAccepted) {
        // Reported for the same reason readData() reports its token: the low
        // five bits say whether the card took the block, and if not, whether
        // it blamed CRC (0x0B) or the write itself (0x0D).
        return fail(Stage::kWriteData, response);
    }

    // Accepted only means received. The card holds MISO low while it commits
    // the block, and reporting success before that would be reporting a write
    // that can still fail. A timeout here is reported against the busy step
    // and the level the line was stuck at, never against the response byte
    // above - that one said 0x05, accepted, and naming it as the cause of a
    // failure is exactly the confusion the two fields exist to prevent.
    const uint8_t committing = waitReady(kBusyTimeoutMs);
    if (committing != kIdleByte) {
        return fail(Stage::kWriteBusy, committing);
    }
    return true;
}

bool SdCard::bringUp() {
    uint8_t goIdle = kIdleByte;
    for (int i = 0; i < kGoIdleAttempts && goIdle != kR1Idle; ++i) {
        if (i > 0) {
            // Give the retry the same starting conditions as the first try
            // rather than the wreckage of the one that just failed.
            deselect();
            warmUp();
            select();
        }
        // CMD0 with CS held low is what moves the card from its native SD
        // protocol into SPI mode; the idle flag is the expected answer here,
        // not an error.
        goIdle = sendCommand(kCmdGoIdle, 0, kCrcGoIdle);
    }
    if (goIdle != kR1Idle) {
        return fail(Stage::kGoIdle, goIdle);
    }

    // CMD8 splits the card generations. A v2 card answers R7 and echoes the
    // check pattern; a v1 card has no such command and says so.
    const uint8_t ifCond = sendCommand(kCmdSendIfCond, kIfCondArg, kCrcSendIfCond);

    // Silence has to be caught before the flags are read, because it does not
    // survive being read as flags: 0xFF has the illegal-command bit set like
    // any other bit, so a card that answered nothing would otherwise pass for
    // a v1 card and fail a second later in ACMD41 - naming the wrong command
    // in exactly the way this enum exists to prevent.
    if (ifCond == kIdleByte) {
        return fail(Stage::kIfCond, ifCond);
    }

    const bool v2 = (ifCond == kR1Idle);
    if (v2) {
        // The echoed pattern is what this step judges, so that is what a
        // failure here reports - the R1 above it was a healthy 0x01 and would
        // name the wrong culprit.
        const uint8_t echo =
            static_cast<uint8_t>(readResponseTail() & kIfCondPatternMask);
        // A mismatch means the answer did not come from a card that understood
        // the question - bad wiring, or a card not actually in SPI mode.
        if (echo != (kIfCondArg & kIfCondPatternMask)) {
            return fail(Stage::kIfCond, echo);
        }
    } else if ((ifCond & kR1IllegalCommand) == 0) {
        // Neither a v2 answer nor v1's "no such command".
        return fail(Stage::kIfCond, ifCond);
    }

    // ACMD41 runs the actual initialisation, and the card reports it is still
    // busy by keeping the idle flag set. Every ACMD is two commands on the
    // wire: CMD55 announces it, CMD41 is it.
    const uint32_t hostCapacity = v2 ? kHostCapacitySupport : 0;
    const uint32_t start = HAL_GetTick();
    uint8_t opCond = kR1Idle;
    do {
        sendCommand(kCmdAppCmd, 0, kCrcIgnored);
        opCond = sendCommand(kAcmdSendOpCond, hostCapacity, kCrcIgnored);
    } while (opCond != kR1Ready && !expired(start, kInitTimeoutMs));

    if (opCond != kR1Ready) {
        return fail(Stage::kOpCond, opCond);
    }

    // Only a v2 card can be high capacity, so only there is the OCR worth
    // reading. A v1 card is byte-addressed by definition.
    if (v2) {
        const uint8_t readOcr = sendCommand(kCmdReadOcr, 0, kCrcIgnored);
        if (readOcr != kR1Ready) {
            return fail(Stage::kReadOcr, readOcr);
        }
        blockAddressing_ = (readResponseTail() & kCardCapacityStatus) != 0;
        type_ = blockAddressing_ ? Type::kSdhc : Type::kSdV2;
    } else {
        type_ = Type::kSdV1;
    }

    // Byte-addressed cards have a programmable block length, and nothing above
    // this class would survive it being anything but 512. High-capacity cards
    // have it fixed and ignore the command.
    if (!blockAddressing_) {
        const uint8_t blockLen =
            sendCommand(kCmdSetBlockLen, kBlockSize, kCrcIgnored);
        if (blockLen != kR1Ready) {
            return fail(Stage::kSetBlockLen, blockLen);
        }
    }

    stage_ = Stage::kReady;
    return true;
}

bool SdCard::init() {
    // First, like every public operation - see readBlock(). The clock change
    // below falls inside the budget too, which is where it belongs: it is time
    // this call spends.
    beginOperation(kInitBudgetMs);

    // Re-entry has to start from the same state as the first call: a card
    // swapped while the hub ran is a different card, possibly of another
    // generation, and it comes up at the slow clock like any other.
    ready_ = false;
    type_ = Type::kUnknown;
    blockAddressing_ = false;
    spiFaults_ = 0;
    setSlowClock();

    // Whatever the card was doing when this MCU last stopped, it is still
    // doing: its own supply never dropped, only ours restarted. Both
    // directions have to be finished before the bus can be judged, and only
    // one of them is visible. A card interrupted mid-read goes on driving
    // MISO, which the idle check below would catch on its own; but a card
    // interrupted in a write's data phase is *receiving*, drives nothing, and
    // leaves the line looking perfectly idle while it silently counts the CMD0
    // frames that follow as the remainder of its block. Hence unconditional
    // clocks rather than clocks only when the line looks wrong - the case that
    // needs them most is the one that looks fine.
    //
    // Harmless to a healthy card: MOSI is held high throughout, so there is no
    // start bit and nothing that can be read as a command.
    finishOpenBlock();

    const uint8_t idleLine = warmUp();

    // A deselected card releases MISO, so with a pull-up on the line these
    // warm-up bytes must read as ones. Anything else means the line is being
    // held down by a card that the clocks above did not free, and no command
    // below could ever be heard over it.
    //
    // The pull-up is the module's, not the MCU's - PC11 is left GPIO_NOPULL.
    // That is a property of the board this runs on rather than a rule: the
    // MSP1804's own MISO pull-up turned out not to be populated, which is one
    // of the reasons its socket is not the one in use. If a module without one
    // is ever wired in, this step stops meaning what it says here, and PC11
    // has to supply the pull-up instead.
    if (idleLine != kIdleByte) {
        return fail(Stage::kBusIdle, idleLine);
    }

    select();
    const bool up = bringUp();
    deselect();

    // Asked before the answer above is believed: a bring-up that ran out of
    // time reaches its last step reading idle bytes, which can look like
    // either verdict. Both are then a statement about the clock, not the card.
    if (budgetBlown_) {
        return fail(Stage::kBudgetSpent, kIdleByte);
    }
    if (!up) {
        // bringUp() has already named the step it stopped at.
        return false;
    }

    setFastClock();
    ready_ = true;
    return true;
}

bool SdCard::concludeTransfer(bool ok) {
    // The operation ends when CS goes back up, not at the last protocol byte,
    // so the release clocks in deselect() are inside the budget and can be
    // what trips it. A block that did arrive is then still reported as a
    // failure - correctly: for that byte to cross the deadline the whole
    // transfer must have taken the best part of a second against the two
    // milliseconds it needs, and a card that far out of contract is exactly
    // what the remount is for. Judging before deselect() would only move the
    // dishonesty, letting an overrun call itself a success.
    if (ok && !budgetBlown_) {
        stage_ = Stage::kReady;
        return true;
    }

    // Two ways to be here. A step failed and named itself through fail(), or
    // every step "succeeded" on the idle bytes exchange() hands back past the
    // deadline and named nothing at all - which is the case this line exists
    // for. Naming it before the drain matters: drainAndWithdraw() starts an
    // operation of its own, and that clears the very flag being read here.
    if (budgetBlown_) {
        fail(Stage::kBudgetSpent, kIdleByte);
    }

    // A transfer abandoned before its block was drained leaves the card still
    // sending it, and every later command would be answered into the middle of
    // that stream. One failure would poison every transfer after it until a
    // remount, so the drain belongs here and not only in init().
    drainAndWithdraw();
    return false;
}

bool SdCard::readBlock(uint32_t lba, uint8_t* dst) {
    // The first act of every public operation, ahead of even the readiness
    // check: fail() reads the spent-budget flag, and one left behind by the
    // operation before would relabel a call that never touched the bus - the
    // exact confusion Stage::kNotReady exists to prevent. Beginning here is
    // what keeps that flag from ever being read stale.
    beginOperation(kTransferBudgetMs);

    if (!ready_) {
        return fail(Stage::kNotReady, kIdleByte);
    }

    select();

    const uint8_t r1 = sendCommand(kCmdReadSingle, blockArgument(lba), kCrcIgnored);
    const bool ok = (r1 == kR1Ready) ? readData(dst)
                                     : fail(Stage::kReadCommand, r1);
    deselect();

    return concludeTransfer(ok);
}

bool SdCard::writeBlock(uint32_t lba, const uint8_t* src) {
    // Begun before the readiness check, for the reason readBlock() gives.
    beginOperation(kTransferBudgetMs);

    if (!ready_) {
        return fail(Stage::kNotReady, kIdleByte);
    }

    select();

    const uint8_t r1 = sendCommand(kCmdWriteSingle, blockArgument(lba), kCrcIgnored);
    const bool ok = (r1 == kR1Ready) ? writeData(src)
                                     : fail(Stage::kWriteCommand, r1);
    deselect();

    return concludeTransfer(ok);
}
