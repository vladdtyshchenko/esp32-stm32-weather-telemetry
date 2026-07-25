#include "nrf24_receiver.h"
#include "radio_config.h"

namespace {

// NRF24L01 command bytes (datasheet §8.3.1, Table 20)
constexpr uint8_t kCmdReadReg   = 0x00; // R_REGISTER, OR with 5-bit reg addr
constexpr uint8_t kCmdWriteReg  = 0x20; // W_REGISTER, OR with 5-bit reg addr
constexpr uint8_t kCmdReadRxPayload = 0x61;
constexpr uint8_t kCmdFlushRx   = 0xE2;

// Register addresses used here (datasheet §9.1, Table 27)
constexpr uint8_t kRegConfig     = 0x00;
constexpr uint8_t kRegEnAa       = 0x01;
constexpr uint8_t kRegEnRxAddr   = 0x02;
constexpr uint8_t kRegSetupAw    = 0x03;
constexpr uint8_t kRegSetupRetr  = 0x04;
constexpr uint8_t kRegRfCh       = 0x05;
constexpr uint8_t kRegRfSetup    = 0x06;
constexpr uint8_t kRegStatus     = 0x07;
constexpr uint8_t kRegRxAddrP1   = 0x0B;
constexpr uint8_t kRegRxPwP1     = 0x12;
constexpr uint8_t kRegFifoStatus = 0x17;

constexpr uint8_t kFifoStatusRxEmpty = 0x01;
constexpr uint8_t kStatusClearAll    = 0x70; // RX_DR|TX_DS|MAX_RT
constexpr uint8_t kStatusClearRxDr   = 0x40;

constexpr uint32_t kSpiTimeoutMs = 100;

} // namespace

Nrf24Receiver::Nrf24Receiver(SPI_HandleTypeDef* hspi,
                              GPIO_TypeDef* cePort, uint16_t cePin,
                              GPIO_TypeDef* csnPort, uint16_t csnPin)
    : hspi_(hspi), cePort_(cePort), cePin_(cePin),
      csnPort_(csnPort), csnPin_(csnPin) {}

bool Nrf24Receiver::writeRegister(uint8_t reg, const uint8_t* buf, size_t len) {
    uint8_t cmd = kCmdWriteReg | (reg & 0x1F);
    HAL_GPIO_WritePin(csnPort_, csnPin_, GPIO_PIN_RESET);
    bool ok = HAL_SPI_Transmit(hspi_, &cmd, 1, kSpiTimeoutMs) == HAL_OK;
    if (ok && len > 0) {
        ok = HAL_SPI_Transmit(hspi_, const_cast<uint8_t*>(buf), len, kSpiTimeoutMs) == HAL_OK;
    }
    HAL_GPIO_WritePin(csnPort_, csnPin_, GPIO_PIN_SET);
    return ok;
}

bool Nrf24Receiver::readRegister(uint8_t reg, uint8_t* buf, size_t len) {
    uint8_t cmd = kCmdReadReg | (reg & 0x1F);
    HAL_GPIO_WritePin(csnPort_, csnPin_, GPIO_PIN_RESET);
    bool ok = HAL_SPI_Transmit(hspi_, &cmd, 1, kSpiTimeoutMs) == HAL_OK;
    if (ok) {
        ok = HAL_SPI_Receive(hspi_, buf, len, kSpiTimeoutMs) == HAL_OK;
    }
    HAL_GPIO_WritePin(csnPort_, csnPin_, GPIO_PIN_SET);
    return ok;
}

bool Nrf24Receiver::readPayload(uint8_t* buf) {
    uint8_t cmd = kCmdReadRxPayload;
    HAL_GPIO_WritePin(csnPort_, csnPin_, GPIO_PIN_RESET);
    bool ok = HAL_SPI_Transmit(hspi_, &cmd, 1, kSpiTimeoutMs) == HAL_OK;
    if (ok) {
        ok = HAL_SPI_Receive(hspi_, buf, telemetry::kPacketSize, kSpiTimeoutMs) == HAL_OK;
    }
    HAL_GPIO_WritePin(csnPort_, csnPin_, GPIO_PIN_SET);
    return ok;
}


bool Nrf24Receiver::init() {
    HAL_GPIO_WritePin(cePort_, cePin_, GPIO_PIN_RESET); // CE low while configuring

    uint8_t config = 0x0F; // PWR_UP | PRIM_RX | EN_CRC | CRCO(16-bit)
    writeRegister(kRegConfig, &config, 1);

    uint8_t enAa = 0x02; // ENAA_P1
    writeRegister(kRegEnAa, &enAa, 1);

    uint8_t enRxAddr = 0x02; // ERX_P1
    writeRegister(kRegEnRxAddr, &enRxAddr, 1);

    uint8_t setupAw = 0x03; // 5-byte addresses
    writeRegister(kRegSetupAw, &setupAw, 1);

    uint8_t setupRetr = (telemetry::kAutoRetransmitDelay << 4) | telemetry::kAutoRetransmitCount;
    writeRegister(kRegSetupRetr, &setupRetr, 1);

    uint8_t rfSetup = 0x06; // 1 Mbps, 0 dBm (PA_MAX)
    writeRegister(kRegRfSetup, &rfSetup, 1);

    writeRegister(kRegRxAddrP1, telemetry::kPipeAddress, 5);

    uint8_t rxPw = static_cast<uint8_t>(telemetry::kPacketSize);
    writeRegister(kRegRxPwP1, &rxPw, 1);

    uint8_t channel = telemetry::kRadioChannel;
    writeRegister(kRegRfCh, &channel, 1);

    // Chip-presence check: read the channel back.
    uint8_t channelReadback = 0;
    if (!readRegister(kRegRfCh, &channelReadback, 1) || channelReadback != telemetry::kRadioChannel) {
        return false;
    }

    writeRegister(kRegStatus, &kStatusClearAll, 1); // clear stale power-on flags
    HAL_GPIO_WritePin(csnPort_, csnPin_, GPIO_PIN_RESET);
    uint8_t flush = kCmdFlushRx;
    HAL_SPI_Transmit(hspi_, &flush, 1, kSpiTimeoutMs);
    HAL_GPIO_WritePin(csnPort_, csnPin_, GPIO_PIN_SET);

    HAL_GPIO_WritePin(cePort_, cePin_, GPIO_PIN_SET); // CE high -> continuous RX
    return true;
}

bool Nrf24Receiver::receive(telemetry::TelemetryPacket& packet) {
    uint8_t fifoStatus = 0;
    if (!readRegister(kRegFifoStatus, &fifoStatus, 1) || (fifoStatus & kFifoStatusRxEmpty)) {
        return false; // SPI read failed, or nothing pending
    }

    uint8_t raw[telemetry::kPacketSize];
    if (!readPayload(raw)) {
        return false;
    }

    writeRegister(kRegStatus, &kStatusClearRxDr, 1); // clear RX_DR

    return telemetry::deserialize(raw, telemetry::kPacketSize, packet);
}