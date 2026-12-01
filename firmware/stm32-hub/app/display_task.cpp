#include "display_task.h"

#include <cstdio>

#include "backlight_controller.h"
#include "backlight_pwm.h"

#include <atomic>
#include "cmsis_os2.h"
#include "logger_task.h"
#include "main.h"
#include "spi.h"
#include "sd_logger_task.h"
#include "st7735_display.h"
#include "telemetry_state.h"
#include "startup_brightness.h"

extern "C" osThreadId_t backlightControllerHandle;

namespace {

constexpr uint32_t kRefreshIntervalMs = 1000;
constexpr uint32_t kButtonSampleTicks = 5;
constexpr uint32_t kControlsReady = 1u;
std::atomic<uint8_t> controlLevel{100};

bool userButtonPressed() {
    // B1 shorts PC13 to ground. The board supplies the pull-up.
    return HAL_GPIO_ReadPin(USER_BUTTON_GPIO_Port, USER_BUTTON_Pin) == GPIO_PIN_RESET;
}

St7735Display display(&hspi2,
                      { TFT_CS_GPIO_Port,  TFT_CS_Pin  },
                      { TFT_DC_GPIO_Port,  TFT_DC_Pin  },
                      { TFT_RST_GPIO_Port, TFT_RST_Pin });

// Layout lives in one block so each milestone can add its zones without
// hunting for numbers inside draw calls. Zone 1 (values) sits above y = 86;
// milestone 9 fills the space below it with zone 2 (link status) and zone 3
// (service line) per spec.md §4.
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

// Zone 2 (spec.md §4): link status, OK/STALE, color-coded green/red. Normal
// text size, not zone 1's "large font" - at scale 2 the widest string below
// would not fit the panel (16 * 12px = 192 > 128).
constexpr int16_t kLinkValueX = kLabelX;
constexpr int16_t kLinkValueY = 94;
// "STALE (Ns)" widest case sized from the type, not a "realistic" guess:
// ageMs is uint32_t, so ageMs/1000 tops out at 4294967 (7 digits) however
// long the hub has been up. "STALE (" + 7 digits + "s)" = 16.
constexpr int   kLinkChars   = 16;
constexpr uint8_t kLinkScale = 1;

// Zone 3 (spec.md §4): received-packet counter, loss %, SD status. Two rows,
// not one - "RX:99999+ LOSS:100% SD:---" spelled out in full at scale 1 alone
// needs 26 * 6 = 156px, past the 128px panel.
// receivedCount is uint32_t (10 digits at its true max) but the panel cannot
// fit that many digits at any legible scale, unlike zone 2's age field - so
// the display side saturates the *value* at kServiceMaxRx instead of trying
// to widen the field to match the type. That keeps kServiceChars a real
// upper bound (never just a "realistic" guess that can still be exceeded),
// at the cost of the counter reading "99999+" instead of the exact count
// past that point.
constexpr uint32_t kServiceMaxRx    = 99999;
constexpr int16_t kServiceValueX    = kLabelX;
constexpr int16_t kServiceCountersY = 108;
constexpr int16_t kServiceSdY       = 122;
constexpr int   kServiceChars      = 19;  // "RX:99999+ LOSS:100%"
constexpr uint8_t kServiceScale     = 1;

// The three SD states, padded to one width in the literals themselves rather
// than through padToWidth: drawText paints background only in the cells it
// draws, so "SD:OK" over a previous "SD:INIT" would leave the old tail on the
// panel. The trailing spaces are load-bearing, and the static_asserts below
// keep the three in step if one is ever reworded.
constexpr char kSdInit[]  = "SD:INIT";
constexpr char kSdOk[]    = "SD:OK  ";
constexpr char kSdError[] = "SD:ERR ";
constexpr int  kSdChars   = sizeof(kSdInit) - 1;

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
static_assert(kLinkValueX + kLinkChars * advance(kLinkScale) <= St7735Display::kWidth,
              "link status field runs off the panel");
static_assert(kServiceValueX + kServiceChars * advance(kServiceScale) <= St7735Display::kWidth,
              "service counters field runs off the panel");
static_assert(sizeof(kSdOk) - 1 == kSdChars,
              "every SD state must be padded to the same field width");
static_assert(sizeof(kSdError) - 1 == kSdChars,
              "every SD state must be padded to the same field width");
static_assert(kServiceValueX + kSdChars * advance(kServiceScale) <= St7735Display::kWidth,
              "SD status field runs off the panel");

// Pads/truncates already-formatted text to exactly width characters. Shared
// by drawLinkStatus and formatServiceCounters: drawText paints background
// only in the cells it draws, so a fixed-width field needs both a minimum
// (pad) and a maximum (truncate) - plain snprintf field width alone only
// gives the minimum, never the maximum.
void padToWidth(char* out, size_t n, const char* text, int width) {
    snprintf(out, n, "%-*.*s", width, width, text);
}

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

void drawLinkStatus(const TelemetrySnapshot& snap) {
    const uint32_t now = osKernelGetTickCount();
    const bool stale = snap.isStale(now);

    char text[kLinkChars + 1];
    if (stale) {
        snprintf(text, sizeof(text), "STALE (%lus)",
                 static_cast<unsigned long>(snap.ageMs(now) / 1000));
    } else {
        snprintf(text, sizeof(text), "OK");
    }

    // kLinkChars is sized from ageMs's own type range (docs above), so this
    // is a true upper bound, not a guess - padToWidth here is belt-and-braces
    // for the pad (minimum) side, since truncation should never actually fire.
    char buf[kLinkChars + 1];
    padToWidth(buf, sizeof(buf), text, kLinkChars);

    const uint16_t color = stale ? St7735Display::kRed : St7735Display::kGreen;
    display.drawText(kLinkValueX, kLinkValueY, buf, color, St7735Display::kBlack, kLinkScale);
}

void formatServiceCounters(char* out, size_t n, const TelemetrySnapshot& snap) {
    // Saturate before formatting, not after: %5lu alone would silently widen
    // past 99999 and let the pad/truncate below start eating into LOSS - the
    // exact bug the first fix attempt left in place. Clamping receivedCount
    // itself makes kServiceChars a real upper bound, matching kLinkChars's
    // type-derived guarantee, rather than another "realistic" range that can
    // still be exceeded.
    const bool overflowed = snap.receivedCount > kServiceMaxRx;
    const uint32_t displayRx = overflowed ? kServiceMaxRx : snap.receivedCount;

    char text[kServiceChars + 1];
    snprintf(text, sizeof(text), "RX:%5lu%s LOSS:%3lu%%",
             static_cast<unsigned long>(displayRx), overflowed ? "+" : "",
             static_cast<unsigned long>(snap.lossPercent()));

    padToWidth(out, n, text, kServiceChars);
}

// Text and colour together, from one switch: they describe a single field, and
// splitting them across two would mean a state added later could be given a
// word here and forgotten there. Neither the counters row nor zone 1 is
// coloured, but zone 2 already earns its green and red the same way (§4), and
// a red SD:ERR is the one thing on this panel a person needs to notice from
// across the room. kInit stays white - it is neither good news nor bad.
struct SdField {
    const char* text;
    uint16_t color;
};

// No default, so a state added to the enum stops the build here rather than
// rendering as an existing one - the rule the SD driver's own name tables and
// the switches in sd_logger_task.cpp follow.
SdField sdField(SdStatus status) {
    switch (status) {
        case SdStatus::kInit:  return { kSdInit,  St7735Display::kWhite };
        case SdStatus::kOk:    return { kSdOk,    St7735Display::kGreen };
        case SdStatus::kError: return { kSdError, St7735Display::kRed   };
    }
    return { kSdInit, St7735Display::kWhite };
}

void drawServiceLine(const TelemetrySnapshot& snap) {
    char buf[kServiceChars + 1];
    formatServiceCounters(buf, sizeof(buf), snap);
    display.drawText(kServiceValueX, kServiceCountersY, buf, St7735Display::kWhite,
                     St7735Display::kBlack, kServiceScale);

    const SdField sd = sdField(app_sd_logger_status());
    display.drawText(kServiceValueX, kServiceSdY, sd.text, sd.color,
                     St7735Display::kBlack, kServiceScale);
}

void drawAll(const TelemetrySnapshot& snap) {
    drawValues(snap);
    drawLinkStatus(snap);
    drawServiceLine(snap);
}

} // namespace

void app_display_init(void) {
    if (!display.init()) {
        app_log("ST7735 init reported SPI errors\r\n");
    }

    drawFrame();
    // An empty snapshot reads as valid == false, so the placeholders come from
    // the same path the live values will: no separate "nothing yet" branch.
    drawAll(TelemetrySnapshot{});
    app_backlight_controller_enable(app_startup_brightness_wait());
    app_log("ST7735 frame drawn\r\n");
}

void app_display_task(void) {
    TelemetrySnapshot snap{};
    app_telemetry_snapshot(snap);
    drawAll(snap);

    osDelay(kRefreshIntervalMs);
}

void app_backlight_controller_enable(uint8_t level) {
    backlightPwmSet(level);
    controlLevel.store(level);
    osThreadFlagsSet(backlightControllerHandle, kControlsReady);
}

void app_backlight_controller_task() {
    osThreadFlagsWait(kControlsReady, osFlagsWaitAny, osWaitForever);
    uint32_t now = osKernelGetTickCount();
    brightness::BacklightController controller(controlLevel.load(), userButtonPressed(), now);
    for (;;) {
        osDelayUntil(now + kButtonSampleTicks);
        now = osKernelGetTickCount();
        controller.sample(userButtonPressed(), now, backlightPwmSet,
                          app_sd_logger_request_brightness);
    }
}
