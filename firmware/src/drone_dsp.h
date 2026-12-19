/* TOPO drone DSP: four latched voices (a chord), BPM-tied tape wow / flutter and drift, a 4-pole low-pass per voice,
 * eleven sound modes, and an optional modulated stereo tape echo. Float, single precision.
 *
 * This is the layer the TOPO engine (eng_topo.c) drives: it keeps one TopoDroneDSP per part in the part's engine
 * memory (engines.c eng_mem, at most ENG_MEM_PART bytes), sets the chord and the voice levels from the part's
 * sounding voices once a block, and calls topo_dsp_process_block. It also builds and runs on its own (tests).
 *
 * Built as part of one translation unit (felucca.c includes every .c file): every function is static.
 *
 * TOPO_MAX_ECHO_SAMPLES: the echo line, per channel. 0 (the default) builds no echo: the state is then well under
 * 1 KB and fits a part's engine memory, and the firmware uses Felucca's DELAY / REVERB sends instead. A host build
 * may define it (before this header) for the echo: 48000 = 1 s at 48 kHz, 2 x 96 KB of int16. */
#ifndef TOPO_DRONE_DSP_H
#define TOPO_DRONE_DSP_H

#include <stdint.h>

#define TOPO_VOICES 4
#ifndef TOPO_MAX_ECHO_SAMPLES
#define TOPO_MAX_ECHO_SAMPLES 0
#endif

typedef enum {
    TOPO_ENGINE_PD_HYBRID = 0,      /* Default: 1984 PD + sub-square + subtle saw */
    TOPO_ENGINE_TAPE_ORGAN,         /* Fundamental + soft 2nd/3rd harmonics */
    TOPO_ENGINE_SOFT_TRI,           /* Rounded triangle + sub-octave sine */
    TOPO_ENGINE_FM_GLASS,           /* 2-op FM shimmer driven by drift LFO */
    TOPO_ENGINE_DUAL_SAW_DARK,      /* Detuned dual-saw pad */
    TOPO_ENGINE_SPECTRAL_NOISE,     /* Band-limited atmospheric noise wash */
    TOPO_ENGINE_PROPHET_BRASS,      /* Detuned saw + pulse bloom */
    TOPO_ENGINE_OB_PAD,             /* Wide stereo-spread saw/triangle chord */
    TOPO_ENGINE_SOLINA_STRING,      /* Ensemble-style octave/chorus shimmer */
    TOPO_ENGINE_VOX_CHOIR,          /* Dual-band formant wash */
    TOPO_ENGINE_MONO_SUB_DRONE,     /* Fifths/octave-biased low-mid anchor */
    TOPO_ENGINE_COUNT
} TopoEngineMode;

typedef struct {
    float sample_rate;
    float bpm;
    int echo_len;                   /* 0 = no echo (TOPO_MAX_ECHO_SAMPLES 0) */
    TopoEngineMode engine;

    /* Knobs (0.0f .. 1.0f) */
    float detune;  /* Voice spread % */
    float warb;    /* BPM-tied wow/flutter + brownian tape sag */
    float flt;     /* 24dB/oct filter cutoff anchor */
    float chor;    /* Drift speed, FM GLASS index, echo mix */

    /* Latched voice frequencies (Hz) and levels (0 .. 1: 0 = the voice is not rendered) */
    float notes_hz[TOPO_VOICES];
    float level[TOPO_VOICES];

    /* Per-voice synthesis & filter state */
    float osc_phase[TOPO_VOICES];
    float detune_phase[TOPO_VOICES];
    float sub_phase[TOPO_VOICES];
    float mod_phase[TOPO_VOICES];
    float drift_phase[TOPO_VOICES];
    float lp_state[TOPO_VOICES][4];
    float bp1_state[TOPO_VOICES];
    float bp2_state[TOPO_VOICES];

    /* Tape transport & drift state */
    float wow_phase;
    float flt_phase;
    float brown_walk;
    uint32_t rng;

#if TOPO_MAX_ECHO_SAMPLES > 0
    /* Compact modulated stereo tape echo (int16_t) */
    int16_t echo_l[TOPO_MAX_ECHO_SAMPLES];
    int16_t echo_r[TOPO_MAX_ECHO_SAMPLES];
#endif
    int echo_idx;
} TopoDroneDSP;

static void topo_dsp_init(TopoDroneDSP *dsp, float sample_rate, float bpm);
static void topo_dsp_set_bpm(TopoDroneDSP *dsp, float bpm);
static void topo_dsp_set_engine(TopoDroneDSP *dsp, TopoEngineMode engine);
static void topo_dsp_set_knobs(TopoDroneDSP *dsp, float detune, float warb, float flt, float chor);
static void topo_dsp_set_chord(TopoDroneDSP *dsp, const float notes_hz[TOPO_VOICES]);
static void topo_dsp_set_voice_levels(TopoDroneDSP *dsp, const float level[TOPO_VOICES]);
static void topo_dsp_process_block(TopoDroneDSP *dsp, float *out_l, float *out_r, int num_frames);

#endif /* TOPO_DRONE_DSP_H */
