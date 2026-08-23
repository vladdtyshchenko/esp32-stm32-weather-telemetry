/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "app.h"
#include "heartbeat_task.h"
#include "logger_task.h"
#include "radio_rx_task.h"
#include "display_task.h"
#include "sd_logger_task.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
/* Needed by the debugger only: OpenOCD reads this value to size its walk over
   pxReadyTasksLists, and without it the task list never builds ("FreeRTOS:
   uxTopUsedPriority is not defined"). FreeRTOS itself never reads the
   variable, so it survives the link only through the reference in
   MX_FREERTOS_Init below - __attribute__((used)) binds the compiler, not the
   linker, and --gc-sections drops any section nothing references. */
const volatile UBaseType_t uxTopUsedPriority __attribute__((used)) = configMAX_PRIORITIES - 1;
/* USER CODE END Variables */
/* Definitions for heartbeatTask */
osThreadId_t heartbeatTaskHandle;
const osThreadAttr_t heartbeatTask_attributes = {
  .name = "heartbeatTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for radioRxTask */
osThreadId_t radioRxTaskHandle;
const osThreadAttr_t radioRxTask_attributes = {
  .name = "radioRxTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityAboveNormal,
};
/* Definitions for loggerTask */
osThreadId_t loggerTaskHandle;
const osThreadAttr_t loggerTask_attributes = {
  .name = "loggerTask",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* Definitions for displayTask */
osThreadId_t displayTaskHandle;
const osThreadAttr_t displayTask_attributes = {
  .name = "displayTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for sdLoggerTask */
osThreadId_t sdLoggerTaskHandle;
const osThreadAttr_t sdLoggerTask_attributes = {
  .name = "sdLoggerTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* Definitions for logQueue */
osMessageQueueId_t logQueueHandle;
const osMessageQueueAttr_t logQueue_attributes = {
  .name = "logQueue"
};
/* Definitions for telemetryStateMutex */
osMutexId_t telemetryStateMutexHandle;
const osMutexAttr_t telemetryStateMutex_attributes = {
  .name = "telemetryStateMutex"
};
/* Definitions for radioIrqSem */
osSemaphoreId_t radioIrqSemHandle;
const osSemaphoreAttr_t radioIrqSem_attributes = {
  .name = "radioIrqSem"
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartHeartbeatTask(void *argument);
void StartRadioRxTask(void *argument);
void StartLoggerTask(void *argument);
void StartDisplayTask(void *argument);
void StartSdLoggerTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* Hook prototypes */
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName);

/* USER CODE BEGIN 4 */
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName)
{
  (void)xTask;
  app_handle_stack_overflow((const char*)pcTaskName);
}
/* USER CODE END 4 */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */
  /* The reference that keeps uxTopUsedPriority in the image. It has to be a
     volatile read: any other expression would be discarded by the compiler
     as pointless long before the linker ever sees the section. */
  (void)uxTopUsedPriority;
  /* USER CODE END Init */
  /* Create the mutex(es) */
  /* creation of telemetryStateMutex */
  telemetryStateMutexHandle = osMutexNew(&telemetryStateMutex_attributes);

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* Create the semaphores(s) */
  /* creation of radioIrqSem */
  radioIrqSemHandle = osSemaphoreNew(1, 0, &radioIrqSem_attributes);

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of logQueue */
  logQueueHandle = osMessageQueueNew (8, sizeof(LogMsg), &logQueue_attributes);

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of heartbeatTask */
  heartbeatTaskHandle = osThreadNew(StartHeartbeatTask, NULL, &heartbeatTask_attributes);

  /* creation of radioRxTask */
  radioRxTaskHandle = osThreadNew(StartRadioRxTask, NULL, &radioRxTask_attributes);

  /* creation of loggerTask */
  loggerTaskHandle = osThreadNew(StartLoggerTask, NULL, &loggerTask_attributes);

  /* creation of displayTask */
  displayTaskHandle = osThreadNew(StartDisplayTask, NULL, &displayTask_attributes);

  /* creation of sdLoggerTask */
  sdLoggerTaskHandle = osThreadNew(StartSdLoggerTask, NULL, &sdLoggerTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartHeartbeatTask */
/**
  * @brief  Function implementing the heartbeatTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartHeartbeatTask */
void StartHeartbeatTask(void *argument)
{
  /* USER CODE BEGIN StartHeartbeatTask */
  /* Infinite loop */
  for(;;)
  {
    app_heartbeat_task();
  }
  /* USER CODE END StartHeartbeatTask */
}

/* USER CODE BEGIN Header_StartRadioRxTask */
/**
* @brief Function implementing the radioRxTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartRadioRxTask */
void StartRadioRxTask(void *argument)
{
  /* USER CODE BEGIN StartRadioRxTask */
  app_radio_rx_enable_irq();
  /* Infinite loop */
  for(;;)
  {
    app_radio_rx_task();
  }
  /* USER CODE END StartRadioRxTask */
}

/* USER CODE BEGIN Header_StartLoggerTask */
/**
* @brief Function implementing the loggerTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartLoggerTask */
void StartLoggerTask(void *argument)
{
  /* USER CODE BEGIN StartLoggerTask */
  /* Infinite loop */
  for(;;)
  {
    app_logger_task();
  }
  /* USER CODE END StartLoggerTask */
}

/* USER CODE BEGIN Header_StartDisplayTask */
/**
* @brief Function implementing the displayTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartDisplayTask */
void StartDisplayTask(void *argument)
{
  /* USER CODE BEGIN StartDisplayTask */
  /* Infinite loop */
  for(;;)
  {
    app_display_task();
  }
  /* USER CODE END StartDisplayTask */
}

/* USER CODE BEGIN Header_StartSdLoggerTask */
/**
* @brief Function implementing the sdLoggerTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartSdLoggerTask */
void StartSdLoggerTask(void *argument)
{
  /* USER CODE BEGIN StartSdLoggerTask */
  /* Infinite loop */
  for(;;)
  {
    app_sd_logger_task();
  }
  /* USER CODE END StartSdLoggerTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

