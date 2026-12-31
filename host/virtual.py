"""Offline external clock bench. No device ports or background I/O."""
import ctypes as c
import hashlib
import json
import math
import wave
from fractions import Fraction

from bench import Event, I, KINDS, Rate, U, integer, pack24, require, timeline

T = c.c_uint64
STATES = ("STOPPED", "ARMED", "RUNNING", "LOST")
TYPES = KINDS + ("disconnect", "reconnect", "poll", "timeout")


class Decision(c.Structure):
    _fields_ = [("tick", T), ("frame", T)] + [(name, U) for name in
                "order kind value state position bpm100 beat muted level accent id".split()]


class Delivery(c.Structure):
    _fields_ = [("tick", T), ("sent", T), ("order", U), ("byte", U)]


def inputs(f):
    require(not f.get("internal_click"), "choose only one clock source")
    require(isinstance(f.get("external"),dict), "external settings required")
    # Reuse the existing fixture generator. Explicit byte streams omit its transport.
    if f["clock"] is None:
        rows, faults = timeline(dict(f, internal_click=True))
    else:
        rows, faults = timeline(f)
    for t, edge in faults:
        if edge in ("disconnect", "reconnect"):
            rows.append((t, -1, edge, 0, 0))
    for tick, order, byte in f.get("echoes", []):
        rows.append((integer(tick, 0, f["stop_tick"]), integer(order), "midi", 1, integer(byte,0,255)))
    # Reserve the first sort slot for link state and the last one for timeout polling.
    rows.sort()
    require(len(rows) <= 100000 and len(set(r[:2] for r in rows)) == len(rows),
            "too many events or duplicate ordering key")
    rows = [(t, integer(o+1,0,2**32-2), k, port, val) for t,o,k,port,val in rows]
    rows.append((f["stop_tick"], 2**32-1, "poll", 0, 0))
    return rows, faults


def downstream(wire):
    # Independent virtual receiver uses a linear pulse counter.
    running = False
    clocks = 0
    beats = []
    for tick, _, byte in wire:
        if byte == 250:
            clocks = 0
            running = True
        elif byte == 251:
            running = True
        elif byte == 252:
            running = False
        elif byte == 248 and running:
            if clocks % 24 == 0:
                beats.append(tick)
            clocks += 1
    return beats


def run_virtual(lib, f):
    rows, faults = inputs(f)
    num, den = (integer(x,1) for x in f["rate"])
    hz = f["tick_hz"]
    rate = Fraction(num,den)
    length = math.ceil(f["stop_tick"]*rate/hz)+1
    require(8000 <= rate <= 192000 and length <= 12000000, "unsupported virtual render length/rate")
    cfg = f["external"]
    timeout = integer(cfg["timeout_ticks"],1,600*hz)
    stall = integer(cfg.get("stall_until",0),0,f["stop_tick"])
    forward = cfg.get("thru",False)
    require(type(forward) is bool, "thru must be boolean")
    blocks = [integer(b,0,65536) for b in f["blocks"]]
    require(any(blocks), "no advancing block")
    n = len(rows)
    events = (Event*n)(*(Event(t,o,TYPES.index(k),port,val) for t,o,k,port,val in rows))
    decisions, wire, stats = (Decision*(2*n))(), (Delivery*n)(), (U*7)()
    r = Rate(num,den,hz)
    route = lib.virtual_route
    route.argtypes = [Rate,c.POINTER(Event),U,T,T,I,c.POINTER(Decision),c.POINTER(Delivery),c.POINTER(U)]
    require(route(r,events,n,timeout,stall,forward,decisions,wire,stats), "virtual route rejected")
    count, sent, peak, dropped, duplicates, echoes, failed = stats
    direct = [(t,o,b) for t,o,k,port,b in rows if k=="midi" and not port]
    output = [(wire[i].sent,wire[i].order,wire[i].byte) for i in range(sent)]
    mono, marks = (I*length)(), (c.c_uint8*length)()
    render = lib.virtual_audio
    render.argtypes = [Rate,c.POINTER(Decision),U,U,c.POINTER(U),U,c.POINTER(I),c.POINTER(c.c_uint8)]
    require(render(r,decisions,count,length,(U*len(blocks))(*blocks),len(blocks),mono,marks),
            "virtual render rejected")
    log = []
    for i in range(count):
        d = decisions[i]
        require(d.frame == math.ceil(d.tick*rate/hz), "sample conversion differs")
        log.append([d.tick,d.order,TYPES[d.kind],I(d.value).value,d.frame,STATES[d.state],
                    d.position,d.bpm100,d.beat,d.muted,d.id])
    beats = [[i,b] for i,b in enumerate(marks) if b]
    pcm = pack24(mono)
    summary = dict(incoming=sum(b==248 for _,_,b in direct),
                   outgoing=sum(b==248 for _,_,b in output),
                   beats=len(beats), audible=sum(mono[i]!=0 for i,_ in beats),
                   direct_equal=output==direct, queue_peak=peak, dropped=dropped,
                   duplicates=duplicates, echoes=echoes, overflow=bool(failed),
                   max_delay=max((wire[i].sent-wire[i].tick for i in range(sent)), default=0),
                   lost=sum(e[5]=="LOST" and (not i or log[i-1][5]!="LOST")
                            for i,e in enumerate(log)))
    for key, expected in cfg.get("expected",{}).items():
        require(summary[key]==expected, f"{key} expected {expected}, got {summary[key]}")
    return pcm, dict(fixture=f,summary=summary,frames=length,wav_hz=round(rate),
                     click_sha256=hashlib.sha256(pcm).hexdigest(),beats=beats,
                     cable=direct,forwarded=output,downstream=downstream(output),
                     cable_beats=downstream(direct),faults=faults,
                     columns="tick order kind value frame state next_pulse bpm100 beat muted id",
                     events=log)


def export_virtual(lib,f,dest):
    pcm, report = run_virtual(lib,f)
    dest.mkdir(parents=True)
    with wave.open(str(dest/"click.wav"),"wb") as w:
        w.setparams((1,3,report["wav_hz"],0,"NONE",""))
        w.writeframes(pcm)
    (dest/"monitor.json").write_text(json.dumps(report,indent=1)+"\n")
    print(json.dumps(report["summary"],indent=2))
    for e in report["events"]:
        if e[2] in ("timeout","disconnect","reconnect"):
            print(e[0],e[2],e[5])
    require(not report["summary"]["overflow"], "virtual queue overflow, session aborted")
