/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* TIMER5 outranks ALNK0, so the scan keeps its 100 us pace while a half buffer renders: before,
 * the ticks stopped for the whole render (0.7 ms idle, several ms loaded), the column lit when it
 * began stayed lit that long (a ~16 Hz flicker over all LEDs, beating with the scan) and the
 * encoders lost frames. Nested in ALNK0 it scans GPIO, counts ms and polls TRS input into the MIDI ring.
 * UART parsing only publishes input; it never changes the sequencer or synth state. The timer
 * remains the ring's sole producer and ALNK0 its sole consumer (usb_poll is still deferred).
 * Timestamping TRS input at 2 kHz during a render avoids load-dependent clock jitter. The time
 * spent nested is handed to the audio ISR so its load figures stay render-only.
 * The USB audio stream cannot wait for the render (one packet per 1 ms frame, a render takes up to
 * ~5 ms): uac_service also runs nested. It touches only EP4 (INDEX is set on every access) and the
 * consumer side of the audio ring, and usb_poll never runs nested, so the two never interleave. */
static __attribute__((noinline)) void t5_usb_poll(void) { usb_poll(); }
#if FELUCCA_UART
static __attribute__((noinline)) void t5_uart_poll(void) { uart_midi_poll(); }
#endif

void fm1_timer5_irq(void)
{
    static uint8_t sub, owed;
    uint32_t t0 = fm1_ticks(), s = sub, usb_due = s == 0u;
    fm1_timer5_ack();
    felucca_dbg.timer_irqs++;
    fm1_input_tick();
    {   /* milliseconds from the 24 MHz TIMER4 (robust to a late tick) */
        static uint32_t last, acc;
        acc += t0 - last;
        last = t0;
        while (acc >= 1000u * FM1_TICKS_PER_US) {
            acc -= 1000u * FM1_TICKS_PER_US;
            fm1_ms++;
        }
    }
    if (usb_due)
        owed |= 1u;                             /* 2 kHz: all USB SIE traffic lives here */
#if FELUCCA_UART
    if (s == 2u)
        t5_uart_poll();                         /* 2 kHz, including during audio: <= 2 new wire bytes per poll */
#endif
    sub = (uint8_t)(s == 4u ? 0u : s + 1u);
    if (felucca_dbg.in_audio) {
        felucca_dbg.nested++;
#if FELUCCA_UAC
        if (usb_due)
            uac_service();
#endif
        t5_nested_ticks += fm1_ticks() - t0;
        return;
    }
    if (owed & 1u)
        t5_usb_poll();
    owed = 0;
}
