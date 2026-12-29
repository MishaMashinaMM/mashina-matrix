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
/* Portable eight-character names, default BACK; KNOB1 cursor, KNOB2 char.
 * Leading/internal spaces rejected; trailing spaces omitted. */
static int mxusb_name(char name[9])
{
    static const char chars[]=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    char cells[9]="BACK    ";unsigned cur=0;int redraw=1;
    mxusb_release();
    for(;;) {
        if(redraw) {
            usb_ui_header("SAVE BACKUP","KNOB 1: CURSOR  KNOB 2: CHAR");
            char display[17];
            for(unsigned i=0;i<8;++i){display[2*i]=cells[i]==' '?'_':cells[i];display[2*i+1]=' ';}
            display[16]=0;
            usb_ui_card(66,display,1);
            char mark[17];memset(mark,' ',16);mark[2*cur]='^';mark[16]=0;
            usb_ui_card(96,mark,0);
            usb_ui_card(134,"A-Z 0-9 - _",0);
            usb_ui_footer("OCT- CANCEL","OCT+ SAVE");
            redraw=0;
        }
        uint32_t k=mxusb_keys();
        int32_t d=panel_enc(EN_K1),e=panel_enc(EN_K2);
        if(d){cur=(unsigned)clamp((int32_t)cur+d,0,7);redraw=1;}
        if(e){unsigned i=0;while(chars[i] && chars[i]!=cells[cur])++i;
            cells[cur]=chars[clamp((int32_t)i+e,0,(int32_t)sizeof chars-2)];redraw=1;}
        if(k==MXUSB_DOWN){mxusb_release();return 0;}
        if(k==MXUSB_UP) {
            memcpy(name,cells,9);unsigned n=8;while(n && name[n-1]==' ')name[--n]=0;
            uint8_t shortname[11];mxusb_release();
            if(!sf_short_name(name,shortname))return 1;
            usb_ui_card(166,"INVALID NAME",1);
        }
    }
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
static const char *mxusb_browse(sqfat_t *fat)
{
    uint32_t folder=0,count=0;
    if(sf_scan_query(fat,fat->root,0,0,&count,&folder,"MATRIX",6,"MATRIX     ",".MXB") || !folder)
        return "CREATE MATRIX FOLDER";
    int action=0,old=-1;
    mxusb_release();
    for(;;) {
        usb_ui_actions(old,action);old=action;
        uint32_t k=mxusb_keys();int32_t d=panel_enc(EN_PRESET);
        if(d)action=clamp(action+d,0,1);
        if(k==MXUSB_DOWN){mxusb_release();return "CANCELLED";}
        if(k==MXUSB_UP){mxusb_release();break;}
    }
    if(action) {
        char name[9];
        if(!mxusb_name(name))return "CANCELLED";
        usb_ui_header("SAVE BACKUP","USB STORAGE");
        usb_ui_card(43,name,1);usb_ui_card(84,"REPLACE SAME USB NAME",0);
        usb_ui_card(136,"DO NOT UNPLUG",0);usb_ui_footer("OCT- CANCEL","OCT+ SAVE");
        if(!mxusb_yes())return "CANCELLED";
        usb_ui_busy("SAVING MXB",0);
        uint32_t irq=motion_guard();
        const char *msg=mxusb_export(fat,folder,name);
        motion_unguard(irq);return msg;
    }
    /* Catalog uses the otherwise idle restore workspace, not extra RAM.
     * Copy selected cluster/length/name before preflight and stage reuse. */
    mx_restore_workspace *w=&matrix_restore_workspace;
    sqfat_named_t *named=w->catalog;
    int rc=sf_scan_query(fat,folder,named,NELEM(w->catalog),&count,0,"MATRIX",6,"MATRIX     ",".MXB");
    if(rc||!count)return rc==-3?"TOO MANY BACKUPS":rc?"DIRECTORY ERROR":"NO MXB BACKUPS";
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
    usb_ui_busy("CHECKING MXB",entry.name);
    if(mxusb_open(&file,fat,&entry,MXL_END-MXL_BEGIN))return "INVALID USB FILE";
    mx_source src={mxusb_read,&file,entry.size};mxb_info confirmed;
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
    if(!matrix_usb_requested)return;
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
            msg=sf_mount(&fat)?"FAT32 REQUIRED":mxusb_browse(&fat);
        }
    }
    fm1_usb_host_off();
    usb_ui_header("USB STORAGE","EXIT HOST MODE");
    usb_ui_card(60,msg,1);usb_ui_card(118,"UNPLUG USB ADAPTER",0);
    usb_ui_footer("OCT- CONTINUE","OCT+ CONTINUE");
    (void)mxusb_yes(); /* either button acknowledges physical unplug */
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
