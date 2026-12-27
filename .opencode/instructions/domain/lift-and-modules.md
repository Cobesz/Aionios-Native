# Domain: Lift and Hook Sites

The **lift** is the ahead-of-time translation of the game's seven ARM64 NSO modules into C++ by nxrecomp. **Hook sites** are the addresses at which the lifter emits entry/mid hooks so the boot code can attach game-specific behavior.

---

## Fields

| Field | Type | Description |
|-------|------|-------------|
| Module table | `xc3/recomp/xc3ns2/config.py` | Load addresses, build ids, module list passed to the lifter. |
| Sites tables | `xc3/sites/sites-<module>.txt` | Shipped entry/mid hook addresses (ASCII, no game bytes). |
| Local sites | `xc3/build/sites-<module>.txt` | Developer overrides, may include `patch` lines with game bytes; untracked. |
| Lift output | `xc3/build/lift/<module>/` | Generated C++ and `.base` marker; git-ignored. |
| Build script | `tools/build/build.ps1` | Copies the XC3 config into nxrecomp and runs the lift. |

---

## Relationships

- Consumes the **game dump** ExeFS and the sites tables.
- Feeds lifted translation units to Zig when building `xc3_boot.exe`.
- Hook callbacks live in `xc3/src/xc3_boot.cpp`; edits to `xc3/src` may add new hook names that require site rows.

---

## Rules and invariants

- Hook tables must be pure ASCII; non-ASCII comments break the lifter.
- Shipped site files may contain only `entryhook`/`midhook` lines; `patch` lines belong in the untracked build sites file.
- `sdk`, `subsdk0..3` and `rtld` are shared with XC2 NS2 3.0.1; many inherited sites apply there. `main` has XC3-specific sites only.
- A lift is reused until the module or its sites file is newer; delete `<module>/.base` to force one.

---

## Lifecycle

`build.ps1 -LiftOnly` -> `xc3/build/lift` -> `build-release.ps1` compiles with Zig and links against `xc3_rt.lib`.

---

## Open questions

- Should new hook sites be generated from symbol analysis instead of hand-maintained address tables?
