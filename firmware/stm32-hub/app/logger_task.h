#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Queue item type for logQueue (CubeMX FreeRTOS queue "logQueue" is
// declared with this exact type in freertos.c: sizeof(LogMsg)).
typedef struct {
    char text[80];
} LogMsg;

// Queues a line for loggerTask to print asynchronously. Non-blocking:
// silently drops the message if the queue is full rather than stalling
// the calling task (logging must never stall a producer, same principle
// as SD-logger graceful degradation in docs/spec.md).
void app_log(const char* line);

// Prints directly on the calling context, bypassing the queue/task.
// Only for contexts where loggerTask isn't guaranteed to be servicing
// the queue: pre-osKernelStart() init, and the stack-overflow hook
// (kernel/queue state may already be compromised at that point).
void app_log_direct(const char* line);

// Task body for loggerTask (called from freertos.c's StartLoggerTask).
void app_logger_task(void);

#ifdef __cplusplus
}
#endif
