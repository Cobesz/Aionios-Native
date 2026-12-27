# SPDX-License-Identifier: GPL-3.0-or-later
# Linux target: source lists that replace the Windows-only backends. Included from CMakeLists.txt before the main
# source glob (which then picks up platform/linux/*.cpp through NXRT_LINUX_SOURCES). Windows builds never read this file.

set(NXRT_LINUX_SOURCES "")
# The Win32 compatibility shim (platform/linux/win32_compat.cpp and the .inc files it includes). The gfx stubs are
# compiled into nxrt_gfx (cmake/gfx.cmake), not into the core library.
file(GLOB NXRT_LINUX_COMPAT_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/platform/linux/*.cpp")
list(FILTER NXRT_LINUX_COMPAT_SOURCES EXCLUDE REGEX "gfx_stubs_linux[.]cpp$")
list(FILTER NXRT_LINUX_COMPAT_SOURCES EXCLUDE REGEX "audio_sink_linux[.]cpp$")
list(APPEND NXRT_LINUX_SOURCES ${NXRT_LINUX_COMPAT_SOURCES})
