/*
ECNG 3006
Name: Ryan Seecharan
ID No: 816033870
*/

#include <sam.h>
#include <stdint.h>
#include <stddef.h>

#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>

/* Verify baseline scheduling configuration */
#if (configUSE_PREEMPTION != 1)
    #error "Expected preemptive scheduler."
#endif

#if (configUSE_TIME_SLICING != 0)
    #error "Time slicing must be disabled."
#endif

/*--------------------------------------------------
  Hardware definitions
--------------------------------------------------*/

#define GPIO_GROUP_B     1U
#define LED_PIN          10U
#define LED_MASK         (1UL << LED_PIN)

#define UART_BAUD_REG    63019U

/*--------------------------------------------------
  Task configuration
--------------------------------------------------*/

#define TASK_STACK_SIZE  256U

/* Baseline: equal priorities */
static const int TASK1_PRIORITY = 1;
static const int TASK2_PRIORITY = 1;
static const int TASK3_PRIORITY = 1;

/* Shared GPIO binary semaphore */
static SemaphoreHandle_t xLEDSemaphore = NULL;

/* Handles used to identify the three application tasks */
static TaskHandle_t xTask1Handle = NULL;
static TaskHandle_t xTask2Handle = NULL;
static TaskHandle_t xTask3Handle = NULL;

/* Diagnostic GPIO masks */
#define TRACE_TASK1_MASK  (1UL << 11)
#define TRACE_TASK2_MASK  (1UL << 20)
#define TRACE_TASK3_MASK  (1UL << 21)

/*--------------------------------------------------
  Question 4 - Runtime Trace Instrumentation

  D5 / PB11: Task 1 blocking indicator
  D6 / PA20: Task 2 blocking indicator
  D7 / PA21: Task 3 blocking indicator

  HIGH = Monitored blocked interval
  LOW  = Outside monitored blocked interval
--------------------------------------------------*/

static void Trace_GPIO_Init(void)
{
    /* Disable peripheral multiplexing */
    PORT->Group[1].PINCFG[11].reg = 0U;
    PORT->Group[0].PINCFG[20].reg = 0U;
    PORT->Group[0].PINCFG[21].reg = 0U;

    /* Initialize diagnostic outputs LOW */
    PORT->Group[1].OUTCLR.reg =
        TRACE_TASK1_MASK;

    PORT->Group[0].OUTCLR.reg =
        TRACE_TASK2_MASK | TRACE_TASK3_MASK;

    /* Configure diagnostic pins as outputs */
    PORT->Group[1].DIRSET.reg =
        TRACE_TASK1_MASK;

    PORT->Group[0].DIRSET.reg =
        TRACE_TASK2_MASK | TRACE_TASK3_MASK;
}

/*--------------------------------------------------
  Called when a monitored task is about to block
--------------------------------------------------*/

void Q4_TraceBlocked(const void *task)
{
    if (task == NULL)
    {
        return;
    }

    if (task == xTask1Handle)
    {
        PORT->Group[1].OUTSET.reg =
            TRACE_TASK1_MASK;
    }
    else if (task == xTask2Handle)
    {
        PORT->Group[0].OUTSET.reg =
            TRACE_TASK2_MASK;
    }
    else if (task == xTask3Handle)
    {
        PORT->Group[0].OUTSET.reg =
            TRACE_TASK3_MASK;
    }
}

/*--------------------------------------------------
  Called when a task returns to the Ready state
--------------------------------------------------*/

void Q4_TraceReady(const void *task)
{
    if (task == NULL)
    {
        return;
    }

    if (task == xTask1Handle)
    {
        PORT->Group[1].OUTCLR.reg =
            TRACE_TASK1_MASK;
    }
    else if (task == xTask2Handle)
    {
        PORT->Group[0].OUTCLR.reg =
            TRACE_TASK2_MASK;
    }
    else if (task == xTask3Handle)
    {
        PORT->Group[0].OUTCLR.reg =
            TRACE_TASK3_MASK;
    }
}


/*--------------------------------------------------
  Monitor blocking on the shared GPIO semaphore.

  The original callback name is retained for
  compatibility with Q4_Trace.h.
--------------------------------------------------*/

void Q4_TraceMutexWait(const void *queue)
{
    /* Monitor only the shared GPIO semaphore */
    if ((xLEDSemaphore != NULL) &&
        (queue == (const void *)xLEDSemaphore))
    {
        Q4_TraceBlocked(
            (const void *)xTaskGetCurrentTaskHandle()
        );
    }
}

/*--------------------------------------------------
  GPIO initialization
--------------------------------------------------*/

static void GPIO_Init(void)
{
    /* Disable peripheral multiplexing on PB10 */
    PORT->Group[GPIO_GROUP_B]
        .PINCFG[LED_PIN].reg = 0U;

    /* Set initial output LOW */
    PORT->Group[GPIO_GROUP_B].OUTCLR.reg =
        LED_MASK;

    /* Configure PB10 as output */
    PORT->Group[GPIO_GROUP_B].DIRSET.reg =
        LED_MASK;
}


/*--------------------------------------------------
  SERCOM5 UART initialization

  TX: PB22, SERCOM5 PAD[2]
  Baud: 115200, 8N1
  Reference clock: GCLK0, 48 MHz
--------------------------------------------------*/

static void UART_Init(void)
{
    /* Enable the SERCOM5 peripheral bus clock */
    PM->APBCMASK.reg |= PM_APBCMASK_SERCOM5;

    /* Connect SERCOM5 core to GCLK0 */
    GCLK->CLKCTRL.reg =
        GCLK_CLKCTRL_ID_SERCOM5_CORE |
        GCLK_CLKCTRL_GEN_GCLK0 |
        GCLK_CLKCTRL_CLKEN;

    while (GCLK->STATUS.bit.SYNCBUSY)
    {
    }

    /* PB22 uses peripheral function D */
    PORT->Group[1].PMUX[11].reg =
        (PORT->Group[1].PMUX[11].reg & 0xF0U)
        | 0x03U;

    PORT->Group[1].PINCFG[22].bit.PMUXEN = 1U;

    /* Reset the USART peripheral */
    SERCOM5->USART.CTRLA.bit.SWRST = 1U;

    while (SERCOM5->USART.SYNCBUSY.bit.SWRST ||
           SERCOM5->USART.CTRLA.bit.SWRST)
    {
    }

    /* Internal clock, LSB first, TX on PAD[2] */
    SERCOM5->USART.CTRLA.reg =
        SERCOM_USART_CTRLA_MODE_USART_INT_CLK |
        SERCOM_USART_CTRLA_DORD |
        SERCOM_USART_CTRLA_TXPO(1);

    /* Baud-rate register for 115200 baud */
    SERCOM5->USART.BAUD.reg = UART_BAUD_REG;

    /* Enable transmitter; default 8-bit frame */
    SERCOM5->USART.CTRLB.reg =
        SERCOM_USART_CTRLB_TXEN;

    while (SERCOM5->USART.SYNCBUSY.bit.CTRLB)
    {
    }

    /* Enable USART */
    SERCOM5->USART.CTRLA.bit.ENABLE = 1U;

    while (SERCOM5->USART.SYNCBUSY.bit.ENABLE)
    {
    }
}

/*--------------------------------------------------
  UART transmission
--------------------------------------------------*/

static void UART_SendString(const char *message)
{
    while (*message != '\0')
    {
        /* Wait until transmit data register is empty */
        while (!(SERCOM5->USART.INTFLAG.reg &
                 SERCOM_USART_INTFLAG_DRE))
        {
        }

        SERCOM5->USART.DATA.reg =
            (uint16_t)(uint8_t)(*message);

        message++;
    }
}

/*--------------------------------------------------
  Task 1: LED ON and 500 ms active wait
--------------------------------------------------*/


static void vTask1(void *pvParameters)
{
    (void)pvParameters;

    const TickType_t xWaitTicks =
        pdMS_TO_TICKS(500U);

    for (;;)
    {
        /* Acquire the shared GPIO semaphore */
        if (xSemaphoreTake(xLEDSemaphore,
                           portMAX_DELAY) == pdTRUE)
        {
            /* Turn LED ON */
            PORT->Group[GPIO_GROUP_B].OUTSET.reg =
                LED_MASK;

            /* Record starting tick */
            TickType_t xStart = xTaskGetTickCount();

            /* Active wait for 500 ms */
            while ((TickType_t)(xTaskGetTickCount()
                   - xStart) < xWaitTicks)
            {
                __NOP();
            }

            /* Release the shared GPIO semaphore */
            xSemaphoreGive(xLEDSemaphore);
        }

        /* Yield to the scheduler */
        taskYIELD();
    }
}


/*--------------------------------------------------
  Task 2: LED OFF and 1-second task delay
--------------------------------------------------*/


static void vTask2(void *pvParameters)
{
    (void)pvParameters;

    for (;;)
    {
        /* Acquire the shared GPIO semaphore */
        if (xSemaphoreTake(xLEDSemaphore,
                           portMAX_DELAY) == pdTRUE)
        {
            /* Turn LED OFF */
            PORT->Group[GPIO_GROUP_B].OUTCLR.reg =
                LED_MASK;

            /*
             * Retain the synchronization object
             * during the delay for comparison
             * with the Q4 mutex implementation.
             */
            vTaskDelay(pdMS_TO_TICKS(1000U));

            /* Release the shared GPIO semaphore */
            xSemaphoreGive(xLEDSemaphore);
        }

        taskYIELD();
    }
}


/*--------------------------------------------------
  Task 3: UART status transmission
--------------------------------------------------*/

static void vTask3(void *pvParameters)
{
    (void)pvParameters;

    for (;;)
    {
        UART_SendString("Task 3: System Running\r\n");

        vTaskDelay(pdMS_TO_TICKS(1000U));
    }
}

/*--------------------------------------------------
  Application entry point
--------------------------------------------------*/

void app_start(void)
{
    /* Initialize hardware */
    GPIO_Init();
    UART_Init();
    Trace_GPIO_Init();

    /* Create shared GPIO mutex */
    xLEDSemaphore = xSemaphoreCreateMutex();

    /*--------------------------------------------------
    Question 5 - Binary Semaphore Initialization
    --------------------------------------------------*/

    /* Create a binary semaphore */
    xLEDSemaphore = xSemaphoreCreateBinary();

    /* Verify successful semaphore creation */
    if (xLEDSemaphore == NULL)
    {
        for (;;)
    {
        /* Semaphore creation failed */
    }
    }

    /*
     * A newly created binary semaphore is empty.
    * Give it once to indicate that the shared
    * GPIO resource is initially available.
    */

    if (xSemaphoreGive(xLEDSemaphore) != pdTRUE)
    {
        for (;;)
    {
        /* Semaphore initialization failed */
    }
    }

    /* Create Task 1 and retain its handle */
    BaseType_t xResult1 = xTaskCreate(
    vTask1,
    "LED_ON",
    TASK_STACK_SIZE,
    NULL,
    (UBaseType_t)TASK1_PRIORITY,
    &xTask1Handle
);

    /* Create Task 2 and retain its handle */
    BaseType_t xResult2 = xTaskCreate(
    vTask2,
    "LED_OFF",
    TASK_STACK_SIZE,
    NULL,
    (UBaseType_t)TASK2_PRIORITY,
    &xTask2Handle
);

    /* Create Task 3 and retain its handle */
    BaseType_t xResult3 = xTaskCreate(
    vTask3,
    "UART_STATUS",
    TASK_STACK_SIZE,
    NULL,
    (UBaseType_t)TASK3_PRIORITY,
    &xTask3Handle
);


    /* Verify all tasks were created */
    if ((xResult1 != pdPASS) ||
        (xResult2 != pdPASS) ||
        (xResult3 != pdPASS))
    {
        for (;;)
        {
        }
    }

    /* Start the FreeRTOS scheduler */
    vTaskStartScheduler();

    /* Scheduler should never return */
    for (;;)
    {
    }
}
