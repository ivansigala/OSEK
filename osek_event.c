/*
 * 
 */

#include "osek_event.h"

OSEK_Event_Status_t OSEK_SetEvent(OSEK_Task_t *task_sp, OSEK_EventMask_t mask)
{
    if (task_sp == NULL || mask == 0U)
    {
        return OSEK_EVENT_ERROR;
    }

    __disable_irq();

    /* Post the event bits */
    task_sp->event_set_mask_u32 |= mask;


    if ((task_sp->state_e == WAITING) &&
        (task_sp->delay_ticks_u32 == 0U) &&
        ((task_sp->event_set_mask_u32 & task_sp->event_wait_mask_u32) != 0U))
    {
        task_sp->event_wait_mask_u32 = 0U;  
        task_sp->state_e             = READY;
    }

    __enable_irq();


    OSEK_Scheduler();

    return OSEK_EVENT_OK;
}


OSEK_Event_Status_t OSEK_ClearEvent(OSEK_EventMask_t mask)
{
    if (mask == 0U)
    {
        return OSEK_EVENT_ERROR;
    }

    OSEK_Task_t *task_sp = OSEK_GetCurrentTask();
    if (task_sp == NULL)
    {
        return OSEK_EVENT_ERROR;
    }

    __disable_irq();
    task_sp->event_set_mask_u32 &= ~mask;
    __enable_irq();

    return OSEK_EVENT_OK;
}


OSEK_Event_Status_t OSEK_WaitEvent(OSEK_EventMask_t mask)
{
    if (mask == 0U)
    {
        return OSEK_EVENT_ERROR;
    }

    __disable_irq();

    OSEK_Task_t *task_sp = OSEK_GetCurrentTask();
    if (task_sp == NULL)
    {
        __enable_irq();
        return OSEK_EVENT_ERROR;
    }

    if ((task_sp->event_set_mask_u32 & mask) != 0U)
    {
        __enable_irq();
        return OSEK_EVENT_OK;
    }


    task_sp->event_wait_mask_u32 = mask;
    task_sp->delay_ticks_u32     = 0U;  
    task_sp->state_e             = WAITING;

    __enable_irq();

    OSEK_Scheduler();

    return OSEK_EVENT_OK;
}


OSEK_Event_Status_t OSEK_GetEvent(const OSEK_Task_t *task_sp,
                                   OSEK_EventMask_t  *mask_out)
{
    if (task_sp == NULL || mask_out == NULL)
    {
        return OSEK_EVENT_ERROR;
    }

    __disable_irq();
    *mask_out = task_sp->event_set_mask_u32;
    __enable_irq();

    return OSEK_EVENT_OK;
}

/* Resource management functions */

OSEK_Resource_Status_t OSEK_Init_Resource(OSEK_Resource_t *res_sp,
                                           uint8_t          ceiling_priority_u8)
{
    if (res_sp == NULL)
    {
        return OSEK_RESOURCE_ERROR;
    }

    res_sp->locked_b            = false;
    res_sp->ceiling_priority_u8 = ceiling_priority_u8;
    res_sp->owner_sp            = NULL;
    res_sp->saved_priority_u8   = 0U;

    return OSEK_RESOURCE_OK;
}

OSEK_Resource_Status_t OSEK_GetResource(OSEK_Resource_t *res_sp)
{
    if (res_sp == NULL)
    {
        return OSEK_RESOURCE_ERROR;
    }

    __disable_irq();

    if (res_sp->locked_b)
    {
        __enable_irq();
        return OSEK_RESOURCE_OCCUPIED;
    }

    OSEK_Task_t *task_sp = OSEK_GetCurrentTask();
    if (task_sp == NULL)
    {
        __enable_irq();
        return OSEK_RESOURCE_ERROR;
    }

    res_sp->saved_priority_u8 = task_sp->priority_u8;


    if (res_sp->ceiling_priority_u8 > task_sp->priority_u8)
    {
        task_sp->priority_u8 = res_sp->ceiling_priority_u8;
    }

    res_sp->locked_b = true;
    res_sp->owner_sp = task_sp;

    __enable_irq();

    return OSEK_RESOURCE_OK;
}


OSEK_Resource_Status_t OSEK_ReleaseResource(OSEK_Resource_t *res_sp)
{
    if (res_sp == NULL)
    {
        return OSEK_RESOURCE_ERROR;
    }

    __disable_irq();

    OSEK_Task_t *task_sp = OSEK_GetCurrentTask();

    if (task_sp == NULL || task_sp != res_sp->owner_sp)
    {
        __enable_irq();
        return OSEK_RESOURCE_NOT_OWNER;
    }


    task_sp->priority_u8 = res_sp->saved_priority_u8;

    res_sp->locked_b          = false;
    res_sp->owner_sp          = NULL;
    res_sp->saved_priority_u8 = 0U;

    __enable_irq();


    OSEK_Scheduler();

    return OSEK_RESOURCE_OK;
}
