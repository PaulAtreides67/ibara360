#!/usr/bin/env python3
"""test 167: make gen/ibarablk/noname.pcm from the remix "Weapon Select".

Usage: python tools/noname/mknoname.py <mp3> <out>

Decodes with ffmpeg to 44.1 kHz stereo s16le, mono = (L+R)/2 rounded,
keeps samples [26877 - 256, 26877 + 2117014), writes them as raw signed
16-bit BIG-endian to <out>. Prints sample count (must be 2117270), byte
size and md5. Fails loudly if ffmpeg is missing or the decoded length is
shorter than needed.
"""
import hashlib
import shutil
import struct
import subprocess
import sys

START = 26877 - 256
COUNT = 2117014 + 256  # 2117270
END = START + COUNT
RATE = 44100


def die(msg):
    print("mknoname: " + msg, file=sys.stderr)
    sys.exit(1)


def main():
    if len(sys.argv) != 3:
        die("usage: mknoname.py <mp3> <out>")
    mp3, out = sys.argv[1], sys.argv[2]
    if not shutil.which("ffmpeg"):
        die("ffmpeg not found in PATH")
    cmd = [
        "ffmpeg", "-v", "error", "-i", mp3,
        "-f", "s16le", "-acodec", "pcm_s16le",
        "-ac", "2", "-ar", str(RATE), "-",
    ]
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if p.returncode != 0:
        die("ffmpeg failed: " + p.stderr.decode("utf-8", "replace").strip())
    pcm = p.stdout
    if len(pcm) % 4 != 0:
        die("decoded size %d is not stereo s16le" % len(pcm))
    samples = len(pcm) // 4
    if samples < END:
        die("decoded length %d samples < needed %d" % (samples, END))
    # mono = (L+R)/2 rounded, keep [START, END)
    out_be = bytearray(COUNT * 2)
    off = 0
    for i in range(START, END):
        j = i * 4
        l = struct.unpack_from("<h", pcm, j)[0]
        r = struct.unpack_from("<h", pcm, j + 2)[0]
        s = l + r
        m = (s + (1 if s >= 0 else -1)) // 2
        if m > 32767:
            m = 32767
        elif m < -32768:
            m = -32768
        struct.pack_into(">h", out_be, off, m)
        off += 2
    with open(out, "wb") as f:
        f.write(out_be)
    md5 = hashlib.md5(out_be).hexdigest()
    print("samples %d" % COUNT)
    print("bytes %d" % len(out_be))
    print("md5 %s" % md5)
    if COUNT != 2117270:
        die("sample count %d != 2117270" % COUNT)


if __name__ == "__main__":
    main()
