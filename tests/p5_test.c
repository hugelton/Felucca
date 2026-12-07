/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>

#define main hostsim_main
#include "hostsim.c"
#undef main

static void render_p5(int32_t *out, int osc_a, int osc_b, int mix, int pwm, int cutoff)
{
    track_t t = {0};
    voice_t v = {0};
    vmod_t m = {0};
    t.p[P_E0] = osc_a;
    t.p[P_E1] = osc_b;
    t.p[P_E3] = mix;
    t.p[P_E4] = cutoff;
    t.p[P_E5] = 20;
    t.p[P_E7] = pwm;
    v.pitch16 = 60 * 16;
    m.pitch16 = v.pitch16;
    m.inc = pitch_inc(m.pitch16);
    m.amp0 = m.amp1 = 32767;
    m.shape = 64 << 8;
    p5_note_on(&t, &v);
    p5_render(&t, &v, out, CTL, &m);
}

static uint32_t render_drum(uint32_t preset, uint32_t note)
{
    uint32_t hash = 0;
    memset(trk, 0, sizeof trk);
    host_tracks_init();
    host_preset(&trk[0], ENGI_DRUM, preset);
    trk_note_on(&trk[0], note, 100);
    for (unsigned block = 0; block < 64; block++) {
        int32_t out[CTL] = {0};
        track_render(&trk[0], out, CTL);
        for (unsigned i = 0; i < CTL; i++)
            hash = hash * 31u + (uint32_t)out[i];
    }
    return hash;
}

static uint32_t render_p5_preset(uint32_t preset, int modulation)
{
    uint32_t hash = 0;
    memset(trk, 0, sizeof trk);
    host_tracks_init();
    host_preset(&trk[0], ENGI_P5, preset);
    p5_preset_mod(&trk[0], preset);
    if (!modulation)
        trk[0].p[P_LD_FLT] = 0;
    trk_note_on(&trk[0], 60, 100);
    for (unsigned block = 0; block < 64; block++) {
        int32_t out[CTL] = {0};
        track_render(&trk[0], out, CTL);
#if FELUCCA_CPU2
        track_lfo_end(&trk[0]);
#endif
        for (unsigned i = 0; i < CTL; i++)
            hash = hash * 31u + (uint32_t)out[i];
    }
    return hash;
}

static uint32_t render_wave_preset(uint32_t preset, int modulation)
{
    uint32_t hash = 0;
    memset(trk, 0, sizeof trk);
    host_tracks_init();
    host_preset(&trk[0], ENGI_WAVE, preset);
    wave_preset_mod(&trk[0], preset);
    if (!modulation)
        trk[0].p[P_LD_SHP] = trk[0].p[P_LD_FLT] = 0;
    else if (modulation == 2)
        trk[0].p[P_LD_FLT] = 0;
    trk_note_on(&trk[0], 48, 100);
    for (unsigned block = 0; block < 128; block++) {
        int32_t out[CTL] = {0};
        track_render(&trk[0], out, CTL);
#if FELUCCA_CPU2
        track_lfo_end(&trk[0]);
#endif
        for (unsigned i = 0; i < CTL; i++)
            hash = hash * 31u + (uint32_t)out[i];
    }
    return hash;
}

static uint32_t render_filter(int attack)
{
    uint32_t hash = 0;
    memset(trk, 0, sizeof trk);
    host_tracks_init();
    host_preset(&trk[0], ENGI_P5, 0);
    trk[0].p[P_FATK] = attack;
    trk[0].p[P_ED_FLT] = 60;
    trk[0].p[P_E4] = 35;
    trk_note_on(&trk[0], 48, 100);
    for (unsigned block = 0; block < 128; block++) {
        int32_t out[CTL] = {0};
        track_render(&trk[0], out, CTL);
#if FELUCCA_CPU2
        track_lfo_end(&trk[0]);
#endif
        for (unsigned i = 0; i < CTL; i++)
            hash = hash * 31u + (uint32_t)out[i];
    }
    return hash;
}

int main(void)
{
    int32_t saw[CTL] = {0}, square[CTL] = {0}, pwm[CTL] = {0}, filtered[CTL] = {0}, muted[CTL] = {0};
    int active = 0;
    assert(NENGINES == 17);
    assert(ENGINES[ENGI_P5] == &ENG_P5);
    assert(ENGINES[ENGI_WAVE] == &ENG_WAVE);
    assert(ENGINES[ENGI_DRUM] == &ENG_DRUM);
    assert(ENGINES[13] == &ENG_SLICE);
    assert(ENGINES[0] == &ENG_ANALOG);
    assert(eng_vis(0) == ENGI_P5 && eng_vis(1) == ENGI_WAVE
           && eng_vis(2) == ENGI_DRUM && eng_vis(3) == 13);

    assert(wave_sample(0x10000000u, 0) != wave_sample(0x10000000u, 100));
    assert(wave_sample(0x18000000u, 0) != wave_sample(0x10000000u, 0));
    for (unsigned i = 0; i < ENG_WAVE.npresets; i++)
        assert(render_wave_preset(i, 1) != 0);
    assert(render_wave_preset(1, 1) != render_wave_preset(1, 0));
    assert(render_wave_preset(1, 2) != render_wave_preset(1, 0));
    assert(render_filter(-1) != render_filter(90));
    {
        track_t t = {0};
        voice_t v = {0};
        int32_t high, low;
        t.p[P_FATK] = 50;
        t.p[P_FDEC] = 60;
        t.p[P_FSUS] = 32;
        t.p[P_FREL] = 60;
        v.gate = 1; v.stage = 1;
        p5_note_on(&t, &v);
        assert(filter_env_tick(&t, &v) > 0);
        for (unsigned i = 0; i < 1000 && v.s[3] == 1; i++)
            filter_env_tick(&t, &v);
        assert(v.s[3] == 2);
        high = v.s[2];
        for (unsigned i = 0; i < 1000; i++)
            filter_env_tick(&t, &v);
        low = v.s[2];
        assert(low < high && low > 0);
        v.gate = 0; v.stage = 3;
        for (unsigned i = 0; i < 500; i++)
            filter_env_tick(&t, &v);
        assert(v.s[2] < low);
    }
    {
        voice_t *first = 0, *second = 0;
        memset(trk, 0, sizeof trk);
        host_tracks_init();
        host_preset(&trk[0], ENGI_P5, 0);
        trk[0].p[P_FATK] = 100;
        trk[0].p[P_ED_FLT] = 40;
        trk_note_on(&trk[0], 48, 100);
        for (unsigned block = 0; block < 20; block++) {
            int32_t out[CTL] = {0};
            track_render(&trk[0], out, CTL);
        }
        trk_note_on(&trk[0], 52, 100);
        {
            int32_t out[CTL] = {0};
            track_render(&trk[0], out, CTL);
        }
        for (unsigned i = 0; i < NVOICE; i++) {
            if (trk[0].v[i].active && trk[0].v[i].note == 48) first = &trk[0].v[i];
            if (trk[0].v[i].active && trk[0].v[i].note == 52) second = &trk[0].v[i];
        }
        assert(first && second && first->s[2] > second->s[2]);
        {
            int32_t level = first->s[2];
            voice_start(&trk[0], first, 55, 100, 0);
            assert(first->s[2] == level && first->s[3] == 1);
        }
    }

    render_p5(saw, 0, 0, 0, 64, 90);
    render_p5(square, 1, 0, 0, 64, 90);
    render_p5(pwm, 1, 0, 0, 100, 90);
    render_p5(filtered, 0, 0, 0, 64, 20);
    assert(memcmp(saw, muted, sizeof saw) != 0);
    assert(memcmp(saw, square, sizeof saw) != 0);
    assert(memcmp(square, pwm, sizeof square) != 0);
    assert(memcmp(saw, filtered, sizeof saw) != 0);

    assert(ENG_P5.npresets == 17);
    {
        uint32_t sounds[NELEM(P5_PRESETS)];
        for (unsigned i = 0; i < ENG_P5.npresets; i++) {
            sounds[i] = render_p5_preset(i, 1);
            assert(sounds[i] != 0);
            for (unsigned j = 0; j < i; j++)
                assert(sounds[i] != sounds[j]);
        }
        assert(sounds[7] != render_p5_preset(7, 0));
    }

    assert(ENG_DRUM.npresets == 11);
    {
        const uint32_t notes[] = {36, 38, 42};
        for (unsigned n = 0; n < NELEM(notes); n++) {
            uint32_t standard = render_drum(0, notes[n]);
            assert(standard != 0);
            for (unsigned i = 4; i < ENG_DRUM.npresets; i++) {
                uint32_t sound = render_drum(i, notes[n]);
                assert(sound != 0 && sound != standard);
            }
        }
    }

    memset(trk, 0, sizeof trk);
    host_tracks_init();
    host_preset(&trk[0], ENGI_P5, 0);
    for (unsigned i = 0; i < 6; i++)
        trk_note_on(&trk[0], 60 + i, 100);
    for (unsigned i = 0; i < NVOICE; i++)
        active += trk[0].v[i].active != 0;
    assert(active == 5);
    puts("P5 experimental engine tests passed");
    return 0;
}
