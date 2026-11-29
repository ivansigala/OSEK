/*
 * Copyright 2024 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*${header:start}*/
#include "pin_mux.h"
#include "clock_config.h"
#include "board.h"
#include "app.h"
#include "fsl_vref.h"
#include "fsl_spc.h"
/*${header:end}*/

/*${variable:start}*/

/*${variable:end}*/
/*${function:start}*/
void BOARD_InitHardware(void)
{   
    vref_config_t vrefConfig;       
    /* attach FRO 12M to FLEXCOMM4 (debug console) */
    CLOCK_SetClkDiv(kCLOCK_DivFlexcom4Clk, 1u);
    CLOCK_AttachClk(BOARD_DEBUG_UART_CLK_ATTACH);

    /* attach FRO 12M to FLEXCOMM2 */
    CLOCK_SetClkDiv(kCLOCK_DivFlexcom2Clk, 1u);
    CLOCK_AttachClk(kFRO12M_to_FLEXCOMM2);

    /* Configuración de reloj */
	CLOCK_SetClkDiv(kCLOCK_DivDac0Clk, 1u);
	CLOCK_AttachClk(kFRO_HF_to_DAC0);

    /* attach FRO HF to DAC2 */
	CLOCK_SetClkDiv(kCLOCK_DivDac2Clk, 1u);
	CLOCK_AttachClk(kFRO_HF_to_DAC2);

    VREF_GetDefaultConfig(&vrefConfig);
    VREF_Init(VREF0, &vrefConfig);

    SPC_EnableActiveModeAnalogModules(SPC0, (kSPC_controlVref | kSPC_controlDac0 | kSPC_controlDac2));

    BOARD_InitBootPins();
    BOARD_InitBootClocks();
    BOARD_InitDebugConsole();
}

/* ${function:end} */
