/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Host test for GitHub #357: a project keeps which User Bank slot each track's sound came from, so the sound's name
 * comes back with it. */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static int reload(uint32_t other)
{
    project_load(other);
    trk[0].p[P_E0] = 1;
    project_load(0);
    return trk[0].p[P_E0] == 1 ? -1 : trk[0].user;   /* -1: the load did not happen */
}

int main(void)
{
    int bad = 0;
    char n[16];

    ui_power_on();
    trk[0].p[P_E0] = 2;
    up_store(2, "MY LEAD");
    up_load(2);
    project_save(1);                              /* B: */
    trk[0].user = 0;
    project_save(1);                              /* .. a project with no user sound */
    up_load(2);
    project_save(0);

    bad += check("#357 the User Bank sound's name comes back with the project",
                 reload(1) == 3 && (up_name(user_of(&trk[0]), n), !strcmp(n, "MY LEAD")));
    up_load(2);
    trk[0].p[P_E0] = 5;                           /* tweaked after loading it: still that sound */
    project_save(0);
    bad += check("#357 a tweaked sound keeps its name", reload(1) == 3 && trk[0].p[P_E0] == 5);
    up_rename(2, "NEW NAME");
    bad += check("#357 a renamed slot keeps the link", reload(1) == 3);
    trk[0].p[P_E0] = 3;
    up_store(2, "OTHER");                         /* another sound saved over the slot */
    bad += check("#357 a slot saved over since names nothing", reload(1) == 0 && trk[0].p[P_E0] == 5);
    project_load(1);
    bad += check("#357 a sound from no user slot stays so", trk[0].user == 0);
    {
        static project_store_t st;
        static project_t p, q;
        up_load(2);
        project_capture(&p);
        bad += check("#357 pack / unpack", proj_pack(&st, &p) && proj_unpack(&q, st.raw, PROJ_STORE_SIZE) &&
                                               q.user[0] == 3 && q.utag[0] == p.utag[0]);
    }
    return bad != 0;
}
