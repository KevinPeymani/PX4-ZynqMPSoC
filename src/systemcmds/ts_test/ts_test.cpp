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
 * @file ts_test.cpp
 *
 * Tests the R5 channels (ch4-7) of the PL timestamp block.
 */

#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/log.h>
#include <px4_platform_common/time.h>
#include <drivers/drv_hrt.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BOARD_HAS_TS_GPIO)
#  error "ts_test needs a board with BOARD_HAS_TS_GPIO"
#endif

/* AXI4-Stream FIFO of the timestamp block on HPM0_FPD; offsets from PG080, as in sw/apu/ts_apu.h */
static constexpr uintptr_t FIFO_BASE = 0xA0000000u;
static constexpr uint32_t FIFO_ISR = 0x00;
static constexpr uint32_t FIFO_RDFR = 0x18;
static constexpr uint32_t FIFO_RDFO = 0x1C;
static constexpr uint32_t FIFO_RDFD = 0x20;
static constexpr uint32_t FIFO_RLR = 0x24;
static constexpr uint32_t FIFO_RESET_KEY = 0xA5;
static constexpr uint32_t RLR_LEN_MASK = 0x007FFFFFu;

/* One event is 8 bytes; ch_change sits in bits 27:20 of its second word */
static constexpr uint32_t EV_BYTES = 8;
static constexpr hrt_abstime EVENT_TIMEOUT_US = 10000;
static constexpr double NS_PER_TICK = 10.0;

static inline volatile uint32_t &fifo_reg(uint32_t offset)
{
	return *reinterpret_cast<volatile uint32_t *>(FIFO_BASE + offset);
}

static void usage()
{
	printf("usage: ts_test toggle <n> <period_us> <ch>\n"
	       "       ts_test latency <n> <period_us> <ch>   (ts_reader must not be running)\n"
	       "       ts_test sync [<n> <period_s>]\n"
	       "       ch is 4..7\n");
}

static bool parse_ch(const char *s, int &ch)
{
	ch = (int)strtol(s, nullptr, 0);
	return ch >= TS_CH_FIRST && ch < TS_CH_FIRST + TS_NUM_CH;
}

/* Advances the deadline by one period and sleeps until it, so the mean period stays exact */
static void wait_period(hrt_abstime &next, hrt_abstime period_us)
{
	next += period_us;
	const hrt_abstime now = hrt_absolute_time();

	if (next > now) {
		px4_usleep(next - now);
	}
}

/* Drains the FIFO until an event that changed channel ch arrives; returns its ts[31:0] */
static int wait_event(int ch, uint32_t &ts_lo)
{
	const hrt_abstime deadline = hrt_absolute_time() + EVENT_TIMEOUT_US;

	for (;;) {
		while (fifo_reg(FIFO_RDFO) == 0) {
			if (hrt_absolute_time() > deadline) {
				return -1;
			}
		}

		const uint32_t len = fifo_reg(FIFO_RLR) & RLR_LEN_MASK;

		if (len != EV_BYTES) {
			for (uint32_t i = 0; i < (len + 3) / 4; i++) {
				const uint32_t discarded = fifo_reg(FIFO_RDFD);
				(void)discarded;
			}

			continue;
		}

		const uint32_t w0 = fifo_reg(FIFO_RDFD);
		const uint32_t w1 = fifo_reg(FIFO_RDFD);

		if (((w1 >> 20) & 0xFFu) & (1u << ch)) {
			ts_lo = w0;
			return 0;
		}
	}
}

static int cmp_u32(const void *a, const void *b)
{
	const uint32_t x = *static_cast<const uint32_t *>(a);
	const uint32_t y = *static_cast<const uint32_t *>(b);
	return (x > y) - (x < y);
}

/* Toggles ch n times at a fixed period, for ts_reader and ts_decode.py toggle on the APU */
static int cmd_toggle(int argc, char *argv[])
{
	int ch;

	if (argc != 3 || !parse_ch(argv[2], ch)) {
		usage();
		return 1;
	}

	const long n = strtol(argv[0], nullptr, 0);
	const hrt_abstime period_us = strtoul(argv[1], nullptr, 0);

	if (n <= 0 || period_us == 0) {
		usage();
		return 1;
	}

	hrt_abstime next = hrt_absolute_time();

	for (long i = 0; i < n; i++) {
		wait_period(next, period_us);
		ts_toggle(ch);
	}

	printf("%ld toggles on ch%d, period %llu us\n", n, ch, (unsigned long long)period_us);
	return 0;
}

/* Ticks from a counter read to the edge of the toggle that follows it: an upper bound on the R5 tap latency */
static int cmd_latency(int argc, char *argv[])
{
	int ch;

	if (argc != 3 || !parse_ch(argv[2], ch)) {
		usage();
		return 1;
	}

	const long n = strtol(argv[0], nullptr, 0);
	const hrt_abstime period_us = strtoul(argv[1], nullptr, 0);

	if (n <= 0 || period_us == 0) {
		usage();
		return 1;
	}

	uint32_t *lat = static_cast<uint32_t *>(malloc((size_t)n * sizeof(uint32_t)));

	if (lat == nullptr) {
		PX4_ERR("no memory for %ld samples", n);
		return 1;
	}

	fifo_reg(FIFO_RDFR) = FIFO_RESET_KEY;
	fifo_reg(FIFO_ISR) = 0xFFFFFFFFu;

	long got = 0;
	long timeouts = 0;
	hrt_abstime next = hrt_absolute_time();

	for (long i = 0; i < n; i++) {
		wait_period(next, period_us);
		const uint32_t c0 = ts_counter();
		ts_toggle(ch);
		uint32_t ts_lo;

		if (wait_event(ch, ts_lo) != 0) {
			timeouts++;
			continue;
		}

		/* Unsigned subtraction stays correct across the 32-bit counter wrap */
		lat[got++] = ts_lo - c0;
	}

	if (got == 0) {
		PX4_ERR("no events received (%ld timeouts)", timeouts);
		free(lat);
		return 1;
	}

	qsort(lat, (size_t)got, sizeof(uint32_t), cmp_u32);
	double sum = 0;

	for (long i = 0; i < got; i++) {
		sum += lat[i];
	}

	printf("samples %ld  timeouts %ld  (ticks / ns)\n", got, timeouts);
	printf("  min    %6u / %8.0f\n", (unsigned)lat[0], lat[0] * NS_PER_TICK);
	printf("  median %6u / %8.0f\n", (unsigned)lat[got / 2], lat[got / 2] * NS_PER_TICK);
	printf("  p99    %6u / %8.0f\n", (unsigned)lat[got * 99 / 100], lat[got * 99 / 100] * NS_PER_TICK);
	printf("  max    %6u / %8.0f\n", (unsigned)lat[got - 1], lat[got - 1] * NS_PER_TICK);
	printf("  mean   %8.1f / %8.0f\n", sum / got, sum / got * NS_PER_TICK);

	free(lat);
	return timeouts ? 1 : 0;
}

/* Prints hrt and the PL counter read back-to-back, to align hrt with PL time */
static int cmd_sync(int argc, char *argv[])
{
	long n = 1;
	unsigned long period_s = 0;

	if (argc == 2) {
		n = strtol(argv[0], nullptr, 0);
		period_s = strtoul(argv[1], nullptr, 0);

	} else if (argc != 0) {
		usage();
		return 1;
	}

	if (n <= 0 || (n > 1 && period_s == 0)) {
		usage();
		return 1;
	}

	hrt_abstime next = hrt_absolute_time();

	for (long i = 0; i < n; i++) {
		if (i > 0) {
			wait_period(next, (hrt_abstime)period_s * 1000000u);
		}

		const hrt_abstime t = hrt_absolute_time();
		const uint32_t c = ts_counter();
		printf("ts_sync hrt_us %llu counter %u\n", (unsigned long long)t, (unsigned)c);
	}

	return 0;
}

extern "C" __EXPORT int ts_test_main(int argc, char *argv[])
{
	if (argc < 2) {
		usage();
		return 1;
	}

	if (strcmp(argv[1], "toggle") == 0) {
		return cmd_toggle(argc - 2, argv + 2);
	}

	if (strcmp(argv[1], "latency") == 0) {
		return cmd_latency(argc - 2, argv + 2);
	}

	if (strcmp(argv[1], "sync") == 0) {
		return cmd_sync(argc - 2, argv + 2);
	}

	usage();
	return 1;
}
