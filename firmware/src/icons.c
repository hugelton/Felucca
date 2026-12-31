/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Icons: 4-bit alpha cells of the Fukiai icon font (MIT), Huffman-coded (cv_alpha_hc), 12 px (parameters, lists) and 16 px
 * (header, dialogs, menu): web/fukiai.ttf -> build/gen/ui_icons.h
 * (tools/gen_aa_icons.py; names from assets/icons.json). Which icon a parameter gets is decided
 * here, by its label. FELUCCA_ICONS=0 turns the parameter icons off (labels get their full width back). */
#include "ui_icons.h"
#ifndef FELUCCA_ICONS
#define FELUCCA_ICONS 1
#endif
#define ICON_CELL 12

/* track k's indicator (1.0.2): not an icon of the font (its numerals alias at 12 to 16 px) but the digit 1..4 in
 * Inter Tight on a cushion, a rounded square in the keycap's language, drawn by cv_icon_on: the cushion in the
 * icon's ink (the selected track's: the accent), the digit in what lies under it; rounded in every STYLE, as the
 * keycaps are. (filled: kept for the callers; every cushion is filled) */
#define ICON_TRK 0xF0u                                /* + k (above ICON_COUNT, below ICON_AUTO) */
static uint32_t trk_icon(uint32_t k, int filled) { (void)filled; return ICON_TRK + k % NTRK; }
static int32_t cv_trk(int32_t x, int32_t y, uint32_t size, uint32_t k, uint16_t fill, uint16_t under)
{
    const aafont_t *f = size > 16u ? &AF_M : &AF_S;
    char s[2] = {(char)('1' + k), 0};
    const aag_t *g = &f->g[glyph(f, (uint8_t)s[0])];
    int32_t in = size > 16u ? 2 : 0, w = (int32_t)size - 2 * in;
    int32_t nud = k == 0u ? 1 : 0;   /* the 1's ink centred looks right of centre (its flag): nudged left 1 px (2 looked left) */
    cv_rrect(x + in, y + in, w, w, -(w / 4), fill, under);
    GFX_HOOK_ALIGN(x + in - nud, y + in, x + in + w - nud, y + in + w, AL_HV, "track cushion digit");   /* (the 1: measured against its nudge) */
    cv_text_on(x + in + (w - g->bw) / 2 - g->bx - nud, y + in + (w - g->bh) / 2 - g->by, f, s, under, fill);   /* its ink centred */
    GFX_HOOK_ITEM(x + in, y + in, x + in + w, y + in + w);
    return (int32_t)size;
}

/* icon id's cell number at *size 12, 16 or 24 px (missing at 16 or 24: its 12 px cell, *size 12), -1: none */
static int32_t icon_cell(uint32_t *size, uint32_t id)
{
    const uint8_t *idx = *size == 24u ? AI24_IDX : *size == 16u ? AI16_IDX : AI12_IDX;
    if (id >= ICON_COUNT)
        return -1;
    if (idx[id] == 0xFFu) {
        if (*size == 12u || AI12_IDX[id] == 0xFFu)
            return -1;
        *size = 12u;
        idx = AI12_IDX;
    }
    return idx[id];
}
/* the ink box of icon id drawn at (0, 0) in a size px cell: b = x0 y0 x1 y1 (past the ink), from the generator's
 * table (tools/gen_aa_icons.py AI*_INK); a cushion: the cushion; nothing: the cell */
static void icon_ink(uint32_t size, uint32_t id, int32_t *b)
{
    uint32_t sz = size, v, i;
    int32_t k = id - ICON_TRK < NTRK ? -1 : icon_cell(&sz, id), in = id - ICON_TRK < NTRK && size > 16u ? 2 : 0;
    if (k < 0) {
        b[0] = b[1] = in;
        b[2] = b[3] = (int32_t)size - in;
        return;
    }
    if (sz == 24u) {
        v = AI24_INK[k];                            /* x0 y0 x1 y1: a byte each */
    } else {                                        /* 12 16: a nibble each, x1-1 y1-1: as the 24's */
        v = sz == 16u ? AI16_INK[k] : AI12_INK[k];
        v = ((v & 15u) | (v & 0xF0u) << 4 | (v & 0xF00u) << 8 | (v & 0xF000u) << 12) + 0x01010000u;
    }
    for (i = 0; i < 4u; i++)
        b[i] = (int32_t)(v >> (8u * i) & 255u);
}

/* icon id at size 12, 16 or 24 px (24: the header battery and USB, the FX map; one missing: its 12 px cell),
 * fg on bg; returns its width */
static int32_t cv_icon_on(int32_t x, int32_t y, uint32_t size, uint32_t id, uint16_t fg, uint16_t bg)
{
    int32_t k;
    if (id - ICON_TRK < NTRK)
        return cv_trk(x, y, size, id - ICON_TRK, fg, bg);
    if ((k = icon_cell(&size, id)) < 0)
        return 0;
    cv_alpha_hc(x, y, size, size, size == 24u ? AI24_DATA + AI24_OFF[k] : size == 16u ? AI16_DATA + AI16_OFF[k] :
                AI12_DATA + AI12_OFF[k], AI_HC, ramp(fg, bg));
    GFX_HOOK_ICON(x, y, size, id);
    GFX_HOOK_TEXT(x, y + cv_oy, x + (int32_t)size, y + cv_oy + (int32_t)size, "icon", 4u);
    return (int32_t)size;
}
/* the same, its ink centred across x .. x + w (w 0: the cell at x) and up and down in y .. y + h (h 0: the cell at y);
 * a pixel left over goes left / up */
static int32_t cv_icon_in(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t size, uint32_t id, uint16_t fg, uint16_t bg)
{
    int32_t b[4];
    icon_ink(size, id, b);
    if (w)
        x += HALF_UP(w - (b[2] - b[0])) - b[0];
    if (h)
        y += HALF_UP(h - (b[3] - b[1])) - b[1];
    return cv_icon_on(x, y, size, id, fg, bg);
}
/* the same, its ink centred on the line cy (between rows cy - 1 and cy: the middle of rows 0 .. 2 cy - 1, the odd row
 * left over going up; header icons: each glyph sits differently in its cell) */
static int32_t cv_icon_mid(int32_t x, int32_t cy, uint32_t size, uint32_t id, uint16_t fg, uint16_t bg)
{
    GFX_HOOK_ALIGN(0, 0, 0, 2 * cy, AL_V | AL_PASS, "header icon on its middle");
    return cv_icon_in(x, 0, 0, 2 * cy, size, id, fg, bg);
}
#define ICON_NONE 0xFFu                   /* no icon (empty column) */
#define ICON_AUTO 0xFEu                   /* draw_column: look the label up */
#define ICON_GAP 2                        /* px between the icon and the label */

#if FELUCCA_ICONS
static uint32_t icon_lookup(const char *l, const char *const *L, const uint8_t *I, uint32_t n, uint32_t def)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (str_eq(l, L[i]))
            return I[i];
    return def;
}

/* label -> icon. Labels shared by several parameters (RATE, WAVE, SET) are
 * told apart by descriptor in param_icon(). Unknown labels get ICON_GENERIC. */
static const char *const ICON_LBL[] = {
    /* track: ENV, LFO, destinations */
    "LVL", "ATK", "DEC", "SUS", "REL", "FLT", "PIT", "SHP", "FX", "RATE", "WAVE", "PHS", "FADE", "AMP",
    /* arp, scale, pattern */
    "MODE", "OCT", "GATE", "SWG", "PROB", "HOLD", "ORD", "ROOT", "SCL", "QNT", "TRN", "LEN", "DIV", "VOIC",
    /* fx sends, voice */
    "DST", "CHO", "DLY", "REV", "VCE", "GLD", "GLMOD", "PRIO", "ALLOC", "DTUNE", "PAN", "MUTE",
    /* global */
    "BPM", "CLK", "TUNE", "TIME", "FDBK", "COLR", "MIX", "SIZE", "DAMP", "TYPE", "CRT", "CDP", "MIDI", "SYNC",
    "ROUT", "CPU", "SLOT", "LOAD", "SAVE", "ENG", "CLRSQ", "INIT", "ERASE", "CH", "LEVEL",
    /* engines (eng_*.c edit[] labels) */
    "DTN", "NOIS", "CUT", "RES", "DRV", "KTR", "ALG", "R2", "R3", "R4", "IDX", "MDEC", "FB", "CHIP", "DUTY",
    "CRSH", "SWP", "VIB", "ARP", "TONE", "SET", "BITS", "LOOP", "WAVE2", "DCW", "ENV", "LINE", "SUB", "FOLD",
    "WAV#", "DCY", "INT2", "INT3", "PW", "REG", "BODY", "TOP", "PERC", "CLICK", "ROTR", "SRC", "START", "PTCH",
    "DCAY", "POS", "DENS", "SPRD", "MODEL", "STRC", "BRIT", "BOW", "EXC", "HARM", "BEND", "CHRD", "SYMP", "DECY",
    "SNAP", "KIT", "KICK", "VOWL", "VOWL2", "TALK", "SHIFT", "BUZZ", "BRTH", "Q", "RAND", "FREQ", "TRK", "DRFT",
    "MLVL", "MRAT", "MEG", "VMOD", "DTUN",
    /* fixed columns drawn by ui_draw.c (STEP page, preset browser) */
    "NOTE", "STEP", "FLAG", "ACC", "LANE", "HIT", "SLD", "TRACK", "SLCR", "PAT", "DEPTH",
};
static const uint8_t ICON_ID[] = {
    /* track: ENV, LFO, destinations */
    ICON_LEVEL, ICON_ATTACK, ICON_DECAY, ICON_SUSTAIN, ICON_RELEASE, ICON_CUTOFF, ICON_PITCH, ICON_SHAPE,
    ICON_MOD, ICON_RATE, ICON_WAVE, ICON_PHASE, ICON_FADE, ICON_LEVEL,
    /* arp, scale, pattern */
    ICON_ARP, ICON_OCTAVE, ICON_GATE, ICON_SWING, ICON_PROB, ICON_HOLD, ICON_ORDER, ICON_PITCH, ICON_SCALE,
    ICON_QUANTIZE, ICON_TRANSPOSE, ICON_LENGTH, ICON_DIVISION, ICON_OCTAVE,
    /* fx sends, voice */
    ICON_DIST, ICON_CHORUS, ICON_DELAY, ICON_REVERB, ICON_VOICE, ICON_GLIDE, ICON_GLIDE, ICON_ORDER,
    ICON_VOICE, ICON_DETUNE, ICON_PAN, ICON_MUTE,
    /* global */
    ICON_TEMPO, ICON_TEMPO, ICON_TUNE, ICON_TIME, ICON_FEEDBACK, ICON_TONE, ICON_MIX, ICON_SIZE, ICON_DAMP,
    ICON_REVERB, ICON_RATE, ICON_MOD, ICON_MIDI, ICON_TEMPO, ICON_MIX, ICON_CHIP, ICON_SAVE, ICON_LOAD,
    ICON_SAVE, ICON_WAVE, ICON_CLEAR, ICON_CLEAR, ICON_CLEAR, ICON_MIDI, ICON_LEVEL,
    /* engines (eng_*.c edit[] labels) */
    ICON_DETUNE, ICON_NOISE, ICON_CUTOFF, ICON_RESO, ICON_DRIVE, ICON_KEYTRACK, ICON_ALGORITHM, ICON_RATIO,
    ICON_RATIO, ICON_RATIO, ICON_MOD, ICON_DECAY, ICON_FEEDBACK, ICON_CHIP, ICON_PULSE, ICON_BITS, ICON_SWEEP,
    ICON_VIBRATO, ICON_ARP, ICON_TONE, ICON_SAMPLE, ICON_BITS, ICON_LOOP, ICON_WAVE, ICON_SHAPE, ICON_ENV,
    ICON_MIX, ICON_SUB, ICON_FOLD, ICON_WAVE, ICON_DECAY, ICON_TRANSPOSE, ICON_TRANSPOSE, ICON_PULSE,
    ICON_DRAWBAR, ICON_LEVEL, ICON_TONE, ICON_DECAY, ICON_ATTACK, ICON_VIBRATO, ICON_SAMPLE, ICON_STEPS,
    ICON_PITCH, ICON_DECAY, ICON_PHASE, ICON_GRAIN, ICON_NOISE, ICON_PHYS, ICON_SHAPE, ICON_TONE, ICON_SUSTAIN,
    ICON_MIX, ICON_RATIO, ICON_SWEEP, ICON_SCALE, ICON_MIX, ICON_DECAY, ICON_NOISE, ICON_SAMPLE, ICON_ATTACK,
    ICON_VOICE, ICON_VOICE, ICON_SWEEP, ICON_TRANSPOSE, ICON_PULSE, ICON_NOISE, ICON_RESO, ICON_PROB,
    ICON_CUTOFF, ICON_KEYTRACK, ICON_SWEEP, ICON_MOD, ICON_RATIO, ICON_DECAY, ICON_ACCENT, ICON_DETUNE,
    /* fixed columns drawn by ui_draw.c (STEP page, preset browser) */
    ICON_PITCH, ICON_STEPS, ICON_ACCENT, ICON_ACCENT, ICON_DRUM, ICON_GATE, ICON_SLIDE, ICON_MIX,
    ICON_SLICE, ICON_STEPS, ICON_MIX,
};
_Static_assert(NELEM(ICON_LBL) == NELEM(ICON_ID), "ICON_LBL/ICON_ID");

static uint32_t icon_for_label(const char *l)
{
    if (!l || !l[0] || l[0] == '-')
        return ICON_NONE;
    return icon_lookup(l, ICON_LBL, ICON_ID, NELEM(ICON_LBL), ICON_GENERIC);
}

/* WAVE / WAVE2 set to a shape: that shape's icon (value names of the engines and the LFO) */
static const char *const WAVE_LBL[] = {
    "SIN", "TRI", "SAW", "SQR", "PLS", "PWM", "S&H", "NOIS", "DSIN", "SPLS", "RSAW", "RTRI", "RTRP",
};
static const uint8_t WAVE_ID[] = {
    ICON_W_SIN, ICON_W_TRI, ICON_W_SAW, ICON_W_SQR, ICON_W_PLS, ICON_W_PWM, ICON_W_SH, ICON_NOISE,
    ICON_W_DSIN, ICON_W_SPLS, ICON_W_RSAW, ICON_W_RTRI, ICON_W_RTRP,
};
_Static_assert(NELEM(WAVE_LBL) == NELEM(WAVE_ID), "WAVE_LBL/WAVE_ID");

static uint32_t param_icon(const param_desc_t *d, int32_t v)
{
    if (!d)
        return ICON_NONE;
    if (d->fmt == F_ENUM && d->names && v >= d->min && v <= d->max &&
        (str_eq(d->label, "WAVE") || str_eq(d->label, "WAVE2"))) {
        uint32_t ic = icon_lookup(d->names[v], WAVE_LBL, WAVE_ID, NELEM(WAVE_LBL), ICON_NONE);
        if (ic != ICON_NONE)
            return ic;
    }
    if (d == &TP[P_LWAVE])
        return ICON_LFO_WAVE;                 /* "WAVE" is also the oscillator wave */
    if (d == &TP[P_ARATE] || d == &TP[P_SLRATE])
        return ICON_DIVISION;                 /* arp / SLICER RATE is a note division, not Hz */
    if (d->names == N_TRIO_MODE)
        return ICON_CUTOFF;                   /* TRIO's MODE is the filter type, not the arp mode */
    if (d == &TP[P_FTYPE])
        return ICON_CUTOFF;                   /* ANALOG's filter TYPE (1.5): "TYPE" is also the reverb's */
    if (d == &TP[P_ESYNC])
        return ICON_TEMPO;                    /* ENV SYNC (1.5): as LFO 2's SYNC */
    if (d->names == N_NOISE_MODE)
        return ICON_NOISE;                    /* NOISE's MODE is the source; its CLK the register clock */
    if (d == &NOISE_CLK)
        return ICON_RATE;
#if FELUCCA_SLICE
    if (d->names == N_SLC_DIV)
        return ICON_SLICE;                    /* SLICE: DIV is the slicing, MODE the gate, REV the direction */
    if (d->names == N_SLC_MODE)
        return ICON_GATE;
    if (d->names == N_SLC_REV)
        return ICON_ORDER;
#endif
    return icon_for_label(d->label);
}

/* the MOD page: the icon of a source, of a destination (an engine parameter: its own) */
static uint32_t mod_src_icon(int32_t s)
{
    static const uint8_t I[MS_N] = {ICON_MOD, ICON_LFO_WAVE, ICON_ENV, ICON_ACCENT, ICON_KEYTRACK, ICON_PROB,
                                    ICON_MOD, ICON_MIDI, ICON_LEVEL, ICON_W_SH, ICON_GLIDE};
    return I[clamp(s, 0, MS_N - 1)];
}
static uint32_t mod_dst_icon(const track_t *t, int32_t d)
{
    static const uint8_t I[MD_E1] = {ICON_MOD, ICON_PITCH, ICON_CUTOFF, ICON_SHAPE, ICON_LEVEL, ICON_PAN, ICON_DIST,
                                     ICON_CHORUS, ICON_DELAY, ICON_REVERB, ICON_RATE, ICON_VIBRATO};
    uint32_t id;
    d = clamp(d, 0, MD_N - 1);
    if (d == MD_DEPTH)
        return ICON_LFO_WAVE;
    if (d >= MD_VEL)                                   /* (1.5.6: VEL, TIME) */
        return d == MD_VEL ? ICON_ACCENT : ICON_TIME;
    if (d < MD_E1)
        return I[d];
    id = P_E0 + (uint32_t)(d - MD_E1);
    return param_icon(track_desc(t, id), t->p[id]);
}

/* engine name (ENGINES[]->name) -> icon */
static uint32_t engine_icon(const char *name)
{
    static const char *const L[] = {
        "ANALOG",
#if FELUCCA_FM4
        "DIGITAL",
#endif
        "PHASE", "LOFI", "SAMPLE", "VOICE", "TRIO", "WHEEL", "SLICE", "GRAIN", "PHYS", "DRUM", "NOISE", "FM6", "ADPCM",
    };
    static const uint8_t I[] = {
        ICON_WAVE,
#if FELUCCA_FM4
        ICON_ALGORITHM,
#endif
        ICON_PHASE, ICON_BITS, ICON_SAMPLE, ICON_MOUTH, ICON_TRIO, ICON_DRAWBAR, ICON_SLICE, ICON_GRAIN, ICON_PHYS,
        ICON_DRUM, ICON_NOISE, ICON_MOD, ICON_SAMPLE,
    };
    _Static_assert(NELEM(L) == NELEM(I), "engine_icon L/I");
    return icon_lookup(name, L, I, NELEM(L), ICON_GENERIC);
}

/* MOTION: the knob and its trace; recording into it (REC armed on the selected track, playing): its REC form */
static uint32_t motion_icon(void) { return rec_on(TSEL) ? ICON_X_MOTION_REC : ICON_X_MOTION; }

/* the icon beside a page's title in the footer (the pages that have one of their own; else ICON_NONE) */
static uint32_t page_icon(const page_t *pg)
{
    switch (pg->graph) {
    case GR_TRK: return ICON_X_MIXER;         /* MIXER (HOME): vertical faders */
    case GR_PATS: return ICON_X_PATTERN;      /* SAVE > PHRASES: the pattern loader */
    case GR_SONG: return ICON_X_SONG;         /* SONG: the disc */
    case GR_EVENTS: return motion_icon();     /* AUTOMATION */
    default: return ICON_NONE;
    }
}

#else
static uint32_t icon_for_label(const char *l) { (void)l; return ICON_NONE; }
static uint32_t param_icon(const param_desc_t *d, int32_t v) { (void)d; (void)v; return ICON_NONE; }
static uint32_t engine_icon(const char *name) { (void)name; return ICON_NONE; }
static uint32_t mod_src_icon(int32_t s) { (void)s; return ICON_NONE; }
static uint32_t mod_dst_icon(const track_t *t, int32_t d) { (void)t; (void)d; return ICON_NONE; }
static uint32_t motion_icon(void) { return ICON_NONE; }
static uint32_t page_icon(const page_t *pg) { (void)pg; return ICON_NONE; }
#endif
