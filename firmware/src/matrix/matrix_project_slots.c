/* SPDX-License-Identifier: GPL-3.0-only
 * MATRIX RAM project directory. No retained or physical storage assumptions.
 * Save stages a valid MXP2 before replacing a slot; load validates again.
 */
#define MXP_SLOTS 4u
typedef struct {
    mx_performance record[MXP_SLOTS];
    uint8_t used;
    uint32_t revision;
} mxp_slots;
static int mxps_used(const mxp_slots *s,unsigned slot)
{
    return slot<MXP_SLOTS && !!(s->used&(1u<<slot));
}
static int mxps_save(mxp_slots *s,unsigned slot,const mx_performance *candidate)
{
    if(slot>=MXP_SLOTS || mxp_validate(candidate->b,MXP_BYTES)!=MXP_OK) return 0;
    s->record[slot]=*candidate;
    s->used|=(uint8_t)(1u<<slot);
    ++s->revision;
    return 1;
}
static int mxps_clear(mxp_slots *s,unsigned slot)
{
    if(slot>=MXP_SLOTS) return 0;
    memset(&s->record[slot],0,sizeof s->record[slot]);
    s->used&=(uint8_t)~(1u<<slot);
    ++s->revision;
    return 1;
}
static int mxps_name(const mxp_slots *s,unsigned slot,char *name)
{
    name[0]=0;
    if(!mxps_used(s,slot)) return 0;
    memcpy(name,s->record[slot].b+MXP_NAME,MXP_NAME_LEN);
    name[MXP_NAME_LEN]=0;
    return 1;
}
static int mxps_rename(mxp_slots *s,unsigned slot,const char *name)
{
    if(!mxps_used(s,slot) || !name) return 0;
    mx_performance *p=&s->record[slot];
    if(mxp_validate(p->b,MXP_BYTES)==MXP_BAD) return 0;
    uint8_t n[MXP_NAME_LEN]={0};
    for(unsigned i=0;i<MXP_NAME_LEN && name[i];++i) n[i]=(uint8_t)name[i];
    if(!mxp_name_valid(n)) return 0;
    memcpy(p->b+MXP_NAME,n,MXP_NAME_LEN); mxp_seal(p);
    ++s->revision;
    return 1;
}
