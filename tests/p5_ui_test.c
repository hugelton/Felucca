/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#define UI_TEST_NO_MAIN
#include "ui_test.c"

static void test_experimental_inserts(void)
{
    track_t *t = &trk[0];
    int32_t b[CTL], first = 0, second = 0;
    uint32_t i, block;
    set_engine_of(t, ENGI_P5);
    t->p[P_ITYPE] = IT_PREAMP;
    t->p[P_IA] = 60; t->p[P_IB] = 110; t->p[P_IC] = 112;
    t->p[P_IMIX] = 0;
    ins_rest(t);
    for (i = 0; i < CTL; i++) b[i] = 12000;
    track_insert(t, b, CTL);
    for (i = 0; i < CTL; i++) assert(b[i] == 12000);
    t->p[P_IMIX] = 127;
    for (block = 0; block < 16; block++) {
        for (i = 0; i < CTL; i++) b[i] = 12000;
        track_insert(t, b, CTL);
    }
    assert(b[0] != 12000);
    assert(str_eq(ins_desc(IT_PREAMP, 0)->label, "DRIVE"));

    ins_rest(t);
    t->p[P_ITYPE] = IT_TAPE;
    t->p[P_IA] = 0; t->p[P_IB] = 100; t->p[P_IC] = 0;
    for (block = 0; block < 40; block++) {
        memset(b, 0, sizeof b);
        track_insert(t, b, CTL);
    }
    for (block = 0; block < 110; block++) {
        memset(b, 0, sizeof b);
        if (!block) for (i = 0; i < 4; i++) b[i] = 16000;
        track_insert(t, b, CTL);
        for (i = 0; i < CTL; i++) {
            int32_t a = b[i] < 0 ? -b[i] : b[i];
            if (block >= 39 && block <= 48 && a > first) first = a;
            if (block >= 80 && block <= 90 && a > second) second = a;
        }
    }
    assert(first > 100 && second > 10 && second < first);
    assert(str_eq(ins_desc(IT_TAPE, 0)->label, "TIME"));
    assert(str_eq(ins_desc(IT_TAPE, 1)->label, "FDBK"));
    assert(str_eq(ins_desc(IT_TAPE, 2)->label, "WOW"));
    {
        track_t *other = &trk[1];
        set_engine_of(other, ENGI_P5);
        other->p[P_ITYPE] = IT_TAPE;
        other->p[P_IA] = 127; other->p[P_IB] = 127; other->p[P_IC] = 127;
        other->p[P_IMIX] = 127;
        ins_rest(other);
        for (block = 0; block < 500; block++) {
            memset(b, 0, sizeof b);
            track_insert(other, b, CTL);
            for (i = 0; i < CTL; i++) assert(b[i] == 0);
        }
        for (block = 0; block < 600; block++) {
            for (i = 0; i < CTL; i++) b[i] = (block & 1u) ? 262143 : -262144;
            track_insert(other, b, CTL);
            for (i = 0; i < CTL; i++) assert(b[i] > -300000 && b[i] < 300000);
        }
    }

    ins_rest(t);
    for (block = 0; block < 60; block++) {
        memset(b, 0, sizeof b);
        track_insert(t, b, CTL);
        for (i = 0; i < CTL; i++) assert(b[i] == 0);
    }
    memset(t->v, 0, sizeof t->v);
    t->tail = 0;
    memset(b, 0, sizeof b);
    for (i = 0; i < 4; i++) b[i] = 16000;
    track_insert(t, b, CTL);
    first = 0;
    for (block = 0; block < 60; block++) {
#if FELUCCA_CPU2
        mixsum_t sm = {0};
        mix_part(t, CTL, &sm);
        for (i = 0; i < CTL; i++)
            if (sm.l[i] > first) first = sm.l[i];
#else
        memset(mix_l, 0, sizeof mix_l);
        mix_part(t, CTL);
        for (i = 0; i < CTL; i++)
            if (mix_l[i] > first) first = mix_l[i];
#endif
    }
    assert(first > 100 && ins[0].tape_tail > 0);
    for (block = 0; block < TAPE_TAIL_BLOCKS + 2u; block++) {
#if FELUCCA_CPU2
        mixsum_t sm = {0};
        mix_part(t, CTL, &sm);
#else
        mix_part(t, CTL);
#endif
    }
    assert(!t->ins_run && !ins[0].tape_count);
    assert(project_save(2) == 0);
    t->p[P_ITYPE] = IT_OFF;
    project_load(2);
    assert(t->p[P_ITYPE] == IT_TAPE && t->p[P_IA] == 0
           && t->p[P_IB] == 100 && t->p[P_IC] == 0);
    i = (uint32_t)up_store(1, "TAPE TEST");
    assert(i == 0 || i == 3);
    t->p[P_ITYPE] = IT_OFF;
    assert(up_load(1) == 0);
    assert(t->p[P_ITYPE] == IT_TAPE && t->p[P_IB] == 100);
}

int main(void)
{
    uint32_t i, j, k, total;
    uint32_t p5_seen = 0, drum_seen = 0;
    int found_p5 = 0, found_wave = 0, found_drum = 0, found_slice = 0;
    persist_t settings_backup;
    ui_power_on();
    assert(trk[0].eng_req == ENGI_P5 && trk[3].eng_req == ENGI_DRUM);
    preset_all_pos(&total);
    for (i = 0; i < total; i++) {
        uint32_t e = preset_all_at(i, &k);
        assert(e == ENGI_P5 || e == ENGI_WAVE || e == ENGI_DRUM || e == 13u || e == NENGINES);
        found_p5 |= e == ENGI_P5;
        found_wave |= e == ENGI_WAVE;
        found_drum |= e == ENGI_DRUM;
        found_slice |= e == 13u;
        if (e == ENGI_P5)
            p5_seen |= 1u << k;
        if (e == ENGI_DRUM)
            drum_seen |= 1u << k;
    }
    assert(found_p5 && found_wave && found_drum && found_slice);
    assert(p5_seen == (1u << ENG_P5.npresets) - 1u);
    assert(drum_seen == ((1u << 0) | (1u << 6) | (1u << 7) | (1u << 9) | (1u << 10)));
    set_engine_of(&trk[0], ENGI_DRUM);
    apply_preset_to(&trk[0], 4);
    assert(project_save(3) == 0);
    apply_preset_to(&trk[0], 0);
    project_load(3);
    assert(trk[0].preset == 4 && trk[0].p[P_E0] == DRUM_PRESETS[4].e[0]);
    i = preset_pos(&total);
    assert(i == total);
    i = eng_list_pos(&total);
    assert(i == total);
    eng_list_step(1);
    assert(trk[0].preset == 0);
    apply_preset_to(&trk[0], 4);
    eng_list_step(-1);
    assert(trk[0].preset == 10);
    assert(favorite_set(ENGI_DRUM, 4, 1));
    assert(favorite_set(ENGI_DRUM, 6, 1));
    list_set(1);
    preset_pos(&total);
    for (i = 0; i < total; i++)
        assert(preset_at(i, &k) != ENGI_DRUM || k != 4);
    list_set(1u + CAT_DRUM);
    preset_pos(&total);
    for (i = 0; i < total; i++)
        assert(preset_at(i, &k) != ENGI_DRUM || ((drum_seen >> k) & 1u));
    list_set(0);
    assert(favorite_set(0, 0, 1));
    set_engine_of(&trk[0], ENGI_DRUM);
    for (i = 4; i < ENG_DRUM.npresets; i++) {
        apply_preset_to(&trk[0], i);
        assert(trk[0].preset == i && trk[0].p[P_E0] == DRUM_PRESETS[i].e[0]
               && preset_cat(ENGI_DRUM, i) == CAT_DRUM);
    }
    for (i = 0; i < ENG_P5.npresets; i++) {
        set_engine_of(&trk[0], ENGI_P5);
        apply_preset_to(&trk[0], i);
        assert(trk[0].preset == i && preset_cat(ENGI_P5, i) != CAT_OTHER);
        assert(favorite_set(ENGI_P5, i, 1));
        for (j = 0; j < ENG_P5.npresets; j++)
            assert(!!favorite_has(ENGI_P5, j) == (j <= i));
        if (i == 7u)
            assert(trk[0].p[P_LSYNC] == 6 && trk[0].p[P_LD_FLT] == 50);
        else
            assert(trk[0].p[P_LSYNC] == 0 && trk[0].p[P_LD_FLT] == 0);
    }
    assert(favorite_has(0, 0));
    for (i = 0; i < ENG_WAVE.npresets; i++) {
        assert(preset_cat(ENGI_WAVE, i) != CAT_OTHER);
        assert(favorite_set(ENGI_WAVE, i, 1));
    }
    assert(!(ui_idle & 1u));
    menu_put(MI_ANIM, 2);
    assert(ui_idle & 1u);
    settings_export(&settings_backup);
    for (i = 0; i < ENG_P5.npresets; i++)
        assert(favorite_set(ENGI_P5, i, 0));
    assert(ui_idle & 1u);
    menu_put(MI_ANIM, 0);
    assert(settings_import(&settings_backup, sizeof settings_backup));
    assert(ui_idle & 1u);
    for (i = 0; i < ENG_P5.npresets; i++)
        assert(favorite_has(ENGI_P5, i));
    for (i = 0; i < ENG_WAVE.npresets; i++)
        assert(favorite_has(ENGI_WAVE, i));
    assert(favorite_has(0, 0));
    menu_put(MI_ANIM, 0);
    assert(!(ui_idle & 1u));
    for (i = 0; i < ENG_P5.npresets; i++)
        assert(favorite_has(ENGI_P5, i));

    set_engine_of(&trk[0], 0);
    apply_preset_to(&trk[0], 4);
    i = (uint32_t)up_store(0, "LEGACY");
    assert(i == 0 || i == 3);
    assert(project_save(0) == 0);
    set_engine_of(&trk[0], ENGI_P5);
    project_load(0);
    assert(trk[0].eng_req == 0 && trk[0].preset == 4);
    set_engine_of(&trk[0], ENGI_P5);
    assert(up_load(0) == 0);
    assert(trk[0].eng_req == 0);

    set_engine_of(&trk[0], ENGI_P5);
    apply_preset_to(&trk[0], 7);
    assert(project_save(1) == 0);
    set_engine_of(&trk[0], ENGI_DRUM);
    project_load(1);
    assert(trk[0].eng_req == ENGI_P5 && trk[0].preset == 7
           && trk[0].p[P_LSYNC] == 6 && trk[0].p[P_LD_FLT] == 50);
    set_engine_of(&trk[0], ENGI_WAVE);
    apply_preset_to(&trk[0], 2);
    assert(trk[0].p[P_LD_SHP] == 50);
    assert(trk[0].p[P_FATK] == -1);
    trk[0].p[P_FATK] = 25; trk[0].p[P_FDEC] = 40;
    trk[0].p[P_FSUS] = 75; trk[0].p[P_FREL] = 90;
    song.mch[0] = 17; song.mch[1] = 16; song.mch[2] = 2; song.mch[3] = 9;
    song.g[G_ROUTE] = ROUTE_TRACK;
    assert(project_save(1) == 0);
    i = (uint32_t)up_store(2, "WAVE");
    assert(i == 0 || i == 3);
    set_engine_of(&trk[0], ENGI_P5);
    project_load(1);
    assert(trk[0].eng_req == ENGI_WAVE && trk[0].preset == 2 && trk[0].p[P_LD_SHP] == 50);
    assert(trk[0].p[P_FATK] == 25 && trk[0].p[P_FDEC] == 40
           && trk[0].p[P_FSUS] == 75 && trk[0].p[P_FREL] == 90);
    assert(song.g[G_ROUTE] == ROUTE_TRACK && song.mch[0] == 17 && song.mch[1] == 16
           && song.mch[2] == 2 && song.mch[3] == 9);
    set_engine_of(&trk[0], ENGI_P5);
    assert(up_load(2) == 0 && trk[0].eng_req == ENGI_WAVE && trk[0].p[P_LD_SHP] == 50);
    assert(trk[0].p[P_FATK] == 25 && trk[0].p[P_FDEC] == 40
           && trk[0].p[P_FSUS] == 75 && trk[0].p[P_FREL] == 90);
    {
        project_t source, decoded;
        project_store_t wire;
        uint32_t packed_midi = 0, hash;
        set_engine_of(&trk[0], ENGI_P5);
        song.mch[0] = 17; song.mch[1] = 16; song.mch[2] = 2; song.mch[3] = 9;
        song.g[G_ROUTE] = ROUTE_TRACK;
        assert(motion_set_lock(&trk[0], 2, P_E5, 37) == 0);
        project_capture(&source);
        assert(proj_pack(&wire, &source));
        assert(proj_unpack(&decoded, wire.raw, PROJ_STORE_SIZE));
        assert(memcmp(&source, &decoded, sizeof source) == 0);
        assert(decoded.motion.count && MOTION_ID(&decoded.motion.event[0]) == P_E5);
        motion_clear(&trk[0]);
        project_capture(&source);
        assert(proj_pack(&wire, &source));
        for (i = 0; i < 24u; i++)
            packed_midi |= (uint32_t)(wire.raw[PROJ_FM6_OFF + i] >> 7) << i;
        for (i = 0; i < NTRK * FM6_PACKED; i++)
            wire.raw[PROJ_FM6_OFF + i] &= 127u;
        wire.raw[PROJ_MIDI_OFF] = (uint8_t)packed_midi;
        wire.raw[PROJ_MIDI_OFF + 1u] = (uint8_t)(packed_midi >> 8);
        wire.raw[PROJ_MIDI_OFF + 2u] = (uint8_t)(packed_midi >> 16);
        wire.raw[66] = P_COUNT - 4u;
        wire.raw[67] = 0;
        hash = proj_hash(wire.raw, PROJ_STORE_SIZE - 4u);
        memcpy(wire.raw + PROJ_STORE_SIZE - 4u, &hash, sizeof hash);
        assert(proj_unpack(&decoded, wire.raw, PROJ_STORE_SIZE));
        assert(decoded.t[0].engine == ENGI_P5 && decoded.t[0].p[P_FATK] == -1);
        assert(decoded.g[G_ROUTE] == ROUTE_TRACK && memcmp(decoded.mch, source.mch, NTRK) == 0);
        assert(memcmp(decoded.fm6, source.fm6, sizeof source.fm6) == 0);
    }
    test_experimental_inserts();
    puts("P5 selection and project compatibility tests passed");
    return 0;
}
