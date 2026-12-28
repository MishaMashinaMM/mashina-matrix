#!/usr/bin/env python3
"""Test the offline candidate-layout proof without real SDK or JieLi compiler."""
import sys
import struct
import unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools"))
import fm1pkg_make as pkg
import matrix_layout as layout

class LayoutTest(unittest.TestCase):
    def setUp(self):
        self.image=b"\x04\x81\x80\x00"*64
        with patch.object(pkg,"sdk_file",side_effect=lambda name: {
                "uboot.boot":b"BOOT"*32,"cfg_tool.bin":b"TOOL"*16,
                "cfg/eq_cfg_hw.bin":b"EQ"*24}[name]):
            self.flash=pkg.flash_image(self.image,pkg.KEY)
    def mutate_entry(self,index,changed):
        flash=bytearray(self.flash)
        area=bytearray(flash[0x4000:])
        pkg.sfc(area,0,len(area),0,pkg.KEY)
        start=index*32
        area[start:start+32]=changed
        _,end=struct.unpack_from("<II",area,4)
        # Re-seal app ancestor so failure is semantic, not merely CRC.
        struct.pack_into("<H",area,2,pkg.crc16(area[32:end]))
        struct.pack_into("<H",area,0,pkg.crc16(area[2:32]))
        pkg.sfc(area,0,len(area),0,pkg.KEY)
        flash[0x4000:]=area
        return bytes(flash)
    def test_package(self):
        vm,n,end=layout.directory(self.flash,self.image,pkg.KEY)
        self.assertEqual((vm,n),(0x93000,0x56000))
        self.assertLess(end,vm)
        for bad in (self.flash[:-1],self.flash+b"\xff"):
            with self.assertRaises(ValueError):
                layout.directory(bad,self.image,pkg.KEY)
        with self.assertRaises(ValueError):
            layout.directory(self.flash,b"wrong",pkg.KEY)
        with self.assertRaises(ValueError):
            layout.directory(self.flash,self.image,0)
        with self.assertRaises(ValueError):
            layout.directory(self.flash,self.image,pkg.KEY,expected_tag=layout.probe_tag())
    def test_semantic_layout(self):
        for index,row in (
            (3,pkg.entry(0xffff,0x94000,0x55000,0x12,0x80,0,"VM")),
            (4,pkg.entry(0xffff,0,0x94000,0x92,0x82,0,"PRCT")),
            (5,pkg.entry(0xffff,0xe8000,0x1000,0x92,0x80,0,"BTIF")),
            (6,pkg.entry(0xffff,0xe9000,0x12000,0x92,0x81,1,"USR")),
        ):
            with self.assertRaises(ValueError):
                layout.directory(self.mutate_entry(index,row),self.image,pkg.KEY)
    def test_candidate_bounds(self):
        constants=layout.constants()
        for begin,end in ((0x93000,0xdf000),(0x97000,0xe1000),
                          (0x97100,0xdf000),(0x97000,0xe0000),
                          (0x97000,0x97000)):
            with patch.object(layout,"constants",return_value={**constants,"BEGIN":begin,"END":end}):
                with self.assertRaises(ValueError):
                    layout.directory(self.flash,self.image,pkg.KEY)
    def test_link_evidence(self):
        image=struct.pack("<5I",10220,16,1536,10280,8)
        syms=("02000120 l O .text 00000014 matrix_layout_wire\n"
              "01c09000 l O .bss 00002828 matrix_restore_workspace\n"
              "01c09000 g .bss 00000000 _bss_start\n"
              "01c19000 g .bss 00000000 _bss_end\n")
        self.assertEqual(layout.link_evidence(image,syms),(10220,16,1536,8,10280,0x7000))
        for bad in (syms.replace("01c19000 g","01c1f000 g"),syms.replace("00002828","00002800"),
                    syms.replace(".bss 00002828",".text 00002828")):
            with self.assertRaises(ValueError):
                layout.link_evidence(image,bad)

if __name__=="__main__":
    unittest.main()
