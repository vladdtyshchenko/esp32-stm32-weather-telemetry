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

uint32_t redrawCount = 0;

// Every element here exists to falsify one specific assumption; nothing is
// decorative. See docs/spec.md milestone 7.
void drawTestScreen(void) {
    using D = St7735Display;

    display.fillScreen(D::kBlack);

    // 1 px border. Wrong GRAM offsets clip one edge and leave a stripe of
    // noise on the opposite one.
    display.fillRect(0, 0, D::kWidth, 1, D::kWhite);
    display.fillRect(0, D::kHeight - 1, D::kWidth, 1, D::kWhite);
    display.fillRect(0, 0, 1, D::kHeight, D::kWhite);
    display.fillRect(D::kWidth - 1, 0, 1, D::kHeight, D::kWhite);

    // Colour bars. A wrong MADCTL BGR bit turns the square under "R" blue.
    display.fillRect(10, 12, 32, 24, D::kRed);
    display.fillRect(48, 12, 32, 24, D::kGreen);
    display.fillRect(86, 12, 32, 24, D::kBlue);
    display.drawText(23, 40, "R", D::kRed,   D::kBlack, 2);
    display.drawText(61, 40, "G", D::kGreen, D::kBlack, 2);
    display.drawText(99, 40, "B", D::kBlue,  D::kBlack, 2);

    // Scaled text, plus text flush against the border in both corners: a
    // one-pixel error in setAddressWindow shows up as a gap or an overlap
    // against a line whose position is already known to be right.
    display.drawText(8, 62, "ST7735S", D::kWhite, D::kBlack, 2);
    // Non-black background over a filled band. Until now every string drew
    // bg equal to the cleared screen, leaving half of spec 2.3's "RGB565
    // foreground/background" requirement structurally untested — and that is
    // the path the colour-coded link status in spec 4 depends on.
    display.fillRect(8, 108, 112, 20, D::kBlue);
    display.drawText(14, 114, "BG", D::kWhite, D::kBlue, 2);
    display.drawText(62, 114, "OK", D::kBlack, D::kGreen, 2);

    // Both strings sit one pixel inside the border: two glyphs at scale 1 are
    // 12 x 7, so "BR" occupies 115..126 / 152..158 against border lines at
    // x=127 and y=159. Touching the border itself would overwrite the very
    // pixels the offset test depends on.
    display.drawText(1, 1, "TL", D::kGreen, D::kBlack);
    display.drawText(D::kWidth - 13, D::kHeight - 8, "BR", D::kGreen, D::kBlack);

    // The 96th glyph: 0x7F must land inside the font table, not one past its
    // end. Formatted through kDegree with %c, which is the path the milestone 8
    // UI will take - a literal escape would prove a route nothing ships.
    char degreeProbe[10];
    snprintf(degreeProbe, sizeof(degreeProbe), "26.3%cC", D::kDegree);
    display.drawText(8, 140, degreeProbe, D::kWhite, D::kBlack, 2);
}

} // namespace

void app_display_init(void) {
    if (!display.init()) {
        app_log_direct("ST7735 init reported SPI errors\r\n");
    }

    drawTestScreen();
    app_log_direct("ST7735 test screen drawn\r\n");
}

void app_display_task(void) {
    // Redraws in place once a second: proves partial updates do not corrupt
    // the address window, and that bg painting leaves no fragments behind.
    char line[16];
    snprintf(line, sizeof(line), "%lu", static_cast<unsigned long>(redrawCount++));
    display.drawText(8, 92, line, St7735Display::kWhite, St7735Display::kBlack, 2);

    TelemetrySnapshot snap{};
    app_telemetry_snapshot(snap);
    // Temporary probe: proves the state module carries packets across the task
    // boundary before any of it reaches the panel. Dies with drawTestScreen()
    // when milestone 8 step 4 draws the real values here.
    char lineTmp[32];
    snprintf(lineTmp, sizeof(lineTmp), "snap valid=%d seq=%u\r\n", snap.valid, snap.packet.seq);
    app_log(lineTmp);

    osDelay(kRefreshIntervalMs);
}
