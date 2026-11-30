"""Host side of the binary telemetry protocol (see firmware/app/telemetry.h), plus a live serial monitor.

    pip install pyserial
    python tools/telemetry.py /dev/ttyUSB0          # or COM5 on Windows; type "mode bin" on the node first
Frame: AA 55 | len | type | payload | crc16-ccitt (over len..payload), little-endian.
"""
import struct
import sys

SYNC = b"\xAA\x55"
SAMPLE = struct.Struct("<HhHhBIH")   # seq, temp_centi, rh_centi, temp_avg_centi, alarm, uptime_ms, i2c_errors
ALARMS = {0: "NORMAL", 1: "HIGH", 2: "LOW"}


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


class Decoder:
    """Feed raw bytes; yields decoded sample dicts. Resynchronises on noise, rejects bad CRCs."""

    def __init__(self):
        self.buf = bytearray()
        self.crc_errors = 0

    def feed(self, data: bytes):
        self.buf += data
        while True:
            i = self.buf.find(SYNC)
            if i < 0:
                del self.buf[:-1]
                return
            del self.buf[:i]
            if len(self.buf) < 4:
                return
            length, ftype = self.buf[2], self.buf[3]
            total = 4 + length + 2
            if len(self.buf) < total:
                return
            frame = bytes(self.buf[:total])
            del self.buf[:total]
            if struct.unpack_from("<H", frame, 4 + length)[0] != crc16_ccitt(frame[2:4 + length]):
                self.crc_errors += 1
                continue
            if ftype == 0x01 and length == SAMPLE.size:
                seq, t, rh, avg, alarm, up, errs = SAMPLE.unpack_from(frame, 4)
                yield {"seq": seq, "temp_c": t / 100, "rh_pct": rh / 100, "temp_avg_c": avg / 100,
                       "alarm": ALARMS.get(alarm, alarm), "uptime_s": up / 1000, "sensor_errors": errs}


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    import serial  # pyserial

    dec = Decoder()
    with serial.Serial(sys.argv[1], 115200, timeout=0.2) as port:
        while True:
            for s in dec.feed(port.read(256)):
                print(f"#{s['seq']:5d} {s['uptime_s']:9.3f}s  T={s['temp_c']:6.2f}C  avg={s['temp_avg_c']:6.2f}C  "
                      f"RH={s['rh_pct']:6.2f}%  {s['alarm']:<6}  errors={s['sensor_errors']}")


if __name__ == "__main__":
    sys.exit(main())
