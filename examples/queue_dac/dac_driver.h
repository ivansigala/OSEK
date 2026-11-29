/*
 * DAC_DRIVER.h
 *
 *  Created on: Oct 31, 2025
 *      Author: diego
 */

#ifndef DAC_DRIVER_H_
#define DAC_DRIVER_H_

#include <stdbool.h>
#include "fsl_vref.h"
#include "fsl_spc.h"
#include "fsl_dac14.h"
#include "fsl_dac.h"
#include "fsl_debug_console.h"

#define EX_DAC_VREF_VOLTAGE (3.3f)
#define DAC14_BASE DAC2

/**
 * @brief DAC type enumeration
 */
typedef enum {
    kDAC_Type_DAC,    // 12-bit DAC (DAC0)
    kDAC_Type_DAC14   // 14-bit DAC (DAC2)
} dac_type_t;

/**
 * @brief Structure to hold DAC configuration
 */
typedef struct {
    LPDAC_Type *dac_base;    // DAC peripheral (DAC0 for 8-bit, DAC2 for 14-bit)
    SPC_Type *spc_base;      // SPC peripheral for power control
    dac_type_t dac_type;     // DAC type (8-bit or 14-bit)
    bool dma_enabled;        // Enable DMA for FIFO
    bool opamp_enabled;      // Enable output amplifier (DAC14 only)
} dac_conf_t;

/**
 * @brief Initialize DAC with given configuration
 */
status_t dac_init(dac_conf_t *config);

/**
 * @brief Write value to DAC
 */
status_t dac_write(dac_conf_t *config, uint32_t value);

#endif /* DAC_DRIVER_H_ */