# Memory audit: room for new effects (image 0684f8fe)

**Date:** 2026-12-16
**Branch:** `integrate/todo-20261216` (3e96fdb). The image was built from 722847e plus a test-only commit.
**Image:** 0684f8fe, 0.2.1-F1216C, 109 types (0..108).
**Sources:**
- `build/audit/dsp.elf`, `platform/nds32/out/app.elf` and `app.map`, and the linker scripts (`platform/dsp/link.ld`, `platform/nds32/start/app.ld`), all from `/root/frost-work/gp5-release-20261216-211000`.
- For comparison, the build of faee79f2 (F1216, 105 types) in `gp5-release-20261216-024402`.
- Struct sizes come from `sizeof` with the same compiler and the same flags. They agree with the ELF: `frost_chain` measures 15,184 B on both sides.

This is a measurement only. No source code was changed, nothing was flashed and nothing was pushed.

> **Correction to the earlier report.** The build prints "GP5_LARGE 92,452 of 124,928 bytes". That figure only counts the `.large` section and leaves out `.lcode` (the code that runs from LARGE, 32,464 B). The actual LARGE region is **124,916 of 124,928 B used: 12 B free**. It is not at 74%.

---

## Summary

| Region | Size | Used | Free | Is it the limit? |
|---|---:|---:|---:|---|
| DSP resident flash (0x4400..0x10348) | 48,968 | 38,516 (78.7%) | 10,452 | No |
| DSP dsp-data / XFLASH (0x14000, window 0x55028) | 348,200 | 188,224 | 159,976 | No |
| DSP VARS (0x20000E00..0x20005C00) | 19,968 | 19,812 | 156 | **Yes**, for new globals |
| DSP LARGE (0x10000000..0x1001E800) | 124,928 | 124,916 | **12** | **Yes**, for any table that grows |
| Overlay module table | 80 rows | 80 | **0** | **Yes**: a new module has to join a family |
| Effect IDs with reserved DSP RAM | 120 | 109 | **11** | **Yes** |
| Slot state union | 152 B | — | — | Yes: growing it moves `frost_chain` |
| Controller app flash (up to STORE 0x160000) | 1,376,256 | 216,368 | 1,159,888 | No |
| Controller RAM (0x20004000..0x20047FE0) | 278,496 | 92,976 | 185,520 | No |

**How many fit (point 5):** 11 new IDs, whether they are remixes or medium-sized effects. Beyond that, LARGE has to be freed first.

**Remixes as a MODE switch:** they need neither an ID nor a module, so their limits are different: the 10 parameters, the 152 B of state, and how much the host module grows.

---

## 1. DSP RAM

### 1.1 Linker limits (`platform/dsp/link.ld`, `gp5_dsp.h`)

| Range | Use |
|---|---|
| 0x20000000..0x20000DFF | Reserved: the tick patcher copies the resident's RAM image here |
| 0x20000E00..0x20005BFF | **VARS**: `.data` + `.bss`, 19,968 B |
| 0x20005C00..0x20006BFF | **Stack**, 4 KB, its own region (it does not share VARS) |
| 0x20006C00..0x20007FFF | Platform: RX buffer, patcher, frame log, status (GP5_CYCLES_* at 0x20007F74) |
| 0x10000000..0x1001E7FF | **LARGE**: `.lcode` (pinned at 0x7ED0) followed by `.large` |
| 0x1001E800..0x1001FFFF | Platform: audio DMA |

- VARS is used up to `__bss_end` = 0x20005B64, which gives 19,812 B. That leaves **156 B free** (the build log reports 19,808).
- `.data` takes 2,964 B (0x20000E00..0x20001994). **All of it is code copied to RAM** (`t`/`T` symbols and veneers). There is no data object in `.data`.
- So no table in `.data` should be const: they all already are. The large tables (`frost_effects`, `frost_params_*`, `frost_load_cost`) are in flash or XFLASH.

### 1.2 Largest symbols in VARS

The DSP is a single translation unit (`responder.c` includes everything). The file column is where each symbol is defined.

| # | Symbol | Bytes | Type | File |
|---:|---|---:|---|---|
| 1 | frost_modulation_pool | 13,872 | bss (3 × FrostModulation 4,624) | firmware/dsp/firmware.h |
| 2 | frost_link_tx | 1,076 | bss (1,024 B ring) | firmware/dsp/link_tx.h |
| 3 | frost_load | 908 | bss (telemetry) | firmware/dsp/timing_watch.h |
| 4 | frost_chain_commit_route | 852 | RAM code (.data) | engine/chain.c |
| 5 | frost_slots_command | 660 | RAM code | firmware/protocol/slots.c |
| 6 | frost_slots_apply | 460 | RAM code | firmware/protocol/slots.c |
| 7 | frost_timing | 448 | bss (telemetry) | firmware/dsp/timing_watch.h |
| 8 | frost_slot_command_ram | 376 | RAM code | firmware/dsp/firmware.h |
| 9 | send_frame | 244 | RAM code | firmware/dsp/control_service.inc |
| 10 | frost_chain_set | 134 | RAM code | engine/chain.c |
| 11 | frost_tuner | 80 | bss | firmware/dsp/firmware.h |
| 12 | frost_service | 68 | bss | firmware/dsp/timing_watch.h |
| 13 | frost_chain_enable | 58 | RAM code | engine/chain.c |
| 14 | line_output | 56 | bss | firmware/dsp/firmware.h |
| 15 | slot_protocol | 44 | bss | firmware/dsp/firmware.h |
| 16 | frost_link_rx | 44 | bss | firmware/dsp/firmware.h |
| 17 | frost_ir_rx | 32 | bss | firmware/dsp/ir_files.h |
| 18 | frost_input_meter | 24 | bss | firmware/dsp/firmware.h |
| 19 | frost_global_eq | 24 | bss | firmware/dsp/global_eq.h |
| 20 | frost_effect_find | 24 | RAM code | engine/effect.c |
| 21 | frost_output_meter | 20 | bss | firmware/dsp/firmware.h |
| 22 | finite_float | 18 | RAM code | firmware/dsp |
| 23 | frost_chain_transition | 10 | RAM code | engine/chain.c |
| 24–25 | frost_ovl_loaded_inv, frost_ir_fft_bindings | 8 + 8 | bss | firmware.h / effects/cabinet_ir/ir.c |

There are also eight 8 B veneers to LARGE (64 B).

### 1.3 Per-slot state and slots

- `FROST_SLOT_COUNT` = **9**. Each `FrostInstance` is **256 B**: type 4 + target 40 + current 44 + wet 8 + **union 152** + policy 8.
- `FrostEffectState` (the union) is **152 B**.
- `frost_chain` (LARGE) is 15,184 B:
  - 9 slots: 2,304 B.
  - `ir_pool`: 2 × FrostIR of 4,104 = 8,208 B.
  - `pending_preset`: 4,512 B, of which 4,096 are IR coefficients.
  - The rest: 160 B.
- If one union member grows by Δ bytes, `frost_chain` grows by 9 × Δ and moves every LARGE address after it. LARGE has 12 B free.

The 10 largest members, which set the size of the union:

| # | Member | Bytes |
|---:|---|---:|
| 1 | shimmer | 152 |
| 2 | bassdrv | 148 |
| 3 | ge9 | 144 |
| 4 | verbity2 | 140 |
| 5 | lofi | 136 |
| 5 | bassamp | 136 |
| 7 | amphead | 120 |
| 8 | octave | 116 |
| 8 | freeze | 116 |
| 10 | drop | 112 |
| 10 | drive2 | 112 |

105-108 for comparison: formant 68; nasty, ensemble and flutter are smaller. A new effect may use **up to 152 B** of state at no cost. Its buffers have to go in a workspace class:

| Class | Size | How many |
|---|---:|---:|
| delay | 44,224 B | 1 |
| modulation | 4,624 B | 3 |
| reverb | 11,292 B | 1 |

---

## 2. Controller

### 2.1 Real limits

**Flash**
- The app is linked from 0x10000.
- `app.ld` allows 0x168000, which matches the loader's `MAX_LEN`. But the controller's own STORE area starts at **0x160000** (`hal/flash.h`), and Valeton's presets are at 0x170000.
- So the real ceiling is 0x10000..0x160000 = **1,376,256 B**.
- Used 216,368 B (text 88,656 + rodata 127,712). **Free 1,159,888 B (84%).**

**RAM**
- `.data` + `.bss` run from 0x20004000 to `_end` 0x2001AB30: **92,976 B used**.
- From there to 0x20047FE0 (the hand-over mark) there is nothing: **185,520 B free**. There is no heap.
- The stack lives below 0x20004000 (16 KB, separate). The BLE exchange memory is at 0x20048000 and above.

### 2.2 Breakdown of the +2,720 B (faee79f2 → 0684f8fe)

The app grew by 2,724 B in sections: text +332, rodata +2,392, data 0. Between those two images, BT "Frost", the tuner, tap on REVERSE and RAIN/JOIN also came in. Their code accounts for almost all of the text.

| Item | Bytes | From 105-108? |
|---|---:|---|
| `frost_control_effects`: 4 rows × 532 B | +2,128 | yes |
| Effect name, unit and label strings (merged `.rodata.str`, no symbol) | ≈ +220 (remainder) | yes, estimated |
| `names.5631` (a pointer per effect) | +16 | yes |
| `frost_labels_formant` | +12 | yes |
| `CSWTCH.1189` (a `switch` turned into a table) | +9 | probably |
| `frost_picker_types` (one byte per type) | +4 | yes |
| text: fw_editor_reply +124, fw_para_push +52, tap_apply +30, gp5_ble_irq +24, foot_hold_tick +10, … | +332 | no (BT, tap, foot) |
| JSON | 0 | `effects.json` is only for the web, not in the firmware |

**Cost of one effect in the controller:** about 532 B of table plus 50–100 B of strings, so about 600 B. The controller has room for more than 1,000 effects.

### 2.3 Catalog structs (`engine/control_catalog.h`, `engine/metadata.h`)

```c
typedef struct { const char *name; float minimum, maximum, initial; unsigned flags; } FrostParameter;          // 20 B
typedef struct { const char *name, *unit; int minimum, maximum, step, initial, scale;
                 const char *const *labels; } FrostControlParameter;                                          // 32 B
typedef struct { const char *short_name,*name; unsigned count;
                 FrostControlParameter p[FROST_PARAMETERS];    // 10 × 32
                 FrostParameter dsp[FROST_PARAMETERS];         // 10 × 20
               } FrostControlEffect;                                                                          // 532 B
```

**Duplication:**
- `dsp[]` repeats, in float form, the range already in `p[]`: min, max, initial and scale. It is the same information as the DSP's `frost_params_*` (109 arrays, 10,060 B in the DSP's XFLASH).
- **Fixed array of 10.** The 109 effects use 503 parameters in total:

  | Parameters | Effects |
  |---:|---:|
  | 1 | 1 |
  | 2 | 9 |
  | 3 | 26 |
  | 4 | 26 |
  | 5 | 11 |
  | 6 | 17 |
  | 7 | 11 |
  | 8 | 6 |
  | 10 | 2 |

  The empty entries take **30,524 B of the 57,988 B** in the table.
- `frost_font` and `font` are both 295 B, but their contents differ: **they are not duplicates**.

---

## 3. Overlays

### 3.1 Module table

- **Flash:** `frost_ovl_modules[]` in XFLASH is 80 × 16 B = 1,280 B (type, start, end, entry). `frost_ovl_block_rows` takes 876 B.
- **RAM:** `frost_ovl_plan_cache` in LARGE (pinned at 0x1001C2FC) is 1,252 B:

  | Field | Bytes |
  |---|---:|
  | index[120] | 120 |
  | modules[80] × 8 B | 640 |
  | first | 4 |
  | placed + copy_mask (128 bits each) | 32 |
  | loaded_inv_high | 8 |
  | at[80] × 2 B | 160 |
  | **unused[72]** | **288** |

  Each module costs **10 B of RAM** (8 for the row, 2 for `at`) and 16 B of XFLASH.
- **Occupancy: 80 of 80** (`FROST_MODULE_CAPACITY` 80). That is why FORMANT went into FILTRAMP's module.
- **What raising `FROST_MODULE_CAPACITY` would involve:**
  - RAM: `unused[72]` has room for **28 more modules** (288 ÷ 10) without moving `preset_transfer` or `frost_ovl_pool2`.
  - The masks are 128 bits, so the static assert allows up to 127.
  - Flash: 16 B per row in XFLASH, with plenty of room.
  - Protocol: nothing changes.
  - Tools: the module list in `tools/prepare_gp5.py` (it must match `FROST_OVL_MODULES`), the asserts on pinned addresses, `tests/test_overlay_admission.py` and `test_overlay_planner.py`, `tools/overlay_bytes.py` and `web/dsp_cost.js` (it repeats the admission split).
  - Another limit to watch: `FrostOvlRow.start8` is u16, so a module must be linked below 0x80000. XFLASH ends at 0x69028, which is fine.

### 3.2 Overlay window and admission rule

- Two pools:

  | Pool | Bytes | Where |
  |---|---:|---|
  | `frost_ovl_pool` | 10,496 (+32 unused) | 0x10008078 |
  | `frost_ovl_pool2` | 7,168 | 0x1001CBE0 |

  That is 17,664 B in total.
- The size of each module is rounded up to 8. Modules shared by several slots count once.
- A chain is admitted if the sum fits in pool 1, or if some subset of its modules fits in pool 2 (≤ 7,168) and the rest fits in pool 1 (≤ 10,496). The search is exact, in Gray order. A module never crosses from one pool into the other.
- So the largest module that can be admitted is 10,496 B. The largest today is FCM (5,604 B).

### 3.3 Modules from largest to smallest (bytes in XFLASH; 124,700 B in total)

| # | Module | Bytes | Effects |
|---:|---|---:|---|
| 1 | fcm | 5,604 | FCM |
| 2 | lofi | 4,972 | LOFI |
| 3 | shimmer | 4,772 | SHIMMER |
| 4 | ampheads | 4,684 | DELUXE, TWIN, AC30, JC120, JCM800, RECTIFIER, 5150 |
| 5 | bass | 4,216 | BASS, BASSAMP, SUBOCT, BASSWAH |
| 6 | clearcoat | 4,136 | CLEARCOAT |
| 7 | pog | 3,232 | POG (octave) |
| 8 | filtramp | 3,112 | FILTRAMP, FORMANT |
| 9 | dualecho | 3,076 | DUALECHO |
| 10 | verbity2 | 2,784 | VERBITY2 |
| 11 | freeze | 2,760 | FREEZE |
| 12 | drop | 2,644 | DROP |
| 13 | pitchdly | 2,612 | PITCHDLY |
| 14 | duckverb | 2,416 | DUCKVERB |
| 15 | bd2 | 2,400 | BD2 |
| 16 | freqout | 2,328 | FREQOUT |
| 17 | distplus | 2,284 | DISTPLUS |
| 18 | dd3 | 2,232 | DD3 |
| 19 | clipper | 2,168 | CLIPPER |
| 20 | sl100 | 2,120 | SL100 |
| 21 | tape | 2,056 | TAPE |
| 22 | reverse | 2,052 | REVERSE |
| 23 | klon | 2,040 | KLON |
| 24 | fz2 | 1,964 | FZ2 |
| 25 | ocd | 1,928 | OCD |
| 26 | fracture | 1,928 | FRACTURE |
| 27 | voice | 1,712 | DEESS, EXCITER |
| 28 | bassdrv | 1,700 | BASSDRV |
| 29 | ricochet | 1,684 | RICOCHET |
| 30 | ensemble | 1,652 | ENSEMBLE |
| 31 | mt2 | 1,600 | MT2 |
| 32 | autowah | 1,560 | AUTOWAH |
| 33 | rat | 1,556 | RAT |
| 34 | hm2 | 1,488 | HM2 |
| 35 | havoc | 1,484 | HAVOC |
| 36 | dm2 | 1,392 | DM2 |
| 37 | acoustic | 1,376 | ACOUSTIC |
| 38 | tapesat | 1,232 | TAPESAT |
| 39 | timmy | 1,200 | TIMMY |
| 40 | nasty | 1,184 | NASTY |
| 41 | bb | 1,184 | BLUESBREAKER |
| 42 | glitch | 1,180 | GLITCH |
| 43 | tapestop | 1,124 | TAPESTOP |
| 44 | pingpong | 1,096 | PINGPONG |
| 45 | muff | 1,060 | MUFF |
| 46 | univibe | 984 | UNIVIBE |
| 47 | octavia | 936 | OCTAVIA |
| 48 | gatelope | 932 | GATELOPE |
| 49 | ts | 892 | TS |
| 50 | wah | 888 | WAH |
| 51 | stutter | 856 | STUTTER |
| 52 | vintage_fuzz | 836 | VINTAGE_FUZZ |
| 53 | doubler | 828 | DOUBLER |
| 54 | autopan | 816 | AUTOPAN |
| 55 | vb2 | 792 | VB2 |
| 56 | sd1 | 768 | SD1 |
| 57 | rotary | 756 | ROTARY |
| 58 | flutter | 752 | FLUTTER |
| 59 | opto | 748 | OPTO |
| 60 | cali_eq | 744 | CALI_EQ |
| 61 | hlpf | 692 | HLPF |
| 62 | ns1x | 656 | NS1X |
| 63 | mistress | 644 | MISTRESS |
| 64 | m117 | 640 | M117 |
| 65 | point | 620 | POINT |
| 66 | multiband | 612 | MULTIBAND |
| 67 | compplus | 580 | COMPPLUS |
| 68 | foxx | 536 | FOXX |
| 69 | powersag | 524 | POWERSAG |
| 70 | slicer | 480 | SLICER |
| 71 | phase90 | 444 | PHASE90 |
| 72 | ns2 | 440 | NS2 |
| 73 | harmtrem | 420 | HARMTREM |
| 74 | ge9 | 388 | GE9 |
| 75 | swell | 324 | SWELL |
| 76 | ringmod | 276 | RINGMOD |
| 77 | tr2 | 268 | TR2 |
| 78 | treble_boost | 224 | TREBLE_BOOST |
| 79 | dynacomp | 212 | DYNACOMP |
| 80 | crusher | 208 | CRUSHER |

The six largest add up to 28,384 B, more than the 17,664 B of the two pools. Some chains are refused on purpose (`FROST_SLOT_CHAIN_FULL`).

### 3.4 Repeated helpers that could move to resident code

- `exp2`, `log2`, `sin01`, `soft_clip`, `allpass_coef`, `db_to_gain` and `taper_log` are **already** far calls (`engine/overlay_far_on.h`). They are not repeated.
- These are inlined (`always_inline`) and repeated in several overlays:

  | Helper | Used in |
  |---|---|
  | `frost_soft_clip_aa` | bassamp, clipper, drives, drives2, extras, havoc, tape_sat, timmy, voice |
  | `frost_hard_clip_aa` | clipper, drives, drives2 |
  | `frost_germanium_clip_aa` | drives, drives2, vintage_fuzz |
  | `frost_knobs_changed` | bassamp, drives, dynamics |
  | `frost_svf` | acoustic, autowah |
  | `frost_split3` | multiband, ns1x |
  | the pitch-shift read (`pog_ps_read` 76 B, `drop_ps_read` 180 B) | pog, drop |

- LARGE already has the out-of-line versions: `frost_soft_clip_aa_call` (280 B), `frost_hard_clip_aa_call` (248 B) and `frost_germanium_clip_aa_slow` (200 B). Using them in the overlays would only need a `#define` in `overlay_far_on.h`.
- **Savings: not measured** (the code is inlined, so it has no symbol). A rough estimate is 100–300 B per affected module, which counts against the pool, not against flash.
- **Cost:** a call per sample in the hot loop. It has to be measured with `tools/block_arm_bench.py` before deciding.

---

## 4. GP5_LARGE

| Block | Bytes | Kind |
|---|---:|---|
| `.lcode` (code; pinned at 0x7ED0, about 88 B of slack at the end) | 32,464 | fixed |
| frost_delay_workspace | 44,224 | **dynamic pool**: one delay-class effect at a time |
| frost_chain (slots 2,304, ir_pool 8,208, pending_preset 4,512) | 15,184 | fixed |
| frost_reverb_workspace | 11,292 | **dynamic pool**: one reverb effect |
| frost_ovl_pool + pool2 | 10,528 + 7,168 | **dynamic pools**: overlays per route |
| frost_ovl_plan_cache (288 B `unused`) | 1,252 | fixed |
| frost_ovl_kernel + frost_ovl_block (120 × 4 each) | 960 | fixed (capacity 120) |
| preset_transfer | 480 | fixed (pinned 0x1001C7E0) |
| frost_fcm_rx | 420 | fixed |
| frost_split | 276 | fixed |
| frost_line_tap | 256 | fixed |
| frost_load_cost_ram (120 × 2) and the `*_ram` mode tables | 240 + 120 | fixed |
| others (fault_recovery, ovl_copy, expr_volume, …) | ≈ 100 | fixed |

The modulation pool (3 × 4,624) is in **VARS**, not in LARGE.

**Real free space:** 12 B at the end (0x1001E7F4..0x1001E800). Inside the fixed objects, without moving addresses, there are: 288 B of `unused` in the plan cache (reserved so it can grow), 32 B at the end of pool 1 and about 88 B of code slack in `.lcode`.

**Restrictions:**
- **Wait-states:** there is no documented figure in the platform or in docs/. Empirically, the addresses matter. The note in `FROST_OVL_POOL` (2026-12-07) says that moving LARGE objects by +576 or +1,024 B made route adds late on the pedal. That is why `__lcode_end`, `frost_ovl_pool`, `frost_load_cost_ram`, `frost_ovl_plan_cache`, `preset_transfer`, `frost_ovl_pool2` and `__large_end` are pinned, and the linker or `prepare_gp5.py` stops the build if one moves.
- **Alignment:** `.large` is aligned to 8. Modules are linked 8-aligned below 0x80000, and their size is rounded up to 8. `FROST_OVL_POOL` is kept as a Thumb immediate (0xA4 << 6) so the compare does not change size and the code after it does not move.
- **Lifetime:** everything is zeroed before `fw_init`.
  - The pools are rewritten on a route commit, at the midpoint of the fade, with every slot silent.
  - The workspaces are exclusive per class and are reset in `init_workspace`.
  - There is no heap.

---

## 5. Effect ID limits

| Limit | Value | Where | Room left |
|---|---|---|---|
| DSP RAM tables (`frost_ovl_kernel/block`, `frost_load_cost_ram`, `plan_cache.index`) | 120 | `FROST_EFFECT_CAPACITY` (engine/metadata.h) | **11 (109..119)** |
| Static assert | ≤ 127 | `FrostEffectCapacity` | 18 |
| Type in presets / sync / quick preset / chain | `uint8_t`, 255 = `FROST_EMPTY` | preset.h, sync_wire.h, quick_preset_wire.h, preset_store.h | up to 254 in theory |
| Wire (USB-MIDI and BLE-MIDI) | 32-bit words, SysEx in **nibbles** (`web/pedal.js`: `b >> 4, b & 15`) | firmware/protocol, web | no 7-bit limit |
| `FrostOvlRow.type`, `plan_cache.index` | `uint8_t` | firmware.h | 255 |
| Controller | `frost_control_effects[FROST_EFFECTS]`, `frost_picker_types` (bytes) | control_catalog.h | grows with the build, nothing reserved |
| Web | ids from `effects.json` | web | no limit found |

The comment "seven bits in places: never above 127" (commit 0172151) is the reason for the cap at 127. I did not find a current place where a type goes through 7 bits. Before going past 127, that should be checked in the web (share URLs, Chocolate, local storage).

Practical cap: **120 types without moving LARGE**. Going up to 127 costs 11 B per ID in LARGE (4 + 4 + 2 + 1), 77 B for 7 IDs. LARGE has no room for that today unless something is freed or `unused` in the plan cache is rearranged (which moves pinned addresses).

**How `preset_store` loads an old preset** (`firmware/controller/preset_store.h`, `store_record_to_words`):
- Each slot in the record stores `type` (u8), enabled, bypass and **its own number of parameters `s[3]`**. A slot is 36 B in version 1/2 and 44 B in version 3, for 10 parameters.
- On loading, parameter `j` takes the stored value if `j < s[3]`. Otherwise, or if the value is NaN, it takes **`dsp[j].initial`**. Then the value is clamped to `[dsp[j].minimum, dsp[j].maximum]`. Extra stored parameters are ignored.
- An unknown type becomes EMPTY.
- **Consequence:** a parameter added **at the end** loads with its default in old presets. For the sound to stay the same, the default has to reproduce the old behaviour (for example MODE = 0 meaning "as before"). Inserting a parameter in the middle shifts the values: never do that.

---

## 6. Plan (phases)

| Phase | Action | Bytes freed (region) | Risk to presets/MIDI | How to validate |
|---|---|---|---|---|
| 2 – DSP RAM | ~~Move the cold RAM code~~ **Withdrawn 2026-12-17: this code is not cold.** `engine/hot_code.h` (FROST_CTL_RAM, FROST_RECALL_COMMIT_RAM) and `firmware/protocol/route_large.c` record on-pedal measurements: a cold flash line costs ~2.4k cycles, a slot edit from flash took 106k cycles, a commit from flash more than two audio periods, and moving code in DSP flash once raised every audio block by ~11k cycles. Was: (`frost_chain_commit_route` 852, `slots_command` 660, `slots_apply` 460, `slot_command_ram` 376, `chain_set` 134, `chain_enable` 58) to resident flash (10,452 B free) | up to ≈2,500 (VARS) | None in format. Timing risk: it runs during route commits | Host tests, `flash_report`, route-change bench, `GP5_LATE_BLOCKS` on the pedal while switching presets |
| 2 – DSP RAM | Trim telemetry `frost_load` (908) and `frost_timing` (448) to what the web reads. **Checked 2026-12-17:** the pedal's DSP % uses only the newest window, but `tools/record_slot_load.py` reads every window and every timing record; packing fields without changing the wire saves ~150 B | ≈150 (VARS) | None. The web's DSP % must keep working | test_dsp_usage, web DSP readout |
| 2 – DSP RAM | `frost_link_tx` ring from 1,024 to 512 (the reserve is 516 B: one frame plus ACK) | ≤508 (VARS) | MIDI: bank/preset reads could get slower or stall | Bank read and backup.py/verify.py with 20 presets |
| 2 – DSP RAM | `pending_preset.ir_coefficients` (4,096) as q15 or read from the controller (IR link) | 2,048–4,096 (LARGE) | **High**: IR load in presets | IR tests, loading presets with IRs, compare output |
| 2 – DSP RAM | Rule for every effect: state ≤ 152 B; buffers **only** in the delay/mod/reverb workspaces. **Never share a static buffer between effects** | — | — | Static assert on `sizeof` per member |
| 3 – Controller | `FrostControlEffect` with a variable-length parameter list (`count`) instead of 10 fixed | ≈30,500 (flash app) | None if the values do not change | `export_effects.py` → byte-identical `effects.json`; test_slot_editor, preset_store tests |
| 3 – Controller | Drop `dsp[]` and derive the float range from `p[]` × scale | ≈10,000 more (flash app) | Medium: `store_record_to_words` uses `dsp[].initial/min/max` for clamping and defaults | Old v1/v2/v3 presets give the same words; MIDI CC scaling the same |
| 4 – Overlays/resident | Raise `FROST_MODULE_CAPACITY` 80 → up to 108, using `unused[72]` in the plan cache | 0 B moved; adds up to 28 module rows | None | `prepare_gp5.py` asserts (addresses), test_overlay_admission/planner, `dsp_cost.js` |
| 4 – Overlays/resident | Far call for the `_aa` clippers (`soft`/`hard`/`germanium`) in overlays (versions already in LARGE) | est. 100–300 per module (pool; not measured) | None if bit-exact. More cycles per sample | `block_arm_bench` before/after; host bit-exact test; admission only improves |
| 4 – Overlays/resident | Leave `frost_effects` (3,052 B, 28 B/row) in resident flash: it is on the hot path | — | — | — |
| 5 – Remixes | Remix as a **MODE switch** (a STEPPED parameter added at the end) in the existing effect | No ID, no module row, no catalog bytes (the slot already exists). Cost: about 20–60 B of labels plus the mode's code in the host module (100–500 B of pool) | Old presets load MODE = `initial`: it must equal the current sound. MIDI CCs per index do not change if the parameter goes at the end | Preset-load test with an old record; host bit-exact with MODE = 0 against before; `test_web_modules` |
| 5 – Remixes | Remix as a **new ID** in the same family (like FORMANT) | Uses 1 of the 11 IDs; about 600 B in the controller and about 70 B in the DSP | None for existing ones | Admission tests and family mapping in `frost_ovl_plan_init/load` |

### Estimate (point 5)

**Remixes as MODE:** they need no ID or module. The limit is 10 parameters per effect and how much the host module grows.
- 107 of the 109 effects have at least one free parameter slot (only 2 are at 10).
- 19 are at 7 or more, so they have little room left.

In practice, dozens fit. The thing to watch is the host module's size in the pool.

**Remixes with a new ID:** at most **11**, sharing the 11 free IDs with new effects.
- Cost per ID: about 28 B of resident flash (row) plus about 40 B of code, 24 B of XFLASH per parameter or cost, and about 600 B in the controller.

**Medium new effects** (module of 1–2.5 KB, state ≤ 152 B, ring from an existing workspace class):
- **Up to 11** (the same 11 IDs).
- Today each one has to join a family module, which grows that module and makes its chains harder to admit.
- With phase 4 (raising the module capacity) each one gets its own module, with no address moving.
- The DSP time budget will run out before memory does.

**Beyond 11:** first free LARGE (phase 2) and raise `FROST_EFFECT_CAPACITY` towards 127, which costs 11 B of LARGE per ID and moves pinned addresses.
