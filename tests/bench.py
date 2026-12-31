import ctypes
import json
import sys
import tempfile
import wave
from pathlib import Path

sys.path.insert(0, str(Path("host").resolve()))
import bench

if not __debug__:
    raise RuntimeError("tests require assertions")
lib = ctypes.CDLL(sys.argv[1])


def rejects(f, path=None):
    try:
        bench.run(lib, f, path=path)
    except ValueError:
        return
    raise AssertionError("bad input accepted")


def check(f, root):
    baseline = None
    for blocks in ([64], [0, 1, 63, 377, 17, 128, 511]):
        for _ in range(2):
            pcm, report = bench.run(lib, dict(f, blocks=blocks))
            result = pcm, report["events"], report["meters"], report["faults"]
            if baseline is None:
                baseline = result
            assert result == baseline
    events = report["events"]
    midi = [e for e in events if e["kind"] == "midi"]
    assert midi[0]["value"] == 250 and midi[-1]["value"] == 252
    assert all(e["value"] == 248 for e in midi[1:-1])
    ticks = [e["tick"] for e in midi[1:-1]]
    if f["id"] == "steady":
        assert ticks == list(range(0, 180000001, 7500000))
        assert not report["faults"] and events[2]["buttons"] == 3
    else:
        # Independent closed form for the sum of an arithmetic progression.
        kept = [i for i in range(25) if i not in (5, 12, 13, 14, 15)]
        ideal = [round(i*7500000 - 750000*i*(i-1)/23) for i in kept]
        errors = [abs(x-y) for x, y in zip(ticks, ideal)]
        assert len(ticks) == len(ideal) and 0 < max(errors) <= 36000
        faults = report["faults"]
        assert [k for _, k in faults] == ["missing","disconnect"]+["offline"]*4+["reconnect"]
        assert ticks[10] < faults[1][0] < faults[-1][0] == ticks[11]
        assert events[1]["rgb"][:3] == [0x42ffcd]*3
    assert len(set(e["lcd"] for e in events)) > 1
    assert not any(events[-1]["rgb"]) and not events[-1]["buttons"]
    frames = report["frames"]
    left = bytearray(frames*6)
    right = bytearray(frames*6)
    for frame in range(0, frames, 257):
        left[frame*6 + 2] = 128
    for frame in range(63, frames, 131):
        right[frame*6 + 5] = 64
    assert pcm == bytes(a|b for a,b in zip(left,right))
    for side, golden, silent in (("left",left,1), ("right",right,0)):
        isolated, info = bench.run(lib, f, source=side)
        assert isolated == golden
        assert info["meters"][silent] == {"peak":0,"rms":0}
    dest = root/f["id"]
    bench.save(dest, pcm, report)
    assert json.loads((dest/"monitor.json").read_text()) == report
    wav = dest/"capture.wav"
    assert bench.run(lib, f, path=wav)[0] == pcm
    with wave.open(str(wav), "wb") as w:
        w.setparams((2,2,report["wav_hz"],0,"NONE",""))
        w.writeframes(bytes.fromhex("ff7f0080")*frames)
    assert bench.run(lib, f, path=wav)[0] == bytes.fromhex("00ff7f000080")*frames
    rejects(dict(f, version=2))
    rejects(dict(f, blocks=[0]))
    rejects(dict(f, controls=f["controls"]*2))
    rejects(dict(f, stop_tick=1))
    rejects(dict(f, rate=[48000,1]), wav)
    print("PASS", f["id"], frames, "frames x4, clock, panel, stereo isolation, WAV16/24, guards")


with tempfile.TemporaryDirectory(prefix="fixtures-") as tmp:
    for name in ("steady", "ramp"):
        check(json.loads(Path("fixtures",name+".json").read_text()), Path(tmp))
