/*
 * osek_queue.h
 *
 * OSEK-like queue API for bare-metal microcontrollers.
 *
 * Design notes
 * ------------
 *  - Queues use a dynamically allocated circular buffer (malloc at init time).
 *  - Mutual exclusion is achieved by disabling IRQs around every read/write,
 *    making each data transfer atomic — no separate mutex primitive needed.
 *  - Optional per-queue task permission list (array_tasks_spp):
 *      NULL / empty  → any task (or ISR) may access the queue.
 *      Non-empty     → only the listed tasks are allowed; ISRs are always
 *                      trusted and bypass the check.
 *
 * Created on: Apr 28, 2026
 * Author: diego
 */

#ifndef OSEK_QUEUE_H_
#define OSEK_QUEUE_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include "OSEK.h"

/*******************************************************************************
 * Types
 ******************************************************************************/

/**
 * @brief  Return codes shared by all queue service calls.
 */
typedef enum {
    OSEK_QUEUE_OK          = 0,  /**< Operation succeeded.                     */
    OSEK_QUEUE_FULL        = 1,  /**< Send failed — queue has no free slots.   */
    OSEK_QUEUE_EMPTY       = 2,  /**< Receive failed — queue contains no data. */
    OSEK_QUEUE_ERROR       = 3,  /**< Bad argument (NULL pointer, zero size…). */
    OSEK_QUEUE_PERM_DENIED = 4   /**< Caller is not on the allowed-task list.  */
} OSEK_Queue_Status_t;

/**
 * @brief  Queue control block.
 *
 *  All fields are managed exclusively by the queue API.  User code should
 *  treat this struct as opaque and access it only through the service calls.
 */
typedef struct OSEK_Queue_s {
    uint8_t        *data_pu8;          /**< Dynamically allocated data buffer.   */
    uint32_t        write_idx_u32;     /**< Next slot to write into (producer).  */
    uint32_t        read_idx_u32;      /**< Next slot to read from  (consumer).  */
    uint32_t        count_u32;         /**< Items currently held in the queue.   */
    uint32_t        capacity_u32;      /**< Maximum items the queue can hold.    */
    uint32_t        item_size_u32;     /**< Bytes per item.                      */
    uint8_t         queue_id_u8;       /**< Caller-assigned queue identifier.    */
    OSEK_Task_t   **array_tasks_spp;   /**< Tasks permitted to access the queue. */
    uint8_t         num_tasks_u8;      /**< Length of array_tasks_spp.           */
} OSEK_Queue_t;

/*******************************************************************************
 * Service prototypes
 ******************************************************************************/

/**
 * @brief  Allocate and initialise a new queue.
 *
 * @param  queue_id_u8      Identifier to tag this queue with (user-defined).
 * @param  capacity_u32     Maximum number of items the queue can hold at once.
 * @param  item_size_u32    Size in bytes of a single queue item.
 * @param  array_tasks_spp  Pointer to an array of task pointers that are
 *                          permitted to send/receive on this queue.
 *                          Pass NULL to allow access from any task or ISR.
 * @param  num_tasks_u8     Number of entries in array_tasks_spp.
 *                          Ignored when array_tasks_spp is NULL.
 *
 * @return Pointer to the initialised queue control block, or NULL if either
 *         parameter is invalid or heap allocation fails.
 */
OSEK_Queue_t *OSEK_Init_Queue(uint8_t       queue_id_u8,
                               uint32_t      capacity_u32,
                               uint32_t      item_size_u32,
                               OSEK_Task_t **array_tasks_spp,
                               uint8_t       num_tasks_u8);

/**
 * @brief  Copy one item into the tail of the queue.
 *
 *  Safe to call from both task and ISR context.  IRQs are disabled for the
 *  duration of the copy to guarantee atomicity.
 *
 * @param  queue_sp  Queue to send to.
 * @param  data_pv   Pointer to the item to copy in (item_size_u32 bytes read).
 *
 * @return OSEK_QUEUE_OK          — item was enqueued successfully.
 *         OSEK_QUEUE_FULL        — queue is at capacity; item was NOT stored.
 *         OSEK_QUEUE_PERM_DENIED — calling task is not on the allowed list.
 *         OSEK_QUEUE_ERROR       — NULL argument passed.
 */
OSEK_Queue_Status_t OSEK_QueueSend(OSEK_Queue_t *queue_sp, const void *data_pv);

/**
 * @brief  Copy one item from the head of the queue into the caller's buffer.
 *
 *  Safe to call from both task and ISR context.  IRQs are disabled for the
 *  duration of the copy to guarantee atomicity.
 *
 * @param  queue_sp  Queue to receive from.
 * @param  data_pv   Buffer that receives the item (must be >= item_size_u32).
 *
 * @return OSEK_QUEUE_OK          — item was dequeued successfully.
 *         OSEK_QUEUE_EMPTY       — queue is empty; buffer was NOT written.
 *         OSEK_QUEUE_PERM_DENIED — calling task is not on the allowed list.
 *         OSEK_QUEUE_ERROR       — NULL argument passed.
 */
OSEK_Queue_Status_t OSEK_QueueReceive(OSEK_Queue_t *queue_sp, void *data_pv);

/**
 * @brief  Return the number of items currently held in the queue.
 */
uint32_t OSEK_QueueCount(const OSEK_Queue_t *queue_sp);

/**
 * @brief  Return the number of free slots remaining in the queue.
 */
uint32_t OSEK_QueueSpacesAvailable(const OSEK_Queue_t *queue_sp);

#endif /* OSEK_QUEUE_H_ */
