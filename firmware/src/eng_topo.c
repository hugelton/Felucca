/* SPDX-License-Identifier: GPL-3.0-only */
/* TOPO (engine 15, Topo's): a tape-worn drone pad. Four voices of the drone layer (drone_dsp.c, float) played by the
 * part's own notes: the keys, the sequencer, MIDI. Selected on a track like any engine; a track on another engine
 * runs none of it.
 *
 * How it sits on Felucca's voices: the part's voices carry the notes, the ADSR, velocity, glide, bend and the
 * modulation as for any engine, but render nothing themselves. Each sounding voice's render call (voice.c
 * track_render) hands its pitch (m->inc) and amplitude (m->amp1: the envelope x velocity, LFO -> AMP, fades) to one
 * of the drone's four slots; after the voices, post() sets the drone's chord and levels from the slots and renders
 * the drone's block, its left and right summed into the part (a part is mono: PAN and SPREAD place it, fx.c).
 * A slot whose voice did not render this block is at level 0, so with no note sounding the part is exactly silent
 * (post renders nothing then, not even the tape hiss).
 *
 *   DTUNE WARB FLT CHOR   drone_dsp.h's four knobs (0..127 -> 0..1)
 *   MODE                  the eleven sound modes (TopoEngineMode)
 *   SYNC                  ON: the drift and wow follow the song's tempo (song.g[G_BPM]; an external MIDI clock sets it,
 *                         midi_clock.c); OFF: a fixed 90 BPM
 *
 * State: per part, in the part's engine memory (engines.c eng_mem; zeroed when the part switches to TOPO from an
 * engine that used it): the drone (no echo: TOPO_MAX_ECHO_SAMPLES 0; the DELAY and REVERB sends do that) and the
 * slots, about 330 bytes. CPU: the drone renders in float (the FM-1's FPU) once per block for the part, at most four
 * voices, nothing while the part is silent. */
#include "drone_dsp.c"

#define TOPO_FREE_BPM 90.0f                        /* SYNC OFF */
#define TOPO_OUT_GAIN (8.0f * (float)VOICE_FS)     /* the drone's -1..1 (four voices) into the part: a triad near ANALOG
                                                    * SOFT PAD's level (tests/topo_test.c), the loudest corner < 4 VOICE_FS */

typedef struct {
    TopoDroneDSP dsp;
    float hz[TOPO_VOICES];                         /* each slot's pitch and amplitude, from its voice's last render */
    float lvl[TOPO_VOICES];
    uint8_t slot_v[TOPO_VOICES];                   /* the voice in each slot: index + 1, 0 = free */
    uint8_t seen;                                  /* bit s: slot s's voice rendered in this block */
    uint8_t ready;                                 /* the drone was initialised (0 after eng_mem_claim zeroed it) */
} topo_part_t;
ENG_MEM_FITS("TOPO", sizeof(topo_part_t));

static topo_part_t *topo_part(const struct track *t) { return (topo_part_t *)ENG_MEM((uint32_t)(t - trk) % NPART); }

static const char *const N_TOPO_MODE[TOPO_ENGINE_COUNT] = {
    "PD", "ORGAN", "TRI", "GLASS", "SAW", "NOISE", "BRASS", "OBPAD", "STRNG", "CHOIR", "SUB",
};

/* the knobs and the tempo, once a block (before the voices) */
static void topo_block(struct track *t)
{
    topo_part_t *s = topo_part(t);
    const int16_t *p = t->p;
    if (!s->ready) {
        topo_dsp_init(&s->dsp, (float)FS, TOPO_FREE_BPM);
        s->ready = 1;
    }
    topo_dsp_set_knobs(&s->dsp, p[P_E0] * (1.0f / 127.0f), p[P_E1] * (1.0f / 127.0f), p[P_E2] * (1.0f / 127.0f),
                       p[P_E3] * (1.0f / 127.0f));
    topo_dsp_set_engine(&s->dsp, (TopoEngineMode)((uint32_t)p[P_E4] % TOPO_ENGINE_COUNT));
    topo_dsp_set_bpm(&s->dsp, p[P_E5] ? (float)song.g[G_BPM] : TOPO_FREE_BPM);
    s->seen = 0;
}

static void topo_note_on(struct track *t, voice_t *v)
{
    (void)t;
    (void)v;                                       /* (the drone's state is the part's: post) */
}

/* a sounding voice: its pitch and amplitude into its slot (adds nothing to out: post renders the drone) */
static void topo_render(struct track *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    topo_part_t *s = topo_part(t);
    uint32_t vi = (uint32_t)(v - t->v) + 1u, k, free_k = TOPO_VOICES;
    (void)out;
    (void)n;
    for (k = 0; k < TOPO_VOICES; k++) {
        if (s->slot_v[k] == vi)
            break;
        if (free_k == TOPO_VOICES && (!s->slot_v[k] || !t->v[s->slot_v[k] - 1u].active))
            free_k = k;
    }
    if (k == TOPO_VOICES) {                        /* a new voice: a free slot (none: more than four, not heard) */
        if (free_k == TOPO_VOICES)
            return;
        k = free_k;
        s->slot_v[k] = (uint8_t)vi;
    }
    s->hz[k] = (float)m->inc * ((float)FS / 4294967296.0f);
    s->lvl[k] = (m->amp1 < 0 ? 0 : m->amp1) * (1.0f / 32767.0f);
    s->seen |= (uint8_t)(1u << k);
}

/* after the voices: the drone's block into the part; 0 (silent, nothing rendered) while no voice sounds */
static uint32_t topo_post(struct track *t, int32_t *out, uint32_t n)
{
    topo_part_t *s = topo_part(t);
    float lvl[TOPO_VOICES], l[CTL], r[CTL];
    uint32_t k, i;
    if (!s->ready || !s->seen)
        return 0;
    for (k = 0; k < TOPO_VOICES; k++)
        lvl[k] = (s->seen >> k) & 1u ? s->lvl[k] : 0.0f;
    if (n > CTL)
        n = CTL;
    topo_dsp_set_chord(&s->dsp, s->hz);
    topo_dsp_set_voice_levels(&s->dsp, lvl);
    topo_dsp_process_block(&s->dsp, l, r, (int)n);
    for (i = 0; i < n; i++)
        out[i] += (int32_t)((l[i] + r[i]) * (0.5f * TOPO_OUT_GAIN));
    return 1;
}

/* the drone of track t, for the UI (ui_draw.c topo_draw_contours): 0 unless t plays TOPO and its drone has started */
static const TopoDroneDSP *topo_dsp_of(const struct track *t)
{
    uint32_t p = (uint32_t)(t - trk);
    if (p >= NPART || t->engine != ENGI_TOPO || eng_mem_owner[p] != ENGI_TOPO + 1u)
        return 0;
    return topo_part(t)->ready ? &topo_part(t)->dsp : 0;
}

static const preset_t TOPO_PRESETS[] = {
    /* DTUNE WARB FLT CHOR | MODE SYNC - - ; ATK DEC SUS REL ; slow pads, the DELAY and REVERB sends up */
    {"TAPE DRONE", {32, 91, 48, 76, 0, 1, 0, 0}, {95, 80, 120, 105}, 0, 0, FX(0, 20, 45, 90), PAT(5)},
    {"TAPE ORGAN", {20, 70, 60, 50, 1, 1, 0, 0}, {80, 80, 120, 95}, 0, 0, FX(0, 30, 35, 80), PAT(5)},
    {"SOFT TRI", {25, 60, 55, 60, 2, 1, 0, 0}, {90, 80, 120, 100}, 0, 0, FX(0, 25, 40, 85), PAT(5)},
    {"FM GLASS", {15, 50, 80, 90, 3, 1, 0, 0}, {85, 80, 115, 105}, 0, 0, FX(0, 20, 55, 95), PAT(5)},
    {"DARK SAWS", {55, 70, 35, 60, 4, 1, 0, 0}, {90, 80, 120, 100}, 0, 0, FX(0, 35, 40, 85), PAT(5)},
    {"NOISE WASH", {30, 80, 50, 70, 5, 1, 0, 0}, {100, 80, 120, 110}, 0, 0, FX(0, 10, 50, 100), PAT(5)},
    {"WARM BRASS", {40, 50, 60, 55, 6, 1, 0, 0}, {75, 80, 115, 90}, 0, 0, FX(0, 30, 35, 75), PAT(5)},
    {"OB PAD", {50, 60, 58, 65, 7, 1, 0, 0}, {85, 80, 120, 100}, 0, 0, FX(0, 40, 40, 85), PAT(5)},
    {"STRINGS", {45, 55, 62, 80, 8, 1, 0, 0}, {90, 80, 120, 100}, 0, 0, FX(0, 50, 35, 85), PAT(5)},
    {"VOX CHOIR", {35, 60, 50, 70, 9, 1, 0, 0}, {95, 80, 120, 105}, 0, 0, FX(0, 30, 40, 95), PAT(5)},
    {"SUB ANCHOR", {10, 40, 30, 40, 10, 1, 0, 0}, {80, 80, 120, 95}, 0, 1, FX(0, 0, 20, 60), PAT(8)},
};

_Static_assert(NELEM(TOPO_PRESETS) <= 16u, "TOPO: favorites.c keeps 16 favourite bits");

static const engine_t ENG_TOPO = {
    .name = "TOPO",
    .page_title = {"DRONE", "MODE"},
    .edit = {
        {"DTUNE", F_PCT, 0, 127, 32, 0, 0},
        {"WARB", F_PCT, 0, 127, 91, 0, 0},
        {"FLT", F_PCT, 0, 127, 48, 0, 0},
        {"CHOR", F_PCT, 0, 127, 76, 0, 0},
        {"MODE", F_ENUM, 0, TOPO_ENGINE_COUNT - 1, 0, N_TOPO_MODE, 0},
        {"SYNC", F_ONOFF, 0, 1, 1, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
    },
    .presets = TOPO_PRESETS,
    .npresets = NELEM(TOPO_PRESETS),
    .note_on = topo_note_on,
    .render = topo_render,
    .block = topo_block,
    .post = topo_post,
    .knob = {P_E0, P_E1, P_E2, P_E3},
    .poly = TOPO_VOICES,
    .mem = sizeof(topo_part_t),
};
