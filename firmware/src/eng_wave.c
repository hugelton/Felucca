/* SPDX-License-Identifier: GPL-3.0-only */
/* Four original single-cycle frames; linear interpolation in phase and frame position. */
static const int16_t WAVE_FRAMES[4][16] = {
    {0, 12539, 23170, 30274, 32767, 30274, 23170, 12539, 0, -12539, -23170, -30274, -32767, -30274, -23170, -12539},
    {0, 8192, 16384, 24576, 32767, 24576, 16384, 8192, 0, -8192, -16384, -24576, -32767, -24576, -16384, -8192},
    {0, 4096, 8192, 12288, 16384, 20480, 24576, 28672, 0, -28672, -24576, -20480, -16384, -12288, -8192, -4096},
    {0, 28000, 12000, 30000, 0, -30000, -12000, -28000, 0, 28000, 12000, 30000, 0, -30000, -12000, -28000}
};

static int32_t wave_sample(uint32_t phase, uint32_t position)
{
    uint32_t pos = position * 3u, frame = pos >> 7, blend = pos & 127u;
    uint32_t index = phase >> 28, next = (index + 1u) & 15u, frac = (phase >> 20) & 255u;
    int32_t a = WAVE_FRAMES[frame][index];
    int32_t b = WAVE_FRAMES[frame + 1u][index];
    a += ((WAVE_FRAMES[frame][next] - a) * (int32_t)frac) >> 8;
    b += ((WAVE_FRAMES[frame + 1u][next] - b) * (int32_t)frac) >> 8;
    return a + (((b - a) * (int32_t)blend) >> 7);
}

static void wave_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t a = v->ph[0], b = v->ph[1], i, inc_a = m->inc;
    uint32_t inc_b = cents_inc(m->pitch16, p[P_E2], m->fine);
    int32_t modulation = ((m->shape - (64 << 8)) * p[P_E7]) >> 15;
    uint32_t pos_a = (uint32_t)clamp(p[P_E0] + modulation, 0, 127);
    uint32_t pos_b = (uint32_t)clamp(p[P_E1] + modulation, 0, 127);
    int32_t mix_b = p[P_E3] * 258, mix_a = 32767 - mix_b;
    int32_t f1 = v->s[0], f2 = v->s[1];
    int32_t cut = (p[P_E4] << 8) + m->cutoff + (p[P_E6] * (v->pitch16 - 60 * 16) >> 4);
    tsvf_t filter;
    tsvf_coef(&filter, cut, p[P_E5]);
    for (i = 0; i < n; i++) {
        int32_t x = mulq15(wave_sample(a, pos_a), mix_a) + mulq15(wave_sample(b, pos_b), mix_b);
        int32_t y = soft_knee(tsvf_lp(&filter, x >> 1, &f1, &f2), 16000) * 2;
        out[i] += voice_amp(y, m, i) * 2;
        a += inc_a;
        b += inc_b;
    }
    v->ph[0] = a; v->ph[1] = b;
    v->s[0] = f1; v->s[1] = f2;
}

static const preset_t WAVE_PRESETS[] = {
    {"WAVE INIT", {0, 35, 7, 48, 100, 15, 50, 100}, {2, 65, 110, 30}, 15, 0, FX(0, 8, 0, 10), PAT(0)},
    {"WAVE WOBBLE", {48, 80, -8, 55, 55, 60, 35, 127}, {0, 55, 105, 25}, 10, 1, FX(28, 0, 0, 8), PAT(0)},
    {"BRO GROWL", {78, 105, 18, 60, 65, 80, 30, 127}, {0, 65, 100, 30}, 18, 1, FX(55, 0, 0, 10), PAT(0)},
    {"DUB REESE", {45, 70, 28, 64, 58, 35, 30, 110}, {2, 75, 110, 35}, 16, 1, FX(25, 16, 0, 12), PAT(0)},
    {"ROBOT BASS", {100, 115, -20, 52, 72, 85, 40, 127}, {0, 65, 80, 20}, 35, 1, FX(45, 0, 5, 8), PAT(0)},
    {"WAVE LEAD", {55, 95, 10, 45, 95, 35, 55, 100}, {2, 55, 105, 40}, 20, 1, FX(20, 12, 24, 20), PAT(0)},
};
_Static_assert(NELEM(WAVE_PRESETS) <= 8, "wavetable favorites capacity");
_Static_assert(NELEM(ANALOG_PRESETS) <= 232, "wavetable favorites reserve ANALOG preset bits 232..239");

static void wave_preset_mod(track_t *t, uint32_t preset)
{
    if (preset > 0u && preset < 5u) {
        t->p[P_LSYNC] = 6;
        t->p[P_LD_SHP] = 50;
        t->p[P_LD_FLT] = 30;
    }
}

static const engine_t ENG_WAVE = {
    .name = "WAVETABL",
    .page_title = {"WAVES", "FILTER"},
    .edit = {
        {"WAVE A", F_PCT, 0, 127, 0, 0, 0},
        {"WAVE B", F_PCT, 0, 127, 35, 0, 0},
        {"DETUNE", F_INT, -63, 63, 7, 0, "ct"},
        {"MIX", F_PCT, 0, 127, 48, 0, 0},
        {"CUT", F_CUTOFF, 0, 127, 100, 0, 0},
        {"RES", F_PCT, 0, 127, 15, 0, 0},
        {"KTR", F_PCT, 0, 127, 50, 0, 0},
        {"MOD", F_PCT, 0, 127, 100, 0, 0},
    },
    .presets = WAVE_PRESETS,
    .npresets = NELEM(WAVE_PRESETS),
    .note_on = p5_note_on,
    .render = wave_render,
    .knob = {P_E0, P_E4, P_E5, P_REL},
    .poly = 5,
    .keep = 0x03,
};
