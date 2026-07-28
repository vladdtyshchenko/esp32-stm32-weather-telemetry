#include "radio_rx_task.h"

#include <cstdint>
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
// 6 s is a conservative value picked for this recovery alone - long enough to
// never fire during normal operation, short enough that a stuck flag cannot
// go unnoticed for long. No relation to STALE_THRESHOLD (docs/spec.md 3.4):
// that one governs when the UI calls the data stale, this one bounds how
// long the driver can stay deaf before it retries clearing the flag - two
// different failure domains that happen to use the same order of magnitude.
constexpr uint32_t kIrqTimeoutMs = 6000;

// The most urgent level from which osSemaphoreRelease() may still be called:
// FreeRTOS traps anything numerically below
// configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY, which FreeRTOSConfig.h sets to
// 5. Re-applied here because app_radio_rx_disable_irq() undoes the enable
// CubeMX generates in MX_GPIO_Init(), and both places must state the same
// priority.
constexpr uint32_t kRadioIrqPreemptPriority = 5;
constexpr uint32_t kRadioIrqSubPriority = 0;

// Decision state for duplicate/gap detection on incoming `seq`. Private to
// this task alone - no mutex needed, since radioRxTask is the only reader
// and writer, unlike TelemetrySnapshot's receivedCount/lossCount
// (telemetry_state.h), which are the published *results* of the decision
// made here, not the decision itself.
bool hasAcceptedSeq = false;  // false until the very first packet is accepted
uint16_t lastAcceptedSeq = 0; // seq of the last accepted (non-duplicate) packet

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
        const bool duplicate = hasAcceptedSeq && packet.seq == lastAcceptedSeq;
        if (!duplicate) {
            // Gap since the last accepted packet, 0 for the normal
            // consecutive case and for the very first packet ever. A seq
            // that went backwards (node restart, or in principle uint16_t
            // wraparound after ~36 h uptime) is deliberately not counted as
            // loss - the two cases are indistinguishable from seq alone, and
            // silently resetting the gap to 0 is the safer failure mode than
            // reporting a huge bogus count from wrapped unsigned arithmetic.
            uint16_t lost = 0;
            if (hasAcceptedSeq && packet.seq > lastAcceptedSeq) {
                lost = packet.seq - lastAcceptedSeq - 1;
            }
            lastAcceptedSeq = packet.seq;
            hasAcceptedSeq = true;
            app_telemetry_publish(packet, lost);
        }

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
