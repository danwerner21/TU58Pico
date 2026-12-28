# Makes a FAT16 SD card image from files:  py mkcard.py card.img file...
# Reads files back out of one:             py mkcard.py -x card.img NAME out
# SPDX-License-Identifier: GPL-3.0-or-later
import struct, sys, os
SECT, SPC, NFAT, ROOT, RES = 65536, 4, 64, 512, 1       # 32 MB, 2 KB clusters
DATA = RES + 2 * NFAT + ROOT // 16
def name83(n):
    b, _, e = os.path.basename(n).upper().rpartition('.')
    assert len(b) <= 8 and len(e) <= 3, n
    return (b.ljust(8) + e.ljust(3)).encode()
def make(img, files):
    d = bytearray(SECT * 512)
    d[0:62] = struct.pack('<3s8sHBHBHHBHHHIIBBBI11s8s', b'\xeb\x3c\x90', b'MSDOS5.0', 512, SPC, RES, 2,
        ROOT, 0, 0xF8, NFAT, 63, 255, 0, SECT, 0x80, 0, 0x29, 0x5458, b'TU58CARD   ', b'FAT16   ')
    d[510:512] = b'\x55\xaa'
    fat, cl = [0xFFF8, 0xFFFF], 2
    for i, f in enumerate(files):
        b = open(f, 'rb').read(); n = max(1, -(-len(b) // (SPC * 512)))
        o = (RES + 2 * NFAT) * 512 + 32 * i
        d[o:o + 32] = struct.pack('<11sB10sHHHI', name83(f), 0x20, b'', 0, 0x5D9B, cl, len(b))
        o = (DATA + (cl - 2) * SPC) * 512; d[o:o + len(b)] = b
        fat += list(range(cl + 1, cl + n)) + [0xFFFF]; cl += n
    t = struct.pack('<%dH' % len(fat), *fat)
    for k in range(2): o = (RES + k * NFAT) * 512; d[o:o + len(t)] = t
    open(img, 'wb').write(d)
def extract(img, name, out):
    d = open(img, 'rb').read(); r = (RES + 2 * NFAT) * 512
    for i in range(ROOT):
        e = d[r + 32 * i:][:32]
        if e[:11] == name83(name) and e[11] != 15:
            cl, n = struct.unpack('<HI', e[26:32]); b = b''
            while 2 <= cl < 0xFFF8:
                o = (DATA + (cl - 2) * SPC) * 512; b += d[o:o + SPC * 512]
                cl = struct.unpack_from('<H', d, RES * 512 + 2 * cl)[0]
            open(out, 'wb').write(b[:n]); return
    sys.exit('not found')
if sys.argv[1] == '-x': extract(*sys.argv[2:5])
else: make(sys.argv[1], sys.argv[2:])
