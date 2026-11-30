"""The Python decoder must understand frames produced by the C encoder (same bytes as tests/test_app.c)."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from telemetry import SAMPLE, Decoder, crc16_ccitt  # noqa: E402


def frame(seq=513, t=-1234, rh=4567, avg=-1200, alarm=2, up=123456789, errs=3) -> bytes:
    payload = SAMPLE.pack(seq, t, rh, avg, alarm, up, errs)
    body = bytes([len(payload), 0x01]) + payload
    return b"\xAA\x55" + body + struct.pack("<H", crc16_ccitt(body))


def test_crc_check_value():
    assert crc16_ccitt(b"123456789") == 0x29B1


def test_decode_with_noise_and_split_reads():
    d = Decoder()
    data = b"\x00\xAA\x13" + frame() + frame(seq=514)
    out = []
    for i in range(0, len(data), 5):        # arrives in small chunks like a real serial port
        out += list(d.feed(data[i:i + 5]))
    assert [s["seq"] for s in out] == [513, 514]
    assert out[0]["temp_c"] == -12.34 and out[0]["alarm"] == "LOW" and out[0]["uptime_s"] == 123456.789


def test_corrupted_frame_rejected():
    d = Decoder()
    bad = bytearray(frame())
    bad[8] ^= 1
    assert list(d.feed(bytes(bad) + frame(seq=7)))[0]["seq"] == 7
    assert d.crc_errors == 1
