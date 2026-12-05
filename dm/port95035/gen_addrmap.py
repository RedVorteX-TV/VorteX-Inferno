#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
"""Regenerate addrmap.tsv from the two decompressed main images (nso.py output): 3.3.94012 and 3.4.95035.

  gen_addrmap.py <main 3.3.94012 image> <main 3.4.95035 image> > addrmap.tsv

Text: instructions are normalized (PC-relative immediates and page offsets masked), unique 6-instruction windows
present in both images become anchors, the anchors are reduced to a monotonic chain (the linker kept the order),
and each anchor run is extended word by word while the normalized instructions keep matching.
Data: every matched adrp + add/ldr/str pair gives (old target, new target); runs of equal delta are written.
Needs numpy. Reads only the two images given; writes nothing else."""
import sys, bisect, collections, struct
import numpy as np
A = open(sys.argv[1], 'rb').read(); B = open(sys.argv[2], 'rb').read()
TA, TB = 0x1b786a0, 0x1b7f5a0
a = np.frombuffer(A[:TA // 4 * 4], dtype='<u4'); b = np.frombuffer(B[:TB // 4 * 4], dtype='<u4')
def norm(w):
    w = w.copy()
    for mask, val, keep in ((0x7c000000, 0x14000000, 0xfc000000), (0x1f000000, 0x10000000, 0x9f00001f),
                            (0xff000010, 0x54000000, 0xff00001f), (0x7e000000, 0x34000000, 0xff00001f),
                            (0x7e000000, 0x36000000, 0xfff8001f), (0x3b000000, 0x18000000, 0xff00001f),
                            (0x7f800000, 0x11000000, 0xffc003ff), (0x3b000000, 0x39000000, 0xffc003ff)):
        m = (w & mask) == val; w[m] &= keep
    return w
na, nb = norm(a), norm(b); K = 6
def kh(n):
    h = np.zeros(len(n) - K + 1, dtype=np.uint64)
    for i in range(K): h = h * np.uint64(1000003) + n[i:len(n) - K + 1 + i].astype(np.uint64)
    return h
ua, ia, ca = np.unique(kh(na), return_index=True, return_counts=True)
ub, ib, cb = np.unique(kh(nb), return_index=True, return_counts=True)
_, xa, xb = np.intersect1d(ua[ca == 1], ub[cb == 1], return_indices=True)
pa = ia[ca == 1][xa]; pb = ib[cb == 1][xb]; o = np.argsort(pa); pa = pa[o]; pb = pb[o]
pbl = pb.tolist(); tails = []; tidx = []; prev = [-1] * len(pbl)
for i, v in enumerate(pbl):
    k = bisect.bisect_left(tails, v)
    if k == len(tails): tails.append(v); tidx.append(i)
    else: tails[k] = v; tidx[k] = i
    prev[i] = tidx[k - 1] if k > 0 else -1
keep = []; i = tidx[-1]
while i >= 0: keep.append(i); i = prev[i]
keep = np.array(keep[::-1]); pa = pa[keep]; pb = pb[keep]; d = pb.astype(np.int64) - pa.astype(np.int64)
same = np.zeros(len(d), bool); same[1:] |= d[1:] == d[:-1]; same[:-1] |= d[:-1] == d[1:]
pa, d = pa[same], d[same]
NONE = None; m = [NONE] * len(a)
for s, dd in zip(pa.tolist(), d.tolist()):
    for j in range(K): m[s + j] = dd
nal, nbl = na.tolist(), nb.tolist()
for _ in range(2):
    for rng in (range(len(a)), range(len(a) - 1, -1, -1)):
        cur = None
        for i in rng:
            if m[i] is not None: cur = m[i]; continue
            if cur is None: continue
            j = i + cur
            if 0 <= j < len(nbl) and nal[i] == nbl[j]: m[i] = cur
            else: cur = None
def adrp_t(w, pc):
    imm = (((w >> 5) & 0x7ffff) << 2) | ((w >> 29) & 3)
    if imm & (1 << 20): imm -= 1 << 21
    return (pc & ~0xfff) + (imm << 12)
def off_use(w, rd):
    if (w & 0x7f800000) == 0x11000000 and ((w >> 5) & 31) == rd: return ((w >> 10) & 0xfff) << (12 * ((w >> 22) & 1))
    if (w & 0x3b000000) == 0x39000000 and ((w >> 5) & 31) == rd:
        size = (w >> 30) & 3; v = (w >> 26) & 1; opc = (w >> 22) & 3
        return ((w >> 10) & 0xfff) << (4 if v and opc >= 2 and size == 0 else size)
    return None
pairs = collections.defaultdict(collections.Counter)
for i in np.where((a & 0x9f000000) == 0x90000000)[0].tolist():
    if m[i] is None: continue
    j = i + m[i]; wa = int(a[i]); wb = int(b[j])
    if (wb & 0x9f000000) != 0x90000000: continue
    p_a = adrp_t(wa, i * 4); p_b = adrp_t(wb, j * 4)
    for k in range(1, 6):
        if i + k >= len(a) or m[i + k] is None: break
        x = int(a[i + k]); y = int(b[i + k + m[i + k]])
        oa = off_use(x, wa & 31); ob = off_use(y, wb & 31)
        if oa is not None and ob is not None: pairs[p_a + oa][p_b + ob] += 1; break
dmap = {}
for k, c in pairs.items():
    (v, n), = c.most_common(1)
    if len(c) > 1 and c.most_common(2)[1][1] * 3 > n: continue
    dmap[k] = v
w = sys.stdout.write
w('# 3.3.94012 (1.0.34.0, main build db0507f36b84200ac05f75d76ed5026f) -> 3.4.95035 (1.0.35.0, main build 721f42ea94fe5f6f1af00ba3836032a8)\n')
w('# kind\tstart(3.3)\tend(3.3, exclusive)\tdelta  - text: every 4-byte word in [start,end) matched (normalized instruction equality); "-" = unmatched\n')
w('# data: addresses referenced by matched adrp+add/ldr pairs; a run covers [first,last] referenced address with the same delta\n')
s = 0
for i in range(1, len(m) + 1):
    if i == len(m) or m[i] != m[s]:
        w(f"text\t{s * 4:#x}\t{i * 4:#x}\t{'-' if m[s] is None else hex(m[s] * 4)}\n"); s = i
runs = []
for k in sorted(dmap):
    dl = dmap[k] - k
    if runs and runs[-1][2] == dl: runs[-1][1] = k
    else: runs.append([k, k, dl])
for x, y, dl in runs: w(f"data\t{x:#x}\t{y + 1:#x}\t{dl:#x}\n")
