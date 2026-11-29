/*
 * Copyright (c) 2015, Freescale Semiconductor, Inc.
 * Copyright 2016-2025 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/* System */
#include <stdio.h>
#include <math.h>

/* Board / SDK */
#include "fsl_device_registers.h"
#include "fsl_debug_console.h"
#include "board.h"
#include "app.h"

/* OSEK kernel */
#include "OSEK.h"

/* OSEK queue driver (this project) */
#include "osek_queue.h"

/* Peripheral drivers */
#include "timer_driver_mcxn947.h"
#include "dac_driver.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

#define QUEUE_DEPTH     10U         
#define DAC_DEFINITION  4096U     
#define SYSTICK_HZ      1000U        
#define FREQ_CYCLE_MS   2000U       

/* Task priorities — higher number = higher priority */
#define PRIORITY_DAC_TASK        2U
#define PRIORITY_FREQ_CYCLE_TASK 1U

/*******************************************************************************
 * Globals
 ******************************************************************************/
static OSEK_Queue_t *g_example_queue_sp = NULL;

static volatile uint32_t g_t_u32 = 0U;
static volatile uint8_t g_frequency_state_u8 = 0U;
static volatile bool g_timer_can_send_b = true;
static volatile bool g_queue_was_full_b = false;


static timer_ctrl_t g_sensor_timer = {
    .timer_id  = 0U,
    .frequency = 100U
};

/* DAC configuration */
static dac_conf_t g_dac_config = {
    .dac_base     = DAC0,
    .spc_base     = SPC0,
    .dac_type     = kDAC_Type_DAC,
    .dma_enabled  = false,
    .opamp_enabled = true
};

OSEK_Task_t *task_idle_ptr = NULL;
static OSEK_Task_t *g_dac_task_handle_sp        = NULL;
static OSEK_Task_t *g_freq_cycle_task_handle_sp = NULL;

/*******************************************************************************
 * Prototypes
 ******************************************************************************/
static void dac_task(void);
static void task_idle(void);
static void frequency_cycle_task(void);


/*******************************************************************************
 * Code
 ******************************************************************************/

static void change_sensor_frequency(timer_ctrl_t *timer_sp, uint32_t new_freq_hz)
{
    LPTMR_StopTimer(timer_sp->lptmr_base);

    uint32_t period_ticks = CLOCK_SOURCE_LPTMR / new_freq_hz;
    LPTMR_SetTimerPeriod(timer_sp->lptmr_base, period_ticks);
    timer_sp->frequency = new_freq_hz;

    LPTMR_StartTimer(timer_sp->lptmr_base);
}

static void sensor_emulation_callback(void)
{
    uint32_t sensor_data =
        (uint32_t)((DAC_DEFINITION / 2U) * sin(g_t_u32 / 100.0) + (DAC_DEFINITION / 2U));

    g_t_u32++;

    if (g_timer_can_send_b)
    {
        OSEK_Queue_Status_t status = OSEK_QueueSend(g_example_queue_sp, &sensor_data);

        if (status == OSEK_QUEUE_FULL)
        {
            /* Queue saturated — pause the ISR until the consumer drains space */
            PRINTF("Queue FULL! Pausing ISR sends...\r\n");
            g_timer_can_send_b = false;
            g_queue_was_full_b  = true;
        }
    }
}


/*!
 * @brief  dac_task — consumer task (priority PRIORITY_DAC_TASK).
 */
static void dac_task(void)
{
    uint32_t wave_value_u32 = 0U;

    timer_start(&g_sensor_timer);

    while (1)
    {
        OSEK_Queue_Status_t status =
            OSEK_QueueReceive(g_example_queue_sp, &wave_value_u32);

        if (status != OSEK_QUEUE_OK)
        {
           
            PRINTF("Queue empty, waiting...\r\n");
            OSEK_TaskDelay(10U);
        }
        else
        {
            PRINTF("Received value: %u\r\n", wave_value_u32);
            dac_write(&g_dac_config, wave_value_u32);

            /* Re-arm the ISR sender if it was paused due to a full queue */
            if (g_queue_was_full_b)
            {
                if (OSEK_QueueSpacesAvailable(g_example_queue_sp) > 0U)
                {
                    g_timer_can_send_b = true;
                    g_queue_was_full_b  = false;
                    PRINTF("Queue space available, resuming timer sends...\r\n");
                }
            }

            /* Yield for 1 tick so the scheduler can dispatch lower-priority
             * tasks (e.g. frequency_cycle_task) that have become READY.
             * Without this, dac_task would monopolise the CPU on the success
             * path and starve any task with priority < PRIORITY_DAC_TASK,
             * because OSEK is strictly priority-based with no time-slicing. */
            OSEK_TaskDelay(1U);
        }
    }
}


static void frequency_cycle_task(void)
{
    while (1)
    {
     
        OSEK_TaskDelay(FREQ_CYCLE_MS);

        switch (g_frequency_state_u8)
        {
            case 0U:
                
                change_sensor_frequency(&g_sensor_timer, 1000U);
                g_frequency_state_u8 = 1U;
                PRINTF("\n=== EDGE CASE 1: QUEUE FULL MODE (1000 Hz) ===\r\n");
                break;

            case 1U:
                
                change_sensor_frequency(&g_sensor_timer, 5U);
                g_frequency_state_u8 = 2U;
                PRINTF("\n=== EDGE CASE 2: QUEUE EMPTY MODE (5 Hz) ===\r\n");
                break;

            case 2U:
                /* Back to normal operation */
                change_sensor_frequency(&g_sensor_timer, 100U);
                g_frequency_state_u8 = 0U;
                PRINTF("\n=== NORMAL MODE (100 Hz) ===\r\n");
                break;

            default:
                g_frequency_state_u8 = 0U;
                break;
        }
    }
}


/*!
 * @brief Main function
 */
int main(void)
{

    BOARD_InitHardware();
    dac_init(&g_dac_config);

    task_idle_ptr = OSEK_CreateTask(task_idle, 0, true);

    g_dac_task_handle_sp = OSEK_CreateTask(dac_task,
                                            PRIORITY_DAC_TASK,
                                            true);

    g_freq_cycle_task_handle_sp = OSEK_CreateTask(frequency_cycle_task,
                                                   PRIORITY_FREQ_CYCLE_TASK,
                                                   true);

    if (g_dac_task_handle_sp == NULL || g_freq_cycle_task_handle_sp == NULL)
    {
        PRINTF("Task creation failed!\r\n");
        while (1) { ; }
    }

    static OSEK_Task_t *allowed_tasks_sp[1];
    allowed_tasks_sp[0] = g_dac_task_handle_sp;

    g_example_queue_sp = OSEK_Init_Queue(
        0U,                  /* queue_id  */
        QUEUE_DEPTH,         /* capacity  */
        sizeof(uint32_t),    /* item_size */
        allowed_tasks_sp,    /* allow-list: dac_task + ISR context             */
        1U                   /* one entry in allow-list                         */
    );

    if (g_example_queue_sp == NULL)
    {
        PRINTF("Queue creation failed!\r\n");
        while (1) { ; }
    }


    if (timer_init(&g_sensor_timer) != kStatus_Success)
    {
        PRINTF("Timer init failed!\r\n");
        while (1) { ; }
    }

    timer_attach_callback(&g_sensor_timer, sensor_emulation_callback);

    PRINTF("=== NORMAL MODE (100 Hz) ===\r\n");
    PRINTF("Frequency will cycle every 2 s: Normal(100) -> Full(1000) -> Empty(5) -> repeat\r\n\r\n");

    OSEK_Init(SYSTICK_HZ);

    /* Should never reach here */
    for (;;) { ; }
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