#!/usr/bin/env python3
"""Dice qué es cada .nsp de Diablo II: Resurrected leyendo solo las cabeceras de sus NCA (con header_key), sin extraer nada.
Tells what each Diablo II: Resurrected .nsp is by reading only its NCA headers (with header_key); nothing is extracted.

  nsp_ident.py --keys <prod.keys> <paquete.nsp> [...]

Una línea por paquete, separada por tabuladores | one tab-separated line per package:
  <rol>\t<ids de título>\t<ruta>
  rol / role: base (0100726014352000), update (0100726014352800), warlock (DLC Reign of the Warlock, 0100726014353001),
              xci (no se mira por dentro | not inspected), other (otro juego o contenido | another game or content),
              error (no se puede leer | cannot be read: el motivo va en la 2.ª columna | the reason is in the 2nd column)
El rol sale del NCA «Meta» (el contenido que declara qué título es el paquete) y, para el DLC, además tiene que haber
un NCA de datos con ese mismo título. Sale con 0 si pudo leer todos.
The role comes from the Meta NCA (the content that declares which title the package is); for the DLC there must also
be a data NCA with that same title id. Exit status 0 when every package could be read.
"""
import argparse, os, struct, sys
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

BASE, UPDATE, WARLOCK = 0x0100726014352000, 0x0100726014352800, 0x0100726014353001
# tipo de contenido en la cabecera NCA (+0x205) | content type in the NCA header
PROGRAM, META, CONTROL, MANUAL, DATA, PUBLIC_DATA = range(6)


def load_header_key(path):
    for line in open(path, encoding='utf8', errors='replace'):
        if '=' in line:
            a, b = line.split('=', 1)
            if a.strip().lower() == 'header_key':
                try:
                    k = bytes.fromhex(b.strip())
                except ValueError:
                    break
                if len(k) == 32:
                    return k
    sys.exit('nsp_ident: prod.keys no tiene un header_key válido | prod.keys has no valid header_key')


def xts_dec(key, data, ss=0x200):
    out = bytearray()
    for i in range(0, len(data), ss):
        out += Cipher(algorithms.AES(key), modes.XTS((i // ss).to_bytes(16, 'big'))).decryptor().update(data[i:i + ss])
    return bytes(out)


def pfs0_files(f):
    h = f.read(16)
    if len(h) < 16 or h[:4] != b'PFS0':
        raise ValueError('no es un .nsp (PFS0) | not an .nsp (PFS0)')
    n, st = struct.unpack('<II', h[4:12])
    if n > 4096 or st > 1 << 20:
        raise ValueError('cabecera PFS0 inválida | invalid PFS0 header')
    ents = [struct.unpack('<QQII', f.read(24)) for _ in range(n)]
    strs = f.read(st); base = 16 + 24 * n + st
    for off, size, no, _ in ents:
        yield strs[no:strs.index(b'\0', no)].decode('utf8', 'replace'), base + off, size


def ident(path, hk):
    if path.lower().endswith('.xci'):
        return 'xci', '-'
    metas, datas = set(), set()
    with open(path, 'rb') as f:
        files = list(pfs0_files(f))
        for name, off, size in files:
            if not name.lower().endswith('.nca') or size < 0xC00:
                continue
            f.seek(off); hdr = xts_dec(hk, f.read(0xC00))
            if hdr[0x200:0x204] not in (b'NCA3', b'NCA2'):
                raise ValueError('no puedo descifrar la cabecera NCA (¿prod.keys de otra consola o archivo dañado?) | '
                                 'cannot decrypt the NCA header (wrong prod.keys or damaged file?)')
            tid, ctype = struct.unpack_from('<Q', hdr, 0x210)[0], hdr[0x205]
            if ctype == META:
                metas.add(tid)
            elif ctype in (DATA, PUBLIC_DATA):
                datas.add(tid)
    ids = ','.join(f'{t:016x}' for t in sorted(metas)) or '-'
    if metas == {BASE}:
        return 'base', ids
    if metas == {UPDATE}:
        return 'update', ids
    if metas == {WARLOCK} and WARLOCK in datas:
        return 'warlock', ids
    return 'other', ids


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--keys', required=True)
    ap.add_argument('packages', nargs='+')
    a = ap.parse_args()
    hk = load_header_key(a.keys); bad = 0
    for p in a.packages:
        try:
            role, ids = ident(p, hk)
        except (OSError, ValueError, struct.error) as e:
            role, ids = 'error', str(e).replace('\t', ' '); bad = 1
        print(f'{role}\t{ids}\t{os.path.abspath(p)}', flush=True)
    sys.exit(bad)


if __name__ == '__main__':
    main()
