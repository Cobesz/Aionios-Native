Aionios Native (Linux AppImage)
===============================

Xenoblade Chronicles 3 - Nintendo Switch 2 Edition, recompiled to run natively on Linux with Vulkan.

This image contains no game data. You need your own copy of the game, version 3.0.0, as a .nup file
(the dump includes the game's add-on content, which holds most of its data).

Running it
----------
Make the AppImage executable and run it directly (or run it with --appimage-extract-and-run when FUSE is not
available). On first use pass your .nup and a writable data folder; the setup engine unpacks the game, translates
and compiles the game code with Zig (downloaded once from ziglang.org and checked), translates the shaders and
writes nxrt.ini:

    ./Aionios-Native-v<version>-Linux-x86_64.AppImage prepare --game /path/to/game.nup --data ~/.local/share/aionios --fetch-zig
    ./Aionios-Native-v<version>-Linux-x86_64.AppImage play    --data ~/.local/share/aionios
    ./Aionios-Native-v<version>-Linux-x86_64.AppImage play    --data ~/.local/share/aionios --headless --seconds 60

For `prepare`/`play` without --app the data folder defaults to $RECOMPLAUNCHER_DATA, else
$XDG_DATA_HOME/aionios. Keep about 45 GB free in that data folder. The first build takes a while.

Requirements: x86-64 Linux with a Vulkan 1.3 driver (Mesa RADV/ANV or the NVIDIA driver), a Wayland or X11 session,
and the usual desktop libraries. The image ships its own Python, shader harness, spirv-val and the runtime.
Zig is not bundled: prepare downloads the pinned x86_64-linux archive once.

RecompLauncher
--------------
The image root carries recomplauncher.json and a root Aionios CLI wrapper. RecompLauncher reads the manifest
straight from the AppImage, unpacks the image into a plain folder and runs AppRun (or Aionios) with --prepare and
--play, using {data} in RECOMPLAUNCHER_DATA. Easy Setup enables --fetch-zig on Linux, and the setup engine writes
{data}/prepare.done only after the executable and nxrt.ini are ready.

What is in the image
--------------------
    AppRun                          entry point (launcher/CLI dispatch)
    Aionios                         root CLI wrapper for RecompLauncher
    recomplauncher.json             Easy Setup manifest (Windows + Linux programs, Linux glibc 2.35 / Vulkan 1.3)
    usr/bin/Aionios                 Tauri launcher
    usr/share/aionios/engine/       xc3_setup.py, shader tools, mod tools, stub sources, hook site tables, nxrecomp headers, fsr4up-vk, fsr4fg-vk and sl-ngx sources
    usr/share/aionios/runtime/      libxc3_rt.so + xc3_rt.map
    usr/share/aionios/tools/        bundled Python 3.12 (with nxrecomp), shader harness, spirv-val
    usr/share/aionios/licenses/     project and third-party licences

Notes
-----
- The lifted game code is built on your PC into <data>/bin/xc3_boot against libxc3_rt.so; no game code is in the image.
- On Linux NVIDIA, DLSS/DLAA and DLSS Frame Generation (RTX 40+, SDR output) are built on the PC from NVIDIA's DLSS
  SDK and the MIT sl-ngx provider when chosen. One AMD FSR choice is offered for upscaling and frame generation.
  FSR 3.1 upscaling and FSR 3 frame generation are
  built into the runtime; FSR 4.1.2 upscaling and FSR 4.0.2 frame generation are built on this PC from AMD's
  SHA-256-checked FidelityFX SDK DLLs when FSR is first chosen (FSR 4 frame generation needs a Radeon RX 9000 card;
  other cards fall back to FSR 3), using the bundled Zig, and are selected automatically when supported. FSR frame
  generation can be toggled live in the F1 menu. HDR, audio (through SDL3/PipeWire), input, mods and the F1 overlay
  are supported on Linux.
- Logs are in <data>/logs; saves in <data>/save; the shader cache in <data>/cache/shaders/spirv (append-only).
- The game is single-instance. Wait about 25 seconds after it exits before starting it again.
