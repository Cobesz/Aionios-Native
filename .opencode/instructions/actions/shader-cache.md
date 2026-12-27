# Action: Build and Extend the Shader Cache

This workflow extracts NVN2 shader records from the game's archives, translates them offline to SPIR-V, and appends the missing run-time-discovered blocks to the same cache.

---

## Trigger

- Setup engine `shaders` stage during `prepare`.
- Developer runs the shader tools manually from [docs/BUILD.md](../../../docs/BUILD.md#44-shaders).
- Game run dumps blocks that exist in no archive (`NXRT_NVN_DUMP_MISSING`), followed by `build_cache.py --blocks <dump folder>`.

---

## Flow

### Step 1 — Index
`tools/shader/cache/ard_index.py` reads `bf3.ard` (and `bf3_dlc01..04.ard`) and writes a TSV index.

### Step 2 — Extract
`extract_embedded.py` extracts embedded shader records into a per-archive work folder.

### Step 3 — Translate
`build_cache.py --blocks <folder> --cache <spirv dir> --harness <spirv_harness> --jobs N` translates only blocks missing from the cache, keyed by shader hash.

### Step 4 — Runtime additions
The runtime writes untranslatable-at-extract-time blocks to the missing folder; the setup engine runs `shaders` on them during and after play.

---

## External tools called

| Tool | Why |
|------|-----|
| `spirv_harness.exe` (Ryujinx-derived translator + SASS front end) | Translates NVN2 shaders to SPIR-V. |
| `spirv-val` | Validation of translated modules. |
| Python with `zstandard` | Reads the archive compression formats. |

---

## Files written

| Path | Operation | Notes |
|------|-----------|-------|
| `cache/shaders/spirv/<hash>.spv` | append only | Never rebuild or delete. |
| `work/shaders/<archive>/` | create/update | Scratch extraction, git-ignored. |
| `work/missing-xc3/` (dev) | update | Runtime shader dumps. |

---

## Error cases

| Condition | Behavior |
|-----------|----------|
| Unsupported shader record | Translation fails for that record; recorded in inventory comparisons. |
| Existing cache entry | Skipped because the cache is append-only. |
| Missing archive | Tool reports the missing input; no game data is bundled. |

---

## Open questions

- Should translation failures be summarized automatically after each setup run?
