# Environment and toolchain

Everything needed to lift, compile and run the game on Windows or Linux from a checkout. On Windows run
`pwsh -NoProfile -File tools\setup\check-env.ps1` first: it reports what is missing and can fill in the Python
packages the lifter needs. A player running a release needs none of this. The Linux target, its host packages and
portable AppImage are described in [LINUX.md](LINUX.md).

## 1. Host toolchain

Put these on `PATH`, or point `XC2_ENV` at a script that does it (the build scripts dot-source that script):

| tool | used for |
|---|---|
| CMake 3.28+ | the `xc3_rt.dll` build (`xc3/release`) |
| Ninja | the CMake generator |
| LLVM / `clang-cl` 18+ | compiling `xc3_rt.dll` (`llvm-objdump`, `llvm-mc`, `llvm-cxxfilt` come along) |
| MSVC 14.4x + Windows SDK 10.0.2xxxx | headers and libraries `clang-cl` links against |
| Zig | compiling the lift and linking `xc3_boot.exe` (`XC2_ZIG`, `PATH`, or the copy under `third_party/fefw-recomp/game-build/release/zig`) |
| Vulkan SDK 1.4+ | `spirv-val` and the other SPIR-V tools, validation layers |
| .NET SDK 10 | the shader harness (Ryujinx's translator) |
| Python 3.12 | the lifter, the setup engine and the shader tools |
| vcpkg | `libvpx` and `libvorbis` (`x64-windows-static`) for the runtime; set `VCPKG_ROOT` |
| Node.js + Rust/cargo | the launcher (`launcher/`, Tauri) |
| Git | the build stamp (`git describe`) |

```powershell
$env:XC2_ENV = '<path to your env script>.ps1'     # optional, if the tools are not on PATH
```

## 2. Python packages

| package | needed by |
|---|---|
| `lz4` | the lifter: NSO LZ4 segments (`nxrecomp/nso.py`) |
| `capstone` 5.0.9 exactly | the lifter: jump-table disassembly (`nxrecomp/jumptables.py`) |
| `zstandard` | `.nup` unpacking and the zstd records of the XC3 shader archives |
| `unicorn`, `pyelftools` | only upstream oracle and survey tools (optional) |

`tools\setup\check-env.ps1` installs `lz4`/`capstone`/`unicorn` for you if it can find them locally.
`ModuleNotFoundError: No module named 'lz4'` or `'capstone'` means the environment is incomplete.
`build-release.ps1` (without `-SkipPython`) builds an embeddable Python with `capstone`, `lz4`, `zstandard` and
nxrecomp inside; `build.ps1` prefers it when it exists.

## 3. Build and run

| what | command |
|---|---|
| lift | `tools\build\build.ps1 -LiftOnly` |
| link | `tools\build\build-release.ps1` (`xc3_rt.dll` with CMake + clang-cl, `xc3_boot.exe` with Zig) |
| play | `tools\run\play.ps1 -Profile xc3dev` |
| package | `tools\build\make-package.ps1` |

A checkout and a release run the same split; [BUILD.md](BUILD.md) has the details.

### Linux host

| what | command / packages |
|---|---|
| packages (Ubuntu 22.04 baseline, glibc 2.35) | clang-18 + lld-18, CMake 3.25+, Ninja, pkg-config, `glslang-tools` (`glslangValidator` for the Linux runtime's built-in FSR 3.1 shaders), `libvorbis-dev libogg-dev libvpx-dev zlib1g-dev`, `libasound2-dev libpulse-dev libpipewire-0.3-dev` (SDL3 audio drivers; without the dev headers SDL3 builds no audio backend and the game falls back to the silent null sink), `libudev-dev libusb-1.0-0-dev` (SDL3 HIDAPI gamepad enumeration; without them controllers such as the Steam Controller are not seen at all), SDL3's X11/Wayland headers (`libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev libwayland-dev libxkbcommon-dev wayland-protocols libegl1-mesa-dev libgles2-mesa-dev`) |
| launcher | Node.js 22+, Rust stable, `libwebkit2gtk-4.1-dev libgtk-3-dev librsvg2-dev libssl-dev libayatana-appindicator3-dev libxdo-dev` |
| runtime | `cmake -S xc3/release -B xc3/build/linux-u22-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-18 -DCMAKE_CXX_COMPILER=clang++-18 -DNXRT_DEPS_DIR=$PWD/work/deps -DNXRT_ASTC2BC7=OFF -DXC3_LTO=OFF -DXC3_PGO=off && cmake --build xc3/build/linux-u22-release --target xc3_rt` |
| harness | `python3 tools/build/build-harness.py --out work/harness --rid linux-x64` (needs .NET SDK 10) |
| launcher build | `bash tools/build/build-launcher-linux.sh` |
| AppImage | `python3 tools/build/build-linux.py --runtime xc3/build/linux-u22-release --harness work/harness --launcher launcher/src-tauri/target/release/Aionios --cache work/linux-cache --out xc3/build/package` |
| engine | `python3 tools/setup/xc3_setup.py prepare --game <file.nup> --data <dir> --fetch-zig` then `... play --data <dir>` |
| tests | `xc3/build/linux-tests/nxrt_tests --all` (configure the runtime with `-DNXRT_BUILD_TESTS=ON -DNXRT_BUILD_GFX=ON -DNXRT_BUILD_GAMES=ON`) |

The Linux runtime is built against glibc 2.35 (Ubuntu 22.04) and links libvpx/libvorbis/ogg/SDL3/dav1d/libstdc++
statically; it needs only libc, libm and libz from the host, and SDL3 opens the host's `libudev.so.1` (and
`libusb-1.0.so.0` when a controller needs libusb) at run time for HIDAPI gamepads. The Tauri launcher uses the
host's WebKitGTK 4.1/GTK 3 libraries. CI builds and packages the same way in `.github/workflows/release.yml`
(Python/CI checks and `nxrt_tests` run before packaging, then the unpacked AppImage and its RecompLauncher
manifest/CLI entry points are smoke-tested; the workflow uploads workflow artifacts only and leaves release
publication to the maintainers); `.github/workflows/cpp-build.yml` also compiles the Linux runtime and
runs `nxrt_tests` on pushes and pull requests.

## 4. Data layout (read-only, never committed)

| path | what |
|---|---|
| `xc3\game\exefs\` | the 3.0.0 ExeFS: `main`, `sdk`, `subsdk0..3`, `rtld`, `main.npdm` |
| `xc3\game\romfs\` | the program's own romfs (only `dummy.bin`) |
| `xc3\game\dlc\<add-on id>\romfs\` | the add-on content; `010074F013263009` holds `bf3.ard`, `bf3.arh`, `movie\`, `sound\` |
| `xc3\build\boot\shader_cache\spirv\` | the translated shaders (`<hash>.spv`) |
| `work\save-xc3\`, `work\logs-xc3\`, `work\missing-xc3\` | the developer profile's saves, logs and run-time shader dumps |
| `work\` | scratch, git-ignored |

In a release the same things live under the player's data folder (`recompdata\`: `cache\game`, `cache\shaders`,
`save`, `logs`); see [tools/setup/README.md](../tools/setup/README.md).

## 5. Tools

| task | tool |
|---|---|
| environment check | `tools\setup\check-env.ps1`, `tools\setup\doctor.ps1` |
| address to symbol | `tools\analysis\symat.py` |
| `.nup` list / verify / unpack | `tools\analysis\nup_extract.py --list / --verify / --pkg N --out DIR` |
| guest function names for thread dumps | `tools\build\guest-symbols.ps1` (run by `build.ps1`) |
| patch one instruction (diagnostic) | `patch <addr> <orig> <new>` in `xc3\build\sites-<module>.txt`, then re-lift |
| log a function's arguments | `entryhook` + `NXRT_DEBUG_ENTRY` |
| dump memory at a crash | `[debug] dump_ptrs` / `dump_at` |
| GPU pass timings | `[prof] gpu_passes = 1` |
| collect a bug report | `tools\run\report.ps1` |

## 6. Diagnostics

Every switch lives in `nxrt.ini` next to the executable (or as an `NXRT_*` environment variable, which wins).

| switch | what it prints |
|---|---|
| `[gfx] validation = 1` | the Vulkan validation layer's complaints, with VUIDs. **Start here for anything that looks wrong on screen**: it is the only thing that says which call the driver rejected |
| `[gfx] log_fps = 1` | one line per second: mean/1% low/worst frame time, plus the GPU time of the present pass. A present pass of 0 ms with a black screen means the GPU is not doing the work |
| `[nvn] replay_stats = 60` | the replay phase breakdown every 60 frames (draw setup, call, out, per-phase µs) |
| `[prof] gpu_passes = 1` | GPU time per render pass and per non-pass operation (feedback copies, gaps, memory writes) |
| `[nvn] fb_debug = 1` | why a sampler binding is or is not treated as a self-sampled attachment |
| `[nvn] gpl = 0` | turns off `VK_EXT_graphics_pipeline_library`. **The first thing to try if the device is lost** (`vkQueueSubmit2` returning -4, a TDR in the event log) |
| `[nvn] async_submit = 0` | serialises submissions; narrows down a hang that only happens with several frames in flight |
| `[debug] dump_ptrs` / `dump_at` | dumps memory at a crash |

The log names the device's capabilities once, near the top:

```
gfx: features: geometry 1 float64 1 ... hostMemImport 1 pushDesc 1 uboRobustness 0
gfx: swapchain 2560x1440, 4 images, format 64, color space 1000104008 (hdr10), present mode fifo
```

If a line there says a feature is 0 that you expect to be 1, that is the first thing to look at.

## 7. Pitfalls

1. The sites tables (`xc3\sites\*.txt`, `xc3\build\sites-*.txt`) must stay **pure ASCII**: the lifter reads them as ANSI.
2. A lift is redone when its ExeFS module or its sites file is newer than the lifted code; delete
   `xc3\build\lift\<module>\.base` to force one.
3. `build.ps1 -LiftOnly` stops after the lift; the link is `build-release.ps1`.
4. Wait about 25 s after the game exits before starting it again; a fast relaunch hits
   `MapViewOfFileEx error 487` and the game asserts.
5. The game is single-instance: linking while it runs fails with `permission denied`.
6. Do not set `[gfx] present_mode = mailbox`: an HDR surface may not support it and it silently degrades.
