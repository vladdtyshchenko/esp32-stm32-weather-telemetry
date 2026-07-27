#include "radio_rx_task.h"

#include <cstdio>

#include "cmsis_os2.h"
#include "logger_task.h"
#include "main.h"
#include "nrf24_receiver.h"
#include "spi.h"
#include "telemetry_packet.h"
#include "telemetry_state.h"

extern osSemaphoreId_t radioIrqSemHandle;

namespace {

constexpr uint32_t kInitFailHaltDelayMs = 1000;
// Bounded wait instead of osWaitForever - the only recovery from a lost
// falling edge. If the STATUS clear in processIncomingPackets() never reaches
// the chip (a corrupted byte on the wire returns HAL_OK, so this is not even
// detectable here), RX_DR stays set, IRQ stays low, and no later packet can
// produce an edge: the retry would sit behind the very mechanism that broke.
// 6 s is the STALE_THRESHOLD the UI will promise from milestone 9 on
// (3 x SENSOR_INTERVAL, docs/spec.md 3.4), so the radio can never be blind
// for longer than the screen already admits to the user.
constexpr uint32_t kIrqTimeoutMs = 6000;

// The most urgent level from which osSemaphoreRelease() may still be called:
// FreeRTOS traps anything numerically below
// configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY, which FreeRTOSConfig.h sets to
// 5. Re-applied here because app_radio_rx_disable_irq() undoes the enable
// CubeMX generates in MX_GPIO_Init(), and both places must state the same
// priority.
constexpr uint32_t kRadioIrqPreemptPriority = 5;
constexpr uint32_t kRadioIrqSubPriority = 0;

Nrf24Receiver radio(&hspi1,
                    { NRF_CE_GPIO_Port,  NRF_CE_Pin  },
                    { NRF_CSN_GPIO_Port, NRF_CSN_Pin });

void processIncomingPackets(void) {
    // Release IRQ before reading, not after. That ordering is what turns a
    // transient SPI failure in the drain below into a one-cycle hiccup: the
    // flag is already down, so the next packet still produces an edge. A
    // packet landing mid-drain re-asserts RX_DR and costs one spare wake-up
    // with an empty FIFO - harmless.
    if (!radio.clearInterruptFlags()) {
        app_log("NRF24: STATUS clear failed\r\n");
    }

    telemetry::TelemetryPacket packet;
    while (radio.receive(packet)) {
        app_telemetry_publish(packet);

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
    // pulse: it stays low until RX_DR is cleared, which happens once per
    // wake-up at the top of processIncomingPackets(). EXTI triggers on the
    // falling edge alone, so a line already low when this task starts - a warm
    // STM32 reset with the radio still powered is the case where no edge is
    // ever coming - would leave the task waiting forever on a packet that is
    // already sitting in the FIFO. Draining first breaks that cycle on the
    // very first pass; the bounded wait below catches every later missed edge.
    processIncomingPackets();
    osSemaphoreAcquire(radioIrqSemHandle, kIrqTimeoutMs);
}

void app_radio_rx_handle_exti(uint16_t GPIO_Pin) {
    if (GPIO_Pin == NRF_IRQ_Pin_Pin) {
        osSemaphoreRelease(radioIrqSemHandle);
    }
}

void app_radio_rx_disable_irq(void) {
    HAL_NVIC_DisableIRQ(EXTI9_5_IRQn);
}

void app_radio_rx_enable_irq(void) {
    HAL_NVIC_SetPriority(EXTI9_5_IRQn, kRadioIrqPreemptPriority, kRadioIrqSubPriority);
    HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);
}
