import ctypes
import hashlib
import json
import math
import sys
from fractions import Fraction
from pathlib import Path

sys.path.insert(0, str(Path("host").resolve()))
from virtual import run_virtual

if not __debug__:
    raise RuntimeError("tests require assertions")
lib = ctypes.CDLL(sys.argv[1])
steady = json.loads(Path("fixtures/external.json").read_text())
loss = json.loads(Path("fixtures/external-loss.json").read_text())
P = 7500000
F8, START, CONT, STOP = 248,250,251,252


def tap(t, key):
    return [(t,"button",key,1),(t,"button",key,0)]


def midi(t, *values):
    return [(t,"midi",0,v) for v in values]


def explicit(rows, stop, **config):
    events = [[t,i,k,port,v] for i,(t,k,port,v) in enumerate(rows)]
    f = dict(steady, controls=events, clock=None, stop_tick=stop,
             external=dict({"timeout_ticks":5*P,"thru":True}, **config))
    return run_virtual(lib,f)


def hundred():
    wire = [(0,1,START)]+[(i*P,100001,F8) for i in range(9600)]+[(9600*P,1,STOP)]
    for rate in ([44100,1],[750000,17]):
        signature = None
        for blocks in ([64],[0,1,63,377,17,128,511]):
            pcm, report = run_virtual(lib,dict(steady,rate=rate,blocks=blocks))
            assert report["cable"] == report["forwarded"] == wire
            assert report["downstream"] == report["cable_beats"] == [i*24*P for i in range(400)]
            beats = [[math.ceil(Fraction(*rate)*i/2), i%4+1] for i in range(400)]
            assert report["beats"] == beats
            for i,(frame,beat) in enumerate(beats):
                start = frame*3
                assert pcm[start:start+3]!=bytes(3)
                assert not any(pcm[start+600*3:start+22049*3])
            assert report["events"][-2][7] == 12000
            assert report["events"][-1][5] == "STOPPED"
            if signature is not None:
                assert report["click_sha256"] == signature
            signature = hashlib.sha256(pcm).hexdigest()
        print("PASS",rate,"100 bars, 9600 F8 in/out, 400 attacks, direct cable exact, two block patterns")


def transitions():
    # Stop after 10 pulses. Clocks while stopped do not move the saved position.
    rows = tap(0,14)+midi(0,START)
    rows += midi(10*P,STOP)+midi(20*P,CONT)+midi(40*P,START)
    rows += tap(12*P,15)+tap(25*P,13)+tap(26*P,13)
    for i in range(66):
        rows += midi(i*P,F8)
    _, r = explicit(rows,67*P)
    assert r["downstream"] == [0,34*P,40*P,64*P]
    assert r["beats"] == [[math.ceil(i*44100/48),b] for i,b in [(0,1),(34,2),(40,1),(64,2)]]
    assert r["events"][-1][7] == 12000
    # Ignore incoming clock until D. No transport bytes may be synthesized.
    rows = tap(0,14)+tap(2*P,15)+tap(3*P,14)+tap(27*P,14)
    for i in range(52):
        rows += midi(i*P,F8)
    _, r = explicit(rows,53*P)
    assert r["summary"]["direct_equal"] and r["summary"]["audible"]==2
    assert r["beats"] == [[math.ceil(i*44100/48),b] for i,b in [(2,1),(26,2),(50,3)]]
    assert all(b==F8 for _,_,b in r["forwarded"])
    _, no_thru = explicit(rows,53*P,thru=False)
    assert not no_thru["forwarded"] and no_thru["click_sha256"]==r["click_sha256"]
    # No later MIDI needed for timeout. Clock alone cannot re-arm.
    _, r = explicit(tap(0,14)+midi(0,START,F8),10*P)
    assert r["events"][-2][:3] == [5*P,0,"timeout"] and r["events"][-1][5]=="LOST"
    _, r = explicit(tap(0,14)+midi(0,START,F8)+midi(7*P,F8)+tap(8*P,15)+midi(9*P,F8),10*P)
    assert r["beats"] == [[0,1],[math.ceil(9*44100/48),1]]
    # Reopening transport between beats cannot resurrect a faded strike.
    data, r = explicit(tap(0,14)+midi(0,START,F8)+midi(720000,STOP)+
                       midi(1440000,CONT,F8),P)
    assert not any(data[160*3:])
    assert r["summary"]["beats"] == 1
    print("PASS Start/Stop/Continue, mute, clock-only alignment, timeout and explicit recovery")


def faults():
    pcm,r = run_virtual(lib,loss)
    _,other = run_virtual(lib,dict(loss,blocks=[64]))
    assert r["events"]==other["events"] and r["click_sha256"]==other["click_sha256"]
    assert r["forwarded"]==r["cable"] and r["summary"]["lost"]==3
    clocks=[e for e in r["events"] if e[2]=="midi" and e[3]==F8]
    kept=[i for i in range(97) if i!=5 and not 15<=i<=21 and not 44<=i<=49]
    err=[abs(e[0]-round(i*P-750000*i*(i-1)/95)) for e,i in zip(clocks,kept)]
    assert len(clocks)==len(kept) and 0<max(err)<=36000
    assert 14500<clocks[-1][7]<15500
    assert [e[2] for e in r["events"] if e[2] in ("timeout","disconnect","reconnect")]==["timeout","disconnect","reconnect","timeout"]
    assert [e[5] for e in r["events"] if e[2]=="reconnect"]==["LOST"]
    assert all(not e[8] for e in clocks if e[5]=="LOST")
    assert any(e[5]=="LOST" for e in clocks)
    assert r["events"][-3][0] == 684000000
    assert r["events"][-3][5] == "LOST"
    # A single missing pulse shifts the local beat to the next received clock.
    rows=tap(0,14)+midi(0,START)
    for i in range(26):
        if i!=8:
            rows+=midi(i*P,F8)
    _, r = explicit(rows,26*P)
    assert r["beats"]==[[0,1],[math.ceil(25*44100/48),2]] and len(r["forwarded"])==26
    print("PASS jitter, pulse omissions, period ramp, disconnect/reconnect, LOST latch")


def relay():
    # Inert virtual byte data only, including a recovery-shaped SysEx.
    stream=[START,0x90,60,F8,100,61,100,0xf2,1,0xfb,2,0xf0,0x7d,1,0xfe,2,0xf7,
            0xf0,0x22,0x24,0x35,0x7d,0xf7,STOP]
    rows=sum((midi(i*1000,b) for i,b in enumerate(stream)),[])
    _,r=explicit(rows,P)
    assert [b for _,_,b in r["forwarded"]]==stream and r["summary"]["direct_equal"]
    # Distinct equal bytes and order are retained. Only same-tick F8 is suppressed.
    _,r=explicit(midi(0,START,F8,0x90,60,60,F8)+midi(P,F8),2*P)
    assert r["summary"]["duplicates"]==1 and [b for _,_,b in r["forwarded"]]==[START,F8,0x90,60,60,F8]
    f=dict(loss,echoes=[[1,0,F8],[2,0,STOP]])
    _,r=run_virtual(lib,f)
    assert r["summary"]["echoes"]==2 and r["summary"]["direct_equal"]
    burst=midi(0,*([0xFE]*64))
    _,r=explicit(burst,2*P,stall_until=P)
    assert len(r["forwarded"])==64 and r["summary"]["max_delay"]==P
    assert r["summary"]["queue_peak"]==64 and not r["summary"]["overflow"]
    _,r=explicit(burst+midi(0,START)+midi(P,F8),2*P,stall_until=P)
    assert not r["forwarded"] and r["summary"]["dropped"]==66
    assert r["summary"]["overflow"] and r["events"][-1][5]=="LOST"
    print("PASS interleaved raw bytes, duplicate/echo filters, 64-byte stall and overflow")


transitions()
faults()
relay()
hundred()
