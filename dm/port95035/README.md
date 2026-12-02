# dm/port95035 — game 3.4.95035 (Switch 1.0.35.0)

Upstream d2r-mobile is written for game 3.3.94012 (Switch 1.0.34.0): it reaches into the game's `main` module with
literal offsets, and its rewriter (`dm/tools/patch_nso.py`) carries cuts, observation points and parameters for that
build. This directory ports a pristine upstream tree to 3.4.95035 mechanically.

What changed between the two builds, measured on the two `main` images:

- `sdk` and `subsdk0` are byte-identical; only `main` changed (+28 KB of code on 27 MB).
- 99.5 % of `main`'s instructions match one for one (PC-relative immediates aside); code below 0x243844 did not move.
- No struct layout changed (no field offset in the host code needed a new value).

Files:

| File | What it is |
|---|---|
| `addrmap.tsv` | 3.3 → 3.4 address map of `main` (text runs with their delta; data runs from matched adrp+add/ldr pairs) |
| `gen_addrmap.py` | regenerates `addrmap.tsv` from the two decompressed `main` images (`dm/tools/nso.py`) |
| `xlate.py` | `T(addr)` → (new address, `exact` / `near` / None) |
| `sites.tsv` | the decision for every main-range literal in code (not comments) of the ported files: new literal or `KEEP` |
| `text.tsv` | plain replacements: version strings, build ID, hashes, PC-relative instruction words, embedded shader offsets |
| `port.py` | `apply <tree>` rewrites a tree in place; `check <tree>` lists literals the tables do not decide yet |

How it was checked:

- Every cut, observation point and parameter of the rewriter asserts the original bytes at its 3.4 address; the
  ported `patch_nso.py` runs clean on the 3.4.95035 `main` (62 cuts, 21 observation points, 7 parameters, 43 gates).
- Independent cross-check with D2R-Rakanishu (N1v0k), which ported an earlier upstream to 3.4.95035 by hand: all 43
  cuts the two have in common are byte-identical, all 21 observation points are identical, and 1067 of the host-code
  addresses that both use agree (the remaining few were mispairings of the source alignment, checked by hand).

Updating to a new upstream: check out upstream, `port.py check .` lists the new literals with a proposed
translation; add the reviewed lines to `sites.tsv` (or `text.tsv`), then `port.py apply .`.
