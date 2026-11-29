/*
 * OSEK.c
 *
 * Created on: Jan 24, 2026
 * Author: diego
 */

#include "OSEK.h"

/*******************************************************************************
 * Global variables
 ******************************************************************************/
static OSEK_Task_t * volatile g_actual_task_sp = NULL;
OSEK_Task_t * volatile g_next_task_sp = NULL;

static OSEK_Task_t *g_head_task_sp = NULL; 
/* Only referenced from inline assembly: "used" keeps them in optimized builds */
static uint32_t g_main_link_register __attribute__((used)) = 0;
static uint32_t g_main_stack_pointer __attribute__((used)) = 0;

/* Static memory pools to avoid malloc */
static OSEK_Task_t g_task_tcb_pool[MAX_TASKS];
/* The ARM procedure call standard needs the stack pointer on an 8-byte boundary */
static uint32_t    g_task_stack_pool[MAX_TASKS][STACK_SIZE] __attribute__((aligned(8)));
static uint8_t     g_task_count = 0;

/*******************************************************************************
 * Functions BASIC API
 ******************************************************************************/

__attribute__((naked)) void OSEK_ReturnToMain(void) {
    __asm volatile (
        "ldr r1, =g_main_stack_pointer \n"
        "ldr sp, [r1] \n"                  
        "ldr r1, =g_main_link_register \n"
        "ldr r0, [r1] \n"                  
        "bx r0 \n"                         
    );
}

void OSEK_Init(uint32_t tick_rate_hz) {
    /* r0 holds tick_rate_hz, so the copy goes through r2/r3 and both are
     * declared as clobbered */
    __asm volatile (
        "mov r2, sp\n"
        "ldr r3, =g_main_stack_pointer\n"
        "str r2, [r3]\n"
        "mov r2, lr\n"
        "ldr r3, =g_main_link_register\n"
        "str r2, [r3]\n"
        : : : "r2", "r3", "memory"
    );

    OSEK_InitSysTick(SystemCoreClock, tick_rate_hz);
    OSEK_Scheduler(); 
}

void OSEK_Scheduler(void) {
    __disable_irq(); 

    OSEK_Task_t *search_iterator_sp       = g_head_task_sp;
    OSEK_Task_t *highest_priority_task_sp = NULL;
    uint8_t      max_priority_found_u8    = 0U;
    bool         task_found               = false;

    while (search_iterator_sp != NULL) {
        if (search_iterator_sp->state_e == READY || search_iterator_sp->state_e == RUNNING) {
            if (!task_found || search_iterator_sp->priority_u8 > max_priority_found_u8) {
                max_priority_found_u8 = search_iterator_sp->priority_u8;
                highest_priority_task_sp = search_iterator_sp;
                task_found = true;
            }
        }
        search_iterator_sp = search_iterator_sp->next_task_sp;
    }

    if (highest_priority_task_sp != NULL) {
        if ((g_actual_task_sp == NULL) || 
            (g_actual_task_sp->state_e == SUSPENDED) ||
            (g_actual_task_sp->state_e == WAITING) ||
            (highest_priority_task_sp->priority_u8 > g_actual_task_sp->priority_u8)) {

            g_next_task_sp = highest_priority_task_sp;
            g_next_task_sp->state_e = RUNNING;

            if (g_actual_task_sp != NULL && g_actual_task_sp->state_e == RUNNING) {
                g_actual_task_sp->state_e = READY;
            }

            __enable_irq(); 

            // Force the context switch by pending the SysTick exception manually
            if (__get_IPSR() != 15) {
                *((volatile uint32_t *)0xE000ED04) = (1 << 26); // Set PENDSTSET
            }
            return;
        }
    } else {
        if (g_actual_task_sp != NULL && (g_actual_task_sp->state_e == SUSPENDED || g_actual_task_sp->state_e == WAITING)) {
            g_actual_task_sp = NULL; 
            __enable_irq();
            if (__get_IPSR() == 0) {
                extern void OSEK_ReturnToMain(void);
                OSEK_ReturnToMain();
            }
            return;
        }
    }
    
    __enable_irq();
}

OSEK_Task_t* OSEK_CreateTask(OSEK_TaskEntry_t task_name_fp, uint8_t task_priority_u8, bool task_autostart_b) {
    if (g_task_count >= MAX_TASKS) return NULL;

    OSEK_Task_t *new_task_sp = &g_task_tcb_pool[g_task_count];
    uint32_t *task_stack = g_task_stack_pool[g_task_count];
    g_task_count++;

    new_task_sp->next_task_sp = NULL;
    new_task_sp->prev_task_sp = NULL;

    uint32_t *top_of_stack = task_stack + STACK_SIZE;
    new_task_sp->stack_base_pu32     = top_of_stack;
    new_task_sp->delay_ticks_u32     = 0U;
    new_task_sp->event_set_mask_u32  = 0U;
    new_task_sp->event_wait_mask_u32 = 0U;

    new_task_sp->task_addr_pf = task_name_fp;
    new_task_sp->priority_u8  = task_priority_u8;
    new_task_sp->autostart_b  = task_autostart_b;
    new_task_sp->state_e      = task_autostart_b ? READY : SUSPENDED;
    
    // --- 1. FAKE HARDWARE EXCEPTION FRAME (8 words) ---
    *(--top_of_stack) = 0x01000000;                     // xPSR (Set Thumb bit)
    *(--top_of_stack) = ((uint32_t)task_name_fp) | 1;   // PC (Task Entry)
    *(--top_of_stack) = (uint32_t)OSEK_TerminateTask;   // LR (Return Trap)
    for(int i = 0; i < 5; i++) { *(--top_of_stack) = 0; } // R12, R3, R2, R1, R0

    // --- 2. FAKE SOFTWARE EXCEPTION FRAME (10 words) ---
    *(--top_of_stack) = 0xFFFFFFF9;                     // LR (EXC_RETURN value)
    for(int i = 0; i < 9; i++) { *(--top_of_stack) = 0; } // R11 down to R3

    new_task_sp->stack_ptr_pu32 = top_of_stack;

    if(g_head_task_sp == NULL) {
        g_head_task_sp = new_task_sp;
    } else {
        OSEK_Task_t *iterator_task_sp = g_head_task_sp;
        while(iterator_task_sp->next_task_sp != NULL) {
            iterator_task_sp = iterator_task_sp->next_task_sp;
        }
        iterator_task_sp->next_task_sp = new_task_sp;
        new_task_sp->prev_task_sp      = iterator_task_sp;
    }

    return new_task_sp;
}

void OSEK_ActivateTask(OSEK_Task_t *task_name_sp) {
    __disable_irq(); 
    if(task_name_sp == NULL) { __enable_irq(); return; }

    if (task_name_sp->state_e == SUSPENDED) {
        uint32_t *top_of_stack = task_name_sp->stack_base_pu32;

        *(--top_of_stack) = 0x01000000;                     // xPSR
        *(--top_of_stack) = ((uint32_t)task_name_sp->task_addr_pf) | 1; // PC
        *(--top_of_stack) = (uint32_t)OSEK_TerminateTask;   // LR
        for(int i = 0; i < 5; i++) { *(--top_of_stack) = 0; }

        *(--top_of_stack) = 0xFFFFFFF9;                     // EXC_RETURN
        for(int i = 0; i < 9; i++) { *(--top_of_stack) = 0; }

        task_name_sp->stack_ptr_pu32     = top_of_stack;
        /* Fresh activation — clear any stale event state */
        task_name_sp->event_set_mask_u32  = 0U;
        task_name_sp->event_wait_mask_u32 = 0U;
    }

    if(g_actual_task_sp != NULL && g_actual_task_sp->state_e == RUNNING) {
        g_actual_task_sp->state_e = READY;
    }
    
    task_name_sp->state_e = READY;
    __enable_irq(); 

    OSEK_Scheduler(); // Scheduler will safely handle the context pend
}

void OSEK_TerminateTask(void) {
    __disable_irq(); 
    if(g_actual_task_sp == NULL) { __enable_irq(); return; }

    g_actual_task_sp->state_e = SUSPENDED;
    __enable_irq();

    OSEK_Scheduler();
}

OSEK_Task_t *OSEK_GetCurrentTask(void) {
    return g_actual_task_sp;
}

void OSEK_ChainTask(OSEK_Task_t *task_name_sp) {
    __disable_irq(); 
    if(task_name_sp == NULL) { __enable_irq(); return; }

    if(g_actual_task_sp != NULL) {
        g_actual_task_sp->state_e = SUSPENDED;
    }

    if (task_name_sp->state_e == SUSPENDED) {
        uint32_t *top_of_stack = task_name_sp->stack_base_pu32;

        *(--top_of_stack) = 0x01000000;
        *(--top_of_stack) = ((uint32_t)task_name_sp->task_addr_pf) | 1;
        *(--top_of_stack) = (uint32_t)OSEK_TerminateTask;
        for(int i = 0; i < 5; i++) { *(--top_of_stack) = 0; }

        *(--top_of_stack) = 0xFFFFFFF9;
        for(int i = 0; i < 9; i++) { *(--top_of_stack) = 0; }

        task_name_sp->stack_ptr_pu32     = top_of_stack;
        /* Fresh chain — clear any stale event state */
        task_name_sp->event_set_mask_u32  = 0U;
        task_name_sp->event_wait_mask_u32 = 0U;
    }

    task_name_sp->state_e = READY;
    __enable_irq(); 

    OSEK_Scheduler();
}

/*******************************************************************************
 * Functions TIMER BASED API
 ******************************************************************************/

__attribute__((naked)) void SysTick_Handler(void) {
    __asm volatile (
        "push {r3-r11, lr} \n"         // 10 registers for strict 8-byte alignment

        "mov r0, #0 \n"
        "msr msplim, r0 \n"

        "bl OSEK_SysTick_Update \n" 

        "ldr r0, =g_actual_task_sp \n"
        "ldr r1, [r0] \n"              
        
        "ldr r2, =g_next_task_sp \n"
        "ldr r3, [r2] \n"              
        
        "cmp r1, r3 \n"
        "beq systick_exit \n"          

        "cbz r1, skip_save_systick \n" 
        "str sp, [r1] \n"              
        
        "skip_save_systick: \n"
        "str r3, [r0] \n"              
        "ldr sp, [r3] \n"              

        "systick_exit: \n"
        "pop {r3-r11, lr} \n"          
        "bx lr \n"                     // Hardware pops the remaining 8
    );
}

void OSEK_InitSysTick(uint32_t system_core_clock_hz, uint32_t tick_rate_hz) {
    SysTick_Config(system_core_clock_hz / tick_rate_hz); 
}

void OSEK_TaskDelay(uint32_t ticks_u32) {
    __disable_irq(); 

    if (g_actual_task_sp != NULL && ticks_u32 > 0) {
        g_actual_task_sp->state_e = WAITING;
        g_actual_task_sp->delay_ticks_u32 = ticks_u32;
        __enable_irq(); 
        OSEK_Scheduler(); 
    } else {
        __enable_irq();
    }
}

void OSEK_SysTick_Update(void) {
    // Only advance time if the timer naturally hit zero (ignores manual pending)
    if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) {
        OSEK_Task_t *iterator_sp = g_head_task_sp;

        while (iterator_sp != NULL) {
            if (iterator_sp->state_e == WAITING) {
                if (iterator_sp->delay_ticks_u32 > 0) {
                    iterator_sp->delay_ticks_u32--;
                    if (iterator_sp->delay_ticks_u32 == 0) {
                        iterator_sp->state_e = READY;
                    }
                }
            }
            iterator_sp = iterator_sp->next_task_sp;
        }
    }
    OSEK_Scheduler(); 
}