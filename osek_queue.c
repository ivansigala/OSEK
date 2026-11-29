/*
 * osek_queue.c
 *
 * OSEK-like queue implementation — circular buffer, dynamic allocation,
 * IRQ-disabled critical sections for atomicity.
 *
 * Created on: Apr 28, 2026
 * Author: diego
 */

#include "osek_queue.h"
#include <string.h>            /* memcpy                                       */
#include "fsl_debug_console.h" /* PRINTF (optional, for debug asserts)         */

/*******************************************************************************
 * Private helpers
 ******************************************************************************/

static bool queue_access_allowed(const OSEK_Queue_t *queue_sp)
{
    /* Rule 1 — ISR context is unconditionally trusted */
    if (__get_IPSR() != 0U)
    {
        return true;
    }

    /* Rule 2 — open queue (no restriction list) */
    if (queue_sp->array_tasks_spp == NULL || queue_sp->num_tasks_u8 == 0U)
    {
        return true;
    }

    /* Rule 3 — walk the allow-list */
    OSEK_Task_t *caller_sp = OSEK_GetCurrentTask();

    for (uint8_t i = 0U; i < queue_sp->num_tasks_u8; i++)
    {
        if (queue_sp->array_tasks_spp[i] == caller_sp)
        {
            return true;
        }
    }

    return false;
}

/*******************************************************************************
 * Public API
 ******************************************************************************/

OSEK_Queue_t *OSEK_Init_Queue(uint8_t       queue_id_u8,
                               uint32_t      capacity_u32,
                               uint32_t      item_size_u32,
                               OSEK_Task_t **array_tasks_spp,
                               uint8_t       num_tasks_u8)
{
    /* Sanity-check parameters */
    if (capacity_u32 == 0U || item_size_u32 == 0U)
    {
        return NULL;
    }

    /* Allocate the control block */
    OSEK_Queue_t *queue_sp = (OSEK_Queue_t *)malloc(sizeof(OSEK_Queue_t));
    if (queue_sp == NULL)
    {
        return NULL;
    }

    /* Allocate the data buffer  (capacity × item_size bytes) */
    queue_sp->data_pu8 = (uint8_t *)malloc(capacity_u32 * item_size_u32);
    if (queue_sp->data_pu8 == NULL)
    {
        free(queue_sp);
        return NULL;
    }

    /* Initialise all fields */
    queue_sp->write_idx_u32   = 0U;
    queue_sp->read_idx_u32    = 0U;
    queue_sp->count_u32       = 0U;
    queue_sp->capacity_u32    = capacity_u32;
    queue_sp->item_size_u32   = item_size_u32;
    queue_sp->queue_id_u8     = queue_id_u8;
    queue_sp->array_tasks_spp = array_tasks_spp;
    queue_sp->num_tasks_u8    = num_tasks_u8;

    return queue_sp;
}


OSEK_Queue_Status_t OSEK_QueueSend(OSEK_Queue_t *queue_sp, const void *data_pv)
{
    if (queue_sp == NULL || data_pv == NULL)
    {
        return OSEK_QUEUE_ERROR;
    }

    if (!queue_access_allowed(queue_sp))
    {
        return OSEK_QUEUE_PERM_DENIED;
    }

    /* --- Enter critical section --- */
    __disable_irq();

    if (queue_sp->count_u32 >= queue_sp->capacity_u32)
    {
        __enable_irq();
        return OSEK_QUEUE_FULL;
    }

    /* Copy the item into the next free write slot */
    uint8_t *dst = queue_sp->data_pu8
                 + (queue_sp->write_idx_u32 * queue_sp->item_size_u32);

    memcpy(dst, data_pv, queue_sp->item_size_u32);

    /* Advance write pointer with wrap-around */
    queue_sp->write_idx_u32 = (queue_sp->write_idx_u32 + 1U)
                             % queue_sp->capacity_u32;
    queue_sp->count_u32++;

    /* --- Leave critical section --- */
    __enable_irq();

    return OSEK_QUEUE_OK;
}


OSEK_Queue_Status_t OSEK_QueueReceive(OSEK_Queue_t *queue_sp, void *data_pv)
{
    if (queue_sp == NULL || data_pv == NULL)
    {
        return OSEK_QUEUE_ERROR;
    }

    if (!queue_access_allowed(queue_sp))
    {
        return OSEK_QUEUE_PERM_DENIED;
    }

    /* --- Enter critical section --- */
    __disable_irq();

    if (queue_sp->count_u32 == 0U)
    {
        __enable_irq();
        return OSEK_QUEUE_EMPTY;
    }

    /* Copy the item out of the oldest (read) slot */
    const uint8_t *src = queue_sp->data_pu8
                       + (queue_sp->read_idx_u32 * queue_sp->item_size_u32);

    memcpy(data_pv, src, queue_sp->item_size_u32);

    /* Advance read pointer with wrap-around */
    queue_sp->read_idx_u32 = (queue_sp->read_idx_u32 + 1U)
                            % queue_sp->capacity_u32;
    queue_sp->count_u32--;

    /* --- Leave critical section --- */
    __enable_irq();

    return OSEK_QUEUE_OK;
}

uint32_t OSEK_QueueCount(const OSEK_Queue_t *queue_sp)
{
    if (queue_sp == NULL)
    {
        return 0U;
    }
    return queue_sp->count_u32;
}

uint32_t OSEK_QueueSpacesAvailable(const OSEK_Queue_t *queue_sp)
{
    if (queue_sp == NULL)
    {
        return 0U;
    }
    return queue_sp->capacity_u32 - queue_sp->count_u32;
}
