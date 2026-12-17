# `frost_modulation_pool`: read-only study (2026-12-17)

Image read: `71d4b5b2` (0.2.1-F1216D, what the pedal runs). No code changed, nothing compiled, flashed or pushed.

**Summary.**
- Going from 3 to 2 instances frees 4,624 B. No preset on the pedal or in the factory bank uses 3 workspaces, but it blocks combinations that were allowed on purpose.
- Converting to `int16` frees nothing.
- Shortening the buffer frees nothing without changing the sound of 4 effects.
- `LARGE` is not affected in any of the cases.

## 1. Anatomy of `FrostModulation` (4,624 B)

`effects/modulation/modulation.h`:

```c
#define FROST_MOD_SAMPLES 1152u                 /* 26.1 ms at 44.1 kHz in float */
#define FROST_MOD_PCM (2u*FROST_MOD_SAMPLES)    /* 2,304 int16 = 52.2 ms */
typedef struct {
    union { float samples[FROST_MOD_SAMPLES]; int16_t pcm[FROST_MOD_PCM]; } line;   /* 4,608 B */
    unsigned position,valid;                    /* 8 B */
    float phase,distance;                       /* 8 B */
} FrostModulation;                              /* 4,624 B, no padding */
```

- `FROST_MOD_WORKSPACES` is 3 in the release build, because of `FROST_IR_LINK` (`engine/metadata.h:87-95`).
- The reason is written in the code: "AMP + CE-2 + DROP (or POG) fit together".
- Without `FROST_IR_LINK` it is 2. That is the value the host tests compile with.
- In the release build the pool is in `VARS` `.bss`, at 0x20001A40 (`firmware/dsp/firmware.h:127-129`: "31d: modulation buffers move to VARS so LARGE holds the library code").

## 2. Pool users (the 15 effects with `room: 3`)

| ID | Effect | What it uses from the 4,624 B | Read | Comment |
|---|---|---|---|---|
| 6 | CHORUS | float, up to ~1,103 samples (15+10 ms) ≈ 4.4 KB | linear fractional | no feedback |
| 7 | FLANGE | float, ~243 samples (5.5 ms) ≈ 1 KB | linear fractional | **feedback** up to ±0.9 |
| 22 | WARM (CE-2) | float, ~400 samples (9 ms) ≈ 1.6 KB | linear fractional | |
| 23 | LADY | float, ~300 samples (6.85 ms) ≈ 1.2 KB | linear fractional | **positive regen** up to 0.85 |
| 24 | JET (M117) | float, ~430 samples (9.75 ms) ≈ 1.7 KB | linear fractional | **feedback** (REGEN) |
| 26 | WARBLE (VB-2) | float, ~243 samples (5.5 ms) ≈ 1 KB | linear fractional | vibrato, wet only |
| 28 | OCTAVE (POG) | `FrostPsHistory`: 2,048+256 int16 + 16 B = **4,624 B exact** | pitch shift | static assert equal to the size |
| 33 | NAM (FCM) | `FrostFcmWorkspace`, not a ring: model + IIR state in float ≈ 2.3 KB | — | it is the amp state, it cannot go to int16 |
| 34 | DROP | `FrostPsHistory` = **4,624 B exact** | pitch shift | detects up to 1,600 samples of period |
| 77 | DOUBLER | int16, **2,304 words** (52 ms) = 4,608 B | linear fractional | |
| 93 | GLITCH | int16, **2,304** half-rate = 4,608 B | loop | |
| 97 | RICOCHET | int16, 2,048 (mask) = 4,096 B | linear fractional | |
| 105 | NASTY | int16, 2,048 = 4,096 B | linear fractional | |
| 106 | ENSEMBLE | int16, 2,048 = 4,096 B | linear fractional | its own comment: the top of DEPTH would need 5,000 samples |
| 107 | FLUTTER | int16, 2,048 = 4,096 B | linear fractional | |

All 15 need a workspace. The 6 that use less than 2 KB (FLANGE, WARM, LADY, JET, WARBLE, and NAM at ~2.3 KB) are the ones that could live in a smaller one.

## 3. Trim options

| Option | Bytes freed in VARS | Trade-off |
|---|---:|---|
| **1. 3 → 2 instances** | **4,624** | Blocks with `FROST_SLOT_CHAIN_FULL` any chain with 3 of the 15 above. |
| **2. `int16` buffer, keeping 3** | **0** | The size is set by POG/DROP (4,624 exact), DOUBLER and GLITCH (4,608), which are already int16. Converting the 6 float users only adds noise. |
| **3. Shorten the buffer** | **0** without changing sound | No single outlier. See below. |

**Option 1 in detail:**
- **Presets:** I read the pedal backup (19 presets, `backups/frost-before-screen-20261216-214558`) and the factory bank (20). The maximum is 2 per preset: NAM+JET in 3 presets, and WARBLE+DOUBLER in Freeze&Saturate. None would be blocked.
- **What it blocks:** NAM + any two others. That is exactly the case the third workspace was added for: amp + CE-2 + DROP/POG, amp + chorus + octave/doubler. Also chorus + flanger + vibrato, which is typical.
- **Other places to update:** the web reads the limit from `effects.json` (`rooms`, `web/dsp_cost.js:66`) and the controller from `FROST_MOD_WORKSPACES` (`editor_client.h:135`). Both would change together with the DSP.
- **Tests:** the host tests already compile with 2.

**Option 2 in detail:**
- In float→int16, the noise floor goes to about −90 dBFS (quantum 1/8192 over ±4.0, as `frost_pcm16`).
- With feedback (FLANGE ±0.9, LADY 0.85, JET), the error accumulates about 1/(1−g): up to ~+20 dB, so a floor of ~−70 dBFS on long tails.
- Cost: about 2–4 cycles per sample per read and write (`VCVT` + saturation).

**Option 3 in detail:**
- POG/DROP: their history size is checked against `FrostModulation` and the pitch detector needs 2,048 samples (DROP goes up to 1,600 of period).
- DOUBLER: 52 ms.
- CHORUS: needs ~4.4 KB of float.
- Shortening the ring changes the sound or the low range of 4 effects.
- One alternative that shortens nothing: **slots of different sizes**, 2 full plus 1 of ~2.3 KB for FLANGE/WARM/LADY/JET/WARBLE/NAM. It would free ~2.3 KB and keep, for example, NAM + DROP + JET. But it is a change to the workspace assignment in the commit (`chain.c:171-181`, `route_large.c`, `preset.c:24`), the admission and the web. **I don't recommend it without measuring first.**

## 4. LARGE and timing

- **LARGE: 100 % untouched.** In the release build the pool is `.bss` of `VARS`. Shrinking it only moves the `VARS` symbols that follow it (`frost_link_tx`, `frost_load`, `frost_timing`, `frost_tuner`…), none of them pinned. The pinned `LARGE` addresses and their check stay the same.
- **Route-change cycles:** the commit loops over `FROST_MOD_WORKSPACES` (`chain.c:171,181`). With 2 there is one iteration less per slot, a few cycles. Resetting the ring is per effect, not per pool, so it does not change. No new flash code on the commit path.

## 5. Toward more than 120 effects

**The limit is not bytes in VARS, it is addresses in LARGE.**

| Table | Today (120) | 127 | Where |
|---|---:|---:|---|
| `frost_ovl_block` | 480 | +28 | LARGE 0x1001BDC4 |
| `frost_ovl_kernel` | 480 | +28 | LARGE 0x1001BFA4 |
| `frost_load_cost_ram` | 240 | +14 | LARGE 0x1001C20C (pinned) |
| `plan_cache.index` | 120 | +7 | inside the 1,252 B; the 8 B of `unused[2]` absorb it |

- Going to 127 costs **77 B**. The first three tables are before the pinned addresses: growing them in place moves `frost_load_cost_ram`, the plan cache, `preset_transfer` and pool 2. The new check would stop the build.
- **VARS can host extension tables** for IDs 120..126: 7 × (4+4+2) = 70 B in VARS, with `type<120 ? table[type] : ext[type-120]`. That leaves LARGE untouched. `index` grows into `unused`.
- **But it needs very little:** ~70 B, not 4–6 KB. Today there are 156 B free in VARS, so it would fit even without trimming the pool, if tight.
- **Cost:** a compare on the per-slot dispatch. That code is in `.lcode`, so it moves code there. `.lcode` has ~88 B of slack before its pinned end at 0x7ED0; measure it with the ARM bench.
- Per new ID it also costs ~28 B of resident flash (`frost_effects`, 10,452 B free) and ~600 B in the controller. Neither depends on VARS.
