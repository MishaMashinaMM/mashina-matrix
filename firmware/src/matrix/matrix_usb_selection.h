/* SPDX-License-Identifier: GPL-3.0-only
 * UI-only archive selectors. Included after the archive and slot codecs.
 * No live track changes, storage calls, or display invalidation. */
#ifndef MATRIX_USB_SELECTION_H
#define MATRIX_USB_SELECTION_H
typedef struct {
    uint8_t kind,track,sound_slot,bank_slot,motion_pos;
} mxu_ui_selection;
static unsigned mxu_ui_track(const mxu_ui_selection *s,unsigned tracks)
{
    return tracks && s->track>=tracks?tracks-1u:s->track;
}
static unsigned mxu_ui_slot(const mxu_ui_selection *s)
{
    return s->kind==MXU_SOUND?s->sound_slot:
           s->kind==MXU_MOTION?s->motion_pos%MXM_SLOTS:
           s->kind==MXU_BANK?s->bank_slot:0;
}
static unsigned mxu_ui_lane(const mxu_ui_selection *s)
{
    return s->motion_pos/MXM_SLOTS;
}
/* Knobs: 0=K1 (type), 1=K2 (context), 2=ALGORITHM (track).
 * Keep each kind's choice when switching types. Motion is A1..A8,B1..B8. */
static int mxu_ui_turn(mxu_ui_selection *s,unsigned knob,int32_t steps,unsigned tracks)
{
    uint8_t *p;unsigned count;
    if(knob==0) {p=&s->kind;count=MXU_COUNT;}
    else if(knob==1) {
        if(s->kind==MXU_SOUND){p=&s->sound_slot;count=MXS_SLOTS;}
        else if(s->kind==MXU_BANK){p=&s->bank_slot;count=MXA_MAX_BANKS;}
        else if(s->kind==MXU_MOTION){p=&s->motion_pos;count=2u*MXM_SLOTS;}
        else return 0;
    } else if(knob==2 && (s->kind==MXU_SOUND || s->kind==MXU_MOTION)) {
        p=&s->track;count=tracks;
    } else return 0;
    if(!count || !steps)return 0;
    int32_t v=(int32_t)(*p<count?*p:count-1);
    /* Saturate the step before addition (encoder bursts may be large). */
    steps=clamp(steps,-(int32_t)count,(int32_t)count);
    uint8_t next=(uint8_t)clamp(v+steps,0,(int32_t)count-1);
    if(next==*p)return 0;
    *p=next;return 1;
}
#endif
