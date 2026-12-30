# tools/setup — the setup engine

`xc3_setup.py` takes a player's `.nup` and an empty folder to a playable game. A release ships it as
`engine/xc3_setup.py`, and the launcher (`launcher/`, `Aionios.exe` on Windows or `Aionios` on Linux) is only its
face: the window and RecompLauncher's `prepare` / `start` steps all run the same commands. The same engine runs on
Linux: binary names are `bin/xc3_boot`, `bin/libxc3_rt.so` and `zig`, the pinned Zig archive is the `x86_64-linux`
one, and a packaged AppImage defaults its data folder to `$XDG_DATA_HOME/aionios` (or `RECOMPLAUNCHER_DATA`).

```powershell
python tools\setup\xc3_setup.py prepare --game D:\dumps\xc3.nup --data D:\Aionios\recompdata
python tools\setup\xc3_setup.py play    --data D:\Aionios\recompdata
python tools\setup\xc3_setup.py shaders --data D:\Aionios\recompdata      # what the last run dumped
python tools\setup\xc3_setup.py status  --data D:\Aionios\recompdata      # one JSON object
python tools\setup\xc3_setup.py dlss    --data D:\Aionios\recompdata      # fetch NVIDIA's DLSS DLLs (see below)
python tools\setup\xc3_setup.py fsr     --data D:\Aionios\recompdata      # fetch AMD's FSR DLLs (see below)
python tools\setup\xc3_setup.py update-check --data D:\Aionios\recompdata  # is there a newer release? one JSON object (update-fetch gets it)
python tools\setup\xc3_setup.py emit-env                                  # GAME_ENV, read by tools\run\play.ps1
```

Zig is not part of a release. `prepare --fetch-zig` downloads the official archive of the version named in
`xc3_setup.py` (`ZIG_VERSION`) from ziglang.org into `<data>\cache\tools\zig-<version>` (the Windows archive on
Windows, the `x86_64-linux` archive on Linux), and unpacks it only when its SHA-256 is the pinned one. Without the flag, and without a Zig, `prepare` stops and says so. A `tools\zig` folder
inside the release, or `--zig`, is used instead when present.

Inside a release the other tools are found next to it (`tools\python`, `tools\spirv_harness`,
`runtime\xc3_rt.lib`, `engine\{src,include,sites,shader}`). From a checkout, pass them one by one:
`--python --zig --harness --spirv-val --runtime --sites --stub --include --shader-tools --nxrecomp`.

### Windows builds running under Proton or Wine on Linux

The Windows compiler can fail with `manifest_create Unexpected` when Wine rejects a file lock.
Setup can use Linux Zig to compile and link the same Windows target. It reuses the native build's compiler
when available. Otherwise, setup with `--fetch-zig` downloads a verified Linux archive (about 57 MB) into
`cache/tools/zig-proton-<version>`. A cached Windows compiler remains available offline.
The host needs the default Wine Z: mapping, a POSIX shell and mv. Extracting a new compiler also needs tar
with xz support. Setup keeps the Windows runtime, saves and settings in the same data folder.

## Stages of `prepare`

Each stage records what it was built from in `<data>/build.json` and is skipped when that still matches, so a second
run is nearly free and a stopped run continues. `complete` is written last; a release with a new `RECIPE` or a new
runtime DLL rebuilds what changed. Output follows RecompLauncher's protocol: `progress <0..1> <text>` lines,
`wrong-input game <reason>` for a copy that cannot be used, and the reason printed last before a non-zero exit.

`play` checks the same `complete` mark first. When the release in the app folder is not the one the build was made
from (a newer zip unpacked over the folder, with no setup run after it), it runs `prepare` itself before starting
the game, from the remembered `.nup` or the files unpacked from it, and without downloading anything. If that cannot finish, it exits with code 4
and the game does not start on the old build.

| stage | what it does | output |
|---|---|---|
| check | reads the `.nup`'s table, checks `exefs/main`'s build id (3.0.0) and the data add-on | — |
| tools | downloads and checks the Zig compiler when it is not there yet (`--fetch-zig`) | `cache/tools/zig-<version>` |
| extract | streams every file out of the `.nup`, checking its SHA-256 (about 32 GB) | `cache/game/{exefs,romfs,dlc/<id>/romfs}` |
| lift | `python -m nxrecomp lift`, seven modules, `--game xc3ns2`, the sdk/rtld hook sites | `cache/build/lift` |
| compile | Zig, one process per translation unit | `cache/build/obj` |
| link | Zig: the stub + every object + `xc3_rt.lib` (on Linux `libxc3_rt.so` via `-l:libxc3_rt.so`); the runtime files go beside it | `bin/xc3_boot.exe` / `bin/xc3_boot` |
| shaders | `tools/shader/cache` on `bf3.ard` and the four DLC archives | `cache/shaders/spirv` |
| config | `nxrt.ini`, `save/`, `logs/` | `nxrt.ini` |
| pipelines | adds the shipped list of shader combinations (`pipelines.seed`, `pipeline_seed.py`) to the player's own, then has the driver compile the shaders once | `pipeline_keys.bin`, `pipeline_cache.bin` |

Only `check` and `extract` read the `.nup`. When it is not where it was, `prepare` uses what it unpacked before: every
file named in `cache/game/unpacked.json` must be there with its size, and `exefs/main` must have the right build id. A
folder unpacked by a release before v0.1.97 has no such list; it is made then, if the build's state shows that the
unpacking had finished. RecompLauncher is told so with `"keeps_copy": true` in `recomplauncher.json`.

About 400 of the game's shaders are built at run time and exist in no file. The runtime dumps them while it runs
(`[nvn] dump_missing`), and `play` has them translated while the game runs: it hands the runtime its own
`shaders` command (`NXRT_NVN_TRANSLATE_CMD`), which the runtime starts in the background for each new batch, and runs
`shaders` once more after the game exits.

## NVIDIA DLSS

XC3's Switch 2 Edition calls the console's DLSS (NVN2 `nvnCommandBufferEvaluateDlss`, two networks: 1080p and 1440p
output, preset 5). With `[dlss] upscaler = dlss` the runtime hands those calls to NVIDIA DLSS on the PC through
Streamline (`runtime/src/gfx/extras/temporal_dlss.cpp`); `[upscale] render_quality` picks the mode (native = DLAA).
NVIDIA's DLLs are not in the repository or the release. `dlss` reads the eight files it needs (`sl.interposer`,
`sl.common`, `sl.dlss`, `sl.pcl`, `sl.reflex`, `NvLowLatencyVk`, `nvngx_dlss` and its licence) out of NVIDIA's
Streamline v2.14.16 release zip with HTTP range requests (58 MB instead of 263 MB), checks each against `DLSS_FILES`,
and puts them in `<data>\bin\upscalers\streamline`, where the runtime looks. `play` does the same first when DLSS is
chosen and the files are missing; if the download fails the runtime falls back to its built-in temporal upscaler.
`sl.pcl` and `NvLowLatencyVk` are not optional: without them Streamline never sees a present and refuses every evaluation.

With `[dlss] frame_gen = 1` (the launcher's Frame generation) two more files come from the same release:
`sl.dlss_g` and `nvngx_dlssg` (about 8 MB, checked against `DLSSG_FILES`). `dlss` and `play` fetch them only then.

On Linux, `dlss` prepares NVIDIA DLSS/DLAA and DLSS Frame Generation through NVIDIA NGX with the MIT `sl-ngx`
provider instead of Streamline: it downloads the v310.9.16 DLSS SDK Linux headers, `libnvsdk_ngx.a` and the
`libnvidia-ngx-dlss.so.310.9.16` / `libnvidia-ngx-dlssg.so.310.9.16` models from NVIDIA's DLSS repository into
`<data>/cache/ngx` (NVIDIA RTX SDKs License; never in the repository), checks their SHA-256 checksums, and builds
`libsl_ngx.so` with the player's Zig compiler into `<data>/bin/upscalers/ngx/` beside the model libraries. `play` does
the same first when `[dlss] upscaler = dlss`, `[upscale] mode = dlss/dlaa` or `[dlss] frame_gen = 1/dynamic` is
selected, and `status` reports `dlss: true` once the provider is ready. The runtime loads `libsl_ngx.so` for NVIDIA
GPUs on Linux (`temporal_dlss_ngx.cpp`, and `framegen_linux.cpp` for DLSS-G's presenter); non-NVIDIA devices hide
DLSS.

## AMD FSR

`[dlss] upscaler = fsr` and `[dlss] frame_gen = fsr` hand the calls to AMD FSR through the FidelityFX API
(`runtime/src/gfx/extras/temporal_ffx.cpp`). One FSR choice asks for FSR 4 and falls back automatically to FSR 3.1 /
FSR 3 when the card or provider cannot run it; legacy `fsr3`/`fsr4` values read as `fsr`. On Windows the `fsr`
command reads the signed Vulkan DLLs (the loader, upscaler and frame-generation DLLs) and AMD's licence out of the
tag v2.4.0 of the FidelityFX SDK repository, checks each against `FSR_FILES`, and puts only the missing ones needed
by the selected features in `<data>/bin/upscalers/fsr3`, where the runtime looks. `play` does the same first when a
selected feature is missing; `[upscale] fsr_dll` and `[dlss] frame_gen_dll` each override their own feature and skip
that feature's preparation. If preparation fails the runtime uses its built-in temporal upscaler or falls back to
FSR 3.

On Linux, AMD ships no native Vulkan library, so FSR 3.1 upscaling and FSR 3 frame generation are built into
`libxc3_rt.so` from the FidelityFX SDK v2.4.0 sources (`runtime/third_party/amd_ffx_framegen_sdk`, MIT). FSR 4.1.2
upscaling is built on the player's PC by the vendored `fsr4up-vk` source (`third_party/fsr4up-vk`, MIT, pinned
commit) from AMD's SHA-256-checked `amd_fidelityfx_upscaler_vk.dll`, and FSR 4.0.2 frame generation by the vendored
`fsr4fg-vk` source (`third_party/fsr4fg-vk`, MIT, pinned commit) from `amd_fidelityfx_framegeneration_vk.dll`, using
the Zig compiler `prepare` already fetched. The results, `amd_fidelityfx_upscaler_vk.so` and
`amd_fidelityfx_framegeneration_vk.so`, go into `<data>/bin/upscalers/fsr3/` beside AMD's licence and `SOURCE.txt`;
`fsr` verifies the stamped source/AMD-DLL version and skips rebuilding when current. Upscaling and frame generation
are prepared independently, so both FSR 4 options can be enabled together and one feature's custom library path does
not suppress the other's preparation. Selecting the unified `fsr` on Linux prepares the matching FSR 4 provider
and uses it when the card can run it, falling back to the linked FSR 3.1/FSR 3 otherwise (legacy `fsr3` still needs
no download). The launcher and `play` run this preparation when a selected FSR feature's library is missing.

## Other files

| file | what |
|---|---|
| `check-env.ps1`, `doctor.ps1` | the developer toolchain check (versions, every pinned source in `deps.lock.json`) |
| `deps.lock.json` | pinned external sources and tool versions |
