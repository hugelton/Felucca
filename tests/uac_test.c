/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Host test of the USB audio input in src/usb.c (FELUCCA_UAC):
 *   descriptors  the configuration parsed as a host does: lengths, interface and endpoint counts,
 *                class codes, the UAC1 chain (AC header collection, terminals, AS general, type I
 *                format: 44100 and 48000 Hz, the isochronous endpoint: 49 frames), the IADs; with and
 *                without CDC (-DT_CDC=0/1)
 *   ring         uac_render_start / uac_tap (the audio ISR) against uac_packet (TIMER5): renders of 256
 *                frames at the I2S rate, as late as the load makes them, packets at 1 kHz: sizes 43..46,
 *                44.1 on average, every frame delivered in order (bit for bit: 44.1 kHz is not resampled),
 *                then an underrun (repeats), an overrun (drops, the ring never overfills) and a restart.
 *   rate         SET_CUR's value -> the rate (uac_rate_set), GET_CUR / MIN / MAX answers.
 *   resampler    44.1 -> 48 kHz (uac_tap48, uac_fir.h): every output frame against a double-precision
 *                resampler with the prototype computed here (sinc x Kaiser, not read from the table);
 *                the response (20 Hz .. 20 kHz), SNR of sines at -1 dBFS (in band <= 20 kHz: the error
 *                after a fitted sine, through an FFT), the cost (instructions / ns per frame).
 *   ring 48      the same stream tests at 48 kHz: packets of 47..49 (48 on average), every resampled frame
 *                in order (against the reference), a fast and a slow I2S clock (adj up / down), the switch
 *                44.1 -> 48 -> 44.1 mid-stream (silence, primed again, then clean).
 * The SIE is never touched (uac_service and usb_poll are not called). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif
#ifndef HALF_FRAMES
#error "-DHALF_FRAMES=n (src/core.h; run_tests.sh passes it)"
#endif
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#define FELUCCA_OTA 0
#define FELUCCA_CDC T_CDC
#define FELUCCA_UAC 1
static void fm1_delay_ms(uint32_t ms) { (void)ms; }
static uint32_t fm1_ticks(void) { return 0u; }
#pragma GCC diagnostic ignored "-Wint-to-pointer-cast"   /* SIE register macros (never touched here) */
#include "../firmware/bsp/chip/usb.c"

#ifndef UA_LO
#define UA_LO 0u
#endif
#ifndef UA_HI
#define UA_HI 0u
#endif
#ifndef UA_LO48
#define UA_LO48 0u
#endif
#ifndef UA_HI48
#define UA_HI48 0u
#endif

static int fails;
static int check(const char *what, int ok)
{
    printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok)
        fails++;
    return ok;
}

static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

/* ------------------------------------------------------------------ descriptors --- */
static void test_descriptors(void)
{
    const uint8_t *c = CFG_DESC;
    uint32_t total = le16(c + 2), n = sizeof CFG_DESC, off, nif = 0, i;
    int lens_ok = 1, eps_ok = 1, ac_ok = 0, it_ok = 0, ot_ok = 0, asg_ok = 0, fmt_ok = 0, iso_ok = 0, csep_ok = 0;
    int alt0_ok = 0, iad_ok = 1, midi_ok = 0, dup_ok = 1, coll_ok = 0;
    uint8_t seen_if[16] = {0}, if_class[16] = {0}, if_sub[16] = {0};
    int cur_if = -1, cur_alt = -1, cur_neps = 0, got_eps = 0, ac_len_left = -1, ac_total = 0, ac_wt = -1;
    uint8_t coll[8], ncoll = 0, iad_n = 0;
    uint32_t ep_seen[32] = {0};
    char name[96];

    check("device descriptor: 18 bytes, type 1, EP0 64", DEV_DESC[0] == 18 && DEV_DESC[1] == 1 && DEV_DESC[7] == 64);
    check("bcdDevice bumped for the audio input at 44.1 / 48 kHz (x.2x)", (DEV_DESC[12] & 0xF0u) == 0x20u &&
          DEV_DESC[13] == 3);
    check(T_CDC ? "device class misc / IAD (EF 02 01)" : "device class 0 (per interface)",
          T_CDC ? DEV_DESC[4] == 0xEF && DEV_DESC[5] == 2 && DEV_DESC[6] == 1 : DEV_DESC[4] == 0);
    check("configuration: type 2, wTotalLength = the bytes sent", c[1] == 2 && total == n);

    for (off = 0; off < n;) {
        const uint8_t *d = c + off;
        if (d[0] < 2 || off + d[0] > n) {
            lens_ok = 0;
            break;
        }
        if (ac_len_left > 0 && d[1] == 0x24) {
            ac_total += d[0];
            ac_len_left -= d[0];
        } else if (ac_len_left > 0) {
            ac_len_left = -2;                          /* the CS AC block ended early */
        }
        switch (d[1]) {
        case 0x0B:                                     /* IAD */
            iad_n++;
            if (d[0] != 8 || d[2] + d[3] > 16)
                iad_ok = 0;
            if (iad_n == 1 && !(d[2] == 0 && d[3] == 3 && d[4] == 1))
                iad_ok = 0;                            /* audio: IF 0..2 */
            if (iad_n == 2 && !(d[2] == 3 && d[3] == 2 && d[4] == 2))
                iad_ok = 0;                            /* CDC: IF 3..4 */
            break;
        case 4:
            if (cur_if >= 0 && got_eps != cur_neps)
                eps_ok = 0;
            cur_if = d[2];
            cur_alt = d[3];
            cur_neps = d[4];
            got_eps = 0;
            if (cur_if < 16) {
                if (!seen_if[cur_if])
                    nif++;
                seen_if[cur_if] = 1;
                if_class[cur_if] = d[5];
                if_sub[cur_if] = d[6];
            }
            if (d[5] == 1 && d[6] == 2 && cur_alt == 0 && d[4] == 0)
                alt0_ok = 1;
            break;
        case 5:
            got_eps++;
            if (d[2] == 0x84) {
                iso_ok = d[0] == 9 && d[3] == 0x05 && le16(d + 4) == UA_MAXF * 4u && le16(d + 4) <= 1023u &&
                         d[6] == 1 && cur_alt == 1 && if_sub[cur_if] == 2;
            }
            if ((d[2] == 0x01 || d[2] == 0x81) && d[3] == 2 && if_sub[cur_if] == 3)
                midi_ok++;
            if (ep_seen[(d[2] & 15u) + (d[2] >> 7) * 16u]++)
                dup_ok = 0;                            /* each address once (no alt shares one here) */
            break;
        case 0x24:
            if (if_class[cur_if] == 1 && if_sub[cur_if] == 1) {      /* audio control */
                if (d[2] == 1) {
                    ac_ok = d[0] == 8u + d[7] && le16(d + 3) == 0x0100u;
                    ac_len_left = ac_wt = (int)le16(d + 5);
                    ac_total = 0;
                    ac_len_left -= d[0];
                    ac_total += d[0];
                    ncoll = d[7];
                    for (i = 0; i < ncoll && i < sizeof coll; i++)
                        coll[i] = d[8 + i];
                } else if (d[2] == 2) {
                    it_ok = d[0] == 12 && d[3] == 1 && d[7] == 2 && le16(d + 8) == 3u && le16(d + 4) != 0x0101u;
                } else if (d[2] == 3) {
                    ot_ok = d[0] == 9 && d[3] == 2 && le16(d + 4) == 0x0101u && d[7] == 1;
                }
            } else if (if_class[cur_if] == 1 && if_sub[cur_if] == 2) {   /* audio streaming */
                if (d[2] == 1)
                    asg_ok = d[0] == 7 && d[3] == 2 && le16(d + 5) == 1u;
                else if (d[2] == 2)
                    fmt_ok = d[0] == 14 && d[3] == 1 && d[4] == 2 && d[5] == 2 && d
