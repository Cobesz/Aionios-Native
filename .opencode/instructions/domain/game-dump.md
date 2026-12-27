# Domain: Game Dump

The player's own copy of *Xenoblade Chronicles 3 — Nintendo Switch 2 Edition* 3.0.0, supplied as a `.nup` file or unpacked tree. It is the only source of game code, assets and shader archives; the repository never contains it.

---

## Fields

| Field | Type | Description |
|-------|------|-------------|
| Application id | string | `010074F013262000`. |
| Program | string | Program 1, `040074F013262001`, build id `d93b70bcb9347c11c815f29b6f18bda0c4acbef1`. |
| ExeFS | directory | `main`, `sdk`, `subsdk0..3`, `rtld`, `main.npdm`. |
| Romfs | directory | Program's own romfs (only `dummy.bin`). |
| Add-on content | directories | `010074F013263001..3004` (DLC) and `010074F013263009` (game data: `bf3.ard`, `bf3.arh`, movies, sound). |
| Location | path | `xc3/game/` in a developer checkout; `<data>/cache/game/` in a release install. |

---

## Relationships

- The **lift** consumes `exefs/` and `sites/`.
- The **shader cache** is built from `bf3.ard` and the DLC archives under the add-on folders.
- The **runtime** mounts add-on data through `aoc` with `sdk`, `subsdk0..3` and `rtld` shared with XC2 NS2 3.0.1.

---

## Rules and invariants

- Never commit any game file, extension (`.nup`, `.nsp`, `.xci`, `.nca`, `.ard`, `.arh`, `.nro`, `.nso`, keys) or romfs tree; `tools/ci/check_invariants.py` enforces this.
- The repository tools do not decrypt anything.
- Version 3.0.0 is required; setup rejects other versions with `wrong-input game`.

---

## Lifecycle

`*.nup` -> extracted `cache/game/{exefs,romfs,dlc/<id>/romfs}` -> used read-only by lift, setup and runtime. Once extracted, the `.nup` can be moved away; `unpacked.json` records what must remain.

---

## Open questions

- Should the setup engine support future program versions without a new repository release?
