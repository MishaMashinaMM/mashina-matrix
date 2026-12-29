/* SPDX-License-Identifier: GPL-3.0-only
 * Partial archive import: construct a complete prospective MXB from staged
 * metadata and a mixture of immutable resident and independent file banks.
 * No playback state change or flash write occurs here. */
enum { MXU_BACKUP=0, MXU_SOUND=MXA_SOUND, MXU_COLLECTION=MXA_COLLECTION,
       MXU_PERFORMANCE=MXA_PERFORMANCE, MXU_BANK=4, MXU_MOTION=5, MXU_COUNT=6 };

static void mxi_live_deps(mx_performance *live,const mxa_plan *plan)
{
    unsigned mask=mxa_required(MXA_PERFORMANCE,live->b);
    memset(live->b+MXP_BANKS,0,8*MXA_MAX_BANKS);
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(mask&(1u<<i)) {
        mxp_put32(live->b+MXP_BANKS+8*i,plan->sizes[i]);
        mxp_put32(live->b+MXP_BANKS+8*i+4,plan->crcs[i]);
    }
    mxp_seal(live);
}
/* The portable and performance records encode from the same descriptors. */
static int mxi_apply_sound(mx_performance *live,const mx_sound *sound,unsigned track,const mxa_plan *plan)
{
    if(track>=live->b[MXP_TRACKS])return MXA_BAD;
    uint8_t *t=live->b+MXP_TRACK+track*MXP_TRACK_BYTES;
    for(unsigned i=0;i<NELEM(mxs_ids);++i) {
        unsigned id=mxp_index(mxs_ids[i]);if(id>=MXP_TPARAM)return MXA_BAD;
        t[id]=sound->b[MXS_PARAM+i];
    }
    mxi_live_deps(live,plan);return MXA_OK;
}
static int mxi_apply_motion(mx_performance *live,const mx_motion_preset *motion,unsigned track,unsigned lane)
{
    if(track>=live->b[MXP_TRACKS] || lane>=2)return MXA_BAD;
    uint8_t *t=live->b+MXP_TRACK+track*MXP_TRACK_BYTES;
    for(unsigned i=0;i<MXM_PARAMS;++i) {
        unsigned id=mxp_index(matrix_motion_id(lane)+i);if(id>=MXP_TPARAM)return MXA_BAD;
        t[id]=motion->b[MXM_PARAM+i];
    }
    mxp_seal(live);return MXA_OK;
}
/* The caller has captured the actual live state and all directories into
 * stage. Incoming source must stay mounted until commit. An imported bank
 * can reuse an identical resident slot or fill an unreferenced empty slot;
 * it must not change the identity of an existing waveform or silence. */
static int mxi_stage(const mx_source *src,unsigned kind,unsigned track,unsigned slot,unsigned lane,
                     mxb_state *stage,mxb_stream *stream,unsigned *bank_slot)
{
    if(!src || !stage || !stream || !bank_slot ||
       kind<=MXU_BACKUP || kind>=MXU_COUNT)return MXA_BAD;
    unsigned protect=0; mxa_info a={0}; mxa_plan plan={0};
    uint32_t before,after;
    if(mxa_crc(src,0,src->size,&before)!=MXA_OK)return MXA_IO;
    if(mxa_protected_empty(&stage->live,&stage->projects,&stage->sounds,&protect)!=MXA_OK)return MXA_BAD;
    if(kind<=MXU_PERFORMANCE) {
        int rc=mxa_open(src,&a);
        if(rc!=MXA_OK)return rc;
        if(a.kind!=kind)return MXA_BAD;
    } else if(kind==MXU_BANK) {
        if(mx_bank_verify(src,0)!=1)return MXA_BAD;
        a.size=src->size;a.banks=1;a.sizes[0]=src->size;a.crcs[0]=before;
    }
    if(kind!=MXU_MOTION) {
        int rc=mxa_plan_import(src,&a,protect,0,&plan);
        if(rc!=MXA_OK)return rc;
    } else {
        memcpy(plan.sizes,matrix_bank_sizes,sizeof plan.sizes);
        memcpy(plan.crcs,matrix_bank_crcs,sizeof plan.crcs);
    }
    if(kind==MXU_SOUND) {
        if(slot>=MXS_SLOTS)return MXA_BAD;
        mx_sound *r=&stage->sounds.record[slot];
        int rc=mxa_record(src,&a,&plan,0,r,MXS_BYTES);if(rc!=MXA_OK)return rc;
        stage->sounds.used|=1u<<slot;
        if(mxi_apply_sound(&stage->live,r,track,&plan)!=MXA_OK)return MXA_BAD;
    } else if(kind==MXU_COLLECTION) {
        memset(&stage->sounds,0,sizeof stage->sounds);
        for(unsigned i=0;i<a.count;++i) {
            int rc=mxa_record(src,&a,&plan,i,&stage->sounds.record[i],MXS_BYTES);
            if(rc!=MXA_OK)return rc;
            stage->sounds.used|=1u<<i;
        }
    } else if(kind==MXU_PERFORMANCE) {
        int rc=mxa_record(src,&a,&plan,0,&stage->live,MXP_BYTES);
        if(rc!=MXA_OK)return rc;
    } else if(kind==MXU_MOTION) {
        if(slot>=MXM_SLOTS || src->size!=MXM_BYTES)return MXA_BAD;
        mx_motion_preset *r=&stage->motions.record[slot];
        if(mxa_read(src,0,r->b,MXM_BYTES)!=MXA_OK || !mxm_validate(r->b,MXM_BYTES) ||
           mxi_apply_motion(&stage->live,r,track,lane)!=MXA_OK)return MXA_BAD;
    } else *bank_slot=plan.slot[0];
    uint32_t incoming[MXA_MAX_BANKS];
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)
        incoming[i]=plan.incoming[i]?a.offsets[plan.incoming[i]-1u]:UINT32_MAX;
    int rc=mxb_prepare_with(&stage->live,&stage->projects,&stage->sounds,&stage->motions,&stage->device,
                            stream,plan.sizes,plan.crcs,src,incoming);
    if(rc!=MXA_OK)return rc;
    if(mxa_crc(src,0,src->size,&after)!=MXA_OK)return MXA_IO;
    return before==after?MXA_OK:MXA_BAD;
}


/* Reclaim only a populated, unreferenced logical slot. The retained bank
 * views stay stable, and a duplicate alias continues owning its extent.
 * No physical erase or change to live controls occurs here. */
static int mxi_remove_prepare(unsigned slot,const mx_performance *live,const mxp_slots *projects,
                              const mxs_directory *sounds,const mxm_directory *motions,
                              const mx_device *device,mxb_stream *stream)
{
    unsigned refs=0,count=0;
    if(slot>=MXA_MAX_BANKS || !matrix_bank_sizes[slot] ||
       mxa_reference_mask(live,projects,sounds,&refs)!=MXA_OK ||
       (refs&(1u<<slot)))return MXA_BAD;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)count+=matrix_bank_sizes[i]!=0;
    if(count<=1)return MXA_BAD; /* engine requires at least one real matrix */
    uint32_t sizes[MXA_MAX_BANKS],crcs[MXA_MAX_BANKS];
    memcpy(sizes,matrix_bank_sizes,sizeof sizes);memcpy(crcs,matrix_bank_crcs,sizeof crcs);
    sizes[slot]=crcs[slot]=0;
    return mxb_prepare_with(live,projects,sounds,motions,device,stream,sizes,crcs,0,0);
}
static uint32_t mxi_pool_used(void)
{
    uint32_t total=0;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(matrix_bank_sizes[i]) {
        unsigned j;
        /* Validated resident identities are canonical; aliases share one
         * physical extent. No waveform byte scan in the UI render loop. */
        for(j=0;j<i;++j)if(matrix_bank_sizes[j]==matrix_bank_sizes[i] &&
            matrix_bank_crcs[j]==matrix_bank_crcs[i])break;
        if(j==i)total+=mxn_round(matrix_bank_sizes[i]);
    }
    return total;
}
