"""Pulse Lab offline runner. Only file-backed and synthetic inputs."""
import argparse
import ctypes as c
import hashlib
import json
import math
import random
import sys
import wave
from fractions import Fraction
from pathlib import Path

U = c.c_uint32
I = c.c_int32
KINDS = ("midi", "button", "encoder", "adc")


class Rate(c.Structure):
    _fields_ = [("num", U), ("den", U), ("hz", U)]


class Event(c.Structure):
    _fields_ = [("tick", c.c_uint64), ("order", U), ("kind", I),
                ("id", c.c_uint16), ("value", I)]


class Screen(c.Structure):
    _fields_ = [("pixels", c.c_uint16 * 76800), ("buttons", c.c_uint16),
                ("rgb", U * 12)]


Monitor = c.CFUNCTYPE(None, c.POINTER(Event), c.c_uint64, c.POINTER(Screen))


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def integer(x, low=0, high=2**32-1):
    require(type(x) is int and low <= x <= high, "integer outside fixture limits")
    return x


def timeline(f):
    require(f["version"] == 1 and f["ports"] == ["offline"] and f["initial"] == "zero",
            "unsupported fixture version, ports or initial state")
    hz = integer(f["tick_hz"], 1)
    stop = integer(f["stop_tick"], 1, hz * 600)
    if f.get("internal_click") is True:
        require(f["clock"] is None, "internal mode requires clock null")
        rows = []
        for t, order, kind, port, val in f["controls"]:
            require(kind in KINDS, "unknown control")
            integer(port, 0, {"button":16, "encoder":3, "adc":0, "midi":0}[kind])
            rows.append((integer(t,0,stop), integer(order), kind, port, integer(val,-2**31,2**31-1)))
        return sorted(rows), []
    clock = f["clock"]
    a, b = (integer(v, 1, 1000) for v in clock["bpm"])
    n = integer(clock["intervals"], 1, 10000)
    jitter = integer(clock["jitter_ticks"])
    rng = random.Random(integer(f["seed"]))
    gap = clock["disconnect"]
    if gap:
        lo, hi = gap
        require(integer(lo, 1, n) < integer(hi, 1, n), "invalid disconnect")
    dropped = {integer(i, 0, n) for i in clock["drop"]}
    first, last = (Fraction(hz * 60, 24 * bpm) for bpm in (a, b))
    rows = [(0, 0, "midi", 0, 0xfa), (stop, 0, "midi", 0, 0xfc)]
    if "external" in f and f.get("clock_only"):
        rows = []
    faults = []
    tick = Fraction(0)
    previous = -1
    for i in range(n + 1):
        # Interpolate pulse period, retaining all fractional ticks until timestamping.
        t = round(tick) + (rng.randint(-jitter, jitter) if 0 < i < n else 0)
        require(previous < t < stop, "clock jitter reordered pulses or exceeded stop")
        previous = t
        if gap and i in gap:
            faults.append([t, "disconnect" if i == lo else "reconnect"])
        if gap and lo <= i < hi or i in dropped:
            faults.append([t, "offline" if gap and lo <= i < hi else "missing"])
        else:
            rows.append((t, 100000, "midi", 0, 0xf8))
        tick += first + (last-first)*i/max(1, n-1)
    edges = {name: t for t, name in faults}
    for t, order, kind, port, val in f["controls"]:
        require(kind in KINDS, "unknown input type")
        integer(port, 0, {"button": 16, "encoder": 3, "adc": 0, "midi": 0}[kind])
        integer(val, -2**31, 2**31-1)
        integer(t, 0, stop)
        if gap and kind == "midi":
            require(not edges["disconnect"] <= t <
                    edges["reconnect"], "MIDI during disconnect")
        rows.append((t, integer(order), kind, port, val))
    rows.sort()
    require(len(set(r[:2] for r in rows)) == len(rows), "duplicate event key")
    return rows, faults


def samples(source, path, frames, hz):
    if path:
        with wave.open(str(path), "rb") as w:
            width = w.getsampwidth()
            require(w.getnchannels() == 2 and width in (2, 3) and w.getframerate() == hz
                    and w.getcomptype() == "NONE", "expected matching stereo PCM16/24 WAV")
            data = w.readframes(frames)
            require(len(data) == frames*2*width, "short WAV input")
            return [int.from_bytes(data[i:i+width], "little", signed=True) << (24-8*width)
                    for i in range(0, len(data), width)]
    values = []
    for i in range(frames):
        left = (-8388608 if i % 257 == 0 else 0) if source != "right" else 0
        right = (4194304 if i % 131 == 63 else 0) if source != "left" else 0
        values.extend((left, right))
    return values


def pack24(output):
    raw = bytes(output)
    packed = bytearray(len(output)*3)
    for j in range(3):
        packed[j::3] = raw[j if sys.byteorder == "little" else 3-j::4]
    return bytes(packed)


def run(lib, f, source="both", path=None, click_pcm=None):
    rows, faults = timeline(f)
    num, den = (integer(x, 1) for x in f["rate"])
    hz = f["tick_hz"]
    rate = Fraction(num, den)
    require(8000 <= rate <= 192000, "unsupported sample rate")
    frames = math.ceil(f["stop_tick"] * rate / hz) + 1
    require(frames <= 2000000, "fixture exceeds two million frames")
    blocks = [integer(b, 0, 65536) for b in f["blocks"]]
    require(any(blocks), "no nonempty blocks")
    events = (Event * len(rows))(*(Event(t, o, KINDS.index(k), i, v) for t, o, k, i, v in rows))
    buf = I * (2*frames)
    data = buf(*samples(source, path, frames, round(rate)))
    output = buf()
    log = []

    @Monitor
    def record(ptr, frame, display):
        e, s = ptr.contents, display.contents
        log.append(dict(tick=e.tick, order=e.order, kind=KINDS[e.kind], port=e.id,
                        value=e.value, frame=frame, buttons=s.buttons, rgb=list(s.rgb),
                        lcd=hashlib.sha256(bytes(s.pixels)).hexdigest()))

    internal = f.get("internal_click") is True
    mono = (I*frames)() if internal else None
    marks = (c.c_uint8*frames)() if internal else None
    replay = lib.bench_run
    replay.argtypes = [Rate, c.POINTER(Event), c.c_size_t, c.POINTER(U), c.c_size_t,
                       U, c.POINTER(I), c.POINTER(I), Monitor, c.POINTER(I), c.POINTER(c.c_uint8)]
    require(replay(Rate(num, den, hz), events, len(rows), (U*len(blocks))(*blocks),
                   len(blocks), frames, data, output, record, mono, marks), "replay rejected")
    require(len(log) == len(rows), "lost monitor records")
    for entry, row in zip(log, rows):
        require(tuple(entry[k] for k in ("tick", "order", "kind", "port", "value")) == row
                and entry["frame"] == math.ceil(row[0]*rate/hz), "event or sample mismatch")
    require(bytes(data) == bytes(output), "audio passthrough mismatch")
    meters = []
    for ch in range(2):
        channel = output[ch::2]
        meters.append(dict(peak=max(map(abs, channel)),
                           rms=math.sqrt(sum(v*v for v in channel)/frames)/8388608))
    pcm = pack24(output)
    extra = {}
    if internal:
        beats = [[i, beat] for i, beat in enumerate(marks) if beat]
        click = pack24(mono)
        if click_pcm is not None:
            click_pcm.extend(click)
        extra = dict(beats=beats, click_sha256=hashlib.sha256(click).hexdigest(),
                     click_peak=max(map(abs,mono)))
        if "beats" in f["expected"]:
            require(beats == f["expected"]["beats"], "unexpected beat markers")
    clocks = [e["frame"] for e in log if e["kind"] == "midi" and e["value"] == 248]
    expected = f["expected"]
    require((frames, len(clocks), clocks[-1] if clocks else None) ==
            (expected["frames"], expected["clocks"], expected["last_clock_frame"]),
            "fixture timing expectation failed")
    if source == "both" and not path:
        require([m["peak"] for m in meters] == expected["peaks"], "fixture peak mismatch")
    return pcm, dict(fixture=f, source="wav" if path else source, frames=frames, wav_hz=round(rate), meters=meters,
                     audio_sha256=hashlib.sha256(pcm).hexdigest(), events=log, faults=faults, **extra)


def save(dest, pcm, report, click_pcm=None):
    dest.mkdir(parents=True)
    with wave.open(str(dest/"capture.wav"), "wb") as w:
        w.setparams((2, 3, report["wav_hz"], 0, "NONE", ""))
        w.writeframes(pcm)
    if click_pcm:
        with wave.open(str(dest/"click.wav"), "wb") as w:
            w.setparams((1, 3, report["wav_hz"], 0, "NONE", ""))
            w.writeframes(click_pcm)
    (dest/"monitor.json").write_text(json.dumps(report, indent=2)+"\n")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("library", help=argparse.SUPPRESS)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("output", type=Path)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--wav", type=Path)
    group.add_argument("--source", choices=("both", "left", "right"), default="both")
    args = parser.parse_args()
    f = json.loads(args.fixture.read_text())
    if "external" in f:
        require(not args.wav and args.source=="both", "virtual sync uses click-only capture")
        from virtual import export_virtual
        return export_virtual(c.CDLL(args.library), f, args.output)
    click_pcm = bytearray()
    pcm, report = run(c.CDLL(args.library), f, args.source, args.wav, click_pcm)
    save(args.output, pcm, report, click_pcm)
    if click_pcm:
        print(len(report["beats"]), "beat markers, click peak", report["click_peak"])
    for e in report["events"]:
        if e["kind"] == "midi":
            print(f"{e['tick']:12} ticks  {e['frame']:8} frames  {e['value']:02X}")
    for channel, meter in zip("LR", report["meters"]):
        print(f"{channel}  peak {meter['peak']:7}  RMS {meter['rms']:.6f}")
    print(len(report["faults"]), "fault markers in monitor.json")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, TypeError, KeyError, wave.Error, EOFError) as exc:
        sys.exit(f"Bench failed: {exc}")
