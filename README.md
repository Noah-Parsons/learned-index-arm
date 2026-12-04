# Learned indexes on ARM

Do open-source learned index structures give correct answers on ARM processors, 32-bit and
64-bit? They are developed and benchmarked on x86-64 servers. This study tests four of them
on 32-bit ARM (a Raspberry Pi Model B+, ARMv6), 64-bit ARM (a Raspberry Pi 5, Cortex-A76)
and x86-64, and traces every failure to its cause.

| Library | Paper | Commit tested |
|---|---|---|
| RadixSpline | Kipf et al., aiDM 2020 | ab96aa5 (2021-05-13) |
| CHT (Compact Hist-Tree) | Crotty, CIDR 2021 | 8b6f7b3 (2021-07-17) |
| ALEX | Ding et al., SIGMOD 2020 | 4370da6 (2024-03-12) |
| PGM-index | Ferragina and Vinciguerra, PVLDB 2020 | c6fcf3d (2024-11-28) |

## Method

`harness/lidiff.cpp` builds one index on sorted unique keys and checks it against
`std::lower_bound`: for every query, the true position must lie in the range the index
returns (ALEX returns a position, which must equal it). Queries are every fourth stored key,
the same number of random keys between the smallest and largest stored key, and both end keys.

- Key types: 32-bit and 64-bit unsigned.
- Key sets: `uniform`, `clustered` (runs of 1000 keys, 7 apart, at random places), `dense`
  (consecutive), `skewed` (lognormal), `narrow` (clustered, all keys below 2^32).
- Sizes: 300,000 and 1,048,576 keys.
- Each library is also built with the undefined-behaviour sanitizer
  (`-fsanitize=undefined,float-cast-overflow`), which reports every overflowing conversion,
  out-of-range shift and similar, with its source line.

Variants: each library as released; RadixSpline, CHT and PGM-index with the fixes in
`fixes/`; PGM-index with only the 128-bit half of its fix (`pgm-i128`); and ALEX with
`shim/x86intrin.h`, a three-function stand-in for the x86 header ALEX includes, so that its
logic can be tested off x86 at all.

## Running it

```
scripts/fetch.sh            # clone the four libraries at the commits above; make fixed copies
scripts/build.sh            # build every variant for this machine
scripts/run.sh              # run the matrix; resumable (stop with Ctrl+C, rerun to continue)
scripts/run.sh "" quick     # a short check first (100,000 keys only)
```

Results go to `results/<hostname>/`: `matrix.txt` (one line per cell: variant, key type, key
set, size, return code, wrong answers and the first wrong one, search time), `ubsan.txt` (the
sanitizer's reports per cell) and `machine.txt`.

## Results so far (emulation, as of 3 December 2026)

From x86-64 natively and both ARMs under QEMU: 180 cells per platform, in
`results/emulation/`. These still need confirming on the real chips, which is what the
Raspberry Pi runs are for.

- **CHT on 32-bit ARM:** all 20 cells fail. With 32-bit keys, an assertion fails while
  building (10 of 10). With 64-bit keys, it crashes (6) or gives wrong ranges for almost
  every query (4). The sanitizer reports shift exponents of about 2^32 in `cht/builder.h`
  and `cht/cht.h`.
- **PGM-index on 32-bit ARM:** as released, it does not compile. With only the 128-bit
  half of the fix, 64-bit clustered keys give wrong ranges (74,980 of 150,002 queries at
  300,000 keys). The sanitizer reports `double` values of about 10^16 converted to a 32-bit
  `size_t` at `pgm/pgm_index.hpp:259`.
- **ALEX:** as released, it does not compile on either ARM. With the shim, dense 64-bit keys
  give wrong answers on 32-bit ARM (3,100 at 300,000 keys) and on 64-bit ARM (505 at
  1,048,576 keys); x86-64 at -O2 gives none. On every platform, including x86-64, the
  sanitizer reports `int` conversions of out-of-range values and of NaN in its model
  (`alex_base.h:79`, `alex_fanout_tree.h:140`), plus a negation of the minimum 64-bit integer
  (`alex_base.h:170`). The conversions are undefined, and x86 and ARM resolve them
  differently, which is the likely cause of the ARM-only wrong answers.
- **RadixSpline:** correct everywhere. On 32-bit ARM its `__builtin_clzl` call sees only the
  low 32 bits of the key range, so it picks a poorer radix table. Under emulation, search
  over 1,048,576 dense 64-bit keys took 710 ns as released against 511 ns fixed; the real
  B+ will measure the cost properly.
- The sanitizer runtime crashes under 64-bit ARM emulation, so 64-bit ARM sanitizer
  results will come from the Raspberry Pi 5.

| Library | x86-64 | 64-bit ARM | 32-bit ARM | Cause |
|---|---|---|---|---|
| PGM-index | correct | correct | **does not compile**; with the 128-bit fix only, **wrong ranges** | `__int128` missing on 32-bit targets; `double` converted to a 32-bit `size_t` out of range (undefined) |
| CHT | correct | correct | **assertion failure** (32-bit keys), **crashes or wrong answers** (64-bit keys) | `__builtin_clzl` on a 64-bit value: `long` is 32 bits |
| RadixSpline | correct | correct | correct, but slower when 64-bit keys lie below 2^32 | same `__builtin_clzl` pattern; it only chooses a tuning parameter |
| ALEX | correct at -O2 | **does not compile**; with the shim, **wrong answers** (dense keys) | **does not compile**; with the shim, **wrong answers** (dense keys) | x86-only intrinsics; model predictions convert out-of-range and NaN `double` values to `int` (undefined; x86 and ARM differ) |

With the fixes in `fixes/`, PGM-index, CHT and RadixSpline give correct answers in every
cell on all three platforms.

Reported upstream: PGM-index (issue and pull request, December 2026).
