import ctypes
import json
import math
import sys
import tempfile
import wave
from fractions import Fraction
from pathlib import Path

sys.path.insert(0, str(Path("host").resolve()))
import bench

if not __debug__:
    raise RuntimeError("tests require assertions")
lib = ctypes.CDLL(sys.argv[1])
fixture = json.loads(Path("fixtures/click.json").read_text())


def foot(tick, index):
    return [[tick, j+10, "button", 12+index, 1-j] for j in (0, 1)]


def run(f, side="both", path=None):
    audio = bytearray()
    instrument, report = bench.run(lib, f, side, path, audio)
    return instrument, audio, report


def peak(audio, frame):
    return max(abs(int.from_bytes(audio[j:j+3], "little", signed=True))
               for j in range(frame*3, (frame+600)*3, 3))


def test(rate, folder):
    hz = Fraction(*rate)
    expected = dict(fixture["expected"], frames=math.ceil(hz*4)+1,
                    beats=[[math.ceil(hz*i/2), i%4+1] for i in range(8)])
    f = dict(fixture, rate=rate, expected=expected)
    instrument, click, report = run(f)
    assert peak(click, 0) > peak(click, math.ceil(hz/2)) > 0
    assert click[:3] != bytes(3) and click[600*3:1200*3] == bytes(600*3)
    other = dict(f, blocks=[0,1,63,377,17,128,511])
    alt, second, info = run(other)
    assert (instrument, click, report["beats"]) == (alt, second, info["beats"])
    assert run(f, "left")[1] == click
    assert run(f, "right")[1] == click
    # Mute 2 ms into the first attack. Leave beats 2 and 3 silent.
    controls = f["controls"] + foot(720000, 2) + foot(450000000, 2)
    dry, muted, log = run(dict(other, controls=controls))
    start = math.ceil(hz/500)
    resume = math.ceil(hz*5/4)
    assert dry == instrument and log["beats"] == report["beats"]
    assert muted[:start*3] == click[:start*3]
    assert any(muted[start*3:(start+32)*3])
    assert not any(muted[(start+64)*3:resume*3])
    assert muted[resume*3:] == click[resume*3:]
    # D at 0.75 s starts a new bar at the addressed sample.
    origin = math.ceil(hz*3/4)
    aligned = [[0,1],[math.ceil(hz/2),2]] + [[origin+math.ceil(hz*i/2), i%4+1] for i in range(7)]
    _, synced, _ = run(dict(f, controls=f["controls"]+foot(270000000,3),
                             expected=dict(expected, beats=aligned)))
    assert synced[origin*3:origin*3+3] != bytes(3)
    # Change accent and level separately. The master ADC cannot alter either stem.
    def adjust(index, delta):
        return run(dict(f, controls=f["controls"]+[[0, 5, "encoder", index, delta]]))[1]
    neutral = adjust(2, -64)
    assert peak(neutral, 0) < peak(click, 0)
    assert neutral[600*3:math.ceil(hz*2)*3] == click[600*3:math.ceil(hz*2)*3]
    assert peak(adjust(3, -32), 0) < peak(click, 0)
    assert not any(adjust(3, -64))
    assert run(dict(f, controls=f["controls"]+[[0, 5, "adc", 0, 980]]))[:2] == (instrument, click)
    dest = folder/str(rate[0])
    bench.save(dest, instrument, report, click)
    for name, channels, data in [("capture", 2, instrument), ("click", 1, click)]:
        with wave.open(str(dest/(name+".wav"))) as w:
            assert (w.getnchannels(),w.getsampwidth(),w.getframerate()) == (channels,3,round(hz))
            assert w.readframes(w.getnframes()) == data
    assert run(f, path=dest/"capture.wav")[:2] == (instrument, click)
    if rate[0] == 44100:
        with wave.open(sys.argv[2]) as w:
            assert w.getnframes() == 352800 and w.getframerate() == 44100
            assert w.readframes(176400) == click[:-3]
    print("PASS", rate, "separate stems, gain, mute continuity, manual alignment and export")


with tempfile.TemporaryDirectory(prefix="click-") as tmp:
    for rate in ([44100, 1], [750000, 17]):
        test(rate, Path(tmp))
