#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Audit the proposed MATRIX NOR region against actual linked/packed bytes.
Never authorizes a physical write or changes the preview's install sectors.
"""
import re
import struct
from pathlib import Path
import fm1pkg_make as pkg

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "firmware/src/matrix/matrix_layout.h"

def constants():
    names = ("CAPACITY", "SECTOR", "PAGE", "VM_BEGIN", "VM_END", "BEGIN", "END",
             "OLD_JEDEC", "NEW_JEDEC", "META_BYTES")
    src = HEADER.read_text()
    return {name: int(re.search(r"^#define MXL_"+name+r"\s+(0x[0-9A-Fa-f]+)u$",src,re.M)[1],16)
            for name in names}

def require(condition, message):
    if not condition:
        raise ValueError("MATRIX layout: " + message)

def entry(data, at):
    row = data[at:at+32]
    require(len(row)==32, "truncated directory row")
    crc,dcrc,off,size,flags,_,index,name = struct.unpack("<HHIIBBH16s",row)
    require(pkg.crc16(row[2:])==crc,"directory row CRC")
    return name.split(b"\0",1)[0],off,size,flags,dcrc,index

def probe_tag():
    src=(ROOT/"firmware/src/matrix/matrix_probe.h").read_text()
    tag=re.search(r'^#define MXQ_TAG "([^"]+)"$',src,re.M)[1].encode("ascii")
    require(len(tag)<32,"probe tag length")
    return tag.ljust(32,b"\0")

def directory(flash, image, key, expected_tag=None):
    c=constants()
    # Decode the actual package, not merely the Python source literals.
    require(len(flash)==c["VM_BEGIN"],"app-only package length changed")
    top=bytearray(flash[:160])
    for off in range(0,160,32):
        pkg.enc(top,off,32)
    require(pkg.crc16(top[2:32])==int.from_bytes(top[:2],"little"),"top header CRC")
    spl,isd,appdir,mac = (entry(top,o) for o in range(32,160,32))
    require(spl[:4]==(b"uboot.boot",0xA0,spl[2],0) and spl[2]>0 and
            isd[0]==b"isd_config.ini" and isd[1]==spl[1]+spl[2] and isd[1]+isd[2]<=0x4000 and
            isd[2]>=34 and isd[3]==2 and appdir[:4]==(b"app_dir_head",0x4000,0xFFFFFFFF,0x81) and
            mac[:4]==(b"key_mac",0xFF000,0x1000,0x12),"unexpected boot/key directory")
    require(pkg.crc16(flash[spl[1]:spl[1]+spl[2]])==spl[4] and
            pkg.crc16(flash[isd[1]:isd[1]+isd[2]])==isd[4],"boot/config CRC")
    blob=flash[isd[1]:isd[1]+34]
    require(pkg.crc16(blob[:32])==int.from_bytes(blob[32:34],"little") and
            pkg.chipkey_decode(blob)==key,"config key mismatch")
    app=bytearray(flash[0x4000:])
    pkg.sfc(app,0,len(app),0,key)
    head=entry(app,0)
    require(head[0]==b"app_area_head" and head[1]==0x02000120 and head[3]==0x83 and
            0x120<=head[2]<=len(app)-64,"app header bounds")
    end=head[2]
    require(pkg.crc16(app[32:end])==head[4],"app area CRC")
    if expected_tag is not None:
        require(len(expected_tag)==32 and app[224:256]==expected_tag,"preview tag mismatch")
    binary,tool,vm,prct,btif,usr=(entry(app,o) for o in range(32,224,32))
    require(binary[:4]==(b"app.bin",0x120,pkg.APP_SLOT,0x82) and
            tool[0]==b"cfg_tool.bin" and tool[1]==binary[1]+binary[2] and
            tool[2]>0 and tool[1]+tool[2]==end and tool[3]==0x82,"app/cfg extent")
    require(len(image)<=binary[2] and app[binary[1]:binary[1]+len(image)]==image and
            all(b==255 for b in app[binary[1]+len(image):tool[1]]),"linked app bytes or padding")
    require(pkg.crc16(app[binary[1]:tool[1]])==binary[4] and
            pkg.crc16(app[tool[1]:end])==tool[4],"app/cfg CRC")
    require(vm[:4]==(b"VM",c["VM_BEGIN"],c["VM_END"]-c["VM_BEGIN"],0x12) and
            prct[:4]==(b"PRCT",0,c["VM_BEGIN"],0x92) and
            btif[:4]==(b"BTIF",c["VM_END"],c["SECTOR"],0x92) and
            usr[:4]==(b"USR",0xEA000,0x12000,0x92),"unexpected VM/protected/BTIF/USR layout")
    # The trailing nested SDK config directory must also fit before VM.
    cfg,eq=entry(app,end),entry(app,end+32)
    cfg_end=end+cfg[2]
    require(cfg[0]==b"cfg" and cfg[1]==0x20 and cfg[3]==0x83 and
            eq[0]==b"eq_cfg_hw.bin" and eq[1]==0x40 and eq[3]==0x82 and
            eq[2]>0 and cfg_end==end+64+eq[2] and cfg_end<=len(app),"nested cfg extent")
    require(pkg.crc16(app[end+32:cfg_end])==cfg[4] and
            pkg.crc16(app[end+64:cfg_end])==eq[4],"nested cfg CRC")
    require(all(b==255 for b in flash[0x4000+cfg_end:]),"unexpected trailing package bytes")
    require(c["CAPACITY"]==0x100000 and c["SECTOR"]==4096 and c["PAGE"]==256 and
            (c["OLD_JEDEC"],c["NEW_JEDEC"])==(0x856014,0xB36014),"chip geometry constants")
    # Conservative exclusions, independent of candidate address definitions.
    # First four VM sectors remain untouched; last 9+ sectors include the
    # inherited OTA staging, autosave area, stock VM backup, BTIF and USR.
    lo,hi=c["BEGIN"],c["END"]
    require(lo>=vm[1]+4*c["SECTOR"] and hi<=0xDF000 and lo<hi and
            lo%c["SECTOR"]==0 and hi-lo==72*c["SECTOR"] and c["META_BYTES"]==4*c["SECTOR"],"candidate intersects reserved space")
    require(0x4000+cfg_end<=vm[1] and hi<=vm[1]+vm[2] and hi<=mac[1],"candidate overlaps package")
    return vm[1],vm[2],0x4000+cfg_end

def symbol(syms,name,section):
    m=re.search(r"^([0-9a-fA-F]+)\s+.*?\s+"+re.escape(section)+r"\s+([0-9a-fA-F]+)\s+"+name+r"$",syms,re.M)
    require(m is not None,"missing linked symbol "+name)
    return tuple(int(x,16) for x in m.groups())

def link_evidence(image,syms):
    addr,size=symbol(syms,"matrix_layout_wire",".text")
    off=addr-0x02000120
    require(size==20 and off>=0 and off+size<=len(image),"wire manifest outside app")
    meta,header,per_node,workspace,slots=struct.unpack_from("<5I",image,off)
    waddr,wsize=symbol(syms,"matrix_restore_workspace",".bss")
    bss_end=re.search(r"^([0-9a-fA-F]+)\s+.*\s_bss_end$",syms,re.M)
    bss_start=re.search(r"^([0-9a-fA-F]+)\s+.*\s_bss_start$",syms,re.M)
    require(bss_end is not None and bss_start is not None,"missing RAM bounds")
    ram_end=int(bss_end[1],16)
    require(waddr%4==0 and wsize==workspace and wsize>=meta and
            int(bss_start[1],16)>=0x01C08000 and int(bss_start[1],16)<=waddr and
            waddr+wsize<=ram_end<=0x01C20000,"staging workspace not in bounded BSS")
    require((meta,header,per_node,slots)==(10220,16,1536,8),"unexpected codec wire geometry")
    require(0x01C20000-ram_end>=8192,"remaining RAM headroom below 8 KiB")
    return meta,header,per_node,slots,workspace,0x01C20000-ram_end

def report(flash,image,syms,key,expected_tag=None):
    vm,size,cfg_end=directory(flash,image,key,expected_tag)
    meta,header,node,slots,workspace,spare=link_evidence(image,syms)
    c=constants()
    lo,hi=c["BEGIN"],c["END"]
    meta_region=c["META_BYTES"]
    banks=hi-lo-meta_region
    require(meta-4+c["PAGE"]<=meta_region,"metadata exceeds dedicated sectors")
    lines=[
        "MATRIX 4C6 SINGLE-COPY CANDIDATE LAYOUT AUDIT — NO PHYSICAL WRITE AUTHORIZATION",
        f"Decoded app+SDK cfg end {cfg_end:#07x}; VM [{vm:#07x},{vm+size:#07x})",
        "Both known 1 MiB chip geometries; installer write-set checks remain separate.",
        f"Candidate [{lo:#07x},{hi:#07x}) = {hi-lo} B ({(hi-lo)//4096} sectors)",
        f"Metadata [{lo:#07x},{lo+meta_region:#07x}) = {meta_region} B; full MXB metadata+CRC {meta} B",
        f"Single bank pool [{lo+meta_region:#07x},{hi:#07x}) = {banks} B; no redundant generation",
        f"Actual linked restore workspace {workspace} B; remaining .data/.bss headroom {spare} B",
        "Bank counts below assume distinct equal-size banks and ALL metadata slots filled:",
    ]
    for n in (2,3,4,5,6,7,8):
        bank=header+n*n*node
        allocated=(bank+c["SECTOR"]-1)//c["SECTOR"]*c["SECTOR"]
        lines.append(f"  {n}x{n}: {bank} B file, {allocated} B extent, up to {min(slots,banks//allocated)} of {slots} slots")
    lines+=["No physical validation, no NOR mutation, no automatic erase/format, no storage-enabled FWSC.",
            "Recovery staging and all other excluded sectors remain untouched by candidate operations."]
    return "\n".join(lines)+"\n"
