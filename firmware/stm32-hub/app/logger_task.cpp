#include "logger_task.h"

#include <cstring>

#include "cmsis_os2.h"
#include "main.h"
#include "usart.h"

extern osMessageQueueId_t logQueueHandle;

namespace {

constexpr uint32_t kUartTimeoutMs = 100;

} // namespace

void app_log_direct(const char* line) {
    HAL_UART_Transmit(&huart2, reinterpret_cast<const uint8_t*>(line), strlen(line), kUartTimeoutMs);
}

void app_log(const char* line) {
    LogMsg msg{};
    strncpy(msg.text, line, sizeof(msg.text) - 1);
    osMessageQueuePut(logQueueHandle, &msg, 0, 0);
}

void app_logger_task(void) {
    LogMsg msg;
    if (osMessageQueueGet(logQueueHandle, &msg, nullptr, osWaitForever) == osOK) {
        app_log_direct(msg.text);
    }
}
