# Third-party notices

This repository contains and links against third-party software. Components that are checked in are listed with
their path; components fetched at build time by CMake (`FetchContent`, see
`third_party/fefw-recomp/runtime/cmake/gfx_deps.cmake`) are listed with their upstream projects.

## Checked into this repository

| component | path | licence |
|---|---|---|
| fefw-recomp runtime (fork of Goldoire/fefw-recomp) | `third_party/fefw-recomp` | **GPL-3.0** (see its `LICENSE` and `MODIFICATIONS.md`) |
| AMD FidelityFX API headers | `third_party/fefw-recomp/runtime/third_party/amd_ffx_api` | MIT (see its `LICENSE.txt`) |
| AMD FidelityFX API, frame generation | `third_party/fefw-recomp/runtime/third_party/amd_ffx_api_fg` | MIT (see its `LICENSE.txt`) |
| AMD FidelityFX SDK v2.4.0 upscaling and frame-generation sources (subset, with generated shader blobs) | `third_party/fefw-recomp/runtime/third_party/amd_ffx_framegen_sdk` | MIT (see its `LICENSE-AMD-FX-SDK.md`) |
| fsr4fg-vk (FSR 4.0.2 Linux frame-generation provider; includes AMD FidelityFX API headers and Khronos SPIR-V grammar/Vulkan headers) | `third_party/fsr4fg-vk` | MIT (see its `LICENSE`, `LICENSE-SPIRV-Headers.md`, `THIRD_PARTY_NOTICES.md`) |
| AMD FidelityFX FSR 1 | `third_party/fefw-recomp/runtime/third_party/ffx_fsr1` | MIT (see its `LICENSE.txt`) |
| `fsr4up-vk` (Linux FSR 4.1.2 provider sources) | `third_party/fsr4up-vk` | MIT (see its `LICENSE` and `THIRD_PARTY_NOTICES.md`) |
| `sl-ngx` (Linux Vulkan DLSS/DLAA/DLSS-G provider over NVIDIA NGX, with its frame-generation presenter; includes NVIDIA Streamline public headers) | `third_party/sl-ngx` | MIT (see its `LICENSE`, `include/sl/LICENSE-Streamline.txt`, `ORIGIN.txt`) |
| NVIDIA Image Scaling | `third_party/fefw-recomp/runtime/third_party/nvidia_nis` | MIT (see its `LICENSE.txt`) |
| NVIDIA Streamline | `third_party/fefw-recomp/runtime/third_party/nvidia_streamline` | MIT (see its `license.txt`) |
| dav1d (movie decoding) | `third_party/fefw-recomp/runtime/third_party/dav1d` | BSD-2-Clause (see its `COPYING`) |
| DejaVu Sans (fonts) | `third_party/fefw-recomp/runtime/assets/fonts` | Bitstream Vera / public domain additions |
| Source Han Sans SC Regular (the HUD and overlay text face, shipped as `fonts\SourceHanSansSC-Regular.otf`) | `third_party/fefw-recomp/runtime/assets/fonts` | SIL OFL-1.1 (see `licenses/OFL-1.1.txt`); unmodified |
| Alegreya Sans Medium and ExtraBold (the F1 menu's text face; Copyright 2013 The Alegreya Sans Project Authors, <https://github.com/huertatipografica/Alegreya-Sans>) | `third_party/fefw-recomp/runtime/assets/fonts` (`AlegreyaSans-Menu-*.ttf`) | SIL OFL-1.1 (see `licenses/OFL-1.1.txt`); modified: Latin characters only, with lining figures |
| Kenney input prompts | `third_party/fefw-recomp/runtime/assets/prompts` | CC0 |
| nxnative Opus HLE (ported into `x2_opus301.cpp`) | `xc2/src/x2_opus301.cpp` | **MIT** (see `LICENSE.nxnative.MIT`) |
| miniz (inflate for 3D navigation mesh) | `third_party/miniz` | MIT (see its `LICENSE`) |

## Shipped in the release package

| component | where | licence |
|---|---|---|
| SPIRV-Tools `spirv-val.exe` (the harness validates every translated shader with it) | `tools\spirv-val\` | Apache-2.0 (see its `LICENSE.txt` there) |
| FFmpeg, shared GPL build `avcodec-63 / avformat-63 / avutil-61 / swresample-7 / swscale-10` (the film's hardware decoders through libavcodec + D3D11VA) | `runtime\` next to `xc2_boot.exe` | GPL-3.0-or-later; full text in `licenses\FFMPEG-LICENSE.txt` |

FFmpeg is executed as a library, unmodified, from the shared build published at
<https://github.com/BtbN/FFmpeg-Builds> (`ffmpeg-master-latest-win64-gpl-shared`). The runtime that loads it is
GPL-3.0-or-later, so the combination stays under the same licence. Corresponding source for the FFmpeg libraries: the
same release tree (`ffmpeg-master-latest-win64-gpl-shared` publishes the matching sources next to the binaries), or on
request — written offers are honoured for three years from the release date.

## Tool sources

The tools under `third_party/fefw-recomp/tools/` keep their licence copies next to the material they cover:

| material | licence file | licence | what it is |
|---|---|---|---|
| Sascha Willems' Vulkan samples (commit `1cbc8d87`) | `tools/shaders/licenses/LICENSE.SaschaWillems-Vulkan.MIT` | MIT | the stand-in shader corpus in `tools/shaders/corpus/sascha_dksh/` is **compiled from** those samples' GLSL |
| Mesa NAK (`src/nouveau/compiler/nak/sm70_encode.rs`) | `tools/shaders/licenses/LICENSE.mesa-nak.MIT` | MIT | used by `tools/shaders/ampere/decoder`: the Volta+ encoders were **inverted into decode rules** (opcodes, field positions, modifier encodings); no source copied |
| Ryujinx / Ryubing | `tools/shaders/licenses/LICENSE.Ryubing.MIT`, `tools/tiling/licenses/LICENSE.Ryubing.MIT` | MIT | the shader translator packages and the tiling tables |
| SuperMarioWonderRecomp (BelmanteGu) | `tools/shaders/licenses/LICENSE.SuperMarioWonderRecomp.MIT`, `tools/tiling/licenses/LICENSE.SuperMarioWonderRecomp.MIT` | MIT | recompilation findings that both tools cross-check against |
| smo-recomp | `tools/shaders/licenses/LICENSE.smo-recomp.GPL-3.0` | GPL-3.0 | reference findings |
| astc-encoder | `tools/textures/licenses/LICENSE.astc-encoder.Apache-2.0` | Apache-2.0 | the ASTC encoder the texture tool drives (also fetched at build time) |
| bc7enc_rdo | `tools/textures/licenses/LICENSE.bc7enc_rdo` | see the file | BC7 encoder; it bundles **bc7e.ispc** (Apache-2.0, Binomial LLC) and **LodePNG** (Lode Vandevenne) |
| ISPC | `tools/textures/licenses/LICENSE.ispc.BSD-3-Clause` | BSD-3-Clause | the ISPC runtime the BC7 encoder is built with |

## Kept outside this repository

| component | where | licence |
|---|---|---|
| fefw-recomp 0.2.0 reference snapshot | `work/ref/fefw-recomp-ref-0.2.0` (git-ignored; 558 files kept because upstream may be deleted — see `UPSTREAM.md`) | **GPL-3.0** |
| Ryujinx shader translator (`Spv.Generator`, `Ryujinx.Graphics.Shader`) | staged by `tools/build/build-harness.py`, not checked in | **MIT** |
| NVIDIA Streamline (`v2.14.16`) & DLSS (`nvngx_dlss.dll`) | Not in repository or release package; downloaded on demand from NVIDIA's GitHub release when the player chooses DLSS (`tools/setup/xc3_setup.py dlss`, checksums pinned) into `recompdata/bin/upscalers/streamline/` | Streamline: MIT; `nvngx_dlss.dll`: NVIDIA RTX SDKs LICENSE (see `runtime/THIRD_PARTY_NOTICES.md`) |
| NVIDIA DLSS SDK (`v310.9.16` Linux NGX core and DLSS/DLSS-G models) | Not in repository or release package. When DLSS or DLSS Frame Generation is chosen on Linux, setup downloads the SDK headers, `libnvsdk_ngx.a`, `libnvidia-ngx-dlss.so.310.9.16` and `libnvidia-ngx-dlssg.so.310.9.16` from NVIDIA's DLSS repository (NVIDIA RTX SDKs License, `NVIDIA-DLSS-LICENSE.txt` in the player's data folder), checks SHA-256 checksums, and builds the MIT `sl-ngx` provider into `<data>/bin/upscalers/ngx/` with the player's Zig compiler | NVIDIA RTX SDKs License (player-downloaded; see `third_party/sl-ngx/ORIGIN.txt` and `third_party/sl-ngx/README.md`) |
| AMD FidelityFX FSR 3.1/FSR 4 upscaling and FSR 3/FSR 4 frame generation (`v2.4.0`) | Not in repository or release package. On Windows the signed Vulkan DLLs (`amd_fidelityfx_loader_vk`, `amd_fidelityfx_upscaler_vk`, `amd_fidelityfx_framegeneration_vk`) and AMD's licence are downloaded on demand from AMD's GPUOpen repository when the player chooses AMD FSR upscaling or frame generation (`tools/setup/xc3_setup.py fsr`, checksums pinned) into `recompdata/bin/upscalers/fsr3/`. On Linux the DLLs are downloaded there as data: the upscaler DLL is built by the vendored `fsr4up-vk` (`third_party/fsr4up-vk`, MIT) into `amd_fidelityfx_upscaler_vk.so`, the frame-generation DLL by `fsr4fg-vk` (`third_party/fsr4fg-vk`, MIT) into `amd_fidelityfx_framegeneration_vk.so`, both with the player's Zig compiler; FSR 3.1 upscaling and FSR 3 frame generation are built from the MIT SDK v2.4.0 sources under `runtime/third_party/amd_ffx_framegen_sdk` | MIT for these DLLs (listed under MIT in the SDK's `Kits/FidelityFX/docs/license.md`; see `runtime/THIRD_PARTY_NOTICES.md`, `third_party/fsr4up-vk/THIRD_PARTY_NOTICES.md` and `third_party/fsr4fg-vk/THIRD_PARTY_NOTICES.md`) |

## Read for reference only, no code copied

| project | what |
|---|---|
| [AksharDP/xc2-recomp](https://github.com/AksharDP/xc2-recomp) | the Switch 1 recompilation, read to cross-check findings | **MIT** |

## Fetched at build time

| component | fetched by | licence |
|---|---|---|
| SDL3 | `runtime/cmake/gfx_deps.cmake` | Zlib |
| RenHDrum 0.8.0 (`renhdrum.dll`, prebuilt by its author) | `tools/build/fetch-renhdrum.ps1`, SHA-256 pinned in `tools/setup/deps.lock.json`; shipped in a release as `runtime\renhdrum.dll` | MIT OR Apache-2.0 |
| Vulkan-Headers | idem | Apache-2.0 |
| volk | idem | MIT |
| VulkanMemoryAllocator | idem | MIT |
| Dear ImGui | idem | MIT |
| zstd | idem | BSD-3-Clause |
| astc-encoder / bc7enc_rdo | texture transcoder step | Apache-2.0 / MIT |
| Ryujinx packages | `tools/build/build-harness.py` | MIT |

## External tools the build expects on the machine

The Visual Studio Build Tools / MSVC runtime, LLVM (clang-cl, llvm-lib), CMake, Ninja, the .NET SDK, the Vulkan
SDK (spirv-as / spirv-dis / spirv-val / glslc), NASM and Python are used but not redistributed here; each carries
its own licence. [nxrecomp](https://github.com/drakolordx7/nxrecomp) (GPL-3.0) is cloned into
`third_party/nxrecomp` by the user.

## Game code and assets

Not included, not licensed here. The lifted C++ that the build produces from the game's NSO modules is derived
from copyrighted code and is **not** covered by this repository's licence; do not redistribute builds.
