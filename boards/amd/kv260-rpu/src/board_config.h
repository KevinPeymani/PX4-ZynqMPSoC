/****************************************************************************
 *
 *   Copyright (c) 2026 PX4 Development Team. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 * 3. Neither the name PX4 nor the names of its contributors may be
 *    used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 ****************************************************************************/

/**
 * @file board_config.h
 *
 * AMD KV260 RPU internal definitions
 */

#pragma once

#include <px4_platform_common/px4_config.h>
#include <nuttx/compiler.h>
#include <stdint.h>

/* Board kconfig symbols, needed here because px4_config.h includes them only after this file */
#include <px4_boardconfig.h>

#define BOARD_ENABLE_CONSOLE_BUFFER
#define BOARD_CONSOLE_BUFFER_SIZE (1024*3)

/* gpio_r5 AXI GPIO in the PL, on HPM0_LPD */

#define TS_GPIO_BASE       0x80000000u
#define TS_GPIO_SIZE       0x10000u
#define TS_GPIO_DATA       (TS_GPIO_BASE + 0x0)
#define TS_GPIO2_DATA      (TS_GPIO_BASE + 0x8)

/* Timestamping-block channels driven by the R5 */

#define TS_CH_HIL_SENSOR_RX 4
#define TS_CH_RATE_LOOP     5
#define TS_CH_ACT_MOTORS    6
#define TS_CH_ACT_TX        7

#define TS_CH_FIRST         TS_CH_HIL_SENSOR_RX
#define TS_NUM_CH           4

#define BOARD_HAS_TS_GPIO

/* The notaps build label compiles the markers out but keeps the functions for ts_test */

#if !defined(CONFIG_BOARD_TS_NO_MARKS)
#  define TS_MARK(ch)       ts_toggle(ch)
#  define TS_SET(ch, level) ts_set(ch, level)
#endif

#include <px4_platform_common/board_common.h>

__BEGIN_DECLS

void ts_toggle(int ch);
void ts_set(int ch, bool level);
uint32_t ts_counter(void);

__END_DECLS
