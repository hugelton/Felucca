/* SPDX-License-Identifier: GPL-3.0-only */
/* Topo: the garden, Topo's power-on project (main.c felucca_init calls topo_garden after Felucca's own defaults; a
 * project restored by RESTORE LAST, or loaded, replaces it as before). Four parts for ambient playing, no drums (a KO II
 * plays those):
 *   1 TOPO TAPE PD     the drone you play (KEY HOLD in MENU > AUDIO holds the chord, CHORD DRIFT moves it); C major
 *                      (SCL), its steps empty
 *   2 GRAIN SHIMMER    a texture: a few long notes, 13 quarter notes round, now and then left out
 *   3 TOPO LOW ANCHOR  the low root, 23 quarter notes round
 *   4 PHYS KALIMBA     sparse pings, 17 eighth notes round
 * The loops' lengths share no factor (13, 23, 17), the tape loops of Music for Airports: they drift against each other
 * and the whole comes round only after hours; each step's PROB leaves notes out now and then, and a few steps RATCH
 * (retrigger within the step: SHIMMER's A4 three times, KALIMBA's G5 twice), the glitch of the garden. Each loop the
 * PROBs shift a little (garden_loop_top), and the parts sit a few cents apart (GARDEN_CENTS). C major pentatonic,
 * so any white keys of the drone sit with it. 72 BPM, the HALL reverb larger than Felucca's default.
 *
 * Power-on and CLEAR ALL start with the drone alone: part 1 is loaded, the sequencer stopped, nothing sounds until you
 * play. The garden's generative parts (2..4) come in with the sequencer when KEY HOLD is latched and its keys stay
 * held for GARDEN_HOLD_MS (garden_poll, from ui_input.c each frame). Turning KEY HOLD off stops them again. Each
 * start runs the loops from their first step.
 * The test build (tests/hostsim.c) keeps Felucca's power-on; tests/ui_test.c test_garden calls topo_garden. */

#define TOPO_GARDEN 1                /* (project.c project_new: CLEAR ALL's new project is the garden too) */
#define GARDEN_HOLD_MS 20000u        /* KEY HOLD latched and keys held this long: the garden starts */

typedef struct {
    uint8_t step, note, len, prob;   /* the note at step (0..), held len steps (1: not tied), PROB % (0: always) */
    uint8_t rat;                     /* RATCH: the hits of the step, 0 or 1 none (step_set_ratchet: up to 4) */
} garden_note_t;
typedef struct {
    uint8_t eng;
    const char *preset;              /* by name: the engines' preset lists may grow */
    uint8_t slen, sdiv;              /* LEN, DIV (params.c N_DIV: 0 1/4, 1 1/8, 2 1/16) */
    uint8_t nn;
    garden_note_t n[6];
} garden_part_t;

static const garden_part_t GARDEN[NPART] = {
    {ENGI_TOPO, "TAPE PD", 16, 2, 0, {{0}}},
    {8, "SHIMMER", 13, 0, 3, {{0, 64, 4, 80}, {5, 67, 3, 60}, {9, 69, 3, 70, 3}}},                      /* GRAIN: E4 G4 A4 */
    {ENGI_TOPO, "LOW ANCHOR", 23, 0, 3, {{0, 36, 11, 0}, {12, 33, 6, 55}, {19, 31, 4, 40}}},         /* C2 A1 G1 */
    {9, "KALIMBA", 17, 1, 5, {{0, 72, 1, 70}, {3, 79, 1, 50, 2}, {7, 76, 2, 60}, {10, 74, 1, 40}, {14, 81, 1, 45}}},   /* PHYS:
                                                                                                         * C5 G5 E5 D5 A5 */
};
#define GARDEN_BPM 72
#define GARDEN_RSIZE 112

static uint8_t garden_loaded;        /* the generative parts 2..4 are in their tracks (garden_load_part) */

static uint32_t garden_preset(uint32_t e, const char *name)    /* the preset of engine e named so (0: not found) */
{
    uint32_t i, k;
    for (i = 0; i < ENGINES[e]->npresets; i++) {
        const char *a = ENGINES[e]->presets[i].name;
        for (k = 0; a[k] && a[k] == name[k]; k++)
            ;
        if (!a[k] && !name[k])
            return i;
    }
    return 0;
}

/* Each part's detune, in cents: the generative parts only, a few cents apart so they beat against each other slowly */
static const int8_t GARDEN_CENTS[NPART] = {0, 7, -4, 3};

static void garden_load_part(uint32_t i)           /* the garden's part i into its track (steps, engine, preset) */
{
    uint32_t k, j;
    const garden_part_t *g = &GARDEN[i];
    track_t *t = &trk[i];
    garden_fine[i] = GARDEN_CENTS[i] * 2367 / 1000;   /* (1 ct = 2.367 in v->fine's units, as tune_fine) */
    if (!eng_ok(g->eng))
        return;
    set_engine_of(t, g->eng);
    apply_preset_to(t, garden_preset(g->eng, g->preset));   /* with its sends */
    t->engine = t->eng_req;
    eng_mem_claim(t);
    track_defaults_steps(t);
    for (k = 0; k < g->nn; k++) {
        const garden_note_t *n = &g->n[k];
        step_t *s = &t->step[n->step % NSTEP];
        s->note[0] = n->note;
        s->n = 1;
        s->time = ST_NOTE;
        s->vel = 96;
        s->probability = n->prob;
        if (n->rat > 1)
            step_set_ratchet(s, n->rat);             /* a glitch: the note retriggers within its step */
        for (j = 1; j < n->len && n->step + j < NSTEP; j++)
            t->step[n->step + j].time = ST_TIE;
    }
    if (g->eng == ENGI_TOPO && !g->nn)            /* (the drone: C major, so CHORD DRIFT has a scale) */
        t->p[P_SCALE] = 1;
    t->p[P_SLEN] = g->slen;
    t->p[P_SDIV] = g->sdiv;
    pat_sig[i] = steps_sig(t);                     /* a default pattern, not the user's */
    pat_last[i] = 0;
}

static void topo_garden(void)                      /* the power-on and CLEAR ALL project: the drone only, silent */
{
    uint32_t i;
    song.g[G_BPM] = GARDEN_BPM;
    song.g[G_RSIZE] = GARDEN_RSIZE;
    undo_depth++;                                  /* (no undo copy of the power-on loads) */
    garden_load_part(0);
    undo_depth--;
    for (i = 1; i < NPART; i++)
        garden_fine[i] = 0;
    garden_loaded = 0;
    garden_run = 0;
    song.sel = 0;
    ui.force = 1;
}

/* The garden's PROB moves between three presets, a step at a time: each loop of a part shifts its notes' PROB by -15,
 * 0 and +15 in turn (from the base, first), so the holes in the loops wander. Not saved with the project: a start
 * puts the base back. */
static uint8_t garden_epoch[NPART];                /* the loops of each part since the garden's start */
static uint8_t garden_prob_of(uint8_t base, uint8_t epoch)
{
    int v;
    if (!base)
        return 0;                                  /* (always: stays always) */
    v = base + ((int)((epoch + 1u) % 3u) - 1) * 15;
    return (uint8_t)(v < 1 ? 1 : v > 100 ? 100 : v);
}
static void garden_apply_prob(uint32_t i)
{
    uint32_t k;
    const garden_part_t *g = &GARDEN[i];
    for (k = 0; k < g->nn; k++)
        trk[i].step[g->n[k].step % NSTEP].probability = garden_prob_of(g->n[k].prob, garden_epoch[i]);
}

/* Called by the sequencer (seq.c seq_enter) at each loop's first step, not the PLAY start. */
static void garden_loop_top(uint32_t i)
{
    if (!garden_run || i < 1u || i >= NPART)
        return;
    garden_epoch[i]++;
    garden_apply_prob(i);
}

static void garden_start(void)                     /* the generative parts in, and the sequencer from step 1 */
{
    uint32_t i;
    if (!garden_loaded) {
        undo_depth++;
        for (i = 1; i < NPART; i++)
            garden_load_part(i);
        undo_depth--;
        garden_loaded = 1;
    }
    for (i = 1; i < NPART; i++) {
        garden_epoch[i] = 0;
        garden_apply_prob(i);
    }
    seq_start();
    garden_run = 1;
    ui.force = 1;
}

static void garden_stop(void)                      /* KEY HOLD off: the sequencer stops, the parts stay for next time */
{
    if (!garden_run)
        return;
    seq_stop();
    garden_run = 0;
    ui.force = 1;
}

/* Called each frame from ui_input.c, after kb_hold_on is read from topo_prefs. */
static void garden_poll(void)
{
    static uint32_t held_ms;                       /* fm1_ms when the keys were first held this latch (0: not counting) */
    if (!kb_hold_on) {
        garden_stop();
        held_ms = 0;
        return;
    }
    if (garden_run)
        return;
    if (!kb_held) {
        held_ms = 0;
        return;
    }
    if (!held_ms)
        held_ms = fm1_ms | 1u;
    else if (fm1_ms - held_ms >= GARDEN_HOLD_MS) {
        garden_start();
        held_ms = 0;
    }
}
