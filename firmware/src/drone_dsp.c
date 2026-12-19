/* TOPO drone DSP (drone_dsp.h). Plain C99 in single-precision float, with no library calls: no libm (sine from
 * the table below, the rest by hand) and no string.h, so it builds the same on the FM-1 (-fno-builtin) and on the
 * host. No mutable globals: two parts can render on the two cores at once (felucca.c FELUCCA_CPU2). */
#include "drone_dsp.h"

#define SINE_LUT_SIZE 256
#define SINE_LUT_MASK (SINE_LUT_SIZE - 1)
#define TOPO_TWO_PI 6.28318530717958647692f

/* sin(2 pi i / 256), i = 0..255 (python3: math.sin(2 * math.pi * i / 256), 8 decimals) */
static const float TOPO_SINE_LUT[SINE_LUT_SIZE] = {
    0.00000000f, 0.02454123f, 0.04906767f, 0.07356456f, 0.09801714f, 0.12241068f, 0.14673047f, 0.17096189f,
    0.19509032f, 0.21910124f, 0.24298018f, 0.26671276f, 0.29028468f, 0.31368174f, 0.33688985f, 0.35989504f,
    0.38268343f, 0.40524131f, 0.42755509f, 0.44961133f, 0.47139674f, 0.49289819f, 0.51410274f, 0.53499762f,
    0.55557023f, 0.57580819f, 0.59569930f, 0.61523159f, 0.63439328f, 0.65317284f, 0.67155895f, 0.68954054f,
    0.70710678f, 0.72424708f, 0.74095113f, 0.75720885f, 0.77301045f, 0.78834643f, 0.80320753f, 0.81758481f,
    0.83146961f, 0.84485357f, 0.85772861f, 0.87008699f, 0.88192126f, 0.89322430f, 0.90398929f, 0.91420976f,
    0.92387953f, 0.93299280f, 0.94154407f, 0.94952818f, 0.95694034f, 0.96377607f, 0.97003125f, 0.97570213f,
    0.98078528f, 0.98527764f, 0.98917651f, 0.99247953f, 0.99518473f, 0.99729046f, 0.99879546f, 0.99969882f,
    1.00000000f, 0.99969882f, 0.99879546f, 0.99729046f, 0.99518473f, 0.99247953f, 0.98917651f, 0.98527764f,
    0.98078528f, 0.97570213f, 0.97003125f, 0.96377607f, 0.95694034f, 0.94952818f, 0.94154407f, 0.93299280f,
    0.92387953f, 0.91420976f, 0.90398929f, 0.89322430f, 0.88192126f, 0.87008699f, 0.85772861f, 0.84485357f,
    0.83146961f, 0.81758481f, 0.80320753f, 0.78834643f, 0.77301045f, 0.75720885f, 0.74095113f, 0.72424708f,
    0.70710678f, 0.68954054f, 0.67155895f, 0.65317284f, 0.63439328f, 0.61523159f, 0.59569930f, 0.57580819f,
    0.55557023f, 0.53499762f, 0.51410274f, 0.49289819f, 0.47139674f, 0.44961133f, 0.42755509f, 0.40524131f,
    0.38268343f, 0.35989504f, 0.33688985f, 0.31368174f, 0.29028468f, 0.26671276f, 0.24298018f, 0.21910124f,
    0.19509032f, 0.17096189f, 0.14673047f, 0.12241068f, 0.09801714f, 0.07356456f, 0.04906767f, 0.02454123f,
    0.00000000f, -0.02454123f, -0.04906767f, -0.07356456f, -0.09801714f, -0.12241068f, -0.14673047f, -0.17096189f,
    -0.19509032f, -0.21910124f, -0.24298018f, -0.26671276f, -0.29028468f, -0.31368174f, -0.33688985f, -0.35989504f,
    -0.38268343f, -0.40524131f, -0.42755509f, -0.44961133f, -0.47139674f, -0.49289819f, -0.51410274f, -0.53499762f,
    -0.55557023f, -0.57580819f, -0.59569930f, -0.61523159f, -0.63439328f, -0.65317284f, -0.67155895f, -0.68954054f,
    -0.70710678f, -0.72424708f, -0.74095113f, -0.75720885f, -0.77301045f, -0.78834643f, -0.80320753f, -0.81758481f,
    -0.83146961f, -0.84485357f, -0.85772861f, -0.87008699f, -0.88192126f, -0.89322430f, -0.90398929f, -0.91420976f,
    -0.92387953f, -0.93299280f, -0.94154407f, -0.94952818f, -0.95694034f, -0.96377607f, -0.97003125f, -0.97570213f,
    -0.98078528f, -0.98527764f, -0.98917651f, -0.99247953f, -0.99518473f, -0.99729046f, -0.99879546f, -0.99969882f,
    -1.00000000f, -0.99969882f, -0.99879546f, -0.99729046f, -0.99518473f, -0.99247953f, -0.98917651f, -0.98527764f,
    -0.98078528f, -0.97570213f, -0.97003125f, -0.96377607f, -0.95694034f, -0.94952818f, -0.94154407f, -0.93299280f,
    -0.92387953f, -0.91420976f, -0.90398929f, -0.89322430f, -0.88192126f, -0.87008699f, -0.85772861f, -0.84485357f,
    -0.83146961f, -0.81758481f, -0.80320753f, -0.78834643f, -0.77301045f, -0.75720885f, -0.74095113f, -0.72424708f,
    -0.70710678f, -0.68954054f, -0.67155895f, -0.65317284f, -0.63439328f, -0.61523159f, -0.59569930f, -0.57580819f,
    -0.55557023f, -0.53499762f, -0.51410274f, -0.49289819f, -0.47139674f, -0.44961133f, -0.42755509f, -0.40524131f,
    -0.38268343f, -0.35989504f, -0.33688985f, -0.31368174f, -0.29028468f, -0.26671276f, -0.24298018f, -0.21910124f,
    -0.19509032f, -0.17096189f, -0.14673047f, -0.12241068f, -0.09801714f, -0.07356456f, -0.04906767f, -0.02454123f,
};

static const float DRIFT_MULT[TOPO_VOICES]   = { 0.37f, 0.23f, 0.19f, 0.13f };
static const float VOICE_SPREAD[TOPO_VOICES] = { -1.0f, -0.35f, 0.40f, 1.0f };
static const float DEFAULT_FMAJ9[TOPO_VOICES] = { 174.61f, 261.63f, 329.63f, 392.00f };
static const float SUB_MULT[TOPO_VOICES] = { 0.5f, 0.75f, 1.0f, 1.5f };   /* MONO SUB: the voices on the lowest note */

static const float FIXED_TIMB = 0.24f;
static const float MAX_DETUNE_CENTS = 35.0f;
static const float LN2_OVER_1200 = 0.00057762265f; /* ln(2) / 1200 */

static inline float clampf(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

static inline float topo_fabs(float x) {
    return x < 0.0f ? -x : x;
}

static inline float topo_fmax(float a, float b) {
    return a > b ? a : b;
}

static inline float soft_clip(float x) {
    return x / (1.0f + topo_fabs(x));
}

static inline float rand_bipolar(uint32_t *state) {
    *state = (*state * 1664525u + 1013904223u);
    return ((float)(*state >> 8) * (1.0f / 8388608.0f)) - 1.0f;
}

static inline float wrap_phase(float p) {
    while (p >= 1.0f) p -= 1.0f;
    while (p < 0.0f)  p += 1.0f;
    return p;
}

static inline float fast_sin(float phase01) {
    float pos = wrap_phase(phase01) * (float)SINE_LUT_SIZE;
    int idx = (int)pos;
    float frac = pos - (float)idx;
    float a = TOPO_SINE_LUT[idx & SINE_LUT_MASK];
    float b = TOPO_SINE_LUT[(idx + 1) & SINE_LUT_MASK];
    return a + frac * (b - a);
}

/* Fast 2^(cents/1200) using 2nd-order exp(x) approximation; avoids per-sample powf() */
static inline float fast_cents_to_ratio(float cents) {
    float x = cents * LN2_OVER_1200;
    return 1.0f + x + 0.5f * x * x;
}

static inline float tri_wave(float p) {
    p = wrap_phase(p);
    return 1.0f - 4.0f * topo_fabs(p - 0.5f);
}

#if TOPO_MAX_ECHO_SAMPLES > 0
static inline int16_t float_to_i16(float x) {
    float s = clampf(x, -1.0f, 1.0f) * 32767.0f;
    return (int16_t)s;
}

static inline float i16_to_float(int16_t x) {
    return (float)x * (1.0f / 32768.0f);
}
#endif

static void topo_dsp_init(TopoDroneDSP *dsp, float sample_rate, float bpm) {
    unsigned char *b = (unsigned char *)dsp;
    unsigned int i;
    for (i = 0; i < sizeof(*dsp); i++)
        b[i] = 0;
    dsp->sample_rate = (sample_rate > 1000.0f) ? sample_rate : 48000.0f;
    topo_dsp_set_bpm(dsp, bpm);

    dsp->echo_len = (int)(dsp->sample_rate * 1.0f);
    if (dsp->echo_len > TOPO_MAX_ECHO_SAMPLES) {
        dsp->echo_len = TOPO_MAX_ECHO_SAMPLES;
    }

    dsp->engine = TOPO_ENGINE_PD_HYBRID;
    dsp->detune = 0.25f;
    dsp->warb   = 0.72f;
    dsp->flt    = 0.38f;
    dsp->chor   = 0.60f;
    dsp->rng    = 0x1984BEEFu;

    for (int v = 0; v < TOPO_VOICES; v++) {
        dsp->drift_phase[v] = (float)v * 0.23f;
        dsp->level[v] = 1.0f;
    }

    topo_dsp_set_chord(dsp, DEFAULT_FMAJ9);
}

static void topo_dsp_set_bpm(TopoDroneDSP *dsp, float bpm) {
    dsp->bpm = clampf(bpm, 30.0f, 240.0f);
}

static void topo_dsp_set_engine(TopoDroneDSP *dsp, TopoEngineMode engine) {
    if ((int)engine >= 0 && engine < TOPO_ENGINE_COUNT) {
        dsp->engine = engine;
    }
}

static void topo_dsp_set_knobs(TopoDroneDSP *dsp, float detune, float warb, float flt, float chor) {
    dsp->detune = clampf(detune, 0.0f, 1.0f);
    dsp->warb   = clampf(warb,   0.0f, 1.0f);
    dsp->flt    = clampf(flt,    0.0f, 1.0f);
    dsp->chor   = clampf(chor,   0.0f, 1.0f);
}

static void topo_dsp_set_chord(TopoDroneDSP *dsp, const float notes_hz[TOPO_VOICES]) {
    for (int v = 0; v < TOPO_VOICES; v++) {
        dsp->notes_hz[v] = clampf(notes_hz[v], 0.0f, 0.45f * dsp->sample_rate);
    }
}

/* each voice's level, 0 .. 1 (the TOPO engine: its envelope x velocity). A voice at 0 is not rendered: it costs
 * nothing and keeps its phases and filter state for when it comes back. topo_dsp_init sets every level to 1. */
static void topo_dsp_set_voice_levels(TopoDroneDSP *dsp, const float level[TOPO_VOICES]) {
    for (int v = 0; v < TOPO_VOICES; v++) {
        dsp->level[v] = clampf(level[v], 0.0f, 1.0f);
    }
}

static void topo_dsp_process_block(TopoDroneDSP *dsp, float *out_l, float *out_r, int num_frames) {
    const float inv_sr = 1.0f / dsp->sample_rate;
    const float two_pi = TOPO_TWO_PI;
    const float bps = dsp->bpm / 60.0f;
    const float bar_hz = bps / 4.0f;
#if TOPO_MAX_ECHO_SAMPLES > 0
    const float beat_samples = dsp->sample_rate / bps;
    const int ebuf = dsp->echo_len;
#endif

    for (int n = 0; n < num_frames; n++) {
        /* Slow brownian walk (tape aging / capstan drift) */
        float r_brown = rand_bipolar(&dsp->rng);
        dsp->brown_walk = clampf(
            (dsp->brown_walk + r_brown * 0.00035f * dsp->warb) * 0.99992f,
            -1.0f, 1.0f
        );

        /* BPM-tied wow (1/2 bar) & flutter (3x beat) with tape sag */
        float wow_hz = topo_fmax(0.15f, bar_hz * 0.5f * (1.0f + 0.06f * dsp->brown_walk));
        float flt_hz = topo_fmax(1.0f, bps * 3.0f * (1.0f + 0.08f * dsp->brown_walk));

        dsp->wow_phase = wrap_phase(dsp->wow_phase + wow_hz * inv_sr);
        dsp->flt_phase = wrap_phase(dsp->flt_phase + flt_hz * inv_sr);

        float wow = fast_sin(dsp->wow_phase);
        float flutter = fast_sin(dsp->flt_phase) * (0.55f + 0.25f * dsp->brown_walk);
        float tape_cents = (wow * 16.0f + flutter * 7.5f + dsp->brown_walk * 7.0f) * dsp->warb;

        float drone_mix_l = 0.0f;
        float drone_mix_r = 0.0f;
        float anchor = 0.0f;                    /* MONO SUB: the lowest sounding note (all four voices are on it) */
        if (dsp->engine == TOPO_ENGINE_MONO_SUB_DRONE) {
            for (int v = 0; v < TOPO_VOICES; v++)
                if (dsp->level[v] > 0.0f && dsp->notes_hz[v] > 0.0f && (anchor == 0.0f || dsp->notes_hz[v] < anchor))
                    anchor = dsp->notes_hz[v];
        }

        for (int v = 0; v < TOPO_VOICES; v++) {
            if (dsp->level[v] <= 0.0f)
                continue;                       /* (a silent voice: not rendered, its state waits) */
            float rate = topo_fmax(0.015f, bar_hz * DRIFT_MULT[v] * (0.65f + dsp->chor * 0.7f));
            dsp->drift_phase[v] = wrap_phase(dsp->drift_phase[v] + rate * inv_sr);
            float dv = fast_sin(dsp->drift_phase[v]);

            float det_cents = VOICE_SPREAD[v] * dsp->detune * MAX_DETUNE_CENTS;
            float cents = tape_cents + dv * 3.5f * dsp->warb + det_cents;

            float base_note = dsp->notes_hz[v];
            if (dsp->engine == TOPO_ENGINE_MONO_SUB_DRONE) {
                base_note = anchor * SUB_MULT[v];
            }

            float freq = base_note * fast_cents_to_ratio(cents);

            dsp->osc_phase[v] = wrap_phase(dsp->osc_phase[v] + freq * inv_sr);
            dsp->sub_phase[v] = wrap_phase(dsp->sub_phase[v] + freq * 0.5f * inv_sr);
            dsp->detune_phase[v] = wrap_phase(dsp->detune_phase[v] + freq * 1.0065f * inv_sr);

            float p = dsp->osc_phase[v];
            float p2 = dsp->detune_phase[v];
            float sub_sq = (dsp->sub_phase[v] < 0.5f) ? 0.14f : -0.14f;
            float saw = (p * 2.0f - 1.0f) * 0.35f;

            float x = 0.0f;
            float cut_boost = 0.0f;

            switch (dsp->engine) {
                case TOPO_ENGINE_TAPE_ORGAN: {
                    float h1 = fast_sin(p);
                    float h2 = fast_sin(p * 2.0f) * 0.32f;
                    float h3 = fast_sin(p * 3.0f) * 0.12f;
                    x = (h1 + h2 + h3) * 0.65f;
                    break;
                }
                case TOPO_ENGINE_SOFT_TRI: {
                    float sub_sin = fast_sin(dsp->sub_phase[v]) * 0.35f;
                    x = tri_wave(p) * 0.75f + sub_sin;
                    break;
                }
                case TOPO_ENGINE_FM_GLASS: {
                    dsp->mod_phase[v] = wrap_phase(dsp->mod_phase[v] + freq * 2.0f * inv_sr);
                    float idx = (0.4f + 0.9f * (0.5f + 0.5f * dv) * dsp->chor) * (1.0f / two_pi);
                    x = fast_sin(p + idx * fast_sin(dsp->mod_phase[v])) * 0.75f;
                    break;
                }
                case TOPO_ENGINE_DUAL_SAW_DARK: {
                    float saw2 = (p2 * 2.0f - 1.0f) * 0.35f;
                    x = (saw + saw2) * 0.75f + sub_sq * 0.5f;
                    break;
                }
                case TOPO_ENGINE_SPECTRAL_NOISE: {
                    float n_val = rand_bipolar(&dsp->rng);
                    float a_bp = clampf(0.02f + dsp->flt * 0.12f + dv * 0.02f, 0.01f, 0.25f);
                    dsp->bp1_state[v] += a_bp * (n_val - dsp->bp1_state[v]);
                    x = (dsp->bp1_state[v] * 2.4f) + fast_sin(p) * 0.15f;
                    break;
                }
                case TOPO_ENGINE_PROPHET_BRASS: {
                    float saw2 = (p2 * 2.0f - 1.0f) * 0.42f;
                    float width = clampf(0.18f + 0.14f * dv, 0.06f, 0.45f);
                    float pulse = (p < width) ? 0.38f : -0.38f;
                    float bloom = 0.5f + 0.5f * dv;
                    x = (saw * 1.1f + saw2 + pulse * (0.5f + 0.5f * bloom)) * 0.55f;
                    cut_boost = bloom * 480.0f;
                    break;
                }
                case TOPO_ENGINE_OB_PAD: {
                    float saw2 = (p2 * 2.0f - 1.0f) * 0.35f;
                    x = (saw + saw2) * 0.5f + tri_wave(p * 0.5f) * 0.45f;
                    break;
                }
                case TOPO_ENGINE_SOLINA_STRING: {
                    float oct = fast_sin(p * 2.0f) * 0.25f;
                    x = (tri_wave(p) * 0.65f + tri_wave(p2) * 0.35f + oct) * 0.7f;
                    break;
                }
                case TOPO_ENGINE_VOX_CHOIR: {
                    float src = (saw + tri_wave(p2)) * 0.5f;
                    dsp->bp1_state[v] += 0.045f * (src - dsp->bp1_state[v]);
                    dsp->bp2_state[v] += 0.14f  * (src - dsp->bp2_state[v]);
                    x = (dsp->bp1_state[v] * 1.6f + dsp->bp2_state[v] * 1.1f) * 0.75f;
                    break;
                }
                case TOPO_ENGINE_MONO_SUB_DRONE: {
                    float sub_sin = fast_sin(dsp->sub_phase[v]) * 0.65f;
                    x = sub_sin + sub_sq * 0.65f;
                    break;
                }
                case TOPO_ENGINE_PD_HYBRID:
                default: {
                    float warp = clampf(0.25f + 0.20f * dv, 0.05f, 0.95f);
                    float pd_p = (p < warp)
                        ? (p / warp) * 0.5f
                        : 0.5f + ((p - warp) / (1.0f - warp)) * 0.5f;
                    float pd_osc = fast_sin(pd_p);
                    float tb = clampf(FIXED_TIMB + dv * 0.14f, 0.0f, 1.0f);
                    x = (1.0f - tb) * (pd_osc * 0.82f + sub_sq)
                      + tb * (saw * 0.75f + pd_osc * 0.25f + sub_sq * 0.4f);
                    break;
                }
            }

            /* Fast 1-pole approximation for per-voice 24dB/oct filter coefficient */
            float cut_hz = 190.0f + cut_boost + dsp->flt * 1150.0f * (1.0f + dv * 0.3f);
            float alpha = clampf(two_pi * cut_hz * inv_sr, 0.005f, 0.85f);
            for (int i = 0; i < 4; i++) {
                dsp->lp_state[v][i] += alpha * (x - dsp->lp_state[v][i]);
                x = dsp->lp_state[v][i];
            }
            x *= dsp->level[v];

            float pan = (float)v / (float)(TOPO_VOICES - 1);
            drone_mix_l += x * (1.0f - pan * 0.65f);
            drone_mix_r += x * (0.35f + pan * 0.65f);
        }

        float hiss = rand_bipolar(&dsp->rng) * 0.0035f * dsp->warb;
        float dry_l = soft_clip(drone_mix_l * 0.28f) + hiss;
        float dry_r = soft_clip(drone_mix_r * 0.28f) + hiss;

#if TOPO_MAX_ECHO_SAMPLES > 0
        if (ebuf > 0) {
            float dm = (wow * 180.0f + flutter * 55.0f + dsp->brown_walk * 140.0f) * dsp->warb;
            int d_l = (int)(beat_samples * 0.75f + dm);
            int d_r = (int)(beat_samples * 1.0f  - dm);
            if (d_l < 1) d_l = 1;
            if (d_r < 1) d_r = 1;

            int idx_l = (dsp->echo_idx - (d_l % ebuf) + ebuf) % ebuf;
            int idx_r = (dsp->echo_idx - (d_r % ebuf) + ebuf) % ebuf;

            float fb_l = i16_to_float(dsp->echo_l[idx_l]);
            float fb_r = i16_to_float(dsp->echo_r[idx_r]);

            dsp->echo_l[dsp->echo_idx] = float_to_i16(soft_clip(dry_l + fb_r * 0.48f));
            dsp->echo_r[dsp->echo_idx] = float_to_i16(soft_clip(dry_r + fb_l * 0.48f));
            dsp->echo_idx = (dsp->echo_idx + 1) % ebuf;

            out_l[n] = soft_clip(dry_l + fb_l * dsp->chor * 0.58f);
            out_r[n] = soft_clip(dry_r + fb_r * dsp->chor * 0.58f);
            continue;
        }
#endif
        /* no echo (the firmware: Felucca's DELAY / REVERB sends do that) */
        out_l[n] = soft_clip(dry_l);
        out_r[n] = soft_clip(dry_r);
    }
}
