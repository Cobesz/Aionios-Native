// SPDX-License-Identifier: GPL-3.0-or-later
// Pattern from smo-recomp runtime/core/hostrt.c crash_filter (RtlVirtualUnwind loop).
#include "stackwalk.h"

#ifdef __linux__
#include <sys/uio.h>
#include <unistd.h>
#endif

namespace nxrt::detail {

namespace {

bool stack_readable(DWORD64 addr, size_t bytes) {
    if (addr < 0x10000 || (addr & 7) != 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(addr)), &mbi, sizeof mbi)) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    const DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                            PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if (!(mbi.Protect & kReadable)) return false;
    const DWORD64 region_end = static_cast<DWORD64>(reinterpret_cast<uintptr_t>(mbi.BaseAddress)) + mbi.RegionSize;
    return addr + bytes <= region_end;
}

}  // namespace

size_t capture_stack(const CONTEXT* ctx, uint64_t* frames, size_t max) {
    if (!ctx || !frames || max == 0) return 0;
#ifdef _WIN32
    CONTEXT c = *ctx;
    size_t n = 0;
    __try {
        while (n < max && c.Rip) {
            frames[n++] = c.Rip;
            DWORD64 image_base = 0;
            RUNTIME_FUNCTION* rf = RtlLookupFunctionEntry(c.Rip, &image_base, nullptr);
            if (!rf) {  // leaf function without unwind info: the return address is at [rsp]
                if (!stack_readable(c.Rsp, sizeof(DWORD64))) break;
                c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp);
                c.Rsp += 8;
                if (n > 1) break;   // only the first frame may be a leaf; anything else means we lost the chain
                continue;
            }
            if (!stack_readable(c.Rsp, 64)) break;
            void* handler_data = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, c.Rip, rf, &c, &handler_data, &establisher, nullptr);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Under Wine/Proton, unwinding a thread suspended inside a unix-call transition can fault in ntdll!RtlVirtualUnwind.
    }
    return n;
#else
    // Linux: walk the frame-pointer chain (the runtime is built with -fno-omit-frame-pointer). Each frame holds the
    // caller's RBP at [rbp] and the return address at [rbp+8]. Memory is probed with process_vm_readv instead of
    // VirtualQuery: the watchdog calls this while every other thread is parked, and a parked thread may hold a host
    // lock that VirtualQuery or our memory registry would need.
    size_t n = 0;
    if (ctx->Rip) frames[n++] = ctx->Rip;
    uint64_t rbp = ctx->Rbp;
    while (n < max && rbp) {
        if (rbp < 0x10000 || (rbp & 7)) break;
        uint64_t pair[2] = {0, 0};
        struct iovec local{pair, sizeof pair};
        struct iovec remote{reinterpret_cast<void*>(static_cast<uintptr_t>(rbp)), sizeof pair};
        if (::process_vm_readv(::getpid(), &local, 1, &remote, 1, 0) != static_cast<ssize_t>(sizeof pair)) break;
        const uint64_t next_rbp = pair[0], next_rip = pair[1];
        if (!next_rip) break;
        frames[n++] = next_rip;
        if (next_rbp <= rbp + 16) break;
        rbp = next_rbp;
    }
    return n;
#endif
}

}  // namespace nxrt::detail
