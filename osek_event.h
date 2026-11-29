/*
 *
 */

#ifndef OSEK_EVENT_H_
#define OSEK_EVENT_H_

#include <stdint.h>
#include "OSEK.h"

/*******************************************************************************
 * Types
 ******************************************************************************/

/** Bitmask type — each bit is one independent event flag. */
typedef uint32_t OSEK_EventMask_t;

/** Helper macro to define a single event bit by position (0–31). */
#define OSEK_EVENT_BIT(n)   (1UL << (n))

#define OSEK_RESOURCE_STATIC_INIT(ceiling) \
    { false, (uint8_t)(ceiling), NULL, 0U }

typedef enum {
    OSEK_EVENT_OK    = 0,  
    OSEK_EVENT_ERROR = 1    
} OSEK_Event_Status_t;

typedef enum {
    OSEK_RESOURCE_OK        = 0, 
    OSEK_RESOURCE_ERROR     = 1, 
    OSEK_RESOURCE_OCCUPIED  = 2, 
    OSEK_RESOURCE_NOT_OWNER = 3
} OSEK_Resource_Status_t;

typedef struct {
    bool          locked_b;            
    uint8_t       ceiling_priority_u8; 
    OSEK_Task_t  *owner_sp;           
    uint8_t       saved_priority_u8;  
} OSEK_Resource_t;



OSEK_Event_Status_t OSEK_SetEvent(OSEK_Task_t *task_sp, OSEK_EventMask_t mask);


OSEK_Event_Status_t OSEK_ClearEvent(OSEK_EventMask_t mask);


OSEK_Event_Status_t OSEK_WaitEvent(OSEK_EventMask_t mask);


OSEK_Event_Status_t OSEK_GetEvent(const OSEK_Task_t *task_sp, OSEK_EventMask_t  *mask_out);


/* Resource management functions */
OSEK_Resource_Status_t OSEK_Init_Resource(OSEK_Resource_t *res_sp, uint8_t ceiling_priority_u8);

OSEK_Resource_Status_t OSEK_GetResource(OSEK_Resource_t *res_sp);

OSEK_Resource_Status_t OSEK_ReleaseResource(OSEK_Resource_t *res_sp);

#endif /* OSEK_EVENT_H_ */
