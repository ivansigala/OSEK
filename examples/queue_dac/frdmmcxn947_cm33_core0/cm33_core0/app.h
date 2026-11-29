/*
 * Copyright 2024 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef _APP_H_
#define _APP_H_

/*******************************************************************************
 * Definitions
 ******************************************************************************/
/*${macro:start}*/
#define EXAMPLE_BUTTON_GPIO_INTERFACE  Driver_GPIO_PORT0
#define EXAMPLE_LED_GPIO_INTERFACE     Driver_GPIO_PORT0
#define EXAMPLE_BUTTON_PIN             BOARD_SW3_GPIO_PIN
#define EXAMPLE_LED_PIN                BOARD_LED_RED_GPIO_PIN

#define PIN24 24U
#define PIN25 25U
#define PIN26 26U

/*${macro:end}*/

/*******************************************************************************
 * Prototypes
 ******************************************************************************/
/*${prototype:start}*/
void BOARD_InitHardware(void);
/*${prototype:end}*/

#endif /* _APP_H_ */
