/*
 * OSEK.h
 *
 * Created on: Jan 24, 2026
 * Author: diego
 */

#ifndef OSEK_H_
#define OSEK_H_

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "fsl_debug_console.h"

/*******************************************************************************
 * Defines
 ******************************************************************************/

#define MAX_TASKS 10
#define STACK_SIZE 512 

typedef enum {
    SUSPENDED = 0,
    READY,
    RUNNING,
    WAITING
} OSEK_TaskState_t;

typedef void (*OSEK_TaskEntry_t)(void);

typedef struct OSEK_Task_s{
    uint32_t           *stack_ptr_pu32;   /* MUST BE FIRST ELEMENT (Offset 0)        */
    uint32_t           *stack_base_pu32;  /* Stores the original top of the stack    */
    uint32_t            delay_ticks_u32;  /* Remaining ticks for OSEK_TaskDelay      */
    uint8_t             priority_u8;
    bool                autostart_b;
    OSEK_TaskState_t    state_e;
    OSEK_TaskEntry_t    task_addr_pf;
    struct OSEK_Task_s *prev_task_sp;
    struct OSEK_Task_s *next_task_sp;
    /* ----- Event fields (osek_event driver) -------------------------------- */
    uint32_t            event_set_mask_u32;  /* Bits that have been SET on this task  */
    uint32_t            event_wait_mask_u32; /* Bits this task is currently waiting for
                                               (0 when not blocked on an event)       */
} OSEK_Task_t;

/*******************************************************************************
 * Prototypes
 ******************************************************************************/
void OSEK_Init(uint32_t tick_rate_hz);
void OSEK_Scheduler(void);
OSEK_Task_t* OSEK_CreateTask(OSEK_TaskEntry_t task_entry_pf, uint8_t task_priority_u8, bool task_autostart_b);

void OSEK_ActivateTask(OSEK_Task_t *task_name_sp);
void OSEK_TerminateTask(void);
void OSEK_ChainTask(OSEK_Task_t *task_name_sp);

void OSEK_TaskDelay(uint32_t ticks_u32);
void OSEK_InitSysTick(uint32_t system_core_clock_hz, uint32_t tick_rate_hz);

/**
 * @brief  Returns a pointer to the currently running task, or NULL when no
 *         task is active (e.g. before the first context switch).
 *         Used by the queue driver to enforce per-queue task permissions.
 */
OSEK_Task_t *OSEK_GetCurrentTask(void);

#endif /* OSEK_H_ */