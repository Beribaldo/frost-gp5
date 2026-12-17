# Efficiency audit: DSP CPU and overlay pools (2026-12-17)

Image read: `71d4b5b2` (0.2.1-F1216D, what the pedal runs).
- No production code changed. Nothing flashed, nothing pushed.
- The only A/B test ran on a copy of the tree in the scratchpad. `git status` stays clean apart from the reports in `docs/`.

Emulator numbers are **instructions or estimated cycles in Unicorn, not pedal cycles**. To compare them with `load_budget.h` I use the ratio measured on the pedal for RAT: 36,789 cycles for 10,289 instructions, 3.58 cycles per instruction.
- The ratio is not uniform:
  - GAIN came out 3.6x low: its per-slot fixed cost is not in the emulator.
  - SPLIT came out 1.5x low.
  - BREAK came out about 25 % high.
- So the emulator ranks effects, but only the pedal decides the cost.

Block deadline: 278,494 cycles. Admission budget: 230,000, including the base of 19,000.

## 1. CPU

### 1.1 The 15 most expensive in `load_budget.h`

| # | Effect | Module | Budget | % of block | Source of the cost | Emulator ×3.58 (worst block) |
|---|---|---|---:|---:|---|---:|
| 1 | OCTAVE (28) | pog | 119,400 | 42.9 % | old pedal value × emulator ratio | — (pitch_arm_bench) |
| 2 | REVERB (8) | resident | 111,700 | 40.1 % | old pedal value × 1.669 (emulator), **not measured** | — |
| 3 | SL-100 (61) | sl100 | 81,000 | 29.1 % | pedal 2026-11-25 | — |
| 4 | NAM (33) | fcm | 78,000 | 28.0 % | pedal 2026-11-30 | — |
| 5 | CLEARCOAT (75) | clearcoat | 76,200 | 27.4 % | emulator × TAPE, **not measured** | — |
| 6 | UK-800 / CALI / BROWN (49-51) | ampheads | 73,100 | 26.2 % | pedal | — |
| 7 | ENSEMBLE (106) | ensemble | 72,000 | 25.9 % | **static count, never measured** | **56,100** |
| 8 | VERBITY2 (73) | verbity2 | 67,300 | 24.2 % | emulator, **not measured** | — |
| 9 | BASSDRV (100) | bassdrv | 63,700 | 22.9 % | emulator | 63,700 |
| 10 | FREEZE (70) | freeze | 63,000 | 22.6 % | emulator (the pedal value is from the old FREEZE) | — |
| 11 | PITCHDLY (96) | pitchdly | 60,500 | 21.7 % | emulator | 60,700 |
| 12 | DROP (34) | drop | 46,600 | 16.7 % | old pedal value × emulator ratio | — |
| 13 | FRACTURE (94) | fracture | 46,100 | 16.6 % | emulator | 46,100 |
| 14 | FLUTTER (107) | flutter | 44,000 | 15.8 % | **static count, never measured** | **20,900** |
| 15 | BLAST (65) | drives2 | 43,900 | 15.8 % | pedal 2026-11-30 | — |

### 1.2 Mismatches

- **Too high: four effects costed with a static count, never measured.**

  | Effect | Budget | Emulator ×3.58 | Over |
  |---|---:|---:|---:|
  | FLUTTER | 44,000 | 20,900 | ×2.1 |
  | FORMANT | 42,000 | 23,300 | ×1.8 |
  | NASTY | 36,000 | 23,800 | ×1.5 |
  | ENSEMBLE | 72,000 | 56,100 | ×1.3 |

  Together that is about **70,000 cycles reserved too many** in a chain that has all four. They refuse chains that would fit.
- **Possibly too low** (emulator ×3.58 above the budget; they were scaled with TAPE's ratio, 3.0–3.4):
  - SPRING: 42,000 against 51,400.
  - FACE: 35,300 against 41,600.
  - BIG PI: 30,800 against 36,400.
  - ACOUST: 28,900 against 35,700.
  - BBD: 19,000 against 23,100.
  - VIBE: 21,500 against 26,200.
  - HLPF: 18,500 against 22,000.
  - TAPE: 28,200 against 31,500.

  This is not conclusive: BREAK measured on the pedal shows that ×3.58 overestimates heavy kernels. But small kernels and routing ones (GAIN, SPLIT) come out higher on the pedal than in the emulator.
- **Not measured on the pedal and large:** REVERB, OCTAVE, DROP, CLEARCOAT, VERBITY2 and FREEZE. A wrong cost here moves the budget by tens of thousands of cycles.
- **Recommendation:** a pedal session with `tools/record_slot_load.py` (each effect alone, while playing), measuring first the four static-count ones and the six large ones. Change `load_budget.h` only with those numbers, as the standing rule says.

### 1.3 `frost_knobs_changed`

- It is used in 4 files only: `drives.c` (5 kernels), `dynamics.c`, `bassamp.c` and `frost_dsp.h` (the definition).
- The other effects recompute their per-block coefficients every block (exp2, dB to gain, onepole).
- The gain per effect is a few hundred instructions per block: under 1 % of a 20–70k effect. It is worth it only in a kernel that recomputes many transcendentals per block. **Low priority.**

## 2. Shared modules

| Module | Bytes in pool | Inside (bytes per symbol) | Split? |
|---|---:|---|---|
| `ampheads` (45-51) | 4,440 | `frost_amphead_block` 3,980 + `frost_head_mean_slow` 420 + 34 (+248 alignment gap, not copied) | **Per amp: no gain.** All 7 run the same code; the voice is a table of 12 parameters in dsp-data. |
| `bass` (66, 85-87) | 4,216 | `bassamp_block` 1,560 + `ba_band` 368, `suboct_block` 940, `bass_sample` 648, `basswah_block` 592, 4 × 34 | **Yes.** See below |
| `voice` (89-90) | 1,712 | `exciter_block` 1,006, `deess_block` 632, 2 × 34 | Yes, modest |

**`ampheads`:**
- The real difference is that clean voices use one clip stage and lead voices three.
- A clean/lead split (2 modules, +1 row) would make the clean module smaller. I estimate ~1–1.5 KB less, but it needs a test build to know.
- `frost_head_mean_slow` (420 B) is the ADAA tail for large jumps. It could go out of the pool like the `_aa_slow` helpers, which already did. But first measure how often it runs on a high-gain voice: in flash every cold call costs ~2.4k cycles per line.
- Moving the common core to resident flash: **no**. It is the per-sample loop.

**`bass` split in 4** (+3 rows, 84/108). Pool bytes when only that effect is used:

| Effect | Today | Alone | Freed |
|---|---:|---:|---:|
| BASS | 4,216 | ~648 | ~3,570 |
| BASSAMP | 4,216 | ~1,968 | ~2,250 |
| SUBOCT | 4,216 | ~976 | ~3,240 |
| BASSWAH | 4,216 | ~632 | ~3,590 |

With all 4 in the same chain the total stays the same (~4,224).

**`voice` split in 2** (+1 row): DEESS alone takes ~672 (−1,040), EXCITER alone ~1,040 (−672).

**Other duplicated code:** `pog` and `drop` each carry their own copy of the pitch shifter (`*_ps_search`, `_ncc`, `_splice`, `_input`, ~2.3 KB each). Joining them helps only a chain that uses both. Not worth it.

### 2.4 Admission

I simulated admission in the scratchpad with:
- the sizes from `tools/overlay_bytes.json`;
- the two pools of 10,496 and 7,168 B, with the exact split search;
- the 230,000 budget;
- one delay, one reverb and 3 modulation workspaces.

With the `bass` and `voice` split there are **~1,900 chains of 3–6 effects** that today fail with `FROST_SLOT_CHAIN_FULL` but pass both CPU and workspaces, and would fit afterwards. Examples:

| Chain | Pool today → after | CPU |
|---|---|---:|
| UK-800 + SUBOCT + NAM + SHIMMER | 18,904 → 15,664 | 223,800 |
| UK-800 + BASSWAH + NAM + LOFI | 19,104 → 15,520 | 204,400 |
| US-DLX + BASSWAH + OCTAVE + LOFI | 16,864 → 13,280 | 211,900 |
| BASS + NAM + DROP + LOFI + DEESS | 19,024 → 14,416 | 208,300 |
| BASSAMP + DROP + LOFI + FREQOUT + DEESS + RICOCHET | 17,568 → 14,280 | 210,800 |

Several fail with less than 17,664 B in total: no split between the two pools fits them. Taking only `frost_head_mean_slow` (−424) out of `ampheads` unblocks 117 chains, among them UK-800 + SUBOCT + NAM + DUALECHO (17,208 → 16,784).

## 3. `_aa` clippers and cold helpers

### 3.1 A/B measured (emulator, `block_arm_bench.py`)

Method:
- On a copy of the tree, `frost_soft/hard/germanium_clip_aa` became a far call (`FROST_FAR`) to the `_call` versions that already live in LARGE.
- Germanium has no `_call` in the firmware; I made one in the copy.
- Compared with the inline tree (the current one).

| Module | Pool bytes, inline → far | Saved | Worst block, inline → far (instr) | Extra cycles |
|---|---:|---:|---:|---:|
| rat (RAT) | 1,556 → 836 | **720** | 10,601 → 11,471 | **+8 to +11 %** |
| muff (BIG PI) | 1,060 → 384 | 676 | (not in the bench) | — |
| bb (BREAK) | 1,184 → 544 | 640 | 11,520 → 12,262 (DIST) | +1 to +6 % |
| vintage_fuzz (FACE) | 836 → 424 | 412 | 15,083 → 16,432 | **+9 %** |
| havoc | 1,484 → 1,036 | 448 | 8,970 → 9,102 | +1.5 % |
| voice (EXCITER) | 1,712 → 1,320 | 392 | 8,197 → 8,237 | +0.5 % |
| timmy | 1,200 → 852 | 348 | +3 to +4 % (CLEAR, measured 2026-12-17) | — |

The output lives in `build/block/bench-aa-far.txt`.

**Verdict:**
- **Not worth it on the drives that clip on every sample** (RAT, FACE, BREAK DIST): about +1,000–1,350 instructions per block, ≈ +3.5–4.8k pedal cycles, to save 400–700 B.
- **It is worth it on EXCITER and HAVOC** (not on TIMMY: +3–4 % measured on 2026-12-17, over the 2 % limit): −390 to −450 B for +0.5–1.5 %.
- Part of the cost is that the `_call` versions are compiled `-Os` (FROST_COLD). An `-O2` version would need room in LARGE, and there is none.

### 3.2 Per-block or cold helpers in the heavy overlays

| Module | Size | Candidates to leave the pool | Saved |
|---|---:|---|---:|
| fcm (NAM) | 5,472 | `fcmi_reset` 178 + `fcmi_set_lite` 130: on reset and on a LITE change only, not per block | **~312** |
| lofi, shimmer, clearcoat | 4,972 / 4,772 / 4,136 | One monolithic `*_block` (the setup is inlined). Separating the per-block setup would mean splitting the function; I estimate 100–300 B each, but it needs a test build. | ? |
| pog / drop | 3,232 / 2,648 | `*_ps_search`, `_ncc`, `_score` run every 8 samples (coarse search): **not cold**. | 0 |

These would go to `FROST_XCODE`: code that runs directly from dsp-data flash and is reached through a far pointer. That is the existing mechanism for cold code. It costs **no resident flash**, which keeps its 10,452 B free.

## 4. Build hygiene

Today nothing ties `tools/overlay_bytes.json`, `web/effects.json` and `engine/load_budget.h` to the built ELF. On 2026-12-16 they were out of step: 65 modules in the JSON against 81 in the image, and effects without `code`. Proposal, in order of cost:
1. **Firmware CI** (`.github/workflows/firmware.yml`, after "Build the release image"): run `tools/overlay_bytes.py` on the image and fail if it differs from `tools/overlay_bytes.json`. It is cheap and needs no compiler.
2. In the same job, run `tools/export_effects.py` to a temp file and compare it with `web/effects.json`. The job already has clang.
3. A host test that requires, for every non-empty type, `load > 0` and `code` present, except for the resident types, which would be listed. It would also cover the "no `code`" case of FILTRAMP and 105-108 that happened.
4. In `load_budget.h`, a tag per entry (pedal / emulator / static) that the test can read. Then a release refuses "static" costs.

## 5. Prioritized actions

| Priority | Action | Estimated gain | Cost | Risk |
|---|---|---|---|---|
| 1 | Measure on the pedal (`record_slot_load.py`, while playing) FLUTTER, FORMANT, NASTY, ENSEMBLE, then REVERB, OCTAVE, DROP, CLEARCOAT, VERBITY2, FREEZE; update `load_budget.h` with those numbers | up to ~70k cycles less reserved in chains with 105-108; real costs for the 6 largest | 0 code; a pedal session | none in code; a cost that comes out higher refuses chains that load today |
| 1 | Split `bass` into 4 modules (like FORMANT in step 1) | −2.2 to −3.6 KB of pool per bass effect; ~1,900 combinations unblocked (with `voice`) | +3 rows (84/108); 0 resident flash; 0 state | low: placement only; IDs, parameters and presets unchanged |
| 2 | Split `voice` into DEESS / EXCITER | −672 / −1,040 B of pool | +1 row | low |
| 2 | `fcmi_reset` + `fcmi_set_lite` to `FROST_XCODE` | −312 B of NAM pool (the largest module) | ~312 B of dsp-data | low: cold code; check NAM LITE switching |
| 2 | Far call of the `_aa` clipper only in EXCITER, HAVOC (TIMMY measured +3–4 %: left as is) | −390 to −450 B of pool each | +0.5–1.5 % cycles of the effect | low |
| 3 | `ampheads` clean/lead (2 modules) | est. −1 to −1.5 KB for the clean voices | +1 row; test build to measure | medium: two copies of the kernel that must stay identical |
| 3 | `frost_head_mean_slow` out of the pool | −424 B (117 chains) | dsp-data | **measure first** how often it runs: cold flash on the lead voices |
| 3 | CI check for `overlay_bytes.json` / `effects.json` / costs | avoids admission errors in the web | CI time | none |
| 3 | `frost_knobs_changed` in more kernels | <1 % per effect | code per effect | bit-exact if the cache follows the existing pattern |
| — | Far call of the clipper in RAT, FACE, BREAK, BIG PI | −400 to −720 B | **+8–11 %** of the effect | **not recommended** |
| — | Split `ampheads` per amp, or move its core to resident flash | 0 / negative | — | not recommended |
