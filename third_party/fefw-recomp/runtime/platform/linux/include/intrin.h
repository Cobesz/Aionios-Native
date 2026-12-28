// SPDX-License-Identifier: GPL-3.0-or-later
// Linux build only: <intrin.h> resolves to the compiler's x86 intrinsics plus the Win32 shim.
#pragma once
#include <x86intrin.h>
#include "../win32_compat.h"
