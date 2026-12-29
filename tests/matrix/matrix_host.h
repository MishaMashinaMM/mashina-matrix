/* SPDX-License-Identifier: GPL-3.0-only
 * Native MATRIX-only integration fixture, adapted from the inherited hostsim.
 */
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <time.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define __attribute__(x)
#define memset felucca_memset
#define memcpy felucca_memcpy
#define memcmp felucca_memcmp
#include "felucca_tables.h"
#include "../../firmware/src/libc.c"
#undef memset
#undef memcpy
#undef memcmp
static struct { volatile uint32_t notes, buttons; } fm1_in;
#include "../../firmware/src/core.h"
#include "../../firmware/src/engines.c"
#include "../../firmware/src/params.c"
#include "../../firmware/src/mod.c"
#include "../../firmware/src/voice.c"
#include "../../firmware/src/slicer.c"
#include "../../firmware/src/fx.c"
static void fm1_delay_ms(uint32_t ms) { (void)ms; }
#include "../../firmware/src/usb.c"
#include "../../firmware/src/midi_uart.c"                /* TRS MIDI IN: its parser (um_byte) feeds midi_in_q */
#include "../../firmware/src/song_chain.c"
#include "../../firmware/src/seq.c"
#include "../../firmware/src/matrix/matrix_performance.c"
#include "../../firmware/src/matrix/matrix_project_slots.c"
#include "../../firmware/src/matrix/matrix_sound.c"
#include "../../firmware/src/matrix/matrix_motion_preset.c"
#include "../../firmware/src/matrix/matrix_archive.c"
#include "../../firmware/src/matrix/matrix_backup.c"
#include "../../firmware/src/matrix/matrix_persist.c"
#include "../../firmware/src/matrix/matrix_import.c"

static void host_tracks_init(void)
{
    for(unsigned i=0;i<G_COUNT;++i) song.g[i]=GP[i].def;
    for(unsigned k=0;k<NPART;++k) {
        track_t *t=&trk[k];
        t->engine=t->eng_req=ENGI_MATRIX;
        for(unsigned i=0;i<P_COUNT;++i) t->p[i]=TP[i].def;
        for(unsigned i=0;i<NSTEP;++i) t->step[i].time=ST_REST;
    }
    song.master_q12=4096;
    trk_live=NPART;
}
static void host_preset(track_t *t,uint32_t e,uint32_t pi)
{
    (void)e;
    t->eng_req=t->engine=ENGI_MATRIX;
    pi%=NELEM(MATRIX_PRESETS);
    t->preset=(uint8_t)pi;
    const preset_t *p=&MATRIX_PRESETS[pi];
    for(unsigned i=0;i<8;++i)t->p[P_E0+i]=p->e[i];
    for(unsigned i=0;i<4;++i)t->p[P_ATK+i]=p->env[i];
    t->p[P_ED_FLT]=p->fenv;
    matrix_preset_extra(t,pi);
}
