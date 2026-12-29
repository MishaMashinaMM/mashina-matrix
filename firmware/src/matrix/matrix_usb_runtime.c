/* SPDX-License-Identifier: GPL-3.0-only
 * Production USB MXB backup modal; called only from the main loop.
 * A single USB controller changes roles explicitly; all host DMA buffers
 * live in RAM. BOT commands finish before any internal flash mutation.
 */
#include "matrix_usb_backup.h"
#include "../usb_storage_ui.c"
#include "../usb_storage_host.h"
#define SF_SAVE_EXTENSION "MXB"
#include "../usb_storage_write.h"
#undef SF_SAVE_EXTENSION

#define MXUSB_UP (1u<<panel.btn[B_OCTUP])
#define MXUSB_DOWN (1u<<panel.btn[B_OCTDN])
static int mxusb_disk_read(void *ctx,uint32_t lba)
{ (void)ctx;fm1_wdt_feed();return us_read(lba); }
static int mxusb_disk_write(void *ctx,uint32_t lba)
{ (void)ctx;fm1_wdt_feed();return us_write(lba); }
static int mxusb_disk_flush(void *ctx)
{ (void)ctx;return us_flush(); }
static uint32_t mxusb_keys(void)
{ fm1_wdt_feed();fm1_delay_ms(10);return fm1_in.buttons; }
static void mxusb_release(void)
{ while(mxusb_keys()){} }
static int mxusb_yes(void)
{
    mxusb_release();
    uint32_t k;
    do{k=mxusb_keys();}while(k!=MXUSB_UP && k!=MXUSB_DOWN);
    mxusb_release();return k==MXUSB_UP;
}
/* Same multi-tap musical-key NAME popup as projects and user sounds.
 * It owns validation and confirmation, while this modal owns USB I/O. */
static int mxusb_name(char name[9],const char *def)
{
    uint8_t grid=song.grid;
    mxusb_release();(void)fm1_input_note_edges();enc_drop();
    name_open(NK_USB_SAVE,0);
    str_cpy(nm.ph,def,sizeof nm.ph);str_cpy(nm.s,def,sizeof nm.s);
    nm.len=nm.cur=(uint8_t)str_len(nm.s);
    uint32_t prior=0;
    while(name_on()) {
        uint32_t k=mxusb_keys(),press=k&~prior;prior=k;
        uint32_t oct=(press&MXUSB_DOWN?1u:0u)|(press&MXUSB_UP?2u:0u);
        name_input(fm1_input_note_edges(),oct);
        if(name_on()){name_draw();ui_leds();}
    }
    song.grid=grid;
    mxusb_release();(void)fm1_input_edges(0);(void)fm1_input_note_edges();enc_drop();
    if(!nm_usb_result[0])return 0;
    str_cpy(name,nm_usb_result,9);return 1;
}
static const char *mxusb_export(sqfat_t *fat,uint32_t folder,const char *name)
{
    mx_restore_workspace *w=&matrix_restore_workspace;
    if(mxb_prepare_runtime(&w->state.live,&w->state.device,&w->stream)!=MXA_OK)
        return "INVALID LIVE STATE";
    mx_source src=mxb_stream_source(&w->stream);
    sf_save_t save;
    if(sf_save_begin(&save,fat,folder,src.size,name))return "NO SPACE / USB ERROR";
    uint8_t page[MX_STORE_PAGE];
    for(uint32_t off=0;off<src.size;) {
        uint32_t n=src.size-off;if(n>sizeof page)n=sizeof page;
        if(src.read(src.ctx,off,page,n)||sf_save_stream(&save,page,n))return "USB WRITE FAILED";
        off+=n;
    }
    if(sf_sync(fat))return "USB FLUSH FAILED";
    usb_ui_busy("VERIFYING BACKUP",0);
    mx_source check={sf_save_read,&save,src.size};mxb_info info;
    if(mxb_open(&check,&info,0)!=MXA_OK || info.crc!=mx_read32(w->stream.tail))
        return "BACKUP VERIFY FAILED";
    return sf_save_publish(&save)?"USB PUBLISH FAILED":"MXB SAVED";
}
/* The file type is fixed by the SAVE page, never inferred from the
 * name or a caller-supplied extension. */
static const char *const mxusb_ext[MXU_COUNT]={".MXB",".MXS",".MXC",".MXP",".MXT",".MXM"};
static const char *const mxusb_default[MXU_COUNT]={"BACK","SOUND","SOUNDS","PROJECT","MATRIX","MOTION"};
typedef struct {
    sf_save_t file;
    sqfat_t *fat;
    uint32_t folder,size,crc;
    const char *name,*ext;
    int started;
} mxusb_writer;
static int mxusb_archive_write(void *ctx,uint32_t off,const uint8_t *p,uint32_t n)
{
    mxusb_writer *w=ctx;
    if(!w->started) {
        if(off || (!w->size && n<8))return -1;
        if(!w->size)w->size=mx_read32(p+4); /* MXA1 header */
        if(sf_save_begin_ext(&w->file,w->fat,w->folder,w->size,w->name,w->ext+1))return -1;
        w->started=1;w->crc=UINT32_MAX;
    }
    if(off!=w->file.pos || sf_save_stream(&w->file,p,n))return -1;
    w->crc=mx_crc_update(w->crc,p,n);return 0;
}
static const char *mxusb_export_partial(sqfat_t *fat,uint32_t folder,const char *name,unsigned kind)
{
    mxb_state *state=&matrix_restore_workspace.state;
    mxusb_writer w={.fat=fat,.folder=folder,.name=name,.ext=mxusb_ext[kind]};
    int rc=MXA_BAD;
    if(kind==MXU_SOUND) {
        mx_sound r;
        if(!mxs_capture(&r,&trk[matrix_usb_track],name))return "INVALID LIVE SOUND";
        rc=mxa_export(kind,&r,1,mxusb_archive_write,&w);
    } else if(kind==MXU_COLLECTION) {
        unsigned count=0;
        for(unsigned i=0;i<MXS_SLOTS;++i)if(mxs_used(&user_sounds,i))
            state->sounds.record[count++]=user_sounds.record[i];
        if(!count)return "NO SAVED SOUNDS";
        rc=mxa_export(kind,state->sounds.record,count,mxusb_archive_write,&w);
    } else if(kind==MXU_PERFORMANCE) {
        if(!mxp_capture(&state->live,name))return "INVALID LIVE PROJECT";
        rc=mxa_export(kind,&state->live,1,mxusb_archive_write,&w);
    } else if(kind==MXU_BANK || kind==MXU_MOTION) {
        const uint8_t *p;mx_motion_preset r;
        if(kind==MXU_BANK) {
            w.size=matrix_bank_sizes[matrix_usb_slot];p=mxa_resident(matrix_usb_slot);
            if(!w.size || !p)return "EMPTY MATRIX SLOT";
        } else {
            if(!mxm_capture(&r,&trk[matrix_usb_track],matrix_usb_lane,name))return "INVALID MOTION";
            w.size=MXM_BYTES;p=r.b;
        }
        rc=MXA_OK;
        for(uint32_t off=0;off<w.size;) {
            uint32_t n=w.size-off;if(n>MX_STORE_PAGE)n=MX_STORE_PAGE;
            if(mxusb_archive_write(&w,off,p+off,n)){rc=MXA_IO;break;}
            off+=n;
        }
    }
    if(rc!=MXA_OK || !w.started || w.file.pos!=w.size || sf_sync(fat))return "USB SAVE FAILED";
    usb_ui_busy("VERIFYING FILE",name);
    mx_source check={sf_save_read,&w.file,w.size};uint32_t crc;
    if(mxa_crc(&check,0,check.size,&crc)!=MXA_OK || crc!=~w.crc)return "FILE VERIFY FAILED";
    if(kind<=MXU_PERFORMANCE) {
        mxa_info info;if(mxa_open(&check,&info)!=MXA_OK || info.kind!=kind)return "FILE VERIFY FAILED";
    } else if(kind==MXU_BANK) {
        if(crc!=matrix_bank_crcs[matrix_usb_slot] || mx_bank_verify(&check,0)!=1)return "FILE VERIFY FAILED";
    } else {
        mx_motion_preset r;
        if(mxa_read(&check,0,r.b,MXM_BYTES)!=MXA_OK || !mxm_validate(r.b,MXM_BYTES))return "FILE VERIFY FAILED";
    }
    return sf_save_publish(&w.file)?"USB PUBLISH FAILED":"FILE SAVED";
}
static int mxusb_capture_stage(mxb_state *s)
{
    s->valid=0;s->projects=projects;s->sounds=user_sounds;s->motions=matrix_motion_library;
    return mxp_capture(&s->live,proj_name) && mxd_capture_runtime(&s->device);
}
/* Check the exact sector allocation before requesting destructive
 * confirmation. IMPORT never repacks resident extents using XIP sources. */
static int mxusb_import_preflight(const mx_source *src,mxb_info *info)
{
    mxn_reader old,next={.s=&mps_store};unsigned keep;
    if(mxb_open(src,info,0)!=MXA_OK)return 0;
    mx_status st=mxn_mount(&mps_store,&old,0);
    if(matrix_resident_loaded?st!=MX_STORE_OK:(st!=MX_STORE_EMPTY && st!=MX_STORE_CORRUPT))return 0;
    next.info=*info;
    return mxn_plan(src,st==MX_STORE_OK?&old:0,&next,MXN_IMPORT,&keep)==MX_STORE_OK;
}
static const char *mxusb_import_partial(const mx_source *input,const char *name,unsigned kind)
{
    mx_restore_workspace *w=&matrix_restore_workspace;
    unsigned bank=0; mxb_info confirmed;
    if(!mxusb_capture_stage(&w->state))return "INVALID LIVE STATE";
    int rc=mxi_stage(input,kind,matrix_usb_track,matrix_usb_slot,matrix_usb_lane,
                     &w->state,&w->stream,&bank);
    if(rc!=MXA_OK)return rc==MXA_FULL?"NO FREE MATRIX SLOTS":"INVALID / USB READ FAILED";
    mx_source src=mxb_stream_source(&w->stream);
    if(!mxusb_import_preflight(&src,&confirmed))return "NO ROOM / STORAGE INVALID";
    usb_ui_header("IMPORT FILE","WRITES INTERNAL STORAGE");
    usb_ui_card(43,name,1);
    char dest[32];const char *detail="REPLACES LIVE PROJECT";
    if(kind==MXU_SOUND) {
        str_cpy(dest,up_used(matrix_usb_slot)?"REPLACES SOUND SLOT ":"LOADS INTO SOUND SLOT ",sizeof dest);fmt_int(dest+str_len(dest),matrix_usb_slot+1);
        detail=dest;
    } else if(kind==MXU_COLLECTION)detail="REPLACES SOUND LIBRARY";
    else if(kind==MXU_MOTION) {
        str_cpy(dest,mxm_used(&matrix_motion_library,matrix_usb_slot)?"REPLACES MOTION SLOT ":"LOADS INTO MOTION SLOT ",sizeof dest);fmt_int(dest+str_len(dest),matrix_usb_slot+1);
        detail=dest;
    } else if(kind==MXU_BANK) {
        str_cpy(dest,"MATRIX SLOT ",sizeof dest);fmt_int(dest+12,bank+1);
        detail=dest;
    }
    usb_ui_card(80,detail,0);usb_ui_card(111,"BACK UP FIRST",0);
    usb_ui_card(144,"DO NOT UNPLUG / POWER OFF",0);usb_ui_footer("OCT- CANCEL","OCT+ IMPORT");
    if(!mxusb_yes())return "CANCELLED";
    usb_ui_busy("IMPORTING FILE",name);
    uint32_t irq=motion_guard();
#if FELUCCA_UART
    fm1_uart1_midi_stop();
#endif
    bootguard.pending=1;felucca_dbg.stage=0xEDu;
    matrix_probe_quiet();felucca_dbg.stage=0xEEu;
    mx_status st=mps_restore_mode(&src,&confirmed,MXN_IMPORT);
    bootguard.pending=0;felucca_dbg.stage=0;
#if FELUCCA_UART
    memset(&um,0,sizeof um);uart_midi_init();
#endif
    motion_unguard(irq);
    if(st==MX_STORE_OK && kind==MXU_BANK) {
        static char msg[24];str_cpy(msg,"MATRIX LOADED SLOT ",sizeof msg);fmt_int(msg+19,bank+1);return msg;
    }
    return st==MX_STORE_OK?"FILE IMPORTED":mps_restore_dirty?"IMPORT FAILED / FACTORY":"IMPORT REFUSED / NO WRITE";
}
/* One full, identity-bound archive validation before the destructive
 * confirmation. Capacity is measured in erasable extents, not file bytes. */
static int mxusb_preflight(const mx_source *src,mxb_info *info)
{
    if(mxb_open(src,info,0)!=MXA_OK)return 0;
    uint32_t required=0;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)
        if(info->sizes[i] && mxn_duplicate(info,i)<0)required+=mxn_round(info->sizes[i]);
    return required && required<=MXL_BANK_BYTES;
}
static const char *mxusb_browse(sqfat_t *fat,unsigned action,unsigned kind)
{
    uint32_t folder=0,count=0;
    if(sf_scan_query(fat,fat->root,0,0,&count,&folder,"MATRIX",6,"MATRIX     ",mxusb_ext[kind]) || !folder)
        return "CREATE MATRIX FOLDER";
    if(action==2u) {
        char name[9];
        if(!mxusb_name(name,mxusb_default[kind]))return "CANCELLED";
        usb_ui_header(kind==MXU_BACKUP?"SAVE BACKUP":"SAVE FILE","USB STORAGE");
        usb_ui_card(43,name,1);usb_ui_card(84,"REPLACES IF NAME EXISTS",0);
        usb_ui_card(136,"DO NOT UNPLUG",0);usb_ui_footer("OCT- CANCEL","OCT+ SAVE");
        if(!mxusb_yes())return "CANCELLED";
        usb_ui_busy("SAVING FILE",0);
        uint32_t irq=motion_guard();
        const char *msg=kind==MXU_BACKUP?mxusb_export(fat,folder,name):mxusb_export_partial(fat,folder,name,kind);
        motion_unguard(irq);return msg;
    }
    /* Catalog uses the otherwise idle restore workspace, not extra RAM.
     * Copy selected cluster/length/name before preflight and stage reuse. */
    mx_restore_workspace *w=&matrix_restore_workspace;
    sqfat_named_t *named=w->catalog;
    int rc=sf_scan_query(fat,folder,named,NELEM(w->catalog),&count,0,"MATRIX",6,"MATRIX     ",mxusb_ext[kind]);
    if(rc||!count)return rc==-3?"TOO MANY FILES":rc?"DIRECTORY ERROR":"NO MATCHING FILES";
    uint32_t sel=0,prior=~0u;
    for(;;) {
        usb_ui_files(named,count,prior,sel);prior=sel;
        uint32_t k=mxusb_keys();int32_t d=panel_enc(EN_PRESET);
        if(d)sel=(uint32_t)clamp((int32_t)sel+d,0,(int32_t)count-1);
        if(k==MXUSB_DOWN){mxusb_release();return "CANCELLED";}
        if(k==MXUSB_UP){mxusb_release();break;}
    }
    sqfat_named_t entry=named[sel];
    mxusb_file file;
    usb_ui_busy("CHECKING FILE",entry.name);
    if(mxusb_open(&file,fat,&entry,MXL_END-MXL_BEGIN))return "INVALID USB FILE";
    mx_source src={mxusb_read,&file,entry.size};
    if(kind!=MXU_BACKUP)return mxusb_import_partial(&src,entry.name,kind);
    mxb_info confirmed;
    if(!mxusb_preflight(&src,&confirmed))return "INVALID / TOO LARGE MXB";
    usb_ui_header("RESTORE ALL","DESTRUCTIVE REPLACEMENT");
    usb_ui_card(43,entry.name,1);usb_ui_card(80,"REPLACES ALL USER DATA",0);
    usb_ui_card(111,"BACK UP FIRST",0);usb_ui_card(144,"DO NOT UNPLUG / POWER OFF",0);
    usb_ui_footer("OCT- CANCEL","OCT+ RESTORE");
    if(!mxusb_yes())return "CANCELLED";
    usb_ui_busy("RESTORING MXB",entry.name);
    uint32_t irq=motion_guard();
#if FELUCCA_UART
    fm1_uart1_midi_stop();
#endif
    /* New validation after confirmation, with no pending USB data transfer.
     * During flash-off no USB command is issued; page bytes already in RAM. */
    bootguard.pending=1;felucca_dbg.stage=0xEDu;
    matrix_probe_quiet();
    felucca_dbg.stage=0xEEu;
    mx_status st=mps_restore_confirmed(&src,&confirmed);
    bootguard.pending=0;felucca_dbg.stage=0;
#if FELUCCA_UART
    memset(&um,0,sizeof um);uart_midi_init();
#endif
    motion_unguard(irq);
    return st==MX_STORE_OK?"MXB RESTORED":mps_restore_dirty?"RESTORE FAILED / FACTORY":"RESTORE REFUSED / NO WRITE";
}
static void matrix_usb_service(void)
{
    unsigned action=matrix_usb_requested,kind=matrix_usb_kind;
    if((action!=1u && action!=2u) || kind>=MXU_COUNT)return;
    matrix_usb_requested=0;
    if(bootguard.failed || (fm1_boot.p3_rst&4u) || !mps_read_proven() ||
       usb.uboot_req || (usb.config && !usb.suspended)) {
        ui_message("DISCONNECT USB DEVICE / STORAGE LOCKED");return;
    }
    /* Follow the tested SAVE ALL pause path. IRQs resume for input/LCD
     * during the modal; audio never restarts until host has been exited. */
    uint32_t irq=motion_guard();fm1_audio_stop();lcd_sync();
#if FELUCCA_DUAL_CORE
    int parked=fm1_mc_storage_park();
#else
    int parked=1;
#endif
    if(!parked) {
#if FELUCCA_DUAL_CORE
        (void)fm1_mc_storage_resume();
#endif
        fm1_audio_resume();motion_unguard(irq);ui_message("CORE PAUSE FAILED");return;
    }
    seq_stop();transport_req=0;panic_all_now();
    for(unsigned k=0;k<NTRK;++k){memset(trk[k].v,0,sizeof trk[k].v);trk[k].xf_on=0;}
    mb_start_phase=1;
    usb_replug();usb.detached=1;usb.replug=0;usb.config=0;
    mo_r=mo_w;usb.sx_on=usb.rx_pend=0;
#if FELUCCA_UAC
    uac_stream(0);
#ifdef UAC_UIN
    uin_stream(0);
#endif
#endif
    motion_unguard(irq);
    usb_ui_header("USB STORAGE","POWERED USB OTG");
    usb_ui_card(78,"CONNECT POWERED STICK",1);
    usb_ui_footer("OCT- CANCEL","OCT+ CONNECT");
    const char *msg="CANCELLED";
    if(mxusb_yes()) {
        if(us_mount())msg=us_err;
        else {
            sqfat_t fat={.blocks=us_blocks,.sec=us_sec,.read=mxusb_disk_read,
                         .write=mxusb_disk_write,.flush=mxusb_disk_flush};
            msg=sf_mount(&fat)?"FAT32 REQUIRED":mxusb_browse(&fat,action,kind);
        }
    }
    fm1_usb_host_off();
    usb_ui_header("USB STORAGE","EXIT HOST MODE");
    usb_ui_card(60,msg,1);usb_ui_card(118,"YOU MAY UNPLUG ADAPTER",0);
    usb_ui_footer("OCT- CONTINUE","OCT+ CONTINUE");
    (void)mxusb_yes(); /* either button continues; unplugging is optional after host-off */
    irq=motion_guard();
    usb.detached=0;usb.replug=1;
#if FELUCCA_UART
    fm1_uart1_midi_stop();memset(&um,0,sizeof um);uart_midi_init();
#endif
    mi_r=mi_w;midi_in_overflow=0;kb_prev=fm1_in.notes;
    memset(kb_note,KB_SILENT,sizeof kb_note);memset(kb_on,0,sizeof kb_on);memset(kb_sn,0,sizeof kb_sn);
    mo_r=mo_w;mb_start_phase=0;
    memset(abuf,0,sizeof abuf);fm1_audio_ack_aux(fm1_audio_pending());fm1_audio_ack_half();
#if FELUCCA_DUAL_CORE
    int resumed=fm1_mc_storage_resume();
#else
    int resumed=1;
#endif
    fm1_audio_resume();motion_unguard(irq);
    usb_serial_apply();
    (void)fm1_input_edges(0);(void)fm1_input_note_edges();enc_drop();
    lcd_fill(0,0,240,240,T_BG);ui.force=1;
    ui_message(resumed?msg:"CORE RESUME DELAY");
}
