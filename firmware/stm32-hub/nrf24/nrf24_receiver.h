#pragma once

#include "main.h"
#include "telemetry_packet.h"


class Nrf24Receiver {
public:
    Nrf24Receiver(SPI_HandleTypeDef* hspi,
                  GPIO_TypeDef* cePort, uint16_t cePin,
                  GPIO_TypeDef* csnPort, uint16_t csnPin);

    // Configures registers from radio_config.h/telemetry_packet.h,
    // verifies chip presence (write+read-back), raises CE — continuous RX.
    bool init();

    // true only if a VALID packet was actually received this call
    // (passes magic/version/CRC8 in telemetry::deserialize()).
    // false — both when nothing arrived and when garbage/foreign data arrived.
    bool receive(telemetry::TelemetryPacket& packet);

private:
    SPI_HandleTypeDef* hspi_;
    GPIO_TypeDef* cePort_; 
    uint16_t cePin_; 
    GPIO_TypeDef* csnPort_;
    uint16_t csnPin_;
    bool readRegister(uint8_t reg, uint8_t* buf, size_t len);
    bool writeRegister(uint8_t reg, const uint8_t* buf, size_t len);
    bool readPayload(uint8_t* buf);
    bool sendCommand(uint8_t cmd);
};