/*
 * Copyright 2024 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "fsl_debug_console.h"
#include "fsl_common.h"
#include "fsl_ctimer.h"
#include "fsl_inputmux.h"
#include "pin_mux.h"
#include "board.h"
#include "app.h"

#include "gpio_driver_mcxn947.h"
#include "OSEK.h"

/*******************************************************************************
 * Defines
 ******************************************************************************/
#define TICK_RATE_HZ 200U

/* --- Soft UART RX (8N1, 9600 baud) ----------------------------------------
 * CTIMER1 is clocked from PLL0 at 150 MHz (see hardware_init.c), giving:
 * bit_time_ticks = 150_000_000 / 9600 = 15625 ticks/bit
 * The capture (CTIMER0) detects the falling edge of the start bit; CTIMER1
 * match channels are then used to sample each data bit at its midpoint.
 */
#define CTIMER1_CLOCK_HZ      150000000U
#define UART_BAUD_RATE        9600U
#define UART_BIT_TICKS        (CTIMER1_CLOCK_HZ / UART_BAUD_RATE)
#define UART_HALF_BIT_TICKS   (UART_BIT_TICKS / 2U)
#define UART_DATA_BITS        8U
#define UART_NUM              3U

#define CTIMER_CLOCK_HZ 150000000U

#define TICKS_PER_BIT   (CTIMER_CLOCK_HZ / UART_BAUD_RATE)       // ~15625
#define TICKS_HALF_BIT  ((CTIMER_CLOCK_HZ / UART_BAUD_RATE) / 2) // ~7812

/* --- Software PWM ---------------------------------------------------------
 * SysTick runs at TICK_RATE_HZ (200 Hz -> 5 ms/tick). PWM_PERIOD_TICKS
 * controls the PWM frequency: 20 ticks * 5 ms = 100 ms -> ~10 Hz PWM with
 * 5 % duty resolution. The received UART byte (0..255) is mapped linearly
 * to 0..PWM_PERIOD_TICKS so the full byte range maps to 0..100 % duty.
 */
#define PWM_PERIOD_TICKS      20U

typedef struct {
    uint8_t bit_count; // Tracks how many bits we have read (0 to 8)
    uint8_t rx_data;   // The assembled byte
} virt_uart_t;

    /*******************************************************************************
     * Prototypes
     ******************************************************************************/
static void task_pwm1(void);
static void task_pwm2(void);
static void task_pwm3(void);
static void task_uart1(void);
static void task_uart2(void);
static void task_uart3(void);
static void task_idle(void);

void init_ctimer_capture(void* callback);
void init_ctimer_output_compare(void* callback);

virt_uart_t uart1_rx = {0};
virt_uart_t uart2_rx = {0};
virt_uart_t uart3_rx = {0};

/*******************************************************************************
 * Variables
 ******************************************************************************/
/* Task pointers */
OSEK_Task_t *task_pwm1_ptr = NULL;
OSEK_Task_t *task_pwm2_ptr = NULL;
OSEK_Task_t *task_pwm3_ptr = NULL;
OSEK_Task_t *task_uart1_ptr = NULL;
OSEK_Task_t *task_uart2_ptr = NULL;
OSEK_Task_t *task_uart3_ptr = NULL;
OSEK_Task_t *task_idle_ptr = NULL;

// CMSIS global variable that holds the current core clock frequency
extern uint32_t SystemCoreClock; 

gpio_ctrl_t button_gpio = {
    .gpio_base = GPIO0,
    .port_base = PORT0,
    .pin = EXAMPLE_BUTTON_PIN,
    .dir = gpio_input
};

gpio_ctrl_t pwm1_gpio = {
    .gpio_base = GPIO0,
    .port_base = PORT0,
    .pin = PIN24,
    .dir = gpio_output
};

gpio_ctrl_t pwm2_gpio = {
    .gpio_base = GPIO0,
    .port_base = PORT0,
    .pin = PIN25,
    .dir = gpio_output
};

gpio_ctrl_t pwm3_gpio = {
    .gpio_base = GPIO0,
    .port_base = PORT0,
    .pin = PIN26,
    .dir = gpio_output
};

gpio_ctrl_t uart1_pin = {
    .gpio_base = GPIO0,
    .port_base = PORT0,
    .pin = 30U, 
    .dir = gpio_input
};

gpio_ctrl_t uart2_pin = {
    .gpio_base = GPIO0,
    .port_base = PORT0,
    .pin = 29U, 
    .dir = gpio_input
};

gpio_ctrl_t uart3_pin = {
    .gpio_base = GPIO0,
    .port_base = PORT0,
    .pin = 28U, 
    .dir = gpio_input
};

/* Global time stamps */
uint32_t g_last_time_uart1 = 0;
uint32_t g_last_time_uart2 = 0;
uint32_t g_last_time_uart3 = 0;

volatile uint32_t g_pwm1_on_delay = 10;
volatile uint32_t g_pwm1_off_delay = 10;
volatile uint32_t g_pwm2_on_delay = 10;
volatile uint32_t g_pwm2_off_delay = 10;
volatile uint32_t g_pwm3_on_delay = 10;
volatile uint32_t g_pwm3_off_delay = 10;

/*******************************************************************************
 * Code
 ******************************************************************************/

void ctimer_capture_callback(uint32_t flags)
{   
    __disable_irq();
    
    // (Channel 0 / UART 1) 
    if ((flags & kCTIMER_Capture0Flag) != 0U)
    {
        CTIMER_DisableInterrupts(CTIMER0, kCTIMER_Capture0InterruptEnable);
        g_last_time_uart1 = CTIMER_GetCaptureValue(CTIMER0, kCTIMER_Capture_0);
        OSEK_ActivateTask(task_uart1_ptr);
    }

    // (Channel 1 / UART 2)
    if ((flags & kCTIMER_Capture1Flag) != 0U)
    {
        CTIMER_DisableInterrupts(CTIMER0, kCTIMER_Capture1InterruptEnable);
        g_last_time_uart2 = CTIMER_GetCaptureValue(CTIMER0, kCTIMER_Capture_1);
        OSEK_ActivateTask(task_uart2_ptr);
    }

    // (Channel 2 / UART 3)
    if ((flags & kCTIMER_Capture2Flag) != 0U)
    {
        CTIMER_DisableInterrupts(CTIMER0, kCTIMER_Capture2InterruptEnable);
        g_last_time_uart3 = CTIMER_GetCaptureValue(CTIMER0, kCTIMER_Capture_2);
        OSEK_ActivateTask(task_uart3_ptr);
    }
    
    __enable_irq();
}

void ctimer_compare_callback(uint32_t flags)
{   
    // (Match 0 / UART 1)
    if ((flags & kCTIMER_Match0Flag) != 0U)
    {
        uint32_t pin_state = gpio_read_input(&uart1_pin);

        if (uart1_rx.bit_count < 8) 
        {
            if (pin_state) {
                uart1_rx.rx_data |= (1 << uart1_rx.bit_count);
            }
            uart1_rx.bit_count++;
            CTIMER1->MR[kCTIMER_Match_0] += TICKS_PER_BIT;
        } 
        else 
        {
            CTIMER_DisableInterrupts(CTIMER1, kCTIMER_Match0InterruptEnable);
            
            if (pin_state == 1) {
                g_pwm1_on_delay = (uart1_rx.rx_data * PWM_PERIOD_TICKS) / 255;
                g_pwm1_off_delay = PWM_PERIOD_TICKS - g_pwm1_on_delay;
                
                if(g_pwm1_on_delay == 0) {
                    g_pwm1_on_delay = 1;
                    g_pwm1_off_delay = PWM_PERIOD_TICKS - 1;
                } else if (g_pwm1_off_delay == 0) {
                    g_pwm1_off_delay = 1;
                    g_pwm1_on_delay = PWM_PERIOD_TICKS - 1;
                }
            }

            CTIMER_ClearStatusFlags(CTIMER0, kCTIMER_Capture0Flag);
            CTIMER_EnableInterrupts(CTIMER0, kCTIMER_Capture0InterruptEnable);
        }
    }

    // (Match 1 / UART 2)
    if ((flags & kCTIMER_Match1Flag) != 0U)
    {
        uint32_t pin_state = gpio_read_input(&uart2_pin);

        if (uart2_rx.bit_count < 8) 
        {
            if (pin_state) {
                uart2_rx.rx_data |= (1 << uart2_rx.bit_count); 
            }
            uart2_rx.bit_count++;
            CTIMER1->MR[kCTIMER_Match_1] += TICKS_PER_BIT;
        } 
        else 
        {
            CTIMER_DisableInterrupts(CTIMER1, kCTIMER_Match1InterruptEnable);
            
            if (pin_state == 1) {
                g_pwm2_on_delay = (uart2_rx.rx_data * PWM_PERIOD_TICKS) / 255;
                g_pwm2_off_delay = PWM_PERIOD_TICKS - g_pwm2_on_delay;
                
                if(g_pwm2_on_delay == 0) {
                    g_pwm2_on_delay = 1;
                    g_pwm2_off_delay = PWM_PERIOD_TICKS - 1;
                } else if (g_pwm2_off_delay == 0) {
                    g_pwm2_off_delay = 1;
                    g_pwm2_on_delay = PWM_PERIOD_TICKS - 1;
                }
            }
            
            CTIMER_ClearStatusFlags(CTIMER0, kCTIMER_Capture1Flag);
            CTIMER_EnableInterrupts(CTIMER0, kCTIMER_Capture1InterruptEnable);
        }
    }

    // (Match 2 / UART 3)
    if ((flags & kCTIMER_Match2Flag) != 0U)
    {
        uint32_t pin_state = gpio_read_input(&uart3_pin);

        if (uart3_rx.bit_count < 8) 
        {
            if (pin_state) {
                uart3_rx.rx_data |= (1 << uart3_rx.bit_count);
            }
            uart3_rx.bit_count++;
            CTIMER1->MR[kCTIMER_Match_2] += TICKS_PER_BIT;
        } 
        else 
        {
            CTIMER_DisableInterrupts(CTIMER1, kCTIMER_Match2InterruptEnable);
            
            if (pin_state == 1) {
                g_pwm3_on_delay = (uart3_rx.rx_data * PWM_PERIOD_TICKS) / 255;
                g_pwm3_off_delay = PWM_PERIOD_TICKS - g_pwm3_on_delay;
                
                if(g_pwm3_on_delay == 0) {
                    g_pwm3_on_delay = 1;
                    g_pwm3_off_delay = PWM_PERIOD_TICKS - 1;
                } else if (g_pwm3_off_delay == 0) {
                    g_pwm3_off_delay = 1;
                    g_pwm3_on_delay = PWM_PERIOD_TICKS - 1;
                }
            }
            
            CTIMER_ClearStatusFlags(CTIMER0, kCTIMER_Capture2Flag);
            CTIMER_EnableInterrupts(CTIMER0, kCTIMER_Capture2InterruptEnable);
        }
    }
}

/*!
 * @brief Task UART 1 - handles virtual uart 1 9600 baud
 */
static void task_uart1(void)
{
    uart1_rx.bit_count = 0;
    uart1_rx.rx_data = 0;

    uint32_t match_time = g_last_time_uart1 + TICKS_HALF_BIT + TICKS_PER_BIT;
    
    CTIMER1->MR[kCTIMER_Match_0] = match_time;
    
    CTIMER_ClearStatusFlags(CTIMER1, kCTIMER_Match0Flag);
    CTIMER_EnableInterrupts(CTIMER1, kCTIMER_Match0InterruptEnable);
    
    OSEK_TerminateTask();
}

/*!
 * @brief Task UART 2 - handles virtual uart 2 9600 baud
 */
static void task_uart2(void)
{
    uart2_rx.bit_count = 0;
    uart2_rx.rx_data = 0;

    uint32_t match_time = g_last_time_uart2 + TICKS_HALF_BIT + TICKS_PER_BIT;
    
    CTIMER1->MR[kCTIMER_Match_1] = match_time;
    
    CTIMER_ClearStatusFlags(CTIMER1, kCTIMER_Match1Flag);
    CTIMER_EnableInterrupts(CTIMER1, kCTIMER_Match1InterruptEnable);
    
    OSEK_TerminateTask();
}

/*!
 * @brief Task UART 3 - handles virtual uart 3 9600 baud
 */
static void task_uart3(void)
{
    uart3_rx.bit_count = 0;
    uart3_rx.rx_data = 0;

    uint32_t match_time = g_last_time_uart3 + TICKS_HALF_BIT + TICKS_PER_BIT;
    
    CTIMER1->MR[kCTIMER_Match_2] = match_time;
    
    CTIMER_ClearStatusFlags(CTIMER1, kCTIMER_Match2Flag);
    CTIMER_EnableInterrupts(CTIMER1, kCTIMER_Match2InterruptEnable);
    
    OSEK_TerminateTask();
}

/*!
 * @brief Main function
 */
int main(void)
{
    BOARD_InitHardware();

    gpio_init(&button_gpio);
    gpio_init(&pwm1_gpio);
    gpio_init(&pwm2_gpio);
    gpio_init(&pwm3_gpio);

    /* Create tasks with strict priority levels */
    task_idle_ptr = OSEK_CreateTask(task_idle, 0, true); // Priority 0
    task_pwm1_ptr = OSEK_CreateTask(task_pwm1, 1, true);
    task_pwm2_ptr = OSEK_CreateTask(task_pwm2, 2, true);
    task_pwm3_ptr = OSEK_CreateTask(task_pwm3, 3, true);
    task_uart1_ptr = OSEK_CreateTask(task_uart1, 4, false);
    task_uart2_ptr = OSEK_CreateTask(task_uart2, 5, false);
    task_uart3_ptr = OSEK_CreateTask(task_uart3, 6, false);

    init_ctimer_capture(ctimer_capture_callback);
    init_ctimer_output_compare(ctimer_compare_callback);

    /* Initialize the OS */
    OSEK_Init(TICK_RATE_HZ);

    while (1)
    {
    }
}

/*!
 * @brief Task PWM 1
 */
static void task_pwm1(void)
{
    while(1) 
    {
        gpio_set_output(&pwm1_gpio, 1); 
        OSEK_TaskDelay(g_pwm1_on_delay); 
        
        gpio_set_output(&pwm1_gpio, 0);
        OSEK_TaskDelay(g_pwm1_off_delay);
    }
}

/*!
 * @brief Task PWM 2
 */
static void task_pwm2(void)
{
    while(1) 
    {
        gpio_set_output(&pwm2_gpio, 1);
        OSEK_TaskDelay(g_pwm2_on_delay); 
        
        gpio_set_output(&pwm2_gpio, 0);
        OSEK_TaskDelay(g_pwm2_off_delay);
    }
}

/*!
 * @brief Task PWM 3
 */
static void task_pwm3(void)
{
    while(1) 
    {
        gpio_set_output(&pwm3_gpio, 1);
        OSEK_TaskDelay(g_pwm3_on_delay); 
        
        gpio_set_output(&pwm3_gpio, 0);
        OSEK_TaskDelay(g_pwm3_off_delay);
    }
}

/*!
 * @brief Idle Task - Runs when all other tasks are waiting
 */
static void task_idle(void)
{
    while(1) 
    {
        __WFI(); 
    }
}

void init_ctimer_output_compare(void* callback)
{
    ctimer_config_t config;
    static ctimer_callback_t ctimer_callbacks[1];
    ctimer_callbacks[0] = (ctimer_callback_t)callback;

    CTIMER_GetDefaultConfig(&config);
    CTIMER_Init(CTIMER1, &config);
    CTIMER_RegisterCallBack(CTIMER1, ctimer_callbacks, kCTIMER_SingleCallback);

    EnableIRQ(CTIMER1_IRQn);
    CTIMER_StartTimer(CTIMER1);
}

void init_ctimer_capture(void* callback)
{
    ctimer_config_t config;
    static ctimer_callback_t ctimer_callbacks[1];
    ctimer_callbacks[0] = (ctimer_callback_t)callback;

    CTIMER_GetDefaultConfig(&config);
    CTIMER_Init(CTIMER0, &config);
    CTIMER_RegisterCallBack(CTIMER0, ctimer_callbacks, kCTIMER_SingleCallback);

    INPUTMUX->CTIMER0CAP0 = INPUTMUX_CTIMER0CAP0_INP(2U);
    INPUTMUX->CTIMER0CAP1 = INPUTMUX_CTIMER0CAP1_INP(1U);
    INPUTMUX->CTIMER0CAP2 = INPUTMUX_CTIMER0CAP2_INP(0U);

    CTIMER_SetupCapture(CTIMER0, kCTIMER_Capture_0, kCTIMER_Capture_FallEdge, true);
    CTIMER_SetupCapture(CTIMER0, kCTIMER_Capture_1, kCTIMER_Capture_FallEdge, true);
    CTIMER_SetupCapture(CTIMER0, kCTIMER_Capture_2, kCTIMER_Capture_FallEdge, true);

    EnableIRQ(CTIMER0_IRQn);
    CTIMER_StartTimer(CTIMER0);
}