#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Private, persistent MATRIX preview; MASHINA LOADER installation only.

No OTA entry or new flash partition. Explicit confirmed resumable saves only. A
real target link, verified SDK, valid loader, and exact whole-flash
installation simulation are required before an artifact is written.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import build
import fm1pkg_make as pkg
import matrix_link
import matrix_layout

LOADER_REF = "a62e64c89900ccaf4d232723caae16bb0857c374"
PRODUCT = "FM-1_950"
VERSION = "v0.8-storage"
FILENAME = "MASHINA-MATRIX-v0.8-storage.fwsc"
APP_FIRST, APP_END, CAPACITY = 0x4000, 0x93000, 0x100000

def audit_install(loader, package, flash_image, work):
    """Run the actual MASHINA LOADER portable planner/writer on this package.
    Its test harness verifies the backup, seals writes and readbacks, models
    NOR erases/programs, writes the header sector last, and verifies all
    256 sectors. We independently compare the entire resulting flash."""
    loader = loader.resolve()
    actual = subprocess.check_output(["git", "-C", loader, "rev-parse", "HEAD"], text=True).strip()
    if actual != LOADER_REF:
        raise SystemExit("MASHINA LOADER audit checkout does not match the pinned revision")
    if len(flash_image) != APP_END:
        raise SystemExit("Preview must use the existing app-only package range")
    subprocess.run(["make", "-C", loader, "build/standard-test"], check=True)
    gate = work / "chip-gate"
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-DML_STANDARD_INSTALL=1", "-I"+str(loader/"src/flash"),
                    "-I"+str(loader/"src/firmware"), build.SRC/"tests/matrix/preview_chip_gate.c",
                    "-o", gate], check=True)
    subprocess.run([gate], check=True)
    # The independent upstream Python fixture constructs a valid single-bank
    # device header/config key. Add distinct sentinel data outside the app
    # to expose any stray erase (bootloader, user store, recovery, key/MAC).
    sys.path.insert(0, str(loader/"tests"))
    import test_standard
    audit = loader/"build/standard-test"
    report = []
    for chip, tag, seed in (("856014", b"MASHINA-FM1-LIB96-MPS2-ABI-0001", 0x35),
                            ("B36014", b"UNRELATED-FIRMWARE", 0xC2)):
        initial = test_standard.raw_flash(APP_END, tag)
        device = bytearray(((i^(i>>8)^seed)&255) for i in range(CAPACITY))
        device[:len(initial)] = initial
        before, after = work/"before.bin", work/"after.bin"
        before.write_bytes(device)
        if after.exists():
            after.unlink()
        result = subprocess.run([audit, package, before, after, "ok"], check=True,
                                capture_output=True, text=True)
        print(result.stdout, end="")
        expected = bytearray(device)
        expected[APP_FIRST:APP_END] = flash_image[APP_FIRST:APP_END]
        if ("PLAN OK 143 0 " not in result.stdout
            or "INSTALL OK verified 256 reset 0 " not in result.stdout
            or after.read_bytes() != expected):
            raise SystemExit(f"Unexpected {chip} installation write set")
        report.append(f"{chip}: 143 app sectors, no resource/reset sectors; all 256 verified; outside app unchanged (simulation)")
    # These failure modes must leave no output flash and no erase.
    for mode, reason in (("wrong-backup","BACKUP DOES NOT MATCH DEVICE"),
                         ("changed-source","FWSC SECTOR READ OR CRC ERROR")):
        if after.exists():
            after.unlink()
        r = subprocess.run([audit, package, before, after, mode], capture_output=True, text=True)
        if r.returncode == 0 or reason not in r.stdout or after.exists():
            raise SystemExit("Installer did not reject "+mode)
        report.append(mode+": rejected before erase")
    print("\n".join(report))
    return report

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--one-fm1-persist-preview", action="store_true", required=True)
    ap.add_argument("--loader-audit", type=Path, required=True)
    args=ap.parse_args()
    # Remove old preview output first; a failed build can never leave a
    # stale package for upload. The inherited packager remains blocked.
    dest=build.OUT/"matrix-preview"
    if dest.exists():
        shutil.rmtree(dest)
    (build.OUT/"matrix-layout-report.txt").unlink(missing_ok=True)
    img=matrix_link.link_checked(PRODUCT, VERSION, probe=True, persist=True)
    for rel, sha in build.SDK_SHA256.items():
        if hashlib.sha256(pkg.sdk_file(rel)).hexdigest()!=sha:
            raise SystemExit("SDK integrity mismatch: "+rel)
    ota=build.build_loader()
    # Private probe tag identifies THIS app-only package, not storage ownership.
    tag=matrix_layout.probe_tag()
    flash=pkg.flash_image(img, pkg.KEY, layout_tag=tag)
    # Decode the exact packaged bytes, including real SDK config, and verify
    # the proposed layout. This does not activate that layout in the preview.
    layout=matrix_layout.report(flash,img,(build.OUT/"felucca.symbols.txt").read_text(),pkg.KEY,expected_tag=tag)
    (build.OUT/"matrix-layout-report.txt").write_text(layout)
    print(layout)
    raw=pkg.ufw(flash, ota, PRODUCT)
    with tempfile.TemporaryDirectory(prefix="matrix-package-audit-", dir=build.OUT) as tmp:
        work=Path(tmp)
        candidate=work/"candidate.fwsc"
        candidate.write_bytes(raw)
        report=audit_install(args.loader_audit, candidate, flash, work)
    # Only after all checks have passed is this candidate promoted to a
    # downloadable preview artifact. No published release or updater.
    dest.mkdir()
    (dest/FILENAME).write_bytes(raw)
    (dest/"SHA256SUMS").write_text(f"{hashlib.sha256(raw).hexdigest()}  {FILENAME}\n")
    (dest/"INSTALL-AUDIT.txt").write_text(
        "MATRIX persistent preview — installer writes app only; explicit confirmed save writes candidate storage\n"
        +f"Target app: {len(img)} bytes; package: {len(raw)} bytes\n"
        +f"Installer reference: MASHINA LOADER {LOADER_REF}\n"
        +"\n".join(report)+"\n")
    shutil.copy(build.OUT/"matrix-link-report.txt",dest/"TARGET-LINK.txt")
    shutil.copy(build.OUT/"matrix-layout-report.txt",dest/"CANDIDATE-LAYOUT.txt")
    (dest/"READ-ME-FIRST.txt").write_text(
        "Experimental MASHINA MATRIX complete USB archive preview for ONE FM1.\n"
        "Use the latest MASHINA LOADER on previously tested old-chip FM1 hardware.\n"
        "Do not use the usual M-UPGRADE or web installer for this preview.\n"
        "Export your existing performance data, ensure a recovery firmware is available,\n"
        "and use MASHINA LOADER's same-device backup/dry-run/verification workflow.\n"
        "Cancel if the loader reports incompatibility or fails BACKUP MATCH OK.\n"
        "Normal boot mounts validated resident data, or factory banks if unavailable; no automatic writes.\n"
        "Old-chip only. Modify sounds/projects/motions; hold HOME+SAVE for two seconds, release all buttons, then hold PLAY two seconds. OCT- cancels.\n"
        "INIT + SAVE ALL is destructive to prior user data; subsequent SAVE ALL replaces metadata only. Back up existing performance data externally before testing.\n"
        "After SAVE ALL OK, play immediately and save again without restarting. Do not disconnect power during saving. Stop testing on SAVE ALL FAILED.\n"
        "After repeated in-session saves, power cycle once to verify persistence. In ABOUT verify RESIDENT DATA LOADED and the latest edits. USB MXB backup: SAVE > USB STORAGE (SELECT, page 6/7), K1 BACKUP; K3 LOAD, K4 SAVE, OCT+ confirm; regular musical-key NAME popup; powered OTG, FAT32, MATRIX folder.\n"
        "K1 SOUND MXS, SET MXC, PROJECT MXP, MATRIX MXT, MOTION MXM; K2 contextual selection, ALGORITHM track for SOUND/MOTION; K3 LOAD / K4 SAVE, OCT+; individual imports retain unrelated banks and commit without reboot. Back up first. After host mode exits, you may leave the adapter plugged in.\n"
        "Local SAVE ALL and USB MXB export/restore passed on old-chip hardware. Test all six file types on SAVE > USB STORAGE and protected unused-bank removal on SAVE > BANK STORAGE (7/7) using docs/MATRIX-USB-BACKUP.md.\n")
    shutil.copytree(build.SRC/"LICENSES",dest/"LICENSES")
    for n in ("LICENSE","LICENSING.md"):
        shutil.copy(build.SRC/n,dest/n)
    ox=build.SRC/"assets/fonts/OFL-Oxanium.txt"
    if ox.exists():
        shutil.copy(ox,dest/"LICENSES"/ox.name)
    print("Verified private preview package:",dest/FILENAME)

if __name__ == "__main__":
    main()
