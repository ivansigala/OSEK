/*
 * DAC_DRIVER.c
 *
 *  Created on: Oct 31, 2025
 *      Author: diego
 */
#include "dac_driver.h"


status_t dac_init(dac_conf_t *config)
{
    if (config == NULL || config->dac_base == NULL)
    {
        PRINTF("Invalid DAC config\r\n");
        return kStatus_InvalidArgument;
    }


    // 2. DAC-specific initialization
    if (config->dac_type == kDAC_Type_DAC)
    {
        // 8-bit DAC (typically DAC0)
        dac_config_t dacConfigStruct;
        DAC_GetDefaultConfig(&dacConfigStruct);
        dacConfigStruct.referenceVoltageSource = kDAC_ReferenceVoltageSourceAlt1;
        DAC_Init(config->dac_base, &dacConfigStruct);
        DAC_Enable(config->dac_base, true); /* Enable output. */
    }
    else if (config->dac_type == kDAC_Type_DAC14)
    {
        // 14-bit DAC
        dac14_config_t dac14ConfigStruct;
        DAC14_GetDefaultConfig(&dac14ConfigStruct);
        dac14ConfigStruct.enableOpampBuffer = config->opamp_enabled;
        dac14ConfigStruct.enableDAC = true;
        DAC14_Init(DAC14_BASE, &dac14ConfigStruct);

        // Enable DMA if requested
        if (config->dma_enabled)
        {
            DAC14_EnableDMA(DAC14_BASE, kDAC14_FIFOWatermarkDMAEnable, true);
        }
    }
    else
    {
        PRINTF("Invalid DAC type\r\n");
        return kStatus_InvalidArgument;
    }

    return kStatus_Success;
}

status_t dac_write(dac_conf_t *config, uint32_t value)
{
    if (config == NULL || config->dac_base == NULL)
    {
        return kStatus_InvalidArgument;
    }

    if (config->dac_type == kDAC_Type_DAC)
    {
        // 12-bit DAC
        DAC_SetData(config->dac_base, value);
    }
    else if (config->dac_type == kDAC_Type_DAC14)
    {
        // 14-bit DAC
        DAC14_SetData(DAC14_BASE, value);
    }
    else
    {
        return kStatus_InvalidArgument;
    }

    return kStatus_Success;
}