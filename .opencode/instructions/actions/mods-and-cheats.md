# Action: Install Mods, Cheats and Switch 1 Model Conversions

This workflow explains how files under a player's `recompdata/mods` folder affect setup, startup and gameplay.

---

## Trigger

The player places a mod folder in `recompdata/mods` (or manages it through the launcher's Mods page). Code patches and cheats that rewrite game code are built in at the next `prepare`/start.

---

## Flow

### Step 1 — Discovery
The runtime and setup engine scan mod folders, including console-style layouts (`romfs/`, `exefs/`, `cheats/`, and `atmosphere/contents/<title id>` variants).

### Step 2 — Romfs overlay
Files under `romfs/` replace game files by path, including files inside `bf3.ard` and the DLC archives. The log names every replaced file with a `mods:` line.

### Step 3 — Code patches
`exefs/*.ips` and `*.pchtxt` are applied when the game is built, because a statically recompiled game cannot be patched at runtime. The setup re-lifts and recompiles affected parts before startup.

### Step 4 — Model conversion
Switch 1 `.wimdo`/`.wismt` models are converted at startup by `tools/mods/model_convert.py`, borrowing shaders from the same model in the player's Switch 2 copy; results go to `cache/mods`.

### Step 5 — Cheats
`cheats/<build id>.txt` lists Atmosphère cheat codes. Each cheat is off until enabled in the F1 Cheats tab; code-rewriting cheats are built in at the next start like patches.

---

## External tools called

| Tool | Why |
|------|-----|
| `tools/mods/*.py` | Archive indexing/packing, ExeFS patching, mod checking, model conversion. |
| Launcher Mods page | Lists folders and writes `[mods] disabled` in `nxrt.ini`. |

---

## Files written

| Path | Operation | Notes |
|------|-----------|-------|
| `recompdata/cache/mods/` | create/update | Converted model output. |
| `nxrt.ini` `[mods] disabled` | update | Mod enable state. |
| `logs/setup.log`, `logs/play-*.log` | update | Conversion and replacement records. |

---

## Error cases

| Condition | Behavior |
|-----------|----------|
| Code cave too large | Start stops with a message naming the mod. |
| Switch 1 model has no matching shader | Model is skipped and the game's own is shown. |
| Older `.bdat` missing entries | Game may stop; logged as older than the game's own. |
| Several romfs variants in one mod | Setup reports ambiguity; keep only the wanted variant. |

---

## Open questions

- Should mod replacement logs be surfaced in the launcher rather than only in log files?
