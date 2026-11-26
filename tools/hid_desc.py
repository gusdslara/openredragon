#!/usr/bin/env python3
"""Minimal HID report descriptor decoder: prints Report IDs, usage pages and In/Out/Feature sizes."""
import sys
MAIN={0x80:'Input',0x90:'Output',0xB0:'Feature',0xA0:'Collection',0xC0:'EndCollection'}
GLOB={0x04:'UsagePage',0x14:'LogMin',0x24:'LogMax',0x74:'ReportSize',0x84:'ReportID',0x94:'ReportCount'}
LOC={0x08:'Usage',0x18:'UsageMin',0x28:'UsageMax'}
def decode(d):
    i=0; st={'ReportSize':0,'ReportCount':0,'ReportID':0,'UsagePage':0}; sizes={}; out=[]; ind=0
    while i<len(d):
        b=d[i]; n=[0,1,2,4][b&3]; tag=b&0xFC; v=int.from_bytes(d[i+1:i+1+n],'little'); i+=1+n
        if tag in GLOB: st[GLOB[tag]]=v; name=GLOB[tag]
        elif tag in LOC: name=LOC[tag]
        elif tag in MAIN:
            name=MAIN[tag]
            if tag in (0x80,0x90,0xB0):
                k=(st['ReportID'],name); sizes[k]=sizes.get(k,0)+st['ReportSize']*st['ReportCount']
            if tag==0xC0: ind-=1
        else: name=f'tag{tag:02x}'
        out.append('  '*ind+f'{name} 0x{v:x}')
        if tag==0xA0: ind+=1
    return out,sizes
for f in sys.argv[1:]:
    o,s=decode(open(f,'rb').read())
    print('=====',f); print('\n'.join(o))
    for (rid,kind),bits in sorted(s.items()): print(f'  -> ReportID {rid:#04x} {kind}: {bits//8} bytes')
