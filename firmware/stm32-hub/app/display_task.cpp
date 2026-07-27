#include "display_task.h"

#include <cstdio>

#include "cmsis_os2.h"
#include "logger_task.h"
#include "main.h"
#include "spi.h"
#include "st7735_display.h"

namespace {

constexpr uint32_t kRefreshIntervalMs = 1000;

St7735Display display(&hspi2,
                      TFT_CS_GPIO_Port,  TFT_CS_Pin,
                      TFT_DC_GPIO_Port,  TFT_DC_Pin,
                      TFT_RST_GPIO_Port, TFT_RST_Pin,
                      TFT_BL_GPIO_Port,  TFT_BL_Pin);

uint32_t tick = 0;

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

    // Scaled text, plus text hard against both extremes: catches off-by-one
    // in setAddressWindow and in the drawText bounds check.
    display.drawText(8, 62, "ST7735S", D::kWhite, D::kBlack, 2);
    display.drawText(2, 2, "TL", D::kGreen, D::kBlack);
    display.drawText(D::kWidth - 14, D::kHeight - 9, "BR", D::kGreen, D::kBlack);
}

} // namespace

void app_display_init(void) {
    if (!display.init()) {
        app_log_direct("ST7735 init reported SPI errors\r\n");
    }

    // Measured before osKernelStart(): nothing can preempt the fill and
    // inflate the figure.
    const uint32_t start = HAL_GetTick();
    display.fillScreen(St7735Display::kBlack);
    const uint32_t elapsedMs = HAL_GetTick() - start;

    char line[48];
    snprintf(line, sizeof(line), "fillScreen: %lu ms\r\n",
             static_cast<unsigned long>(elapsedMs));
    app_log_direct(line);

    drawTestScreen();
    app_log_direct("ST7735 test screen drawn\r\n");
}

void app_display_task(void) {
    // Redraws in place once a second: proves partial updates do not corrupt
    // the address window, and that bg painting leaves no fragments behind.
    char line[16];
    snprintf(line, sizeof(line), "%lu", static_cast<unsigned long>(tick++));
    display.drawText(8, 92, line, St7735Display::kWhite, St7735Display::kBlack, 2);

    osDelay(kRefreshIntervalMs);
}