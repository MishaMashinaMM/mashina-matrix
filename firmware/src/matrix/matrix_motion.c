/* SPDX-License-Identifier: GPL-3.0-only
 * Independent fixed-point XY motion. One control-rate evaluation per
 * free-running oscillator/track, or per note-triggered oscillator/voice.
 * No floating point, allocations, IO, or per-sample trigonometry. */
enum { MX_PATH_OFF, MX_PATH_ORBIT, MX_PATH_FIG8, MX_PATH_SPIRAL,
       MX_PATH_TRIANGLE, MX_PATH_ZIGZAG, MX_PATH_WANDER, MX_PATH_COUNT };
enum { MXM_PATH, MXM_RATE, MXM_X, MXM_Y, MXM_MODE, MXM_PHASE, MXM_ROT, MXM_SEED,
       MXM_PARAMS };
static const char *const mx_path_names[] = {
    "OFF","ORBIT","FIG 8","SPIRAL","TRIANGLE","ZIGZAG","WANDER"
};
static const char *const mx_mode_names[] = {"FREE","NOTE"};
_Static_assert(P_MX_B_PATH-P_MX_A_PATH==MXM_PARAMS &&
               P_MX_B_SEED-P_MX_B_PATH+1==MXM_PARAMS, "motion lane parameter order");
static unsigned matrix_motion_id(unsigned lane) { return P_MX_A_PATH+lane*MXM_PARAMS; }

/* A stateless, repeatable hash generates eight closed-loop waypoints.
 * Changing seed changes the entire path, not the firmware's global RNG. */
static uint32_t mx_motion_hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15;
    x *= 0x846ca68bu; return x ^ (x >> 16);
}
static void mx_motion_point(unsigned path,unsigned seed,uint32_t ph,int32_t *x,int32_t *y)
{
    static const int16_t tri[3][2]={{0,32767},{-28377,-16384},{28377,-16384}};
    static const int16_t zig[6][2]={{-32767,-32767},{32767,-19660},{-32767,-6553},
                                    {32767,6553},{-32767,19660},{32767,32767}};
    *x=*y=0;
    switch(path) {
    case MX_PATH_ORBIT:
    case MX_PATH_FIG8:
    case MX_PATH_SPIRAL:
        *x=sine_i(ph+0x40000000u);
        *y=sine_i(path==MX_PATH_FIG8 ? ph*2u : ph);
        if(path==MX_PATH_SPIRAL) {
            /* Travel outward for half a turn, inward for half a turn.
             * The loop joins at its center, with no radial jump. */
            unsigned r=ph<0x80000000u ? ph>>16 : (0xffffffffu-ph)>>16;
            *x=mulq15(*x,(int32_t)r); *y=mulq15(*y,(int32_t)r);
        }
        break;
    case MX_PATH_TRIANGLE:
    case MX_PATH_ZIGZAG:
    case MX_PATH_WANDER: {
        unsigned n=path==MX_PATH_TRIANGLE?3u:path==MX_PATH_ZIGZAG?6u:8u;
        /* 64-bit multiply, not divide. At control rate only. */
        uint64_t pos=(uint64_t)ph*n;
        unsigned i=(unsigned)(pos>>32), j=i+1u==n?0u:i+1u;
        unsigned f=(uint32_t)pos>>17;
        if(path==MX_PATH_WANDER) {
            uint32_t a=mx_motion_hash(seed*8u+i+1u), b=mx_motion_hash(seed*8u+j+1u);
            /* Smoothstep between consecutive random points. */
            unsigned ff=(unsigned)mulq15((int32_t)f,(int32_t)f);
            f=(unsigned)mulq15((int32_t)ff,3*32768-2*(int32_t)f);
            *x=mx_lerp((int32_t)(a&65535u)-32768,(int32_t)(b&65535u)-32768,f);
            *y=mx_lerp((int32_t)(a>>16)-32768,(int32_t)(b>>16)-32768,f);
        } else {
            const int16_t (*p)[2]=path==MX_PATH_TRIANGLE?tri:zig;
            *x=mx_lerp(p[i][0],p[j][0],f); *y=mx_lerp(p[i][1],p[j][1],f);
        }
        break;
    }
    default: break;
    }
}
static void mx_motion_offset(const int16_t *p,uint32_t phase,int32_t *out)
{
    out[0]=out[1]=0;
    if(!p[MXM_PATH] || (!p[MXM_X] && !p[MXM_Y])) return;
    int32_t x,y;
    mx_motion_point((unsigned)p[MXM_PATH],(unsigned)clamp(p[MXM_SEED],0,127),
                    phase+((uint32_t)clamp(p[MXM_PHASE],0,127)<<25),&x,&y);
    if(p[MXM_ROT]) {
        uint32_t rot=(uint32_t)clamp(p[MXM_ROT],0,127)<<25;
        int32_t si=sine_i(rot), co=sine_i(rot+0x40000000u);
        int32_t xx=mulq15(x,co)-mulq15(y,si);
        y=mulq15(x,si)+mulq15(y,co); x=xx;
    }
    /* Depth 100% = half the complete grid on either side of center.
     * Rotation precedes per-axis depth so X=0 or Y=0 locks that axis. */
    out[0]=mulq15(clamp(x,-32768,32767),clamp(p[MXM_X],0,127)*128);
    out[1]=mulq15(clamp(y,-32768,32767),clamp(p[MXM_Y],0,127)*128);
}
static uint32_t beat_samples(void); /* fx.c, including measured external MIDI clock */
static uint32_t mx_motion_step(int rate,uint32_t n)
{
    if(rate>=0) return (uint32_t)(((uint64_t)LFO_INC[clamp(rate,0,127)]*n)/CTL);
    static const uint16_t units[12]={384,192,96,48,24,18,16,12,8,6,4,3};
    uint32_t len=beat_samples()*units[clamp(-rate-1,0,11)]/24u;
    if(len<64u) len=64u;
    return (uint32_t)(((uint64_t)n<<32)/len);
}
static void matrix_motion_tick(track_t *t,uint32_t n)
{
    for(unsigned lane=0;lane<2;++lane) {
        const int16_t *p=t->p+matrix_motion_id(lane);
        t->mx_step[lane]=p[MXM_PATH]?mx_motion_step(p[MXM_RATE],n):0;
        t->mx_offset[lane][0]=t->mx_offset[lane][1]=0;
        if(!p[MXM_PATH]) { t->mx_phase[lane]=0; continue; }
        if(!p[MXM_MODE]) {
            mx_motion_offset(p,t->mx_phase[lane],t->mx_offset[lane]);
            t->mx_phase[lane]+=t->mx_step[lane];
        }
    }
}
static void matrix_motion_voice(track_t *t,voice_t *v,unsigned lane,int32_t *out)
{
    const int16_t *p=t->p+matrix_motion_id(lane);
    if(!p[MXM_PATH]) { v->s[2+lane]=0; out[0]=out[1]=0; return; }
    if(p[MXM_MODE]) {
        uint32_t phase=(uint32_t)v->s[2+lane];
        mx_motion_offset(p,phase,out);
        v->s[2+lane]=(int32_t)(phase+t->mx_step[lane]);
    } else {
        out[0]=t->mx_offset[lane][0]; out[1]=t->mx_offset[lane][1];
        v->s[2+lane]=0;
    }
}
