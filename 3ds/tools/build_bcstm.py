#!/usr/bin/env python3
"""Converts an audio file (anything ffmpeg reads) into a looping stereo DSP-ADPCM .bcstm for 3DS HOME-menu theme music.

usage: python3 3ds/tools/build_bcstm.py in.mp3 out.bcstm [--rate 22050] [--max-bytes 3300000]
Needs ffmpeg and a C compiler (builds 3ds/tools/dspadpcm.c on the fly). Loops the whole track (loop start 0 -> end).
Theme BGM limits: <= 3 minutes and <= 0x337F00 bytes. The sample rate is lowered automatically if the file would be too big.
"""
import os, struct, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__))
BLK = 0x3800                       # samples per 0x2000-byte block (14 samples per 8-byte frame)

def convert(src, dst, rate=22050, max_bytes=3300000):
    tmp = tempfile.mkdtemp(); enc = os.path.join(tmp, "dspadpcm")
    subprocess.check_call(["cc", "-O2", "-o", enc, os.path.join(here, "dspadpcm.c")])
    while True:
        chans = []
        for c in (0, 1):
            raw = os.path.join(tmp, f"c{c}.s16")
            subprocess.check_call(["ffmpeg", "-v", "error", "-y", "-i", src, "-ar", str(rate), "-af", f"pan=mono|c0=c{c}", "-f", "s16le", raw])
            subprocess.check_call([enc, raw, raw + ".adpcm", raw + ".hist"], stdout=subprocess.DEVNULL)
            chans.append((open(raw + ".adpcm", "rb").read(), open(raw + ".hist", "rb").read(), os.path.getsize(raw) // 2))
        N = min(c[2] for c in chans); est = ((N + 13) // 14) * 8 * 2
        if est <= max_bytes or rate <= 11025: break
        rate = int(rate * 0.85)
    frames = (N + 13) // 14
    nblocks = (N + BLK - 1) // BLK; last_n = N - (nblocks - 1) * BLK
    last_size = ((last_n + 13) // 14) * 8; last_pad = (last_size + 0x1F) & ~0x1F
    adp = [c[0][:frames * 8] for c in chans]
    # DATA: blocks, channels interleaved per block
    data = bytearray()
    for b in range(nblocks):
        for c in (0, 1):
            seg = adp[c][b * 0x2000:(b + 1) * 0x2000]
            if b == nblocks - 1: seg = seg + b"\0" * (last_pad - len(seg))
            data += seg
    data_blk = b"DATA" + struct.pack("<I", 0x20 + len(data)) + b"\0" * 0x18 + bytes(data)
    data_blk += b"\0" * (-len(data_blk) % 0x20); data_blk = data_blk[:4] + struct.pack("<I", len(data_blk)) + data_blk[8:]
    # SEEK
    seek = bytearray()
    for b in range(nblocks):
        for c in (0, 1): seek += chans[c][1][b * 4:(b + 1) * 4]
    seek_blk = b"SEEK" + struct.pack("<I", 0) + bytes(seek); seek_blk += b"\0" * (-len(seek_blk) % 0x20)
    seek_blk = seek_blk[:4] + struct.pack("<I", len(seek_blk)) + seek_blk[4 + 4:]
    # INFO
    C = [(0,0),(2048,0),(2867,-1434),(3072,-1229),(3686,-1741),(1024,0),(2458,-819),(3277,-1024)]
    coefs = b"".join(struct.pack("<hh", *p) for p in C)
    def adpcm_info(c):
        ps = adp[c][0]
        return coefs + struct.pack("<BBhh", ps, 0, 0, 0) + struct.pack("<BBhh", ps, 0, 0, 0) + b"\0\0"
    info = bytearray(0x100)
    def put(off, fmt, *v): struct.pack_into(fmt, info, off, *v)
    info[0:4] = b"INFO"; put(4, "<I", 0x100)
    put(0x08, "<HHI", 0x4100, 0, 0x18); put(0x10, "<HHI", 0x0101, 0, 0x50); put(0x18, "<HHI", 0x0101, 0, 0x5C)
    put(0x20, "<BBBB", 2, 1, 2, 0); put(0x24, "<IIIIIIIIII", rate, 0, N, nblocks, 0x2000, BLK, last_size, last_n, last_pad, len(seek))
    put(0x4C, "<I", BLK); put(0x50, "<HHI", 0x1F00, 0, 0x18)
    put(0x58, "<I", 1); put(0x5C, "<HHI", 0x4101, 0, 0x20)                    # track table @0x58
    put(0x64, "<I", 2); put(0x68, "<HHI", 0x4102, 0, 0x28); put(0x70, "<HHI", 0x4102, 0, 0x30)   # channel table @0x64
    put(0x78, "<BBH", 0x7F, 0x40, 0); put(0x7C, "<HHI", 0x0100, 0, 0x0C)       # track info @0x78
    put(0x84, "<I", 2); info[0x88] = 0; info[0x89] = 1
    put(0x8C, "<HHI", 0x0300, 0, 0x10); put(0x94, "<HHI", 0x0300, 0, 0x36)    # channel infos
    info[0x9C:0x9C + 0x2E] = adpcm_info(0); info[0xCA:0xCA + 0x2E] = adpcm_info(1)
    hdr = bytearray(0x40); hdr[0:4] = b"CSTM"
    total = 0x40 + len(info) + len(seek_blk) + len(data_blk)
    struct.pack_into("<HHIIHH", hdr, 4, 0xFEFF, 0x40, 0x02000000, total, 3, 0)
    struct.pack_into("<HHII", hdr, 0x14, 0x4000, 0, 0x40, len(info))
    struct.pack_into("<HHII", hdr, 0x20, 0x4001, 0, 0x40 + len(info), len(seek_blk))
    struct.pack_into("<HHII", hdr, 0x2C, 0x4002, 0, 0x40 + len(info) + len(seek_blk), len(data_blk))
    open(dst, "wb").write(bytes(hdr) + bytes(info) + seek_blk + data_blk)
    print(f"wrote {dst}: {N} samples/channel at {rate} Hz ({N / rate:.1f}s), {total} bytes")
    return total

if __name__ == "__main__":
    a = [x for x in sys.argv[1:] if not x.startswith("--")]
    rate = int(sys.argv[sys.argv.index("--rate") + 1]) if "--rate" in sys.argv else 22050
    mx = int(sys.argv[sys.argv.index("--max-bytes") + 1]) if "--max-bytes" in sys.argv else 3300000
    a = [x for x in a if x not in (str(rate), str(mx))]
    convert(a[0], a[1], rate, mx)
