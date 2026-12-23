/* SPDX-License-Identifier: GPL-3.0-only
 * Topo: the drone (drone_dsp.c, the browser page's sound) as a Felucca engine. Each note held or sequenced is a
 * voice, so a chord of up to NVOICE notes is the drone; the part's ADSR, glide, LFOs, matrix, PAN, the FX sends
 * (CHORUS, DELAY, REVERB: in place of drone_dsp.c's own 192 KB tape echo) and the presets are Felucca's.
 * Fixed point, as the other engines, after drone_dsp.c (float):
 *   - the tape transport, per part, once a block (topo_block): a brownian sag, a wow of half a bar and a flutter of
 *     three per beat at the song's tempo (G_BPM, followed live), WARB deep: tape_c16, a pitch offset in 1/16 cent
 *   - per voice: a slow drift LFO (its rate by the voice's slot, DRIFT faster), the detune spread across the slots
 *     (DTN, up to +-35 cents), the oscillators of MODE, a 4-pole low-pass (CUT: 120 Hz .. 7.7 kHz, drone_dsp.c's ran
 *     to 1.3 kHz only; swept by the drift), a little hiss
 * EDIT 1 (TOPO): MODE DTN WARB CUT; EDIT 2 (TAPE): DRFT TONE SUB HISS. KNOB 1..4: MODE DTN WARB CUT.
 * Each MODE has a sound of its own (topo_render): ORGAN drawbars and a key click, steady and unfiltered; GLASS an
 * FM bell; STRNG three spread saws (a string machine); CHOIR a voice through three vowel formants; BRASS a filter
 * that opens with the swell; NOISE wind through a resonant band-pass. TONE is each MODE's own character control.
 * DRFT also makes the voices breathe (above 32): each swells and fades on its own slow cycle, so a held chord forms and
 * dissolves (the idea from AMB-1's pad, Charles Vestal, MPL-2.0; no code from it here). */

static const char *const N_TOPO_MODE[] = {"PD", "ORGAN", "TRI", "GLASS", "SAWS", "NOISE",
                                          "BRASS", "OBPAD", "STRNG", "CHOIR", "SUB"};
enum { TM_PD, TM_ORGAN, TM_TRI, TM_GLASS, TM_SAWS, TM_NOISE, TM_BRASS, TM_OBPAD, TM_STRNG, TM_CHOIR, TM_SUB };

typedef struct {                 /* per part, once per block (topo_block) */
    uint32_t wow, flut;          /* tape wow and flutter phases */
    int32_t brown;               /* the brownian sag, Q15 */
    int32_t rng;                 /* noise32 state */
    int32_t tape_c16;            /* this block's tape pitch offset, 1/16 cent */
    int32_t warb;                /* WARB, Q15 */
} topo_part_t;
static topo_part_t topo_p[NPART];

static uint32_t topo_part(const track_t *t) { return (uint32_t)(t - trk) % NPART; }

/* the tape: drone_dsp.c's per-sample brownian walk, wow (bar / 8 Hz) and flutter (3 per beat), once a block of CTL */
static void topo_block(track_t *t)
{
    topo_part_t *T = &topo_p[topo_part(t)];
    int32_t bpm = song.g[G_BPM] >= 30 ? song.g[G_BPM] : 90, r, wow, flut;
    uint32_t base;
    if (!T->rng)
        T->rng = 0x1984BEEF + (int32_t)topo_part(t);
    T->warb = t->p[P_E2] * 258;                                  /* 0..127 -> Q15 */
    r = (int32_t)(noise32(&T->rng) >> 17) - 16384;               /* +-16384 */
    /* 32 samples of +-0.00035 steps and 0.99992 decay: a step of ~0.002 and 0.99744 a block (at full WARB) */
    T->brown = clamp(((T->brown * 32684) >> 15) + (mulq15(r, T->warb) >> 8), -32767, 32767);
    /* a block's phase step for 1 Hz: 2^32 * CTL / FS = 3116; wow = BPM / 480 Hz, flutter = BPM / 20 Hz */
    base = (uint32_t)bpm * 3116u;
    T->wow += (base / 480u) + (uint32_t)(((int32_t)(base / 480u) >> 8) * (T->brown >> 7) * 15 >> 8);
    T->flut += (base / 20u) + (uint32_t)(((int32_t)(base / 20u) >> 8) * (T->brown >> 7) * 20 >> 8);
    wow = osc_sine(T->wow);
    flut = mulq15(osc_sine(T->flut), 18022 + mulq15(T->brown, 8192));   /* 0.55 + 0.25 brown */
    /* (wow 16 + flutter 7.5 + brown 7) cents, x WARB, in 1/16 cent */
    T->tape_c16 = mulq15((wow * 16 + ((flut * 15) >> 1) + T->brown * 7) >> 11, T->warb);
}

static void topo_note_on(track_t *t, voice_t *v)
{
    uint32_t slot = (uint32_t)(v - t->v) & 3u;
    v->s[4] = (int32_t)(slot * 0x3AE147AEu);                   /* drift phases 0.23 apart, as drone_dsp.c */
    v->s[5] = 0;                                                /* GLASS's modulator, STRNG's third saw, a CHOIR formant */
    v->s[6] = t->p[P_E0] == TM_ORGAN ? 220 : 0;                 /* ORGAN: the key click, 5 ms; NOISE / CHOIR: filter state */
    if (!v->s[7])
        v->s[7] = 0x2468ACE + (int32_t)v->age;                  /* noise state */
    v->ph[1] = v->ph[0] + (1u << 25);
}

/* a one-pole low-pass of x into *s, coefficient a Q15 */
static inline int32_t topo_lp(int32_t *s, int32_t x, int32_t a) { return *s += mulq15(x - *s, a); }
/* a Chamberlin state-variable band-pass (f = 2 sin(pi fc / FS), q = 1 / Q, both Q15): x small (|x| < 4096), so the
 * states stay under 2^17 and every product in 32 bits */
static inline int32_t topo_bp(int32_t *lp, int32_t *bp, int32_t x, int32_t f, int32_t q)
{
    int32_t hp = x - *lp - mulq15(*bp, q);
    *bp += mulq15(hp, f);
    *lp += mulq15(*bp, f);
    return *bp;
}
/* f of a band-pass at hz: 2 pi hz / FS, Q15 (4.67 per Hz; fine below FS / 8) */
#define TOPO_SVF_F(hz) ((hz) * 467 / 100)

/* CHOIR's vowels (TONE: OO .. OH .. AH .. EH), the first three formants in Hz, and their levels (Q15) */
static const int16_t TOPO_VOWEL[4][3] = {{325, 700, 2530}, {450, 800, 2830}, {750, 1150, 2900}, {500, 1700, 2600}};

/* MODE's own character, on TONE (0..127), each mode's: PD the saw's share; ORGAN the drawbars (mellow .. full);
 * TRI the octave sine; GLASS the modulator's ratio (2 .. 3.5: harmonic .. bell); SAWS the twin's detune (0.65 .. 3 %);
 * NOISE the band-pass's resonance; BRASS how far the filter follows the swell; OBPAD saw .. triangle; STRNG the
 * ensemble's spread; CHOIR the vowel; SUB sine .. square */
static void topo_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    static const int32_t DRIFT_MULT[4] = {12124, 7537, 6226, 4260};   /* 0.37 0.23 0.19 0.13, Q15 */
    static const int32_t SPREAD[4] = {-32767, -11469, 13107, 32767};   /* -1 -0.35 0.4 1 */
    const int16_t *p = t->p;
    const topo_part_t *T = &topo_p[topo_part(t)];
    uint32_t slot = (uint32_t)(v - t->v) & 3u, mode = (uint32_t)p[P_E0] % 11u, i;
    int32_t bpm = song.g[G_BPM] >= 30 ? song.g[G_BPM] : 90;
    int32_t chor = p[P_E4] * 258, flt = p[P_E3] * 258, warb = T->warb;
    int32_t tone = p[P_E5] * 258, sub = p[P_E6] * 258, hiss = p[P_E7] * 4;
    int32_t dv, c16, cut, a, boost = 0, w16, ix, fq = 0, qq = 0, fv[3] = {0, 0, 0}, breath;
    uint32_t inc, inc2, incs, incm, rate, ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2], ph3 = (uint32_t)v->s[5];
    int32_t s0 = v->s[0], s1 = v->s[1], s2 = v->s[2], s3 = v->s[3], b1 = v->s[6], nst = v->s[7], s5 = v->s[5];
    uint32_t r1 = 0, r2 = 0, filt = mode != TM_ORGAN && mode != TM_CHOIR && mode != TM_NOISE;   /* the 4-pole low-pass */

    /* the drift LFO, once a block: bar / 4 Hz x the slot's multiplier x (0.65 + 0.7 DRIFT) */
    rate = (uint32_t)bpm * 12985u;                               /* bar Hz's block step: BPM / 240 Hz x 2^32 x CTL / FS
                                                                  * (3116494 a Hz; was 1000x too slow until Topo 1) */
    rate = (uint32_t)mulq15((int32_t)(rate >> 2), DRIFT_MULT[slot]) * 4u;
    rate = (uint32_t)mulq15((int32_t)(rate >> 2), 21299 + mulq15(chor, 22938)) * 4u;
    v->s[4] = (int32_t)((uint32_t)v->s[4] + (rate > 46747u ? rate : 46747u));   /* at least 0.015 Hz */
    dv = osc_sine((uint32_t)v->s[4]);                            /* Q15 */
    /* breathing (Topo, after AMB-1's pad): each voice swells and fades on its own drift cycle (the slots' rates differ,
     * ~8..25 s), a quarter turn from its pitch drift; DRFT above 32 sets how deep (to -95 %, near silence), below it none */
    {
        int32_t bd = clamp((p[P_E4] - 32) * 345, 0, 31129);
        breath = 32767 - mulq15(bd, 16384 - (osc_sine((uint32_t)v->s[4] + 0x40000000u) >> 1));
    }

    /* pitch: the tape, the drift (3.5 cents x WARB) and the spread (DTN, 35 cents), on the note's pitch; ORGAN steady
     * (a quarter of the tape, no drift) */
    c16 = (mode == TM_ORGAN ? T->tape_c16 >> 2 : T->tape_c16 + (mulq15(dv, warb) * 56 >> 15))
        + (mulq15(SPREAD[slot], p[P_E1] * 258) * 560 >> 15);
    inc = cents_inc(m->pitch16, c16 >> 4, m->fine + (((c16 & 15) * 2367) >> 4) / 100);
    if (mode == TM_SAWS)                                         /* the twin: +0.65 .. +3 % (TONE: the beating) */
        inc2 = inc + (inc >> 8) * (uint32_t)(166 + (tone * 600 >> 15)) / 100u;
    else if (mode == TM_STRNG)                                   /* the ensemble: two more saws, +- 4 .. 22 cents */
        inc2 = inc + (inc >> 12) * (uint32_t)(10 + (tone * 45 >> 15) + (mulq15(dv, 6)));
    else
        inc2 = inc + (inc >> 8) * 166u / 100u;                   /* the detuned twin, x1.0065 */
    incs = inc >> 1;                                             /* the sub, an octave down */
    if (mode == TM_GLASS)                                        /* the modulator: x2 .. x3.5 (TONE) */
        incm = (inc >> 9) * (uint32_t)(1024 + (tone * 768 >> 15));
    else if (mode == TM_STRNG)
        incm = inc - (inc2 - inc);                               /* STRNG's third saw, as far below */
    else
        incm = inc << 1;

    /* PD's warp point (0.25 + 0.2 drift of the cycle) and its two slopes, Q16 of the phase */
    w16 = clamp(16384 + mulq15(dv, 13107), 3277, 62259);
    if (mode == TM_PD) {
        r1 = (32768u << 16) / (uint32_t)w16;
        r2 = (32768u << 16) / (uint32_t)(65536 - w16);
    }
    ix = 26214 + mulq15(mulq15(16384 + (dv >> 1), 29491), chor);   /* GLASS: index 0.8 + 0.9 (0.5 + 0.5 drift) DRIFT */
    if (mode == TM_GLASS)
        ix += mulq15(tone, 19661);                               /* .. + 0.6 with the ratio: brighter as it rings */
    if (mode == TM_BRASS)
        boost = mulq15(16384 + (dv >> 1), 480);

    /* the 4-pole low-pass, wider than drone_dsp.c's (190 .. 1340 Hz, every MODE alike dark): 120 Hz x 2^(6 CUT),
     * 120 .. 7680 Hz (CUT 48: ~580 Hz, its default's ~630), swept +-30 % by the drift, + BRASS's bloom; each pole
     * a = w / (1 + w), w = 2 pi f / FS (4.67 per Hz, Q15). BRASS: the cutoff follows the swell (TONE how far) */
    {
        int32_t e = p[P_E3] * 6 * 256 / 127, oc = e >> 8, fr = e & 255;      /* octaves above 120 Hz, Q8 */
        int32_t f = (120 << oc) + (((120 << oc) * fr * (168 + ((88 * fr) >> 8))) >> 16);   /* 2^fr ~ 1 + .66 fr + .34 fr^2 */
        int32_t w;
        if (mode == TM_BRASS)                                    /* 1 - TONE (1 - env): shut at rest, CUT at the peak */
            f = mulq15(f, 32767 - mulq15(tone, 32767 - clamp(m->envq15, 0, 32767))) + 60;
        cut = f + mulq15(f, mulq15(dv, 9830)) + boost;
        w = cut * 467 / 100;
        a = clamp((w << 15) / (32768 + w), 164, 24000);   /* (w < 49000: no overflow) */
        if (mode == TM_NOISE) {                                  /* a resonant band-pass at the cutoff, Q 1.4 .. 12 */
            fq = clamp(TOPO_SVF_F(clamp(cut, 60, 5000)), 280, 23000);
            qq = 23170 - mulq15(tone, 20440);
        }
    }
    if (mode == TM_CHOIR) {                                      /* the vowel: TONE across OO OH AH EH, CUT shifts them */
        int32_t pos = tone * 3, k0 = pos >> 15, fr = pos & 32767, sh = 26214 + mulq15(flt, 13107);   /* x0.8 .. x1.2 */
        uint32_t k;
        if (k0 > 2) { k0 = 2; fr = 32767; }
        for (k = 0; k < 3u; k++) {
            int32_t hz = TOPO_VOWEL[k0][k] + mulq15(TOPO_VOWEL[k0 + 1][k] - TOPO_VOWEL[k0][k], fr);
            hz = mulq15(hz, sh) + mulq15(hz, mulq15(dv, 1311));   /* + the drift, +-4 % */
            fv[k] = clamp(TOPO_SVF_F(hz), 300, 26000);
        }
    }

    for (i = 0; i < n; i++) {
        int32_t x, sq = ph2 < 0x80000000u ? 4588 : -4588;      /* the sub square, 0.14 */
        int32_t saw = mulq15(osc_saw(ph0, inc), 11469);          /* 0.35 */
        switch (mode) {
        case TM_ORGAN: {                                          /* drawbars: 8' 4' 2 2/3' 2', mellow .. full */
            int32_t h2 = 6554 + mulq15(tone, 16384), h3 = mulq15(tone, 13107), h4 = mulq15(tone, 9830);
            x = mulq15(osc_sine(ph0) + mulq15(osc_sine(ph0 << 1), h2) + mulq15(osc_sine(ph0 * 3u), h3)
                       + mulq15(osc_sine(ph0 << 2), h4), 18022);
            if (b1 > 0) {                                         /* the key click */
                x += mulq15((int32_t)(noise32(&nst) >> 17) - 16384, b1 * 40);
                b1--;
            }
            x = mulq15(x, 9830 + flt);                            /* CUT: the level of the brighter bars, no filter */
            break;
        }
        case TM_TRI:
            x = mulq15(osc_tri(ph0), 24576) + mulq15(osc_sine(ph2), 11469) + mulq15(osc_sine(ph0 << 1), mulq15(tone, 9830));
            break;
        case TM_GLASS:
            x = mulq15(osc_sine(ph0 + (uint32_t)(mulq15(osc_sine(ph3), ix) * 20861)), 24576);   /* ix / 2pi cycles */
            ph3 += incm;
            break;
        case TM_SAWS:
            x = mulq15(saw + mulq15(osc_saw(ph1, inc2), 11469), 45056) + sq;   /* (x1.4 of drone_dsp.c's: as loud as the rest) */
            break;
        case TM_NOISE: {                                          /* white noise through the resonant band-pass */
            int32_t nz = ((int32_t)(noise32(&nst) >> 16) - 32768) >> 3;
            x = topo_bp(&s0, &s1, nz, fq, qq);
            x = mulq15(x, 26214 + mulq15(qq, 26214)) * 5 + mulq15(osc_sine(ph0), 3277);   /* (the louder, the less resonant) */
            break;
        }
        case TM_BRASS: {
            uint32_t pw = (uint32_t)clamp(11796 + mulq15(dv, 9175), 3932, 29491) << 17;   /* 0.36 + 0.28 drift */
            int32_t pu = ph0 < pw ? 12452 : -12452, bl = 16384 + (dv >> 1);
            x = mulq15(mulq15(saw, 36045) + mulq15(osc_saw(ph1, inc2), 13763) + mulq15(pu, 16384 + (bl >> 1)), 32767);   /* (x1.8) */
            break;
        }
        case TM_OBPAD: {                                          /* saws .. triangles (TONE) */
            int32_t saws = (saw + mulq15(osc_saw(ph1, inc2), 11469)) >> 1, tris = mulq15(osc_tri(ph0) + osc_tri(ph1), 9830);
            x = saws + mulq15(tris - saws, tone) + mulq15(osc_tri(ph0 >> 1), 14746);
            break;
        }
        case TM_STRNG:                                            /* three saws spread around the note, an octave sine */
            x = mulq15(saw + mulq15(osc_saw(ph1, inc2), 11469) + mulq15(osc_saw(ph3, incm), 11469), 24576)
                + mulq15(osc_sine(ph0 << 1), 4915);
            ph3 += incm;
            break;
        case TM_CHOIR: {                                          /* a saw with breath through three formants */
            int32_t src = ((saw >> 1) + mulq15(osc_saw(ph1, inc2), 5734) + (((int32_t)(noise32(&nst) >> 20)) - 2048)) >> 2;
            int32_t f1 = topo_bp(&s0, &s1, src, fv[0], 3277), f2 = topo_bp(&s2, &s3, src, fv[1], 3277);
            int32_t f3 = topo_bp(&b1, &s5, src, fv[2], 3277);
            x = mulq15(f1, 32767) + mulq15(f2, 19661) + mulq15(f3, 6554 + (flt >> 2));
            x = x * 4;                                            /* (as loud as the other MODEs) */
            break;
        }
        case TM_SUB:                                              /* sine .. square (TONE) */
            x = mulq15(osc_sine(ph2), 21299 - mulq15(tone, 10650)) + mulq15(sq, 21299 + mulq15(tone, 21299));
            break;
        default: {                                                /* PD: phase distortion + sub square + saw */
            uint32_t p16 = ph0 >> 16, pd = p16 < (uint32_t)w16 ? (p16 * r1) >> 16 : 32768u + (((p16 - (uint32_t)w16) * r2) >> 16);
            int32_t po = osc_sine(pd << 16), tb = clamp(tone + mulq15(dv, 4588), 0, 32767);
            x = mulq15(32767 - tb, mulq15(po, 26870) + sq) + mulq15(tb, mulq15(saw, 24576) + (po >> 2) + mulq15(sq, 13107));
            break;
        }
        }
        if (sub)                                                  /* SUB: the octave-down sine under any MODE */
            x += mulq15(osc_sine(ph2), mulq15(sub, 16384));
        ph0 += inc;
        ph1 += inc2;
        ph2 += incs;
        if (filt)
            x = topo_lp(&s3, topo_lp(&s2, topo_lp(&s1, topo_lp(&s0, x, a), a), a), a);
        if (hiss)
            x += mulq15((int32_t)(noise32(&nst) >> 17) - 16384, mulq15(hiss, warb));
        out[i] += voice_amp(mulq15(soft_knee(x, 20000), breath), m, i) * 2;
    }
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->ph[2] = ph2;
    v->s[0] = s0;
    v->s[1] = s1;
    v->s[2] = s2;
    v->s[3] = s3;
    v->s[5] = mode == TM_GLASS || mode == TM_STRNG ? (int32_t)ph3 : s5;
    v->s[6] = b1;
    v->s[7] = nst;
}

/* the presets: drone_dsp.c's defaults first (detune .25, warble .72, filter .38, drift .60), long swells, the delay
 * and reverb sends as its echo was */
static const preset_t TOPO_PRESETS[] = {
    /* MODE DTN WARB CUT DRFT TONE SUB HISS; ATK DEC SUS REL; FENV, MONO; DIST CHORUS DELAY REVERB */
    {"TAPE PD", {TM_PD, 32, 91, 48, 76, 30, 0, 24}, {90, 100, 127, 110}, 0, 0, FX(0, 20, 45, 60)},      /* drone_dsp.c's */
    {"GLASS", {TM_GLASS, 30, 24, 100, 90, 104, 0, 4}, {40, 100, 110, 112}, 0, 0, FX(0, 20, 70, 85)},   /* a bell, ringing */
    {"DARK SAWS", {TM_SAWS, 100, 60, 26, 30, 40, 70, 2}, {85, 100, 127, 105}, 0, 0, FX(12, 0, 20, 35)}, /* low, thick, slow */
    {"STRINGS", {TM_STRNG, 40, 30, 112, 100, 100, 0, 2}, {98, 100, 127, 112}, 0, 0, FX(0, 100, 15, 85)},  /* a string machine */
    {"ORGAN", {TM_ORGAN, 8, 12, 90, 20, 100, 0, 6}, {0, 100, 127, 22}, 0, 0, FX(4, 60, 0, 35)},        /* drawbars out, click */
    {"CHOIR", {TM_CHOIR, 36, 50, 64, 70, 70, 0, 10}, {104, 100, 127, 116}, 0, 0, FX(0, 30, 20, 100)},  /* "ah", far away */
    {"BRASS", {TM_BRASS, 40, 40, 104, 60, 110, 0, 4}, {60, 95, 100, 80}, 0, 0, FX(0, 15, 25, 45)},     /* swells open */
    {"OB PAD", {TM_OBPAD, 60, 55, 70, 72, 20, 25, 12}, {85, 100, 127, 105}, 0, 0, FX(0, 55, 30, 65)},
    {"SOFT TRI", {TM_TRI, 26, 50, 64, 60, 50, 0, 14}, {80, 100, 127, 100}, 0, 0, FX(0, 30, 40, 60)},
    {"NOISE WASH", {TM_NOISE, 64, 100, 72, 114, 96, 0, 0}, {110, 100, 127, 120}, 0, 0, FX(0, 30, 50, 95)},   /* wind */
    {"LOW ANCHOR", {TM_SUB, 19, 51, 40, 44, 50, 0, 8}, {70, 100, 127, 100}, 0, 1, FX(0, 0, 20, 40)},
};

static const engine_t ENG_TOPO = {
    .name = "TOPO",
    .page_title = {"TOPO", "TAPE"},
    .edit = {
        {"MODE", F_ENUM, 0, 10, 0, N_TOPO_MODE, 0},
        {"DTN", F_PCT, 0, 127, 32, 0, 0},
        {"WARB", F_PCT, 0, 127, 91, 0, 0},
        {"CUT", F_PCT, 0, 127, 48, 0, 0},
        {"DRFT", F_PCT, 0, 127, 76, 0, 0},
        {"TONE", F_PCT, 0, 127, 30, 0, 0},
        {"SUB", F_PCT, 0, 127, 0, 0, 0},
        {"HISS", F_PCT, 0, 127, 24, 0, 0},
    },
    .presets = TOPO_PRESETS,
    .npresets = NELEM(TOPO_PRESETS),
    .note_on = topo_note_on,
    .render = topo_render,
    .block = topo_block,
    .knob = {P_E0, P_E1, P_E2, P_E3},
    .keep = 0x0F,                /* the filter */
};
