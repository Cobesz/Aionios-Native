# Domain: Runtime (`third_party/fefw-recomp`)

The vendored Switch runtime fork that supplies kernel services, IPC/HLE services, media and the NVN/NVN2-to-Vulkan command replay layer. It is the `xc3_rt.dll` half of the build and holds no game code.

---

## Fields

| Field | Type | Description |
|-------|------|-------------|
| `runtime/src/core` | code | Runtime core, modules, ABI glue, import resolution. |
| `runtime/src/kernel` | code | SVCs, memory, scheduling, threads, handles. |
| `runtime/src/services` | code | `fsp-srv`, `am`, `vi`, `hid`, `aud`, `aoc`, `time`, etc. |
| `runtime/src/gfx/nvn` | code | NVN/NVN2 command recording and replay over Vulkan. |
| `runtime/src/gfx/play` | code | Play layer, F1 overlay, settings UI, input mapping. |
| `runtime/src/media` | code | Film/video decode and audio track handling. |
| `runtime/games/xc3ns2` | profile | XC3 title profile: defaults, hooks, toggles. |
| `xc3/src/` | code | Game boot code, shims, helpers linked into the DLL. |
| `runtime/docs/CONFIG.md` | generated | Runtime config reference generated from `config/keys.tsv`. |

---

## Relationships

- Imported by `xc3_boot.exe` through `xc3_rt.lib` / `xc3_rt.dll`.
- Reads `nxrt.ini` and `controls.ini`; presentation and input settings come from the launcher and F1 menu.
- Emits NVN replay commands to Vulkan and consumes the **shader cache**.

---

## Rules and invariants

- Any change under `third_party/fefw-recomp/` must be recorded in `third_party/fefw-recomp/MODIFICATIONS.md` (GPL-3.0 notice requirement).
- Keep game-specific logic out of the runtime base; register title behavior through the `xc3ns2` game profile and `xc3/src` hooks.
- Runtime config keys are gated by `config/keys.tsv` and `config_table.py --check`.
- Title layers should register live toggles through descriptor tables rather than hardcoding keys in generic UI code.

---

## Lifecycle

Configured and built by CMake (`third_party/fefw-recomp/runtime` or `xc3/release`), linked into `xc3_rt.dll`, loaded by the stub at startup, and matched by build stamp with `xc3_boot.exe`.

---

## Open questions

- How much of the XC2-specific code path can be retired now that XC3 shares only the lower modules?
