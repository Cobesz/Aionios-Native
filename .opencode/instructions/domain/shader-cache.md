# Domain: Shader Cache

An append-only store of SPIR-V programs keyed by the first 16 hex digits of a shader hash. It is built from the game's own shader archives and augmented with shaders the game generates at run time.

---

## Fields

| Field | Type | Description |
|-------|------|-------------|
| Cache directory | path | `xc3/build/boot/shader_cache/spirv` (dev) or `<data>/cache/shaders/spirv` (release). |
| Entry | `<hash>.spv` | One translated SPIR-V program per shader hash. |
| Archive sources | `.ard` | `bf3.ard` plus `bf3_dlc01..04.ard` from add-on `010074F013263009`. |
| Tools | `tools/shader/cache/` | `ard_index.py`, `extract_embedded.py`, `build_cache.py`, inventory tools. |
| Harness | `spirv_harness.exe` | Ryujinx-derived translator plus SASS front end. |

---

## Relationships

- Produced from the **game dump** archives by the **shader cache action** and the **setup engine**.
- Consumed at run time by the **runtime** when the game binds shader programs.
- Run-time-only blocks (roughly 400) are dumped by the runtime and later translated into the same cache.

---

## Rules and invariants

- The cache is append-only: `build_cache.py` adds only missing hashes; never rebuild or delete a cache directory.
- Translation is offline; only driver pipeline compilation happens on first use.
- No translated shader or cache entry derived from the game is committed to the repository.

---

## Lifecycle

Archive -> index -> extract -> translate/validate -> cache entry -> runtime bind. Run-time dump -> translate -> cache entry.

---

## Open questions

- Can the remaining unsupported records (for example unsupported translation cases) be reduced by extending the front end?
