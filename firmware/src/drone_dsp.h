#ifndef TOPO_DRONE_DSP_H
#define TOPO_DRONE_DSP_H

#include <stdint.h>

#define TOPO_VOICES 4
#define TOPO_MAX_ECHO_SAMPLES 48000  /* 1.0s at 48kHz; int16_t = ~192 KB total */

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
    int echo_len;
    TopoEngineMode engine;

    /* Knobs (0.0f .. 1.0f) */
    float detune;  /* Voice spread % */
    float warb;    /* BPM-tied wow/flutter + brownian tape sag */
    float flt;     /* 24dB/oct filter cutoff anchor */
    float chor;    /* Echo mix/spread + drift speed */

    /* Latched voice frequencies (Hz) */
    float notes_hz[TOPO_VOICES];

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

    /* Compact modulated stereo tape echo (int16_t) */
    int16_t echo_l[TOPO_MAX_ECHO_SAMPLES];
    int16_t echo_r[TOPO_MAX_ECHO_SAMPLES];
    int echo_idx;
} TopoDroneDSP;

void topo_dsp_init(TopoDroneDSP *dsp, float sample_rate, float bpm);
void topo_dsp_set_bpm(TopoDroneDSP *dsp, float bpm);
void topo_dsp_set_engine(TopoDroneDSP *dsp, TopoEngineMode engine);
void topo_dsp_set_knobs(TopoDroneDSP *dsp, float detune, float warb, float flt, float chor);
void topo_dsp_set_chord(TopoDroneDSP *dsp, const float notes_hz[TOPO_VOICES]);
void topo_dsp_process_block(TopoDroneDSP *dsp, float *out_l, float *out_r, int num_frames);

#endif