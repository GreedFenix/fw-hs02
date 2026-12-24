#!/usr/bin/env python3
"""Builds one self-contained HTML gallery from the PPM frames of render_gallery.cpp.

usage: make_gallery.py <frames_dir> <out.html>     (frames_dir/{en,ru}/*.ppm; standard library only)
"""
import base64
import json
import struct
import sys
import zlib
from pathlib import Path
W=Path(sys.argv[1])
OUT=Path(sys.argv[2])
def uri(p):
    d=p.read_bytes(); px=d[-160*80*3:]
    raw=b''.join(b'\0'+px[y*480:(y+1)*480] for y in range(80))
    ch=lambda t,b: struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
    return 'data:image/png;base64,'+base64.b64encode(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>IIBBBBB',160,80,8,2,0,0,0))+ch(b'IDAT',zlib.compress(raw,9))+ch(b'IEND',b'')).decode()
G=[("Everyday use",[("BOOT","Boot animation"),("standby","Standby"),("heating","Heating: bar shows progress to target"),("ready","Ready: bar shows heater load"),("boost","Boost (legacy: HS-02 buttons cannot enter it)"),("cooling","Cooling after the target is lowered"),("standby_hot","Heater off, tip still hot (blinks)"),("sleep","Sleep")]),
("Settings menu",[("root0","Settings, top"),("root4","Settings, bottom"),("sleep0","Sleep, top"),("sleep3","Sleep, bottom"),("tip0","Tip, rows 1–3"),("tip1e","Tip, editing a value"),("tip4","Tip, rows 4–6"),("tip7","Tip, rows 6–8"),("sys0","System, rows 1–3"),("sys4","System, rows 4–6"),("sys7","System, rows 6–8"),("adv0","Advanced")]),
("Confirmations",[("menu_update","Firmware update"),("reset","Factory reset"),("calreset","Reset calibration")]),
("Tip calibration",[("calib_heating","Point 1 of 3, heating"),("calib_ready","Point 2 of 3, enter the reading"),("cal_done","Saved"),("cal_fail","Failed")]),
("Faults and warnings",[("no_tip","No tip"),("shorted","Shorted tip"),("lowvolt","Input below 9 V"),("warn_runaway","Thermal runaway"),("warn_reset","Settings were reset"),("warn_accel","No motion sensor"),("warn_pd","No USB-PD (legacy: not raised on HS-02)")])]
D={l:{p.stem:uri(p) for p in (W/l).glob('*.ppm')} for l in('en','ru')}
use={k for _,g in G for k,_ in g}|{f'boot_{i:02d}' for i in range(25)}
D={l:{k:v for k,v in d.items() if k in use} for l,d in D.items()}
h=''.join(f'<h2>{t}</h2><div class=g>'+''.join(f'<figure><img data-k="{k}" alt="{c}" src="{D["en"].get(k,D["en"]["boot_24"])}"><figcaption>{c}</figcaption></figure>' for k,c in g)+'</div>' for t,g in G)
OUT.write_text('''<!doctype html><html lang=en><meta charset=utf-8><title>HS-02 screens</title><style>
h2{font-size:15px;font-weight:600;margin:28px 0 12px}.g{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,300px),1fr));gap:18px 16px}
figure{margin:0}img{display:block;box-sizing:border-box;width:100%;max-width:344px;image-rendering:pixelated;background:#000;border:10px solid #161618;border-radius:14px;outline:1px solid var(--border)}
figcaption{font-size:13px;color:var(--muted-foreground);margin-top:7px}
.t button{font:inherit;font-size:13px;padding:6px 14px;border:1px solid var(--border);background:transparent;color:var(--foreground);cursor:pointer;border-radius:8px;margin-right:6px}.t button[aria-pressed=true]{background:var(--foreground);color:var(--background)}
</style><div class=t><button data-l=en aria-pressed=true>English</button><button data-l=ru aria-pressed=false>Русский</button></div>'''+h+'<script>const D='+json.dumps(D)+''';let l='en',f=0;const I=[...document.querySelectorAll('img')],b=I.find(i=>i.dataset.k=='BOOT');
const B=()=>b.src=D[l]['boot_'+String(Math.min(f,24)).padStart(2,'0')];
document.querySelectorAll('button').forEach(x=>x.onclick=()=>{l=x.dataset.l;document.querySelectorAll('button').forEach(y=>y.setAttribute('aria-pressed',y==x));I.forEach(i=>{if(i!=b)i.src=D[l][i.dataset.k]});B()});
if(matchMedia('(prefers-reduced-motion: reduce)').matches){f=24;B()}else setInterval(()=>{f=(f+1)%50;B()},50);</script></html>''', encoding='utf-8')
print(sum(len(g) for _,g in G), 'screens')
