#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
"""Build the game files of a newer update from an older extraction plus the newer update .nsp — no base game needed.

Nintendo updates store only what changed; the rest of the RomFS points into the base game (BKTR relocation table).
When the older update already used every base byte the newer one needs (true for D2R 1.0.34.0 -> 1.0.35.0), those
bytes can be taken from the older extraction instead of the base .nsp.

  nsp_update.py --nsp <new update.nsp> --keys <prod.keys> --old-romfs <old Update/RomFS>
                [--old-nsp <old update.nsp> | --plan <plan.json>] --out <new Update dir>

  --old-nsp  the older update .nsp: its relocation table says where each base byte sits in the older extraction
             (guessing "same file, same offset" is not enough: for 1.0.35 it fails the hash check in 227 blocks).
  --plan     instead of --old-nsp: that answer precomputed (file names, offsets and lengths only — no game data),
             made with --write-plan; default plan_1.0.34.0_1.0.35.0.json next to this script.
  --out      gets ExeFS/ and RomFS/. Files that did not change are hard links to the older extraction (same disk:
             no extra space, the older extraction stays intact); the changed ones are written (~700 MB for 1.0.35).

Every 16 KiB block of the new RomFS is checked against the update's own SHA-256 hash tree before anything is moved
into place; on any mismatch nothing is left behind. Reads only the files given; needs python3-cryptography.
"""
import argparse, bisect, hashlib, json, os, shutil, struct, sys, time
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

BLK = 0x4000


def die(msg):
    print(f'nsp_update: {msg}', file=sys.stderr); sys.exit(1)


def say(msg):
    print(f'[{time.strftime("%H:%M:%S")}] {msg}', flush=True)


def load_keys(path):
    k = {}
    for line in open(path, encoding='utf8', errors='replace'):
        if '=' in line:
            a, b = line.split('=', 1); a = a.strip().lower(); b = b.strip().replace('\r', '')
            try: k[a] = bytes.fromhex(b)
            except ValueError: pass
    if 'header_key' not in k or len(k['header_key']) != 32: die('prod.keys has no valid header_key')
    return k


def aes_ecb_dec(key, data): return Cipher(algorithms.AES(key), modes.ECB()).decryptor().update(data)
def aes_ctr(key, iv, data): return Cipher(algorithms.AES(key), modes.CTR(iv)).decryptor().update(data)


def xts_nintendo_dec(key, data, sector=0, ss=0x200):
    out = bytearray()
    for i in range(0, len(data), ss):
        out += Cipher(algorithms.AES(key), modes.XTS((sector + i // ss).to_bytes(16, 'big'))).decryptor().update(data[i:i + ss])
    return bytes(out)


class Nsp:
    def __init__(self, path):
        self.path = path; self.f = open(path, 'rb')
        h = self.f.read(16)
        if h[:4] != b'PFS0': die(f'{path}: not an .nsp (PFS0)')
        n, st = struct.unpack('<II', h[4:12])
        ents = [struct.unpack('<QQII', self.f.read(24)) for _ in range(n)]
        strs = self.f.read(st); base = 16 + 24 * n + st
        self.files = {}
        for off, size, no, _ in ents:
            self.files[strs[no:strs.index(b'\0', no)].decode()] = (base + off, size)

    def read(self, name, off, n):
        b, size = self.files[name]; self.f.seek(b + off); return self.f.read(n)


class Nca:
    """The Program NCA (patch) inside an update .nsp."""
    def __init__(self, nsp, keys):
        self.nsp = nsp; best = None
        for name, (b, size) in nsp.files.items():
            if name.endswith('.nca') and not name.endswith('.cnmt.nca') and (best is None or size > nsp.files[best][1]): best = name
        if best is None: die(f'{nsp.path}: no program NCA')
        self.name = best
        hdr = xts_nintendo_dec(keys['header_key'], nsp.read(best, 0, 0xC00))
        if hdr[0x200:0x204] != b'NCA3': die(f'{nsp.path}: cannot decrypt the NCA header (wrong header_key?)')
        if hdr[0x205] != 0: die(f'{nsp.path}: not a Program NCA')
        self.title_id = struct.unpack_from('<Q', hdr, 0x210)[0]
        gen = max(hdr[0x206], hdr[0x220]); gen = gen - 1 if gen else 0
        rights = hdr[0x230:0x240]
        if rights == bytes(16): die(f'{nsp.path}: no rights ID (not an eShop update dump)')
        tik = next((n for n in nsp.files if n.endswith('.tik') and n[:32].lower() == rights.hex()), None)
        if tik is None: die(f'{nsp.path}: no ticket for rights ID {rights.hex()}')
        t = nsp.read(tik, 0, nsp.files[tik][1])
        sig = struct.unpack_from('<I', t, 0)[0]
        so = {0x10000: 0x240, 0x10003: 0x240, 0x10001: 0x140, 0x10004: 0x140, 0x10002: 0x80, 0x10005: 0x80}.get(sig)
        if so is None: die(f'{nsp.path}: unknown ticket signature')
        if t[so + 0x141] != 0: die(f'{nsp.path}: personalized ticket: dump it with a tool that writes a common ticket')
        kek = keys.get(f'titlekek_{gen:02x}')
        if not kek: die(f'prod.keys has no titlekek_{gen:02x}')
        self.key = aes_ecb_dec(kek, t[so + 0x40:so + 0x50])
        self.hdr = hdr

    def section(self, i):
        s, e = struct.unpack_from('<II', self.hdr, 0x240 + 0x10 * i)
        return s * 0x200, e * 0x200, self.hdr[0x400 + 0x200 * i:0x600 + 0x200 * i]

    def raw(self, off, n): return self.nsp.read(self.name, off, n)

    def ctr_read(self, fh, off, n, generation=None):
        """decrypt [off, off+n) (NCA offsets) with the section's counter; generation replaces the upper word (CtrEx)"""
        a = off & ~0xf; pre = off - a
        raw = self.raw(a, ((pre + n + 15) // 16) * 16)
        upper = bytes(fh[0x147 - i] for i in range(8))
        if generation is not None: upper = upper[:4] + struct.pack('>I', generation)
        return aes_ctr(self.key, upper + struct.pack('>Q', a >> 4), raw)[pre:pre + n]


def bucket_entries(tbl, hdr, fmt, esz):
    magic, ver, cnt = struct.unpack_from('<4sIi', hdr)
    if magic != b'BKTR': die('bad BKTR header')
    _, nsets, end = struct.unpack_from('<IIq', tbl, 0)
    out = []
    for k in range(nsets):
        b = BLK * (1 + k); _, c, _ = struct.unpack_from('<IIq', tbl, b)
        out += [struct.unpack_from(fmt, tbl, b + 0x10 + esz * j) for j in range(c)]
    if len(out) != cnt: die('BKTR table size mismatch')
    return out, end


class Patch:
    """The virtual (patched) RomFS storage of an update: ranges come from the patch or from the base."""
    def __init__(self, nca):
        self.nca = nca; self.sec, e, fh = nca.section(1); self.fh = fh
        if fh[0x3] != 3 or fh[0x4] != 4: die('section 1 is not a patch RomFS (BKTR)')
        io, isz = struct.unpack_from('<QQ', fh, 0x100); ih = fh[0x110:0x120]
        ao, asz = struct.unpack_from('<QQ', fh, 0x120); ah = fh[0x130:0x140]
        ind, self.end = bucket_entries(nca.ctr_read(fh, self.sec + io, isz), ih, '<qqi', 0x14)
        self.ind = [(vo, po, si, (ind[i + 1][0] if i + 1 < len(ind) else self.end) - vo) for i, (vo, po, si) in enumerate(ind)]
        self.ivo = [x[0] for x in self.ind]
        ce, self.ce_end = bucket_entries(nca.ctr_read(fh, self.sec + ao, asz), ah, '<QII', 0x10)
        self.ce = [(o, g) for o, _, g in ce]; self.ceo = [x[0] for x in self.ce]
        sb = fh[0x8:0x100]
        if sb[:4] != b'IVFC': die('patch RomFS without IVFC')
        self.levs = [struct.unpack_from('<QQII', sb, 0x10 + 0x18 * i) for i in range(6)]

    def patch_read(self, po, n):
        out = bytearray()
        while n > 0:
            i = bisect.bisect_right(self.ceo, po) - 1; off, gen = self.ce[i]
            k = min(n, (self.ce[i + 1][0] if i + 1 < len(self.ce) else self.ce_end) - po)
            out += self.nca.ctr_read(self.fh, self.sec + po, k, gen); po += k; n -= k
        return bytes(out)

    def segments(self, vo, n):
        res = []
        while n > 0:
            i = bisect.bisect_right(self.ivo, vo) - 1; v0, po, si, ln = self.ind[i]
            k = min(n, v0 + ln - vo); res.append((vo, k, si, po + (vo - v0))); vo += k; n -= k
        return res

    def read(self, vo, n, base=None):
        out = bytearray()
        for v, k, si, p in self.segments(vo, n):
            if si == 1: out += self.patch_read(p, k)
            elif base is None: raise LookupError(f'base data needed at {p:#x}')
            else: out += base(p, k)
        return bytes(out)

    def romfs(self, base=None):
        """-> {path: (virtual offset, size)}, level-6 offset, level-6 size"""
        L6, L6s = self.levs[5][0], self.levs[5][1]
        hs, dho, dhs, dmo, dms, fho, fhs, fmo, fms, data = struct.unpack('<10Q', self.read(L6, 0x50, base))
        dmeta = self.read(L6 + dmo, dms, base); fmeta = self.read(L6 + fmo, fms, base)
        def dpath(o):
            parts = []
            while o != 0:
                par, _, _, _, _, nl = struct.unpack_from('<6I', dmeta, o); parts.append(dmeta[o + 24:o + 24 + nl].decode()); o = par
            return '/'.join(reversed(parts))
        files = {}; o = 0
        while o + 32 <= len(fmeta):
            par, _, doff, size, _, nl = struct.unpack_from('<IIQQII', fmeta, o)
            dp = dpath(par); files[(dp + '/' if dp else '') + fmeta[o + 32:o + 32 + nl].decode()] = (L6 + data + doff, size)
            o += 32 + ((nl + 3) & ~3)
        return files, L6, L6s


def extract_exefs(nca, out):
    s, e, fh = nca.section(0)
    if fh[0x3] != 2: die('section 0 is not the ExeFS (PFS0)')
    hto, hts, po, ps = struct.unpack_from('<QQQQ', fh, 0x8 + 0x28)
    pfs = nca.ctr_read(fh, s + po, ps)
    if pfs[:4] != b'PFS0': die('cannot decrypt the ExeFS')
    n, st = struct.unpack_from('<II', pfs, 4); base = 16 + 24 * n + st; strs = pfs[16 + 24 * n:base]
    os.makedirs(out, exist_ok=True)
    for i in range(n):
        off, size, no, _ = struct.unpack_from('<QQII', pfs, 16 + 24 * i)
        name = strs[no:strs.index(b'\0', no)].decode()
        with open(os.path.join(out, name), 'wb') as f: f.write(pfs[base + off:base + off + size])
    return n


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--nsp', required=True); ap.add_argument('--keys', required=True)
    ap.add_argument('--old-romfs', required=True); ap.add_argument('--old-nsp'); ap.add_argument('--plan'); ap.add_argument('--write-plan'); ap.add_argument('--out', required=True)
    a = ap.parse_args()
    keys = load_keys(a.keys)
    new = Patch(Nca(Nsp(a.nsp), keys))
    old = None
    if a.old_nsp:
        try:
            old = Patch(Nca(Nsp(a.old_nsp), keys))
            if old.nca.title_id != new.nca.title_id: die('--old-nsp is an update of another game')
        except SystemExit:
            say(f'no uso {a.old_nsp} de referencia: sigo con la tabla'); old = None
    if not os.path.isdir(a.old_romfs): die(f'no such directory: {a.old_romfs}')
    nfiles, L6, L6s = new.romfs()
    say(f'nueva RomFS: {len(nfiles)} archivos, {sum(s for _, s in nfiles.values()) / 2**30:.2f} GiB')

    # base offset -> (old file, offset) through the older update's relocation table (exact mode)
    if old:
        ofiles, _, _ = old.romfs()
        ob = sorted((po, vo, ln) for vo, po, si, ln in old.ind if si == 0); obp = [x[0] for x in ob]
        of = sorted((o, s, p) for p, (o, s) in ofiles.items()); ofo = [x[0] for x in of]
        def base_old(po, n):
            out = []
            while n > 0:
                i = bisect.bisect_right(obp, po) - 1
                while i >= 0 and not (ob[i][0] <= po < ob[i][0] + ob[i][2]): i -= 1
                if i < 0: raise LookupError(f'base {po:#x} not used by the older update')
                b0, vo0, ln = ob[i]; k = min(n, b0 + ln - po); vo = vo0 + (po - b0)
                while k > 0:
                    j = bisect.bisect_right(ofo, vo) - 1
                    if j < 0 or not (of[j][0] <= vo < of[j][0] + of[j][1]): raise LookupError(f'base {po:#x} is not file data in the older update')
                    fo, fs, fp = of[j]; m = min(k, fo + fs - vo); out.append((fp, vo - fo, m)); vo += m; po += m; k -= m; n -= m
            return out

    sig = {'l6': L6s, 'files': len(nfiles), 'title': f'{new.nca.title_id:016x}', 'end': new.end}
    if old:
        # plan: per new file, list of pieces ('p', patch offset, n) / ('o', old path, offset, n)
        plan = {}; unchanged = []
        for path, (vo, size) in nfiles.items():
            pieces = []
            for v, k, si, p in new.segments(vo, size):
                if si == 1: pieces.append(('p', p, k))
                else: pieces += [('o', fp, off, m) for fp, off, m in base_old(p, k)]
            merged = []
            for x in pieces:
                if merged and x[0] == 'o' and merged[-1][0] == 'o' and merged[-1][1] == x[1] and merged[-1][2] + merged[-1][3] == x[2]:
                    merged[-1] = ('o', x[1], merged[-1][2], merged[-1][3] + x[3])
                else: merged.append(x)
            op = os.path.join(a.old_romfs, path)
            if len(merged) == 1 and merged[0][:3] == ('o', path, 0) and merged[0][3] == size and os.path.isfile(op) and os.path.getsize(op) == size:
                unchanged.append(path)
            else:
                for x in merged:
                    if x[0] == 'o' and not os.path.isfile(os.path.join(a.old_romfs, x[1])): die(f'falta {x[1]} en la extracción antigua')
                plan[path] = merged
    else:
        pp = a.plan or os.path.join(os.path.dirname(os.path.abspath(__file__)), 'plan_1.0.34.0_1.0.35.0.json')
        if not os.path.isfile(pp): die(f'falta --old-nsp (o la tabla {pp})')
        P = json.load(open(pp, encoding='utf8'))
        if P['new'] != sig: die('esta actualización no es la que describe la tabla (¿no es la 1.0.35.0?)')
        for path, size in P['old_sizes'].items():
            op = os.path.join(a.old_romfs, path)
            if not os.path.isfile(op) or os.path.getsize(op) != size: die(f'la extracción antigua no es la 1.0.34.0: {path}')
        unchanged = P['unchanged']; plan = {k: [tuple(x) for x in v] for k, v in P['plan'].items()}
    if a.write_plan:
        used = sorted({x[1] for v in plan.values() for x in v if x[0] == 'o'} | set(unchanged))
        json.dump({'new': sig, 'old_sizes': {u: os.path.getsize(os.path.join(a.old_romfs, u)) for u in used},
                   'unchanged': unchanged, 'plan': plan}, open(a.write_plan, 'w', encoding='utf8'), separators=(',', ':'))
        say(f'tabla escrita: {a.write_plan}')
    wsize = sum(nfiles[p][1] for p in plan)
    say(f'{len(unchanged)} archivos iguales (enlace), {len(plan)} cambian ({wsize / 2**20:.0f} MiB a escribir)')

    out = os.path.abspath(a.out); tmp = out + '.tmp'
    if os.path.exists(out): die(f'{out} ya existe')
    shutil.rmtree(tmp, ignore_errors=True); os.makedirs(tmp)
    try:
        # ¿se pueden enlazar (mismo disco, sistema de archivos con enlaces duros)? si no, los iguales se copian
        # can unchanged files be hard-linked (same disk, a filesystem with hard links)? otherwise they are copied
        can_link = False
        if unchanged:
            probe = os.path.join(tmp, '.link-probe')
            try: os.link(os.path.join(a.old_romfs, unchanged[0]), probe); os.unlink(probe); can_link = True
            except OSError: pass
        need = wsize + (0 if can_link else sum(nfiles[p][1] for p in unchanged)) + (256 << 20)
        st = os.statvfs(tmp)
        if st.f_bavail * st.f_frsize < need: die(f'no hay espacio: hacen falta {need / 2**30:.1f} GiB libres en {os.path.dirname(tmp)}')
        if not can_link: say('este disco no admite enlaces: los archivos iguales se copian (más lento, ocupa ~8 GB más)')
        n = extract_exefs(new.nca, os.path.join(tmp, 'ExeFS')); say(f'ExeFS: {n} archivos')
        R = os.path.join(tmp, 'RomFS'); linked = copied = 0
        for path in unchanged:
            d = os.path.join(R, path); os.makedirs(os.path.dirname(d), exist_ok=True)
            try: os.link(os.path.join(a.old_romfs, path), d); linked += 1
            except OSError: shutil.copyfile(os.path.join(a.old_romfs, path), d); copied += 1
        done = 0
        for path, pieces in plan.items():
            d = os.path.join(R, path); os.makedirs(os.path.dirname(d), exist_ok=True)
            with open(d, 'wb') as f:
                for x in pieces:
                    if x[0] == 'p':
                        po, k = x[1], x[2]
                        while k > 0:
                            c = min(k, 32 << 20); f.write(new.patch_read(po, c)); po += c; k -= c
                    else:
                        with open(os.path.join(a.old_romfs, x[1]), 'rb') as s:
                            s.seek(x[2]); k = x[3]
                            while k > 0:
                                c = s.read(min(k, 32 << 20))
                                if not c: die(f'{x[1]} es más corto de lo esperado')
                                f.write(c); k -= len(c)
            done += nfiles[path][1]
            if os.path.getsize(d) != nfiles[path][1]: die(f'{path}: tamaño incorrecto')
        say(f'escritos {done / 2**20:.0f} MiB; enlazados {linked}' + (f', copiados {copied}' if copied else ''))

        # verify: SHA-256 of every 16 KiB block of level 6 against level 5 (both from the update's hash tree)
        L5o, L5s = new.levs[4][0], new.levs[4][1]
        nblk = (L6s + BLK - 1) // BLK; h5 = new.read(L5o, nblk * 32)
        regions = sorted((vo, s, p) for p, (vo, s) in nfiles.items() if s); starts = [r[0] for r in regions]
        handles = {}
        def read6(vo, n):
            out = bytearray()
            while n > 0:
                j = bisect.bisect_right(starts, vo) - 1
                if j >= 0 and regions[j][0] <= vo < regions[j][0] + regions[j][1]:
                    fo, fs, fp = regions[j]; k = min(n, fo + fs - vo)
                    h = handles.get(fp) or handles.setdefault(fp, open(os.path.join(R, fp), 'rb'))
                    h.seek(vo - fo); out += h.read(k)
                else:
                    nxt = starts[j + 1] if j + 1 < len(starts) else L6 + L6s
                    k = min(n, nxt - vo)
                    try: out += new.read(vo, k)
                    except LookupError: out += bytes(k)   # padding between files that the patch takes from the base
                vo += k; n -= k
            return bytes(out)
        bad = 0; t0 = time.time(); CH = 256
        for b in range(0, nblk, CH):
            m = min(CH, nblk - b); data = read6(L6 + b * BLK, min(m * BLK, L6s - b * BLK))
            for i in range(m):
                blk = data[i * BLK:(i + 1) * BLK]
                if len(blk) < BLK: blk += bytes(BLK - len(blk))
                if hashlib.sha256(blk).digest() != h5[(b + i) * 32:(b + i + 1) * 32]:
                    bad += 1
                    if bad <= 5: print(f'  bloque {b + i} no cuadra (offset {(b + i) * BLK:#x})', file=sys.stderr)
            if b % (CH * 256) == 0 and b: say(f'  comprobado {b * 100 // nblk}% ({time.time() - t0:.0f} s)')
        for h in handles.values(): h.close()
        if bad: die(f'{bad} bloques no coinciden con la tabla de hashes de la actualización: no se ha cambiado nada')
        say(f'comprobados {nblk} bloques: todo coincide con la tabla de hashes de la actualización')
        os.rename(tmp, out)
    except BaseException:
        shutil.rmtree(tmp, ignore_errors=True); raise
    say(f'listo: {out}')


if __name__ == '__main__':
    main()
