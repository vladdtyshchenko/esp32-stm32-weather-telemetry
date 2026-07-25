#include "app.h"

#include <cstdio>
#include <cstring>

#include "main.h"
#include "spi.h"
#include "usart.h"
#include "nrf24_receiver.h"
#include "telemetry_packet.h"

namespace {

constexpr uint32_t kInitFailHaltDelayMs = 1000;
constexpr uint32_t kUartTimeoutMs = 100;

Nrf24Receiver radio(&hspi1, NRF_CE_GPIO_Port, NRF_CE_Pin, NRF_CSN_GPIO_Port, NRF_CSN_Pin);

void uartPrintLine(const char* line) {
    HAL_UART_Transmit(&huart2, reinterpret_cast<const uint8_t*>(line), strlen(line), kUartTimeoutMs);
}

} // namespace

void app_init(void) {
    if (!radio.init()) {
        uartPrintLine("NRF24 not found\r\n");
        while (true) {
            HAL_Delay(kInitFailHaltDelayMs);
        }
    }
    uartPrintLine("NRF24 initialized, listening...\r\n");
}

void app_loop(void) {
    telemetry::TelemetryPacket packet;
    while (radio.receive(packet)) {
        bool negative = packet.temp_c_x100 < 0;
        int absTemp = negative ? -packet.temp_c_x100 : packet.temp_c_x100;

        char line[80];
        snprintf(line, sizeof(line), "seq=%u temp_c=%s%d.%02d pressure_pa=%lu\r\n",
                 packet.seq, negative ? "-" : "", absTemp / 100, absTemp % 100,
                 static_cast<unsigned long>(packet.pressure_pa));
        uartPrintLine(line);
    }
}
