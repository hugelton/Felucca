/* SPDX-License-Identifier: GPL-3.0-only */
/* P5: experimental two-oscillator subtractive synthesizer, not a Prophet-5 circuit model. */
static const char *const P5_WAVES[] = {"SAW", "SQR", "TRI"};

static void p5_note_on(track_t *t, voice_t *v)
{
    (void)t;
    v->ph[1] = v->ph[0] + 0x40000000u;
    v->s[0] = v->s[1] = 0;
    v->s[2] = 0;
    v->s[3] = 1;
}

static int32_t p5_osc(uint32_t wave, uint32_t phase, uint32_t inc, uint32_t width)
{
    if (wave == 1u)
        return osc_pulse(phase, inc, width);
    if (wave == 2u)
        return osc_tri(phase);
    return osc_saw(phase, inc);
}

static void p5_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t a = v->ph[0], b = v->ph[1], i;
    uint32_t inc_a = m->inc, inc_b = cents_inc(m->pitch16, p[P_E2], m->fine);
    int32_t shape = clamp(m->shape + ((p[P_E7] - 64) * 256), 0, 127 << 8);
    uint32_t width = 0x80000000u + ((uint32_t)(shape - (64 << 8)) << 15);
    int32_t mix_b = p[P_E3] * 258, mix_a = 32767 - mix_b;
    int32_t f1 = v->s[0], f2 = v->s[1];
    int32_t cut = (p[P_E4] << 8) + m->cutoff + (p[P_E6] * (v->pitch16 - 60 * 16) >> 4);
    tsvf_t filter;
    tsvf_coef(&filter, cut, p[P_E5]);
    for (i = 0; i < n; i++) {
        int32_t x = mulq15(p5_osc((uint32_t)p[P_E0], a, inc_a, width), mix_a)
                  + mulq15(p5_osc((uint32_t)p[P_E1], b, inc_b, width), mix_b);
        int32_t y = soft_knee(tsvf_lp(&filter, x >> 1, &f1, &f2), 16000) * 2;
        out[i] += voice_amp(y, m, i) * 2;
        a += inc_a;
        b += inc_b;
    }
    v->ph[0] = a;
    v->ph[1] = b;
    v->s[0] = f1;
    v->s[1] = f2;
}

static const preset_t P5_PRESETS[] = {
    {"P5 INIT", {0, 0, 4, 64, 90, 20, 64, 64}, {4, 70, 100, 50}, 20, 0, FX(0, 10, 10, 20), PAT(0)},
    {"MODEL D BS", {0, 1, -8, 48, 48, 36, 48, 64}, {0, 55, 85, 25}, 35, 1, FX(8, 0, 0, 10), PAT(0)},
    {"MICRO LEAD", {1, 0, 9, 48, 87, 45, 50, 82}, {2, 55, 105, 35}, 18, 1, FX(4, 18, 32, 18), PAT(0)},
    {"MINI PAD", {0, 2, 12, 48, 65, 16, 40, 64}, {65, 85, 105, 90}, 12, 0, FX(0, 40, 12, 55), PAT(0)},
    {"FREAK PLK", {1, 2, 23, 55, 55, 62, 70, 100}, {0, 65, 0, 45}, 50, 0, FX(0, 14, 25, 30), PAT(0)},
    {"M1 KEYS", {2, 0, 2, 30, 95, 8, 70, 64}, {1, 70, 18, 55}, 15, 0, FX(0, 22, 12, 35), PAT(0)},
    {"P08 BRASS", {0, 1, 7, 45, 52, 24, 55, 70}, {25, 65, 95, 45}, 40, 0, FX(0, 18, 10, 30), PAT(0)},
    {"WOBBLE BS", {0, 1, -8, 55, 48, 70, 32, 72}, {0, 55, 105, 25}, 10, 1, FX(45, 0, 0, 8), PAT(0)},
    {"REESE BASS", {0, 0, 23, 64, 58, 25, 35, 64}, {3, 65, 110, 30}, 20, 1, FX(20, 12, 0, 12), PAT(0)},
    {"DUB GROWL", {1, 0, -17, 58, 42, 90, 45, 90}, {0, 75, 35, 25}, 55, 1, FX(45, 0, 0, 8), PAT(0)},
    {"DUSTY PAD", {2, 0, -10, 42, 44, 18, 32, 64}, {70, 85, 100, 95}, 10, 0, FX(0, 24, 18, 65), PAT(0)},
    {"DARK KEYS", {2, 1, 5, 28, 62, 18, 55, 72}, {1, 75, 18, 50}, 25, 0, FX(4, 12, 20, 40), PAT(0)},
    {"TRIP PLUCK", {0, 2, 7, 45, 38, 35, 50, 64}, {0, 72, 0, 45}, 48, 0, FX(6, 8, 35, 35), PAT(0)},
    {"VCS SPACE", {1, 2, 31, 56, 70, 80, 20, 95}, {35, 75, 85, 75}, 45, 0, FX(6, 18, 50, 55), PAT(0)},
    {"SH101 BASS", {0, 1, -3, 32, 46, 55, 60, 64}, {0, 60, 55, 25}, 48, 1, FX(8, 0, 0, 8), PAT(0)},
    {"OB TWO PAD", {0, 0, 16, 64, 64, 22, 38, 64}, {55, 75, 105, 75}, 18, 0, FX(0, 35, 12, 48), PAT(0)},
    {"MONOP LEAD", {0, 1, 18, 58, 88, 30, 55, 74}, {3, 60, 100, 40}, 22, 1, FX(5, 20, 28, 20), PAT(0)},
};
_Static_assert(NELEM(P5_PRESETS) <= 23, "P5 favorites capacity");
_Static_assert(NELEM(ANALOG_PRESETS) <= 240, "P5 favorites reserve ANALOG preset bits 240..255");

static void p5_preset_mod(track_t *t, uint32_t preset)
{
    if (preset == 7u) {
        t->p[P_LSYNC] = 6;       /* one cycle per eighth note */
        t->p[P_LD_FLT] = 50;
    }
}

static const engine_t ENG_P5 = {
    .name = "P5 STYLE",
    .page_title = {"OSC", "FILTER"},
    .edit = {
        {"OSC A", F_ENUM, 0, 2, 0, P5_WAVES, 0},
        {"OSC B", F_ENUM, 0, 2, 0, P5_WAVES, 0},
        {"DETUNE", F_INT, -63, 63, 4, 0, "ct"},
        {"MIX", F_PCT, 0, 127, 64, 0, 0},
        {"CUT", F_CUTOFF, 0, 127, 90, 0, 0},
        {"RES", F_PCT, 0, 127, 20, 0, 0},
        {"KTR", F_PCT, 0, 127, 64, 0, 0},
        {"PWM", F_PCT, 0, 127, 64, 0, 0},
    },
    .presets = P5_PRESETS,
    .npresets = NELEM(P5_PRESETS),
    .note_on = p5_note_on,
    .render = p5_render,
    .knob = {P_E4, P_E5, P_ATK, P_REL},
    .poly = 5,
    .keep = 0x03,
};
