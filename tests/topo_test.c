/* SPDX-License-Identifier: GPL-3.0-only */
/* TOPO engine test (firmware/src/eng_topo.c, the drone of drone_dsp.c) through hostsim.c, as the other engine tests.
 *   build/host/topo_test                     (run_tests.sh)
 * 1. registration: engine 15 is TOPO, selectable, shown last; 14 (ADPCM not built) is not selectable; its state fits
 *    a part's engine memory.
 * 2. off unless played: a part on TOPO with no note renders exactly zero samples, and exactly zero again once its
 *    notes are released and their release has ended; another engine's part never runs the drone.
 * 3. the notes are the chord: one held A3 sounds at 220 Hz (autocorrelation, +-1 %, the tape wobble off); a held
 *    C major triad fills three slots at the three pitches; a fifth key with four held is not a fifth slot.
 * 4. the knobs reach the drone: DTUNE WARB FLT CHOR (0..127 -> 0..1), MODE, and SYNC: ON follows song.g[G_BPM] (an
 *    external clock sets it), OFF holds 90 BPM.
 * 5. stability: every mode at every corner of the four knobs (0 / 127), five keys at velocity 127: the drone's state
 *    stays finite, the part sounds (not silent) and no sample is past 4 x VOICE_FS.
 * 6. level: a held triad of TAPE DRONE against ANALOG SOFT PAD's, within 10 dB (RMS of the part).
 * 7. engine memory: TOPO -> PHYS -> TOPO on a part starts the drone again from its power-on state; two TOPO parts
 *    keep a drone each.
 * 8. the UI's view (topo_dsp_of): none for a part on another engine, the part's own drone on TOPO. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <math.h>
#include <stddef.h>

static int bad;
static void check(const char *what, int ok)
{
    printf("topo: %-92s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}

#define BUF (FS * 2u)
static int32_t buf[BUF];

/* part t for n samples into buf (from 0); the largest |sample| */
static int32_t trender(track_t *t, uint32_t n)
{
    uint32_t i, k;
    int32_t peak = 0, o[CTL];
    for (i = 0; i < n; i += CTL) {
        track_render(t, o, CTL);
        for (k = 0; k < CTL && i + k < n; k++) {
            buf[i + k] = o[k];
            if (abs(o[k]) > peak)
                peak = abs(o[k]);
        }
    }
    return peak;
}
static double trms(uint32_t a, uint32_t n)
{
    double s = 0;
    uint32_t i;
    for (i = a; i < a + n; i++)
        s += (double)buf[i] * buf[i];
    return sqrt(s / n);
}
static int all_zero(uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (buf[i])
            return 0;
    return 1;
}
/* the strongest period (samples) of buf[a .. a + n) between lo and hi, by normalised autocorrelation */
static double period_of(uint32_t a, uint32_t n, uint32_t lo, uint32_t hi)
{
    uint32_t lag, i, best = lo;
    double bc = -2.0;
    for (lag = lo; lag <= hi; lag++) {
        double xy = 0, xx = 0, yy = 0, c;
        for (i = a; i < a + n; i++) {
            xy += (double)buf[i] * buf[i + lag];
            xx += (double)buf[i] * buf[i];
            yy += (double)buf[i + lag] * buf[i + lag];
        }
        c = xx > 0 && yy > 0 ? xy / sqrt(xx * yy) : 0;
        if (c > bc) {
            bc = c;
            best = lag;
        }
    }
    {   /* parabolic refinement around the peak */
        double c0 = 0, c1 = 0, c2 = 0;
        for (i = a; i < a + n; i++) {
            c0 += (double)buf[i] * buf[i + best - 1u];
            c1 += (double)buf[i] * buf[i + best];
            c2 += (double)buf[i] * buf[i + best + 1u];
        }
        if (c0 - 2 * c1 + c2 < 0)
            return best + 0.5 * (c0 - c2) / (c0 - 2 * c1 + c2);
    }
    return best;
}

static topo_part_t *tp(track_t *t) { return topo_part(t); }
static int finite_dsp(const TopoDroneDSP *d)
{
    const float *f = (const float *)d;
    uint32_t i;
    for (i = 0; i < offsetof(TopoDroneDSP, rng) / sizeof(float); i++)   /* (every float before the rng) */
        if (!isfinite(f[i]))
            return 0;
    return 1;
}

/* track t on TOPO preset pi, at once (host_preset), the envelope quick for the measurements */
static void topo_on(track_t *t, uint32_t pi)
{
    host_preset(t, ENGI_TOPO, pi);
    t->p[P_ATK] = 0;
    t->p[P_DEC] = 0;
    t->p[P_SUS] = 127;
    t->p[P_REL] = 0;
}
static void all_off(track_t *t)
{
    uint32_t n;
    for (n = 0; n < 128u; n++)
        input_off(t, n);
}

static void test_registration(void)
{
    check("engine 15 is TOPO, selectable, the last shown; ENGINES[] has NENGINES (16) entries",
          ENGINES[ENGI_TOPO] == &ENG_TOPO && !strcmp(ENG_TOPO.name, "TOPO") && eng_ok(ENGI_TOPO) &&
          eng_vis(NENG_SHOWN - 1u) == ENGI_TOPO && eng_rank(ENGI_TOPO) == NENG_SHOWN - 1u && NENGINES == 16u);
    check("engine 14 without ADPCM: a silent placeholder, never selectable, never shown",
          FELUCCA_ADPCM ? eng_ok(ENGI_ADPCM) : (!eng_ok(ENGI_ADPCM) && eng_rank(ENGI_ADPCM) != 14u &&
                                               ENGINES[ENGI_ADPCM]->npresets == 0u));
    check("TOPO's state fits a part's engine memory (no echo: TOPO_MAX_ECHO_SAMPLES 0)",
          ENG_TOPO.mem == sizeof(topo_part_t) && sizeof(topo_part_t) <= ENG_MEM_PART && TOPO_MAX_ECHO_SAMPLES == 0 &&
          sizeof(topo_part_t) < 512u);
    check("eleven presets, one per mode, poly 4, HOME knobs DTUNE WARB FLT CHOR",
          ENG_TOPO.npresets == TOPO_ENGINE_COUNT && ENG_TOPO.poly == TOPO_VOICES && ENG_TOPO.knob[0] == P_E0 &&
          ENG_TOPO.knob[3] == P_E3 && !strcmp(ENG_TOPO.edit[4].label, "MODE"));
}

static void test_silence(void)
{
    track_t *t = &trk[0];
    int ok;
    host_tracks_init();
    topo_on(t, 0);
    check("a TOPO part with no note: exactly zero for 1 s (no drone, no hiss)", trender(t, FS) == 0 && all_zero(FS));
    input_on(t, 60, 100);
    ok = trender(t, FS / 2u) > 1000;
    input_off(t, 60);
    trender(t, FS / 2u);                                  /* REL 0: the release ends */
    ok &= trender(t, FS / 2u) == 0 && all_zero(FS / 2u) && !busy_now();
    check("a note sounds; released (REL 0), the part is exactly zero again and has no voice left", ok);
    {
        topo_part_t before = *tp(t);                      /* (ANALOG keeps no engine memory: the region stays as TOPO left it) */
        host_preset(t, 0, 1);                             /* ANALOG SOFT PAD */
        input_on(t, 60, 100);
        trender(t, FS / 4u);
        check("a part on another engine never runs the drone (its state untouched, the UI's view none)",
              !memcmp(&before, tp(t), sizeof before) && !topo_dsp_of(t));
    }
    all_off(t);
}

static void test_pitch(void)
{
    track_t *t = &trk[0];
    topo_part_t *s;
    double per;
    uint32_t k, n = 0, ok = 1;
    static const double HZ[3] = {261.6256, 329.6276, 391.9954};
    host_tracks_init();
    topo_on(t, 2);                                        /* SOFT TRI */
    t->p[P_E0] = 0;                                       /* DTUNE 0, WARB 0: no detune, no tape wobble */
    t->p[P_E1] = 0;
    t->p[P_E2] = 127;
    input_on(t, 57, 100);                                 /* A3 */
    trender(t, FS);
    per = period_of(FS / 4u, 8192u, (uint32_t)(FS / 260.0), (uint32_t)(FS / 180.0));
    printf("    A3: period %.2f samples = %.2f Hz\n", per, FS / per);
    check("one held A3 sounds at 220 Hz (+-1 %)", fabs(FS / per - 220.0) < 2.2);
    all_off(t);
    trender(t, FS / 4u);
    input_on(t, 60, 100);
    input_on(t, 64, 100);
    input_on(t, 67, 100);
    trender(t, FS / 4u);
    s = tp(t);
    for (k = 0; k < TOPO_VOICES; k++) {
        uint32_t j;
        if (!((s->seen >> k) & 1u))
            continue;
        n++;
        for (j = 0; j < 3u && fabs(s->hz[k] - HZ[j]) > HZ[j] * 0.003; j++)
            ;
        ok &= j < 3u && s->lvl[k] > 0.5f;
    }
    check("a held C E G: three slots, at 261.6 / 329.6 / 392.0 Hz (+-0.3 %), each heard", ok && n == 3u);
    input_on(t, 71, 100);
    input_on(t, 74, 100);
    trender(t, FS / 4u);
    for (k = 0, n = 0; k < TOPO_VOICES; k++)
        n += (s->seen >> k) & 1u;
    check("five keys on POLY 4: four slots heard, never a fifth", n == 4u);
    all_off(t);
}

static void test_knobs(void)
{
    track_t *t = &trk[0];
    const TopoDroneDSP *d;
    int ok;
    host_tracks_init();
    topo_on(t, 0);
    t->p[P_E0] = 127;
    t->p[P_E1] = 0;
    t->p[P_E2] = 64;
    t->p[P_E3] = 32;
    t->p[P_E4] = 7;
    t->p[P_E5] = 1;
    song.g[G_BPM] = 72;
    input_on(t, 60, 100);
    trender(t, CTL * 4u);
    d = topo_dsp_of(t);
    ok = d && d == &tp(t)->dsp && d->detune == 1.0f && d->warb == 0.0f && fabsf(d->flt - 64 / 127.0f) < 1e-6f &&
         fabsf(d->chor - 32 / 127.0f) < 1e-6f && d->engine == TOPO_ENGINE_OB_PAD;
    check("DTUNE WARB FLT CHOR and MODE reach the drone (0..127 -> 0..1, MODE 7 OBPAD)", ok);
    check("SYNC ON: the drone's tempo is the song's (72 BPM)", d && d->bpm == 72.0f);
    song.g[G_BPM] = 140;                                  /* (what midi_clock.c does with an external clock) */
    trender(t, CTL);
    check("  the song's tempo changes (140 BPM): the drone follows in the next block", d && d->bpm == 140.0f);
    t->p[P_E5] = 0;
    trender(t, CTL);
    check("SYNC OFF: 90 BPM, whatever the song's", d && d->bpm == TOPO_FREE_BPM);
    all_off(t);
}

static void test_stability(void)
{
    track_t *t = &trk[0];
    uint32_t m, c, k, fails = 0;
    int32_t peak, worst = 0;
    static const uint8_t KEYS[5] = {36, 48, 55, 64, 96};
    for (m = 0; m < TOPO_ENGINE_COUNT; m++)
        for (c = 0; c < 16u; c++) {
            host_tracks_init();
            topo_on(t, m);
            for (k = 0; k < 4u; k++)
                t->p[P_E0 + k] = (c >> k) & 1u ? 127 : 0;
            t->p[P_E4] = (int16_t)m;
            t->p[P_LEVEL] = 127;
            for (k = 0; k < 5u; k++)
                input_on(t, KEYS[k], 127);
            peak = trender(t, FS / 2u);
            if (peak > worst)
                worst = peak;
            if (!finite_dsp(&tp(t)->dsp) || peak > 4 * VOICE_FS || trms(FS / 4u, FS / 4u) < 50.0) {
                printf("    mode %u corner %x: peak %d rms %.0f finite %d\n", m, c, peak, trms(FS / 4u, FS / 4u),
                       finite_dsp(&tp(t)->dsp));
                fails++;
            }
            all_off(t);
        }
    printf("    the loudest sample over the 176 cases: %d (4 x VOICE_FS %d)\n", worst, 4 * VOICE_FS);
    check("every mode x the 16 corners of the four knobs, five keys at 127: finite, sounding, peak <= 4 x VOICE_FS",
          fails == 0);
}

static void test_level(void)
{
    track_t *t = &trk[0];
    double topo, pad;
    static const uint8_t TRIAD[3] = {60, 64, 67};
    uint32_t k;
    host_tracks_init();
    topo_on(t, 0);                                        /* TAPE DRONE */
    for (k = 0; k < 3u; k++)
        input_on(t, TRIAD[k], 100);
    trender(t, FS);
    topo = trms(FS / 2u, FS / 2u);
    all_off(t);
    host_tracks_init();
    host_preset(t, 0, 1);                                 /* ANALOG SOFT PAD */
    t->p[P_ATK] = 0;
    for (k = 0; k < 3u; k++)
        input_on(t, TRIAD[k], 100);
    trender(t, FS);
    pad = trms(FS / 2u, FS / 2u);
    all_off(t);
    printf("    triad RMS: TOPO TAPE DRONE %.0f, ANALOG SOFT PAD %.0f (%.1f dB)\n", topo, pad, 20 * log10(topo / pad));
    check("TOPO's level: a triad within 10 dB of ANALOG SOFT PAD's", fabs(20 * log10(topo / pad)) < 10.0);
}

static void test_memory(void)
{
    track_t *a = &trk[0], *b = &trk[1];
    int ok;
    host_tracks_init();
    topo_on(a, 0);
    input_on(a, 60, 100);
    trender(a, FS / 4u);
    all_off(a);
    trender(a, FS / 8u);
    host_preset(a, ENGI_PHYS, 0);                         /* PHYS: its slots in the same region */
    input_on(a, 60, 100);
    trender(a, FS / 4u);
    all_off(a);
    trender(a, FS / 4u);
    topo_on(a, 0);
    ok = !tp(a)->ready && !tp(a)->seen;                   /* (zeroed by eng_mem_claim: the power-on state) */
    input_on(a, 62, 100);
    ok &= trender(a, FS / 4u) > 1000 && tp(a)->ready && finite_dsp(&tp(a)->dsp);
    check("TOPO -> PHYS -> TOPO: the drone starts again from its power-on state, and sounds", ok);
    topo_on(b, 4);
    b->p[P_E4] = 4;
    input_on(b, 48, 100);
    trender(b, FS / 4u);
    check("two TOPO parts: a drone each (own region, own mode)",
          topo_dsp_of(a) && topo_dsp_of(b) && topo_dsp_of(a) != topo_dsp_of(b) &&
          topo_dsp_of(a)->engine == TOPO_ENGINE_PD_HYBRID && topo_dsp_of(b)->engine == TOPO_ENGINE_DUAL_SAW_DARK);
    all_off(a);
    all_off(b);
}

int main(void)
{
    test_registration();
    test_silence();
    test_pitch();
    test_knobs();
    test_stability();
    test_level();
    test_memory();
    if (bad) {
        printf("topo: %d FAILED\n", bad);
        return 1;
    }
    printf("topo: all passed\n");
    return 0;
}
