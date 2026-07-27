#pragma once

#include "gpio_pin.h"
#include "main.h"
#include "telemetry_packet.h"

class Nrf24Receiver {
public:
    Nrf24Receiver(SPI_HandleTypeDef* hspi, GpioPin ce, GpioPin csn);

    // Configures registers from radio_config.h/telemetry_packet.h,
    // verifies chip presence (write+read-back), raises CE — continuous RX.
    bool init();

    // true only if a VALID packet was actually received this call
    // (passes magic/version/CRC8 in telemetry::deserialize()).
    // false — both when nothing arrived and when garbage/foreign data arrived.
    // Does NOT touch the IRQ line: the caller must call clearInterruptFlags()
    // once per wake-up, before draining. Calling receive() alone leaves RX_DR
    // set, IRQ low, and no further falling edge will ever arrive.
    bool receive(telemetry::TelemetryPacket& packet);

    // Releases the IRQ line by clearing RX_DR|TX_DS|MAX_RT in STATUS.
    // Deliberately independent of the read path — see receive().
    bool clearInterruptFlags();

private:
    SPI_HandleTypeDef* hspi_;
    GpioPin ce_;
    GpioPin csn_;
    bool readRegister(uint8_t reg, uint8_t* buf, size_t len);
    bool writeRegister(uint8_t reg, const uint8_t* buf, size_t len);
    bool readPayload(uint8_t* buf);
    bool sendCommand(uint8_t cmd);
};
