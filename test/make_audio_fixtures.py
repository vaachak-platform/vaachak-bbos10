#!/usr/bin/env python3
"""Small audiobook files for test/engine-extras.sh, built byte by byte so CI
needs no encoder: an MP3 with ID3v2.3 tags, CHAP chapters and a cover, a
constant-bit-rate MP3, an M4B with iTunes tags, Nero chapters and a cover, a
FLAC, and a WAV. The audio itself is silence or filler; only the containers
matter to vaachak_audio_probe."""
import struct
import sys
import wave

out = sys.argv[1]
JPEG = b"\xff\xd8\xff\xe0" + b"\x00" * 60 + b"\xff\xd9"


def syncsafe(n):
    return bytes([(n >> 21) & 0x7F, (n >> 14) & 0x7F, (n >> 7) & 0x7F, n & 0x7F])


def frame(fid, body):
    return fid.encode() + struct.pack(">I", len(body)) + b"\x00\x00" + body


def text(fid, value):
    return frame(fid, b"\x03" + value.encode("utf-8"))


def mp3_frames(count, bitrate_index=9):
    # MPEG-1 Layer III, 128 kbit/s (index 9), 44.1 kHz, no padding, stereo:
    # 417 bytes per frame, 1152 samples.
    header = bytes([0xFF, 0xFB, (bitrate_index << 4) | 0x00, 0x00])
    return (header + b"\x00" * 413) * count


def id3(frames):
    body = b"".join(frames)
    return b"ID3\x03\x00\x00" + syncsafe(len(body)) + body


def chap(element, start, end, title):
    sub = text("TIT2", title)
    return frame("CHAP", element.encode() + b"\x00" + struct.pack(">IIII", start, end, 0xFFFFFFFF, 0xFFFFFFFF) + sub)


# 383 frames of 417 bytes at 128 kbit/s: about 9.98 s by bit rate.
tags = id3([
    text("TIT2", "Tagged Book"),
    text("TPE1", "Ada Writer"),
    text("TALB", "Collected Tales"),
    chap("c1", 0, 4000, "Beginning"),
    chap("c2", 4000, 10000, "Ending"),
    frame("APIC", b"\x00image/jpeg\x00\x03\x00" + JPEG),
])
with open(f"{out}/tagged.mp3", "wb") as f:
    f.write(tags + mp3_frames(383))
with open(f"{out}/plain.mp3", "wb") as f:
    f.write(mp3_frames(383))


def box(kind, payload):
    return struct.pack(">I", 8 + len(payload)) + kind + payload


def ilst_item(kind, value, data_type=1):
    return box(kind, box(b"data", struct.pack(">II", data_type, 0) + value))


# 90.5 s at a 1000 Hz time scale, chapters at 0, 30 and 61.25 s (100 ns units).
mvhd = box(b"mvhd", b"\x00\x00\x00\x00" + struct.pack(">IIII", 0, 0, 1000, 90500) + b"\x00" * 80)
chapters = [(0, b"Part One"), (300000000, b"Part Two"), (612500000, b"Part Three")]
chpl = box(b"chpl", b"\x01\x00\x00\x00" + b"\x00\x00\x00\x00" + bytes([len(chapters)]) +
           b"".join(struct.pack(">Q", t) + bytes([len(n)]) + n for t, n in chapters))
ilst = box(b"ilst", ilst_item(b"\xa9nam", "Boxed Book".encode()) + ilst_item(b"\xa9ART", "Bo Author".encode()) +
           ilst_item(b"\xa9alb", "Boxed Series".encode()) + ilst_item(b"covr", JPEG, 13))
meta = box(b"meta", b"\x00\x00\x00\x00" + box(b"hdlr", b"\x00" * 24) + ilst)
moov = box(b"moov", mvhd + box(b"udta", chpl + meta))
with open(f"{out}/boxed.m4b", "wb") as f:
    f.write(box(b"ftyp", b"M4B \x00\x00\x00\x00M4B mp42isom") + moov + box(b"mdat", b"\x00" * 64))

# FLAC: STREAMINFO for 2,205,000 samples at 44.1 kHz (50 s), then comments.
streaminfo = bytearray(34)
rate, channels, bits, samples = 44100, 2, 16, 2205000
streaminfo[10] = (rate >> 12) & 0xFF
streaminfo[11] = (rate >> 4) & 0xFF
streaminfo[12] = ((rate & 0xF) << 4) | ((channels - 1) << 1) | ((bits - 1) >> 4)
streaminfo[13] = (((bits - 1) & 0xF) << 4) | ((samples >> 32) & 0xF)
streaminfo[14:18] = struct.pack(">I", samples & 0xFFFFFFFF)
comments = [b"TITLE=Flac Book", b"ARTIST=Fay Narrator"]
vc = struct.pack("<I", 6) + b"vendor" + struct.pack("<I", len(comments)) + b"".join(
    struct.pack("<I", len(c)) + c for c in comments)
with open(f"{out}/lossless.flac", "wb") as f:
    f.write(b"fLaC" + bytes([0]) + len(streaminfo).to_bytes(3, "big") + bytes(streaminfo) +
            bytes([0x84]) + len(vc).to_bytes(3, "big") + vc)

# WAV: 2.5 s of 8 kHz mono silence.
with wave.open(f"{out}/short.wav", "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(8000)
    w.writeframes(b"\x00\x00" * 20000)
