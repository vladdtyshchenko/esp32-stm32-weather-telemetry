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
#include "startup_brightness.h"
#include "backlight_controller.h"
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
osThreadId_t backlightControllerHandle;

static void StartBacklightController(void *argument)
{
  (void)argument;
  app_backlight_controller_task();
}

static const osThreadAttr_t backlightControllerAttributes = {
  .name = "backlightController",
  .stack_size = 256 * 4,
  .priority = osPriorityAboveNormal,
};

static void StartSnapshotTask(void *argument)
{
  (void)argument;
  for (;;)
  {
    app_telemetry_capture_task();
  }
}

static void ResolveStartupBrightness(void *argument)
{
  (void)argument;
  app_startup_brightness_resolve();
  osThreadExit();
}

static const osThreadAttr_t startupBrightnessAttributes = {
  .name = "startupBrightness",
  .stack_size = 256 * 4,
  .priority = osPriorityAboveNormal,
};

static const osThreadAttr_t snapshotTaskAttributes = {
  .name = "snapshotTask",
  .stack_size = 256 * 4,
  .priority = osPriorityAboveNormal,
};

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
/* Time source for the run-time stats. DWT->CYCCNT is the tempting choice
   since it needs no timer, but it counts at 84 MHz and its 32-bit counter
   wraps every 51 s, after which the percentages break: the per-task counters
   hold a full first revolution while the divisor has already restarted from
   zero. TIM5 is 32-bit as well but clocked at 20 kHz, so it wraps once every
   59 hours. 20 kHz is 20 FreeRTOS ticks, inside the recommended 10-100x - a
   slower source would round anything under a millisecond down to nothing. */
void vRunTimeStatsInit(void)
{
  __HAL_RCC_TIM5_CLK_ENABLE();

  /* TIM5 hangs off APB1, and when the APB1 divider is anything but 1 the
     timers run at twice the bus clock. */
  uint32_t timClk = HAL_RCC_GetPCLK1Freq();
  if ((RCC->CFGR & RCC_CFGR_PPRE1) != 0U) { timClk *= 2U; }

  TIM5->PSC = (timClk / 20000U) - 1U;
  TIM5->ARR = 0xFFFFFFFFU;
  TIM5->EGR = TIM_EGR_UG;               /* latch PSC into the shadow register */
  TIM5->CR1 = TIM_CR1_CEN;

  /* Without this, every second spent at a breakpoint is charged to whichever
     task was halted: unlike DWT, an ordinary timer does not stop with the
     core. */
  __HAL_DBGMCU_FREEZE_TIM5();
}

uint32_t ulRunTimeStatsCounter(void)
{
  return TIM5->CNT;
}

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
  if (osThreadNew(StartSnapshotTask, NULL, &snapshotTaskAttributes) == NULL)
  {
    Error_Handler();
  }
  if (osThreadNew(ResolveStartupBrightness, NULL, &startupBrightnessAttributes) == NULL)
  {
    Error_Handler();
  }
  backlightControllerHandle = osThreadNew(StartBacklightController, NULL, &backlightControllerAttributes);
  if (backlightControllerHandle == NULL)
  {
    Error_Handler();
  }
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
  if (!app_radio_rx_init())
  {
    osThreadExit();
    return;
  }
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
  app_display_init();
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

