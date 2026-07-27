#include "display_task.h"

#include <cstdio>

#include "cmsis_os2.h"
#include "logger_task.h"
#include "main.h"
#include "spi.h"
#include "st7735_display.h"
#include "telemetry_state.h"

namespace {

constexpr uint32_t kRefreshIntervalMs = 1000;

St7735Display display(&hspi2,
                      { TFT_CS_GPIO_Port,  TFT_CS_Pin  },
                      { TFT_DC_GPIO_Port,  TFT_DC_Pin  },
                      { TFT_RST_GPIO_Port, TFT_RST_Pin },
                      { TFT_BL_GPIO_Port,  TFT_BL_Pin  });

// Layout lives in one block so milestone 9 can add its zones without hunting
// for numbers inside draw calls. Everything below y = 86 is deliberately left
// empty: that is where spec 4's link status and service line go.
constexpr uint16_t kLabelColor = st7735::rgb565(150, 150, 150);

constexpr int16_t kLabelX      = 6;
constexpr int16_t kTempLabelY  = 6;
constexpr int16_t kPressLabelY = 48;

constexpr int   kTempChars  = 7;    // "-12.3" + degree + 'C'
constexpr uint8_t kTempScale = 3;
constexpr int16_t kTempValueX = 1;
constexpr int16_t kTempValueY = 16;

constexpr int   kPressChars  = 10;  // "1013.2 hPa"
constexpr uint8_t kPressScale = 2;
constexpr int16_t kPressValueX = 7;
constexpr int16_t kPressValueY = 58;

// Panel columns one glyph advances, including the renderer's spacing column.
constexpr int16_t advance(uint8_t scale) {
    return static_cast<int16_t>((st7735::font::kFontWidth + 1) * scale);
}

static_assert(kTempValueX + kTempChars * advance(kTempScale) <= St7735Display::kWidth,
              "temperature field runs off the panel");
static_assert(kPressValueX + kPressChars * advance(kPressScale) <= St7735Display::kWidth,
              "pressure field runs off the panel");
// Both fields are right-aligned numerics, so they share a right edge - which is
// also what puts both decimal points on the same column (x = 55).
static_assert(kTempValueX + kTempChars * advance(kTempScale) ==
                  kPressValueX + kPressChars * advance(kPressScale),
              "value fields must end on the same column");
// drawValues() formats both fields through one buffer sized from this one.
static_assert(kPressChars >= kTempChars,
              "the shared draw buffer must be sized from the widest field");

// Fixed width, always: drawText paints background only in the cells it draws,
// so a shorter value would leave the tail of a longer one on screen.
void formatTemperature(char* out, size_t n, const TelemetrySnapshot& snap) {
    if (!snap.valid) {
        snprintf(out, n, " --.-%cC", St7735Display::kDegree);
        return;
    }

    // The sign is glued to the digits rather than printed as its own column:
    // between -0.9 and 0 the integer part is zero, and "-0" prints as "0".
    const int deci = snap.packet.temp_c_x100 / 10;
    const bool neg = deci < 0;
    const int mag = neg ? -deci : deci;

    char num[8];
    snprintf(num, sizeof(num), "%s%d.%d", neg ? "-" : "", mag / 10, mag % 10);
    snprintf(out, n, "%5s%cC", num, St7735Display::kDegree);
}

void formatPressure(char* out, size_t n, const TelemetrySnapshot& snap) {
    if (!snap.valid) {
        snprintf(out, n, "----.- hPa");
        return;
    }

    // Pa -> hPa * 10, exactly: 98494 Pa -> 9849 -> 984.9 hPa.
    const uint32_t hpaX10 = snap.packet.pressure_pa / 10;
    snprintf(out, n, "%4lu.%lu hPa", static_cast<unsigned long>(hpaX10 / 10),
                                     static_cast<unsigned long>(hpaX10 % 10));
}

void drawFrame(void) {
    display.fillScreen(St7735Display::kBlack);
    display.drawText(kLabelX, kTempLabelY,  "TEMPERATURE", kLabelColor,
                     St7735Display::kBlack);
    display.drawText(kLabelX, kPressLabelY, "PRESSURE", kLabelColor,
                     St7735Display::kBlack);
}

void drawValues(const TelemetrySnapshot& snap) {
    char buf[kPressChars + 1];

    // kTempChars + 1, not sizeof(buf): the buffer is shared with the wider
    // pressure field, and snprintf has to clamp to the temperature's own width.
    formatTemperature(buf, kTempChars + 1, snap);
    display.drawText(kTempValueX, kTempValueY, buf, St7735Display::kWhite,
                     St7735Display::kBlack, kTempScale);

    formatPressure(buf, sizeof(buf), snap);
    display.drawText(kPressValueX, kPressValueY, buf, St7735Display::kWhite,
                     St7735Display::kBlack, kPressScale);
}

} // namespace

void app_display_init(void) {
    if (!display.init()) {
        app_log_direct("ST7735 init reported SPI errors\r\n");
    }

    drawFrame();
    // An empty snapshot reads as valid == false, so the placeholders come from
    // the same path the live values will: no separate "nothing yet" branch.
    drawValues(TelemetrySnapshot{});
    app_log_direct("ST7735 frame drawn\r\n");
}

void app_display_task(void) {
    TelemetrySnapshot snap{};
    app_telemetry_snapshot(snap);
    drawValues(snap);

    osDelay(kRefreshIntervalMs);
}
