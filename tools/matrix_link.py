#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Real JieLi application link and audit only. Never builds an OTA loader or FWSC."""
import os
import re
import subprocess
import sys
import build
import matrix_layout
from matrix_generate import generate

# Do not invoke the inherited packager's main(), even on a successful link.
def link_checked(product="MATRIX-DEV", version="v0.1-link", probe=False, write_probe=False, persist=False):
    # A link report must always represent the same safe preview configuration.
    # Refuse overrides rather than quietly masking a requested unsafe mode.
    for key in (
        "FELUCCA_FLASH", "FELUCCA_OTA", "FELUCCA_OTA_DRYRUN", "FELUCCA_OTA_RAMONLY",
        "FELUCCA_FLASH_DIAG", "FELUCCA_LIB32", "FELUCCA_LIB32_WRITE", "FELUCCA_LIB96",
        "FELUCCA_PROJECT_REFS", "FELUCCA_PROJECT_REFS_WRITE", "FELUCCA_PROJECT_REFS_FORMAT",
        "FELUCCA_CLEAN_INSTALL_LAYOUT", "FELUCCA_INITIALIZED_UPDATE", "FELUCCA_PUBLIC_LAYOUT",
        "MASHINA_BLE_EXPERIMENT", "MASHINA_FLAT_PROJECTS", "MASHINA_USB_BACKUP",
        "MASHINA_CLEAN_PREVIEW",
    ):
        if os.environ.get(key, "0") != "0":
            raise SystemExit(f"Unsafe option for MATRIX link-only preview: {key}")
        os.environ[key] = "0"
    if os.environ.get("MASHINA_MATRIX_READ_PROBE","0")!="0":
        raise SystemExit("Probe must be selected by the gated preview builder")
    if os.environ.get("MASHINA_MATRIX_WRITE_PROBE","0")!="0" or (write_probe and not probe):
        raise SystemExit("Write probe must be selected by the gated preview builder")
    if os.environ.get("MASHINA_MATRIX_PERSIST_PREVIEW","0")!="0" or (persist and (not probe or write_probe)):
        raise SystemExit("Persistent preview must be selected by the gated builder")
    os.environ["MASHINA_MATRIX_PERSIST_PREVIEW"]="1" if persist else "0"
    os.environ["MASHINA_MATRIX_READ_PROBE"]="1" if probe else "0"
    os.environ["MASHINA_MATRIX_WRITE_PROBE"]="1" if write_probe else "0"
    os.environ["FELUCCA_NO_SEQUENCER"] = "1"
    build.PRODUCT = product
    build.VERSION = version
    build.OUT.mkdir(parents=True, exist_ok=True)
    build.GEN.mkdir(parents=True, exist_ok=True)
    # No compiler/SDK download from this script. The workflow prepares the
    # official toolchain and records the actual compiler version.
    build.toolchain()
    print(build.tc("cc", "--version"))
    subprocess.run([sys.executable, build.SRC / "tools" / "matrix_factory.py",
                    build.GEN / "matrix_factory.h"], check=True)
    build.generate(matrix_link=True)
    img, syms, dis, rt = build.build_app(matrix_link=True)
    errors, notes = build.check(img, syms, dis, rt)
    errors.extend(build.mmio_check())
    for name in ("fl_erase4k_ram", "fl_prog_ram", "ota_commit", "ota_boot_cleanup"):
        if re.search(r"\s"+name+r"(?:\.[\w.]+)?$", syms, re.M):
            errors.append("Unexpected runtime flash/update symbol: "+name)
    # Only declared probe RAM roots may exist. No legacy
    # NOR read/write HAL or OTA symbols are allowed. build.check separately
    # rejects ANY call instruction in .ram_text.
    for name in ("fl_jedec_ram","fl_read_ram","fl_status_ram","fl_write","fl_erase4k"):
        if re.search(r"\s"+name+r"(?:\.[\w.]+)?$",syms,re.M):
            errors.append("Unexpected inherited flash symbol: "+name)
    for name in ("mpr_jedec_ram","mpr_read_ram","mpr_plain_ram"):
        found=re.search(r"^[0-9a-fA-F]+\s+.*?\s+\.ram_text\s+[0-9a-fA-F]+\s+"+name+r"$",syms,re.M)
        if bool(found)!=probe:errors.append("Read-only RAM probe symbol mismatch: "+name)
    found=re.search(r"^[0-9a-fA-F]+\s+.*?\s+\.ram_text\s+[0-9a-fA-F]+\s+mpw_mutate_ram$",syms,re.M)
    if bool(found)!=write_probe:errors.append("Single-sector write RAM root mismatch")
    found=re.search(r"^[0-9a-fA-F]+\s+.*?\s+\.ram_text\s+[0-9a-fA-F]+\s+mps_mutate_ram$",syms,re.M)
    if bool(found)!=persist:errors.append("Persistent preview RAM root mismatch")
    if persist:
        for sym,sect in (("fm1_c1_main", ".c1_text"),("fm1_mc_box", ".bss"),
                         ("us_ep0", ".bss"),("us_txb", ".bss"),("us_rxb", ".bss"),("us_sec", ".bss")):
            if not re.search(r"^[0-9a-fA-F]+\s+.*?\s+"+re.escape(sect)+r"\s+[0-9a-fA-F]+\s+"+sym+r"$",syms,re.M):
                errors.append("Storage park / USB DMA RAM placement mismatch: "+sym)
    # Verify the three compiled MTR1 byte arrays are exactly the generated
    # banks, located inside the application image rather than writable RAM.
    for bank in ("additive", "fm", "formant"):
        name = "matrix_factory_" + bank
        match = re.search(r"^([0-9a-fA-F]+)\s+.*?\s+\.text\s+([0-9a-fA-F]+)\s+"
                          + name + r"$", syms, re.M)
        expected = generate(bank, 2, 2)
        if not match:
            errors.append("Missing XIP factory bank: " + name)
            continue
        address, size = (int(v, 16) for v in match.groups())
        offset = address - build.APP_XIP
        if size != len(expected) or offset < 0 or offset + size > len(img) or img[offset:offset+size] != expected:
            errors.append("Linked bank bytes or bounds mismatch: " + name)
        else:
            notes.append(f"{name}: {size} validated XIP bytes at {address:#x}")
    try:
        _,_,_,_,workspace,spare=matrix_layout.link_evidence(img,syms)
        notes.append(f"Reserved MATRIX restore workspace {workspace} B; remaining RAM {spare} B")
    except ValueError as exc:
        errors.append(str(exc))
    report = ["MATRIX target link audit ONLY — NOT INSTALLABLE.",
              "No OTA loader or FWSC produced by this link step. Physical verification separate.",
              "Read-only storage probe linked: "+str(probe),
              "Private one-sector write test linked: "+str(write_probe),
              "Private persistent preview linked: "+str(persist),
              *("OK: " + n for n in notes), *("FAIL: " + e for e in errors)]
    (build.OUT / "matrix-link-report.txt").write_text("\n".join(report) + "\n")
    print("\n".join(report))
    if errors:
        raise SystemExit("MATRIX target link audit failed")
    return img

def main():
    if len(sys.argv) != 1:
        raise SystemExit("matrix_link.py takes no arguments and never packages firmware.")
    link_checked()
    return 0

if __name__ == "__main__":
    sys.exit(main())
