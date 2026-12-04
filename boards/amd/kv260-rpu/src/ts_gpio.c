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
 * @file ts_gpio.c
 *
 * R5 channels (ch4-7) of the PL timestamping block, through gpio_r5.
 */

#include <px4_platform_common/px4_config.h>

#include <nuttx/irq.h>
#include <arch/barriers.h>

#include "arm_internal.h"
#include "board_config.h"

#define TS_CH_MASK ((1u << TS_NUM_CH) - 1)

static uint32_t g_shadow;
static bool g_shadow_loaded;

/* Sets the bits in mask to level, or inverts them when toggle is true */

static void ts_update(uint32_t mask, bool toggle, bool level)
{
	irqstate_t flags = enter_critical_section();

	/* Adopt the current levels on first use, so starting creates no edge */
	if (!g_shadow_loaded) {
		g_shadow = getreg32(TS_GPIO_DATA) & TS_CH_MASK;
		g_shadow_loaded = true;
	}

	if (toggle) {
		g_shadow ^= mask;

	} else if (level) {
		g_shadow |= mask;

	} else {
		g_shadow &= ~mask;
	}

	putreg32(g_shadow, TS_GPIO_DATA);

	/* Wait for the write response, so the edge has reached the PL before returning */
	UP_DSB();

	leave_critical_section(flags);
}

void ts_toggle(int ch)
{
	if (ch >= TS_CH_FIRST && ch < TS_CH_FIRST + TS_NUM_CH) {
		ts_update(1u << (ch - TS_CH_FIRST), true, false);
	}
}

void ts_set(int ch, bool level)
{
	if (ch >= TS_CH_FIRST && ch < TS_CH_FIRST + TS_NUM_CH) {
		ts_update(1u << (ch - TS_CH_FIRST), false, level);
	}
}

uint32_t ts_counter(void)
{
	return getreg32(TS_GPIO2_DATA);
}
