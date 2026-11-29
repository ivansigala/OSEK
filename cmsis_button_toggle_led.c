/*
 * cmsis_button_toggle_led.c
 * Author: diego
 */

#include "fsl_debug_console.h"
#include "fsl_common.h"
#include "board.h"
#include "app.h"

/* Drivers */
#include "timer_driver_mcxn947.h"

/* OSEK */
#include "OSEK.h"
#include "osek_event.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

#define SYSTICK_HZ        1000U           
#define SENSOR_TIMER_HZ   2U           

#define EVT_SENSOR_READY  OSEK_EVENT_BIT(0)
#define EVT_ERROR         OSEK_EVENT_BIT(1)

/* Task priorities */
#define PRIORITY_IDLE     0U
#define PRIORITY_CONSUMER 1U
#define PRIORITY_PRODUCER 1U

/*******************************************************************************
 * Prototypes
 ******************************************************************************/
static void task_idle(void);
static void task_consumer(void);

/*******************************************************************************
 * Variables
 ******************************************************************************/
static OSEK_Task_t *task_idle_ptr     = NULL;
static OSEK_Task_t *task_consumer_ptr = NULL;
static OSEK_Task_t *task_producer_ptr = NULL;  
static OSEK_Resource_t shared_bus = OSEK_RESOURCE_STATIC_INIT(2U);


static volatile uint32_t shared_sensor_value_u32 = 0U;
static volatile uint32_t write_count_u32          = 0U;

static timer_ctrl_t timer_0 = {
    .timer_id  = 0U,
    .frequency = SENSOR_TIMER_HZ
};

/*******************************************************************************
 * ISR
 ******************************************************************************/

/**
 * @brief  Timer callback: posts EVT_SENSOR_READY to task_consumer every tick.
 */
static void timer_0_callback(void)
{
    OSEK_SetEvent(task_consumer_ptr, EVT_SENSOR_READY);
}

/*******************************************************************************
 * Task bodies
 ******************************************************************************/

/**
 * @brief  Idle task — lowest priority, keeps the CPU quiet between events.
 */
static void task_idle(void)
{
    while (1)
    {
        __WFI();
    }
}

/**
 * @brief  Consumer task — event-driven, wakes on every timer tick.
 */
static void task_consumer(void)
{

    PRINTF("Consumer task started — waiting for events at %u Hz\r\n",
           SENSOR_TIMER_HZ);
    
    OSEK_TaskDelay(1000U); 

    timer_start(&timer_0);

    while (1)
    {

        OSEK_WaitEvent(EVT_SENSOR_READY | EVT_ERROR);

        OSEK_EventMask_t fired = 0U;
        OSEK_GetEvent(OSEK_GetCurrentTask(), &fired);

  
        OSEK_ClearEvent(EVT_SENSOR_READY | EVT_ERROR);

        if (fired & EVT_SENSOR_READY)
        {
            // Enter critical section
            OSEK_GetResource(&shared_bus);

            // Take a local copy when the bus is owned by this task
            uint32_t local_value = shared_sensor_value_u32;

            OSEK_ReleaseResource(&shared_bus);
            // Leave critical section

    
            PRINTF("Consumer read value: %d\r\n", local_value);
        }

        if (fired & EVT_ERROR)
        {
            PRINTF("EVT_ERROR received\r\n");
        }
    }
}

/*!
 * @brief producer task 
 */
void task_producer(void)
{
    while (1)
    {
        OSEK_TaskDelay(500U); 

        // Enter the critical section
        OSEK_GetResource(&shared_bus);

        shared_sensor_value_u32 = write_count_u32 * 100U; 
        write_count_u32++;

        OSEK_ReleaseResource(&shared_bus);

        PRINTF("Producer wrote value: %d  (write #%d)\r\n",
            shared_sensor_value_u32,
            write_count_u32);


    }
}

/*******************************************************************************
 * Main
 ******************************************************************************/

int main(void)
{
    BOARD_InitHardware();


    if (timer_init(&timer_0) != kStatus_Success)
    {
        PRINTF("Timer init failed!\r\n");
        return -1;
    }

    timer_attach_callback(&timer_0, timer_0_callback);


    task_idle_ptr     = OSEK_CreateTask(task_idle,     PRIORITY_IDLE,     true);
    task_consumer_ptr = OSEK_CreateTask(task_consumer, PRIORITY_CONSUMER, true);
    task_producer_ptr = OSEK_CreateTask(task_producer, PRIORITY_PRODUCER, true);



    if (task_idle_ptr == NULL || task_consumer_ptr == NULL || task_producer_ptr == NULL)
    {
        PRINTF("Task creation failed!\r\n");
        return -1;
    }


    OSEK_Init(SYSTICK_HZ);

    while(1)
    {

    }

}