#include "st7735_display.h"

#include "st7735_commands.h"
#include "font5x7.h"

namespace {

constexpr uint32_t kSpiTimeoutMs = 100;
constexpr uint8_t  kMaxScale     = 4;

// Fill buffer: 64 pixels. Bigger gives diminishing returns, smaller costs
// more HAL calls. 128 bytes on the task stack.
constexpr size_t kChunkBytes = 128;

// One scaled glyph row: (5 + 1 spacing) columns * kMaxScale * 2 bytes.
constexpr size_t kGlyphRowBytes = (kFontWidth + 1) * kMaxScale * 2;

struct InitStep {
    uint8_t        cmd;
    uint8_t        argCount;
    uint16_t       delayMs;
    const uint8_t* args;
};

constexpr uint8_t kMadctlArgs[] = { 0x00 };  // default orientation, RGB order
constexpr uint8_t kColmodArgs[] = { 0x05 };  // 16 bit/pixel, RGB565

constexpr InitStep kInitSequence[] = {
    { st7735::cmd::kSwreset, 0, 150, nullptr     },
    { st7735::cmd::kSlpout,  0, 120, nullptr     },
    { st7735::cmd::kMadctl,  1,   0, kMadctlArgs },
    { st7735::cmd::kColmod,  1,  10, kColmodArgs },
    { st7735::cmd::kNoron,   0,  10, nullptr     },
    { st7735::cmd::kDispon,  0, 100, nullptr     },
};

}  // namespace

St7735Display::St7735Display(SPI_HandleTypeDef* hspi,
        GPIO_TypeDef* csPort, uint16_t csPin,
        GPIO_TypeDef* dcPort, uint16_t dcPin,
        GPIO_TypeDef* rstPort, uint16_t rstPin,
        GPIO_TypeDef* blPort, uint16_t blPin)
    : hspi_(hspi),
      csPort_(csPort), csPin_(csPin),
      dcPort_(dcPort), dcPin_(dcPin),
      rstPort_(rstPort), rstPin_(rstPin),
      blPort_(blPort), blPin_(blPin) {}

void St7735Display::select() {
    HAL_GPIO_WritePin(csPort_, csPin_, GPIO_PIN_RESET);
}

void St7735Display::deselect() {
    HAL_GPIO_WritePin(csPort_, csPin_, GPIO_PIN_SET);
}

HAL_StatusTypeDef St7735Display::writeCommand(uint8_t cmd) {
    HAL_GPIO_WritePin(dcPort_, dcPin_, GPIO_PIN_RESET);
    return HAL_SPI_Transmit(hspi_, &cmd, 1, kSpiTimeoutMs);
}

HAL_StatusTypeDef St7735Display::writeData(const uint8_t* buf, size_t n) {
    if (n == 0) return HAL_OK;
    HAL_GPIO_WritePin(dcPort_, dcPin_, GPIO_PIN_SET);
    return HAL_SPI_Transmit(hspi_, const_cast<uint8_t*>(buf), n, kSpiTimeoutMs);
}

bool St7735Display::init() {
    bool isWriteSuccess = true;

    setBacklight(false);

    // HAL_Delay rather than osDelay throughout: this runs once at start-up, and
    // HAL_Delay adds an extra tick internally to guarantee its minimum, which
    // osDelay(1) does not — it only waits for the next tick, which may be
    // microseconds away and would undercut the 10 us reset pulse.
    // The cost is a ~390 ms busy-wait; only strictly lower-priority tasks are
    // held off by it, and none of them has a deadline this early.
    HAL_GPIO_WritePin(rstPort_, rstPin_, GPIO_PIN_RESET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(rstPort_, rstPin_, GPIO_PIN_SET);
    HAL_Delay(120);

    select();
    for (const InitStep& step : kInitSequence) {
        if (writeCommand(step.cmd) != HAL_OK) {
            isWriteSuccess = false;
        }
        if (step.argCount > 0 && writeData(step.args, step.argCount) != HAL_OK) {
            isWriteSuccess = false;
        }
        if (step.delayMs > 0) {
            HAL_Delay(step.delayMs);
        }
    }
    deselect();

    fillScreen(kBlack);
    setBacklight(true);
    return isWriteSuccess;
}

// Transmit status is deliberately ignored here and in the drawing calls: only
// init() reports SPI health, because a caller that has to check every fill and
// every glyph would drown in error handling for a bus that either works from
// the first command or not at all.
void St7735Display::setAddressWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    const uint8_t cols[] = {
        0, static_cast<uint8_t>(x0 + kColOffset),
        0, static_cast<uint8_t>(x1 + kColOffset),
    };
    writeCommand(st7735::cmd::kCaset);
    writeData(cols, sizeof(cols));

    const uint8_t rows[] = {
        0, static_cast<uint8_t>(y0 + kRowOffset),
        0, static_cast<uint8_t>(y1 + kRowOffset),
    };
    writeCommand(st7735::cmd::kRaset);
    writeData(rows, sizeof(rows));

    writeCommand(st7735::cmd::kRamwr);
}

void St7735Display::fillScreen(uint16_t color) {
    fillRect(0, 0, kWidth, kHeight, color);
}

void St7735Display::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > kWidth)  { w = kWidth  - x; }
    if (y + h > kHeight) { h = kHeight - y; }
    if (w <= 0 || h <= 0) { return; }

    uint8_t chunk[kChunkBytes];
    for (size_t i = 0; i < kChunkBytes; i += 2) {
        chunk[i]     = static_cast<uint8_t>(color >> 8);
        chunk[i + 1] = static_cast<uint8_t>(color & 0xFF);
    }

    select();
    setAddressWindow(x, y, x + w - 1, y + h - 1);

    uint32_t remaining = static_cast<uint32_t>(w) * h * 2;
    while (remaining > 0) {
        const size_t n = remaining < kChunkBytes ? remaining : kChunkBytes;
        writeData(chunk, n);
        remaining -= n;
    }
    deselect();
}

void St7735Display::drawText(int16_t x, int16_t y, const char* s,
                             uint16_t fg, uint16_t bg, uint8_t scale) {
    if (scale == 0 || scale > kMaxScale) { return; }

    const int16_t boxW = (kFontWidth + 1) * scale;
    const int16_t boxH = kFontHeight * scale;
    uint8_t row[kGlyphRowBytes];

    for (; *s != '\0'; ++s, x += boxW) {
        // A glyph that does not fit horizontally is skipped, but x keeps
        // advancing, so a later one may still land on screen. Vertically
        // nothing can improve — y never changes — so bail out entirely.
        if (x < 0 || x + boxW > kWidth) { continue; }
        if (y < 0 || y + boxH > kHeight) { return; }

        // Anything outside printable ASCII renders as a space. Without the
        // upper bound a stray byte — the two bytes of a UTF-8 'degree' sign,
        // for instance — would index far past the table and draw flash noise.
        const uint8_t code = static_cast<uint8_t>(*s);
        const size_t glyph = (code >= kFontFirstChar && code <= kFontLastChar)
                                 ? static_cast<size_t>(code - kFontFirstChar)
                                 : 0;

        select();
        setAddressWindow(x, y, x + boxW - 1, y + boxH - 1);

        for (int16_t ry = 0; ry < boxH; ++ry) {
            const int16_t fontRow = ry / scale;
            size_t o = 0;
            for (int16_t cx = 0; cx <= kFontWidth; ++cx) {
                const bool on = (cx < kFontWidth) &&
                                ((kFont5x7[glyph][cx] >> fontRow) & 0x01);
                const uint16_t c = on ? fg : bg;
                for (uint8_t k = 0; k < scale; ++k) {
                    row[o++] = static_cast<uint8_t>(c >> 8);
                    row[o++] = static_cast<uint8_t>(c & 0xFF);
                }
            }
            writeData(row, o);
        }
        deselect();
    }
}

void St7735Display::setBacklight(bool on) {
    HAL_GPIO_WritePin(blPort_, blPin_, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}