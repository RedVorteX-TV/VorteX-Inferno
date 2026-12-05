# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
"""3.3.94012 -> 3.4.95035 address translation for the main module (see addrmap.tsv)."""
import bisect, os
_T=[]; _D=[]
for line in open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'addrmap.tsv')):
    if line.startswith('#'): continue
    k,a,b,dl=line.rstrip('\n').split('\t')
    (_T if k=='text' else _D).append((int(a,16),int(b,16),None if dl=='-' else int(dl,16)))
_TS=[r[0] for r in _T]; _DS=[r[0] for r in _D]
TEXT_END_33=0x1b786a0
def T(x):
    """-> (new address, how): how = 'exact' (matched word / referenced data run), 'near' (inside a changed stretch: delta of the previous matched run), None"""
    if x<TEXT_END_33:
        i=bisect.bisect_right(_TS,x)-1
        a,b,dl=_T[i]
        if dl is not None: return x+dl,'exact'
        j=i-1
        while j>=0 and _T[j][2] is None: j-=1
        return (x+_T[j][2],'near') if j>=0 else (None,None)
    i=bisect.bisect_right(_DS,x)-1
    if i>=0:
        a,b,dl=_D[i]
        if x<b: return x+dl,'exact'
        if i+1<len(_D) and _D[i+1][2]==dl: return x+dl,'exact'
        if x-b<0x200: return x+dl,'near'
    return None,None
