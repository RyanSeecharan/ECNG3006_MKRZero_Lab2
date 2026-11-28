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

/* Question 3 - Option B */
/* Distinct priorities without priority inheritance */

static const int TASK1_PRIORITY = 3;
static const int TASK2_PRIORITY = 2;
static const int TASK3_PRIORITY = 1;

/* Binary semaphore: No priority inheritance */
static SemaphoreHandle_t xLEDSemaphore = NULL;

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
        if (xSemaphoreTake(xLEDSemaphore, portMAX_DELAY)
            == pdTRUE)
        {
            /* Turn LED ON */
            PORT->Group[GPIO_GROUP_B].OUTSET.reg =
                LED_MASK;

            /* Record starting tick */
            TickType_t xStart = xTaskGetTickCount();

            /* Active waiting: no blocking delay */
            while ((TickType_t)(xTaskGetTickCount()
                   - xStart) < xWaitTicks)
            {
                __NOP();
            }

            /* Release GPIO mutex */
            xSemaphoreGive(xLEDSemaphore);
        }

        /* Yield to another ready task */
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
        if (xSemaphoreTake(xLEDSemaphore, portMAX_DELAY)
            == pdTRUE)
        {
            /* Turn LED OFF */
            PORT->Group[GPIO_GROUP_B].OUTCLR.reg =
                LED_MASK;

            /*
             * Intentional instructional test:
             * retain mutex during the 1-second
             * delay to demonstrate task blocking.
             */
            vTaskDelay(pdMS_TO_TICKS(1000U));

            /* Release GPIO mutex */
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

        /* Block task for 1 second */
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


/*--------------------------------------------------
  Question 3 - Option B

  Create a binary semaphore without
  priority inheritance.
--------------------------------------------------*/

xLEDSemaphore = xSemaphoreCreateBinary();

/* Verify successful semaphore creation */
if (xLEDSemaphore == NULL)
{
    for (;;)
    {
    }
}

/*
 * A newly created binary semaphore is empty.
 * Give it once before starting the scheduler
 * so the first task can acquire it.
 */
if (xSemaphoreGive(xLEDSemaphore) != pdTRUE)
{
    for (;;)
    {
    }
}

    /* Create Task 1 */
    BaseType_t xResult1 = xTaskCreate(
        vTask1,
        "LED_ON",
        TASK_STACK_SIZE,
        NULL,
        (UBaseType_t)TASK1_PRIORITY,
        NULL
    );

    /* Create Task 2 */
    BaseType_t xResult2 = xTaskCreate(
        vTask2,
        "LED_OFF",
        TASK_STACK_SIZE,
        NULL,
        (UBaseType_t)TASK2_PRIORITY,
        NULL
    );

    /* Create Task 3 */
    BaseType_t xResult3 = xTaskCreate(
        vTask3,
        "UART_STATUS",
        TASK_STACK_SIZE,
        NULL,
        (UBaseType_t)TASK3_PRIORITY,
        NULL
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
