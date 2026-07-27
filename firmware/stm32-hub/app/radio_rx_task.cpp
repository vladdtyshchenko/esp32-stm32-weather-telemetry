#include "radio_rx_task.h"

#include <cstdio>

#include "cmsis_os2.h"
#include "logger_task.h"
#include "main.h"
#include "nrf24_receiver.h"
#include "spi.h"
#include "telemetry_packet.h"

extern osSemaphoreId_t radioIrqSemHandle;

namespace {

constexpr uint32_t kInitFailHaltDelayMs = 1000;

Nrf24Receiver radio(&hspi1,
                    { NRF_CE_GPIO_Port,  NRF_CE_Pin  },
                    { NRF_CSN_GPIO_Port, NRF_CSN_Pin });

void processIncomingPackets(void) {
    telemetry::TelemetryPacket packet;
    while (radio.receive(packet)) {
        bool negative = packet.temp_c_x100 < 0;
        int absTemp = negative ? -packet.temp_c_x100 : packet.temp_c_x100;

        char line[80];
        snprintf(line, sizeof(line), "seq=%u temp_c=%s%d.%02d pressure_pa=%lu\r\n",
                 packet.seq, negative ? "-" : "", absTemp / 100, absTemp % 100,
                 static_cast<unsigned long>(packet.pressure_pa));
        app_log(line);
    }
}

} // namespace

void app_radio_rx_init(void) {
    if (!radio.init()) {
        app_log_direct("NRF24 not found\r\n");
        while (true) {
            HAL_Delay(kInitFailHaltDelayMs);
        }
    }
    app_log_direct("NRF24 initialized, listening...\r\n");
}

void app_radio_rx_task(void) {
    // Drain first, then wait. The NRF24 IRQ line is a latched level, not a
    // pulse: it stays low until RX_DR is cleared, and RX_DR is only cleared
    // inside receive(). EXTI triggers on the falling edge alone, so a packet
    // that arrives before radioIrqSemHandle exists - the window between
    // app_init() and MX_FREERTOS_Init() - releases a null semaphore, is lost,
    // and leaves IRQ asserted with no further edge ever coming. Waiting first
    // would then block forever. Draining first breaks that cycle on the very
    // first pass, and covers any other missed edge for free.
    processIncomingPackets();
    osSemaphoreAcquire(radioIrqSemHandle, osWaitForever);
}

void app_radio_rx_handle_exti(uint16_t GPIO_Pin) {
    if (GPIO_Pin == NRF_IRQ_Pin_Pin) {
        osSemaphoreRelease(radioIrqSemHandle);
    }
}
