// SPDX-License-Identifier: GPL-3.0-or-later
// Included from win32_compat.cpp: errors, virtual memory, memory-mapped sections, exceptions and threads.

extern "C" {

DWORD GetLastError(void) { return t_last_error; }
void SetLastError(DWORD err) { t_last_error = err; }

// Lock-free handle peek for the freeze watchdog: the target thread is parked while these run and may itself have been
// suspended holding g_handles_mu. A handle in these paths is a live HandleBox (the watchdog owns a duplicate).
ThreadObj* peek_thread(HANDLE h) {
    if (!h || h == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-1)) || h == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-2))) return nullptr;
    auto* box = static_cast<HandleBox*>(h);
    if (!box->obj || box->obj->kind != Kind::Thread) return nullptr;
    return static_cast<ThreadObj*>(box->obj.get());
}

// ---- memory -----------------------------------------------------------------------------------------------------
void register_write_watch(uint64_t base, uint64_t size);
void unregister_write_watch(uint64_t base);
LPVOID VirtualAlloc(LPVOID addr, SIZE_T size, DWORD type, DWORD protect) {
    if (size == 0) return nullptr;
    std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
    const uint64_t a = reinterpret_cast<uint64_t>(addr);
    if (type & MEM_RESERVE) {
        uint64_t base = a & ~0xFFFull;
        size_t reserve_size = (static_cast<size_t>(size) + 0xFFFFu) & ~size_t{0xFFFFu};
        if (a) {
            // Exact reservation (fixed address). If one of our regions already covers it, this is a commit.
            if (MemRegion* r = find_region_locked(a)) {
                if (a >= r->base && a + size <= r->base + r->size && (type & MEM_COMMIT)) {
                    return VirtualAlloc(addr, size, type & ~MEM_RESERVE, protect);
                }
            }
            void* p = ::mmap(reinterpret_cast<void*>(base), reserve_size, PROT_NONE,
                             MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
            if (p == MAP_FAILED) {
                set_error_from_errno();
                return nullptr;
            }
            if (reinterpret_cast<uint64_t>(p) != base) {
                ::munmap(p, reserve_size);
                SetLastError(ERROR_INVALID_ADDRESS);
                return nullptr;
            }
        } else {
            void* p = ::mmap(nullptr, reserve_size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
            if (p == MAP_FAILED) {
                set_error_from_errno();
                return nullptr;
            }
            base = reinterpret_cast<uint64_t>(p);
        }
        record_region(base, reserve_size, false, MEM_PRIVATE, (type & MEM_WRITE_WATCH) != 0, base, reserve_size,
                      (type & MEM_COMMIT) ? protect : PAGE_NOACCESS);
        if (type & MEM_WRITE_WATCH) register_write_watch(base, reserve_size);
        if (type & MEM_COMMIT) {
            if (!page_protect_range(base, reserve_size, protect)) {
                ::munmap(reinterpret_cast<void*>(base), reserve_size);
                g_mem.erase(base);
                set_error_from_errno();
                return nullptr;
            }
            MemRegion& r = g_mem[base];
            for (auto& b : r.prot) b = static_cast<uint8_t>(protect);
        }
        // No maps-cache invalidation: VirtualQuery answers this region from g_mem and stops free gaps at the next
        // registered region, so mapping guest memory does not force every other thread to re-read /proc/self/maps.
        return reinterpret_cast<void*>(base);
    }
    if (type & MEM_COMMIT) {
        // Commit inside an existing reservation, a section view, or an anonymous region created by MapViewOfFile.
        uint64_t start = a & ~0xFFFull;
        uint64_t end = (a + size + 0xFFF) & ~uint64_t{0xFFF};
        MemRegion* region = find_region_locked(start);
        if (!region) {
            // Not ours (a mapping the C runtime made): mprotect directly if it is mapped.
            if (::mprotect(reinterpret_cast<void*>(start), end - start, posix_from_prot(protect)) == 0) {
                invalidate_maps();   // protection changed outside the registry
                return reinterpret_cast<void*>(start);
            }
            set_error_from_errno();
            return nullptr;
        }
        if (end > region->base + region->size) {
            SetLastError(ERROR_INVALID_ADDRESS);
            return nullptr;
        }
        if (region->section) {
            if (!section_apply_locked(*region, start, end, protect, true)) return nullptr;
        } else {
            if (!page_protect_range(start, end - start, protect)) {
                set_error_from_errno();
                return nullptr;
            }
            const uint64_t p0 = (start - region->base) / 4096, p1 = (end - region->base) / 4096;
            for (uint64_t p = p0; p < p1 && p < region->prot.size(); ++p) region->prot[p] = static_cast<uint8_t>(protect);
        }
        return reinterpret_cast<void*>(start);
    }
    SetLastError(ERROR_INVALID_PARAMETER);
    return nullptr;
}

LPVOID VirtualAllocEx(HANDLE, LPVOID addr, SIZE_T size, DWORD type, DWORD protect) { return VirtualAlloc(addr, size, type, protect); }

BOOL VirtualFree(LPVOID addr, SIZE_T size, DWORD type) {
    if (!addr) return FALSE;
    std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
    const uint64_t base = reinterpret_cast<uint64_t>(addr);
    if (type & MEM_RELEASE) {
        MemRegion* r = find_region_locked(base);
        if (r && base == r->base) {
            uint64_t alloc_base = r->alloc_base, alloc_size = r->alloc_size;
            if (r->view) {
                ::munmap(reinterpret_cast<void*>(base), r->size);
                MemRegion copy = *r;
                g_mem.erase(r->base);
                section_remove_view_locked(copy);
                maps_remove_range(base, copy.size);
                return TRUE;
            }
            // Erase every region belonging to this reservation (committed sub-regions are stored inside one record).
            const uint64_t released_base = r->base;
            ::munmap(reinterpret_cast<void*>(alloc_base), alloc_size);
            unregister_write_watch(alloc_base);
            static thread_local bool in_erase = false;
            (void)in_erase;
            g_mem.erase(released_base);
            maps_remove_range(alloc_base, alloc_size);
            return TRUE;
        }
        // A mapping created by VirtualAlloc(MEM_COMMIT) without a reservation, or a view the registry does not know.
        invalidate_maps();
        const auto maps = read_maps();
        for (const auto& m : maps) {
            if (m.start == base) {
                if (::munmap(reinterpret_cast<void*>(m.start), m.end - m.start) == 0) {
                    invalidate_maps();
                    return TRUE;
                }
                set_error_from_errno();
                return FALSE;
            }
        }
        SetLastError(ERROR_INVALID_ADDRESS);
        return FALSE;
    }
    if (type & MEM_DECOMMIT) {
        uint64_t start = base & ~uint64_t{0xFFF};
        uint64_t end = (base + size + 0xFFF) & ~uint64_t{0xFFF};
        MemRegion* r = find_region_locked(start);
        if (!r) {
            SetLastError(ERROR_INVALID_ADDRESS);
            return FALSE;
        }
        // Windows MEM_DECOMMIT releases the pages (zero-fill next time). madvise + noaccess approximates it.
        if (r->section) {
            if (!section_apply_locked(*r, start, end, 0, false)) return FALSE;
            return TRUE;
        }
        // Anonymous pages return to the zero page with MADV_DONTNEED; dma-buf pages do not support it (EINVAL), so
        // zero those explicitly while they are still accessible. The mapping itself stays in place for dma-buf
        // pages so a later VirtualAlloc(MEM_COMMIT) re-enables the same BO pages the GPU imports.
        uint64_t pos = start;
        for (const auto& [db, ds] : g_dmabuf_ranges) {
            const uint64_t lo = std::max(start, db), hi = std::min(end, db + ds);
            if (lo >= hi || hi <= pos) continue;
            if (pos < lo) ::madvise(reinterpret_cast<void*>(pos), lo - pos, MADV_DONTNEED);
            for (uint64_t a = lo; a < hi; a += 4096) {
                MemRegion* rr = find_region_locked(a);
                if (!rr) continue;
                const size_t p = static_cast<size_t>((a - rr->base) / 4096);
                if (p >= rr->prot.size() || rr->prot[p] == 0) continue;
                const int old = posix_from_prot(rr->prot[p]);
                if (!(old & PROT_WRITE)) ::mprotect(reinterpret_cast<void*>(a), 4096, old | PROT_READ | PROT_WRITE);
                std::memset(reinterpret_cast<void*>(a), 0, 4096);
                if (!(old & PROT_WRITE)) ::mprotect(reinterpret_cast<void*>(a), 4096, old);
            }
            pos = hi;
        }
        if (pos < end) ::madvise(reinterpret_cast<void*>(pos), end - pos, MADV_DONTNEED);
        if (!page_protect_range(start, end - start, PAGE_NOACCESS)) {
            set_error_from_errno();
            return FALSE;
        }
        const uint64_t p0 = (start - r->base) / 4096, p1 = (end - r->base) / 4096;
        for (uint64_t p = p0; p < p1 && p < r->prot.size(); ++p) r->prot[p] = 0;
        return TRUE;
    }
    return FALSE;
}

BOOL nxrt_host_dmabuf_bind(uint64_t base, uint64_t size, int fd) {
    // The range stays registered: its VirtualQuery answer comes from g_mem, not from a /proc/self/maps reload.
    std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
    return dmabuf_bind_locked(base, size, fd) ? TRUE : FALSE;
}
BOOL nxrt_host_dmabuf_unbind(uint64_t base, uint64_t size) {
    std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
    return dmabuf_unbind_locked(base, size) ? TRUE : FALSE;
}
BOOL nxrt_host_dmabuf_overlaps(uint64_t base, uint64_t size) {
    if (!size) return FALSE;
    std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
    return dmabuf_overlaps_locked(base, base + size) ? TRUE : FALSE;
}
BOOL nxrt_host_dmabuf_covers(uint64_t base, uint64_t size) {
    if (!size || (base & 0xFFF) || (size & 0xFFF)) return FALSE;
    std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
    const uint64_t end = base + size;
    if (end < base) return FALSE;
    uint64_t cur = base;
    while (cur < end) {
        auto it = g_dmabuf_ranges.upper_bound(cur);
        if (it != g_dmabuf_ranges.begin()) {
            auto p = std::prev(it);
            if (p->first + p->second > cur) it = p;
        }
        if (it == g_dmabuf_ranges.end() || it->first > cur || it->first + it->second <= cur) return FALSE;
        cur = std::min(end, it->first + it->second);
    }
    return TRUE;
}

BOOL VirtualProtect(LPVOID addr, SIZE_T size, DWORD protect, PDWORD old) {
    if (!addr || size == 0) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
    const uint64_t start = reinterpret_cast<uint64_t>(addr) & ~uint64_t{0xFFF};
    const uint64_t end = (reinterpret_cast<uint64_t>(addr) + size + 0xFFF) & ~uint64_t{0xFFF};
    MemRegion* r = find_region_locked(start);
    if (r) {
        if (old) {
            const uint64_t p = (reinterpret_cast<uint64_t>(addr) - r->base) / 4096;
            const uint8_t cur = p < r->prot.size() ? r->prot[p] : 0;
            *old = cur ? cur : PAGE_NOACCESS;
        }
        if (end > r->base + r->size) { SetLastError(ERROR_INVALID_ADDRESS); return FALSE; }
        if (r->section) {
            if (!section_apply_locked(*r, start, end, protect, false)) return FALSE;
            return TRUE;
        }
        if (!page_protect_range(start, end - start, protect)) { set_error_from_errno(); return FALSE; }
        const uint64_t p0 = (start - r->base) / 4096, p1 = (end - r->base) / 4096;
        for (uint64_t p = p0; p < p1 && p < r->prot.size(); ++p)
            r->prot[p] = (protect == PAGE_NOACCESS && !r->view) ? 0 : static_cast<uint8_t>(protect);
        return TRUE;
    }
    // A mapping outside our registry: ask /proc/self/maps for the current protection. Inside registered regions
    // protection changes do not touch the maps cache: VirtualQuery answers them from the region's page table, and the
    // write tracker makes many of these changes per frame.
    if (old) {
        invalidate_maps();
        *old = PAGE_READWRITE;
        for (const auto& m : read_maps()) {
            if (start >= m.start && start < m.end) {
                const bool rd = m.perms[0] == 'r', wr = m.perms[1] == 'w', ex = m.perms[2] == 'x';
                *old = ex ? (wr ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ) : (wr ? PAGE_READWRITE : (rd ? PAGE_READONLY : PAGE_NOACCESS));
                break;
            }
        }
    }
    if (!page_protect_range(start, end - start, protect)) { set_error_from_errno(); return FALSE; }
    invalidate_maps();
    return TRUE;
}

BOOL VirtualProtectEx(HANDLE, LPVOID addr, SIZE_T size, DWORD protect, PDWORD old) {
    return VirtualProtect(addr, size, protect, old);
}

SIZE_T VirtualQuery(LPCVOID addr, PMEMORY_BASIC_INFORMATION mbi, SIZE_T len) {
    if (!mbi || len < sizeof *mbi) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
    std::memset(mbi, 0, sizeof *mbi);
    const uint64_t a = reinterpret_cast<uint64_t>(addr);
    {
        std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
        if (MemRegion* r = find_region_locked(a)) {
            const uint64_t p = (a - r->base) / 4096;
            // Report the run of pages with the same protection as one region (like Windows does).
            const uint8_t cur = p < r->prot.size() ? r->prot[p] : 0;
            uint64_t q = p + 1;
            while (q < r->prot.size() && r->prot[q] == cur) ++q;
            const uint64_t base = r->base + p * 4096;
            mbi->BaseAddress = reinterpret_cast<PVOID>(base);
            mbi->AllocationBase = reinterpret_cast<PVOID>(r->alloc_base);
            mbi->AllocationProtect = r->prot.empty() ? PAGE_NOACCESS : (r->prot[0] ? r->prot[0] : PAGE_NOACCESS);
            mbi->RegionSize = (q - p) * 4096;
            mbi->Protect = cur ? cur : PAGE_NOACCESS;
            mbi->State = cur ? MEM_COMMIT : MEM_RESERVE;
            mbi->Type = r->type;
            return sizeof *mbi;
        }
    }
    // Not in our registry: consult the cached /proc/self/maps snapshot. A gap is MEM_FREE until the next mapping (or the
    // address limit). A binary search over the sorted entries keeps the VAMM granule scan fast. Registered regions
    // created after the snapshot are not in it (their creation does not invalidate it), so the gap also stops at the
    // next region in g_mem.
    const uint64_t kLimit = 0x7FFFFFFFFFFFull;
    uint64_t next_reg = kLimit;
    {
        std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
        if (MemRegion* r = find_region_locked(a)) {
            const uint64_t p = (a - r->base) / 4096;
            const uint8_t cur = p < r->prot.size() ? r->prot[p] : 0;
            uint64_t q = p + 1;
            while (q < r->prot.size() && r->prot[q] == cur) ++q;
            mbi->BaseAddress = reinterpret_cast<PVOID>(r->base + p * 4096);
            mbi->AllocationBase = reinterpret_cast<PVOID>(r->alloc_base);
            mbi->AllocationProtect = r->prot.empty() ? PAGE_NOACCESS : (r->prot[0] ? r->prot[0] : PAGE_NOACCESS);
            mbi->RegionSize = (q - p) * 4096;
            mbi->Protect = cur ? cur : PAGE_NOACCESS;
            mbi->State = cur ? MEM_COMMIT : MEM_RESERVE;
            mbi->Type = r->type;
            return sizeof *mbi;
        }
        auto next = g_mem.lower_bound(a);
        if (next != g_mem.end()) next_reg = next->first;
    }
    {
        std::lock_guard<std::recursive_mutex> lk(g_maps_mu);
        const std::vector<MapEntry>& maps = maps_locked_refresh();
        size_t lo = 0, hi = maps.size();
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (maps[mid].end <= a) lo = mid + 1;
            else hi = mid;
        }
        if (lo < maps.size() && a >= maps[lo].start && a < maps[lo].end) {
            const MapEntry& m = maps[lo];
            mbi->BaseAddress = reinterpret_cast<PVOID>(m.start);
            mbi->AllocationBase = reinterpret_cast<PVOID>(m.start);
            mbi->RegionSize = m.end - m.start;
            mbi->State = MEM_COMMIT;
            mbi->Protect = prot_from_posix((m.perms[0] == 'r' ? PROT_READ : 0) | (m.perms[1] == 'w' ? PROT_WRITE : 0) |
                                           (m.perms[2] == 'x' ? PROT_EXEC : 0));
            mbi->AllocationProtect = mbi->Protect;
            mbi->Type = (m.perms[3] == 's' || !m.path.empty()) ? MEM_MAPPED : MEM_PRIVATE;
            return sizeof *mbi;
        }
        uint64_t next = lo < maps.size() ? maps[lo].start : kLimit;
        if (next_reg < next) next = next_reg;
        if (next < a) next = kLimit;
        mbi->BaseAddress = reinterpret_cast<PVOID>(a);
        mbi->RegionSize = next - a;
        mbi->State = MEM_FREE;
        mbi->Protect = PAGE_NOACCESS;
        mbi->Type = 0;
        return sizeof *mbi;
    }
}

BOOL VirtualLock(LPVOID addr, SIZE_T size) { return ::mlock(addr, size) == 0 ? TRUE : FALSE; }
BOOL VirtualUnlock(LPVOID addr, SIZE_T size) { return ::munlock(addr, size) == 0 ? TRUE : FALSE; }
BOOL FlushInstructionCache(HANDLE, LPCVOID, SIZE_T) { return TRUE; }
ULONG_PTR GetLargePageMinimum(void) { return 2u * 1024 * 1024; }

// Write watch: MEM_WRITE_WATCH reservations keep a per-page host shadow snapshot of each armed page.
// ResetWriteWatch snapshots the current bytes; GetWriteWatch compares the page with that snapshot and reports
// any difference (WRITE_WATCH_FLAG_RESET then updates the snapshot). This changes no page permissions and no
// VMAs, so a live Vulkan host-pointer import of the pool pages keeps working (mprotect read-only and
// userfaultfd write-protect both make amdgpu's userptr pinning reject the command stream with EFAULT).
//
// Comparing every armed page on every poll is O(used pool bytes): the soft-dirty PTE bit (pagemap bit 55) is a
// coarse filter for pages written since the last global clear. /proc/self/clear_refs costs milliseconds on a
// multi-GiB game process, so a helper thread clears it once a second; before each clear every armed page is
// marked "check" so a write racing the clear can never be missed. Pages whose soft-dirty bit is clear and that
// are not marked check skip the comparison entirely.
namespace {
struct WatchRange {
    uint64_t base, size;
    std::vector<uint8_t> armed;      // pages ResetWriteWatch asked to watch
    std::vector<uint8_t> check;      // armed pages that must be compared even if the soft-dirty bit is clear
    std::vector<uint8_t*> shadow;    // per armed page: 4 KiB snapshot, allocated lazily
};
std::mutex g_watch_mu;
std::vector<WatchRange> g_watch;
int g_pagemap_fd = -1;
int g_clear_refs_fd = -1;
bool g_soft_ready = false;
std::once_flag g_watch_once;
std::vector<uint64_t> g_pm_buf;

void watch_init() {
    std::call_once(g_watch_once, [] {
        g_pagemap_fd = ::open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
        g_clear_refs_fd = ::open("/proc/self/clear_refs", O_WRONLY | O_CLOEXEC);
        if (g_pagemap_fd < 0 || g_clear_refs_fd < 0) {
            if (g_pagemap_fd >= 0) ::close(g_pagemap_fd);
            if (g_clear_refs_fd >= 0) ::close(g_clear_refs_fd);
            g_pagemap_fd = g_clear_refs_fd = -1;
            return;
        }
        g_soft_ready = true;
        std::thread([] {
            for (;;) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                std::lock_guard lk(g_watch_mu);
                for (auto& r : g_watch) {
                    for (size_t p = 0; p < r.armed.size(); ++p)
                        if (r.armed[p]) r.check[p] = 1;
                }
                ::pwrite(g_clear_refs_fd, "4", 1, 0);
            }
        }).detach();
    });
}

bool read_sd_locked(uint64_t page_base, size_t npages, std::vector<uint64_t>& out) {
    out.resize(npages);
    if (!g_soft_ready || npages == 0) return false;
    if (g_pm_buf.size() < npages) g_pm_buf.resize(npages);
    const off_t off = static_cast<off_t>((page_base / 4096) * 8);
    size_t got = 0;
    while (got < npages) {
        const ssize_t r = ::pread(g_pagemap_fd, g_pm_buf.data() + got, (npages - got) * 8, off + static_cast<off_t>(got * 8));
        if (r <= 0) { if (r < 0 && errno == EINTR) continue; return false; }
        got += static_cast<size_t>(r) / 8;
        if (got == 0) return false;
    }
    out.assign(g_pm_buf.begin(), g_pm_buf.begin() + static_cast<std::ptrdiff_t>(npages));
    return true;
}

uint8_t* shadow_page_locked(WatchRange& r, size_t p) {
    if (p >= r.shadow.size()) return nullptr;
    if (r.shadow[p]) return r.shadow[p];
    void* m = nullptr;
    if (::posix_memalign(&m, 4096, 4096) != 0 || !m) return nullptr;
    r.shadow[p] = static_cast<uint8_t*>(m);
    return r.shadow[p];
}
}  // namespace

DWORD ResetWriteWatch(PVOID base, SIZE_T size) {
    watch_init();
    std::lock_guard lk(g_watch_mu);
    const uint64_t b = reinterpret_cast<uint64_t>(base) & ~uint64_t{0xFFF};
    const uint64_t e = (reinterpret_cast<uint64_t>(base) + size + 0xFFF) & ~uint64_t{0xFFF};
    if (e <= b) return 0;
    for (uint64_t cur = b; cur < e;) {
        WatchRange* r = nullptr;
        for (auto& w : g_watch)
            if (cur >= w.base && cur < w.base + w.size) { r = &w; break; }
        if (!r) { SetLastError(ERROR_INVALID_ADDRESS); return static_cast<DWORD>(-1); }
        cur = std::min(e, r->base + r->size);
    }
    for (uint64_t cur = b; cur < e;) {
        WatchRange* r = nullptr;
        for (auto& w : g_watch)
            if (cur >= w.base && cur < w.base + w.size) { r = &w; break; }
        const uint64_t hi = std::min(e, r->base + r->size);
        const size_t p0 = static_cast<size_t>((cur - r->base) / 4096);
        const size_t p1 = std::min(r->armed.size(), static_cast<size_t>((hi - r->base + 4095) / 4096));
        for (size_t p = p0; p < p1; ++p) {
            uint8_t* sh = shadow_page_locked(*r, p);
            if (!sh) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return static_cast<DWORD>(-1); }
            std::memcpy(sh, reinterpret_cast<const void*>(r->base + p * 4096), 4096);
            r->armed[p] = 1;
            r->check[p] = 0;
        }
        cur = hi;
    }
    return 0;
}

DWORD GetWriteWatch(DWORD flags, PVOID base, SIZE_T size, PVOID* addrs, PULONG_PTR count, PULONG gran) {
    watch_init();
    std::lock_guard lk(g_watch_mu);
    if (gran) *gran = 4096;
    if (!count) return 0;
    const uint64_t b = reinterpret_cast<uint64_t>(base) & ~uint64_t{0xFFF};
    const uint64_t e = (reinterpret_cast<uint64_t>(base) + size + 0xFFF) & ~uint64_t{0xFFF};
    const ULONG_PTR cap = *count;
    ULONG_PTR n = 0;
    std::vector<uint64_t> sd;
    for (uint64_t cur = b; cur < e && n < cap;) {
        WatchRange* r = nullptr;
        for (auto& w : g_watch)
            if (cur >= w.base && cur < w.base + w.size) { r = &w; break; }
        if (!r) break;
        const uint64_t hi = std::min(e, r->base + r->size);
        const size_t p0 = static_cast<size_t>((cur - r->base) / 4096);
        const size_t p1 = std::min(r->armed.size(), static_cast<size_t>((hi - r->base + 4095) / 4096));
        const bool have_sd = read_sd_locked(r->base + p0 * 4096, p1 - p0, sd);
        for (size_t p = p0; p < p1 && n < cap; ++p) {
            if (!r->armed[p] || !r->shadow[p]) continue;
            const bool maybe = !have_sd || r->check[p] || ((sd[p - p0] >> 55) & 1);
            if (!maybe) continue;
            const uint8_t* live = reinterpret_cast<const uint8_t*>(r->base + p * 4096);
            if (std::memcmp(live, r->shadow[p], 4096) == 0) {
                if (flags & WRITE_WATCH_FLAG_RESET) r->check[p] = 0;
                continue;
            }
            if (addrs) addrs[n] = reinterpret_cast<PVOID>(r->base + p * 4096);
            ++n;
            if (flags & WRITE_WATCH_FLAG_RESET) {
                std::memcpy(r->shadow[p], live, 4096);
                r->check[p] = 0;
            }
        }
        cur = hi;
    }
    *count = n;
    return 0;
}

void register_write_watch(uint64_t base, uint64_t size) {
    // Do not start the soft-dirty clearer here: MapPhysicalMemory passes MEM_WRITE_WATCH even when
    // [memory] vamm_write_watch is off, and the once-a-second /proc/self/clear_refs then cost 0.5 s every second
    // on a multi-GiB game (the movie ran at 14 fps instead of 60). ResetWriteWatch/GetWriteWatch start it when
    // some owner actually arms pages.
    std::lock_guard lk(g_watch_mu);
    const uint64_t b = base & ~uint64_t{0xFFF};
    const uint64_t e = (base + size + 0xFFF) & ~uint64_t{0xFFF};
    const size_t np = static_cast<size_t>((e - b + 4095) / 4096);
    for (auto& r : g_watch)
        if (r.base == b) {
            for (uint8_t* p : r.shadow) std::free(p);
            r.size = e - b;
            r.armed.assign(np, 0);
            r.check.assign(np, 0);
            r.shadow.assign(np, nullptr);
            return;
        }
    g_watch.push_back(WatchRange{b, e - b, std::vector<uint8_t>(np, 0), std::vector<uint8_t>(np, 0),
                                 std::vector<uint8_t*>(np, nullptr)});
}
void unregister_write_watch(uint64_t base) {
    std::lock_guard lk(g_watch_mu);
    for (size_t i = 0; i < g_watch.size(); ++i)
        if (g_watch[i].base == base || (base >= g_watch[i].base && base < g_watch[i].base + g_watch[i].size)) {
            for (uint8_t* p : g_watch[i].shadow) std::free(p);
            g_watch.erase(g_watch.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
}

// ---- sections (file mappings) ----------------------------------------------------------------------------------
HANDLE CreateFileMappingW(HANDLE file, LPSECURITY_ATTRIBUTES, DWORD protect, DWORD size_hi, DWORD size_lo, LPCWSTR name) {
    auto s = std::make_shared<SectionObj>();
    const uint64_t want = (static_cast<uint64_t>(size_hi) << 32) | size_lo;
    s->reserve_only = (protect & SEC_RESERVE) != 0 && (protect & SEC_COMMIT) == 0;
    if (file == INVALID_HANDLE_VALUE || file == nullptr) {
        s->fd = ::memfd_create("nxrt-section", MFD_CLOEXEC);
        if (s->fd < 0) { set_error_from_errno(); return nullptr; }
        s->size = want;
        if (want && ::ftruncate(s->fd, static_cast<off_t>(want)) != 0) { set_error_from_errno(); return nullptr; }
    } else {
        auto f = lookup<FileObj>(file, Kind::File);
        if (!f) { SetLastError(ERROR_INVALID_HANDLE); return nullptr; }
        s->fd = ::dup(f->fd);
        if (s->fd < 0) { set_error_from_errno(); return nullptr; }
        struct stat st{};
        if (::fstat(s->fd, &st) == 0) s->size = want ? want : static_cast<uint64_t>(st.st_size);
    }
    if (name) s->name = narrow(name);
    return add_obj(s);
}

HANDLE OpenFileMappingW(DWORD, BOOL, LPCWSTR) { SetLastError(ERROR_FILE_NOT_FOUND); return nullptr; }

LPVOID MapViewOfFileEx(HANDLE section, DWORD access, DWORD off_hi, DWORD off_lo, SIZE_T size, LPVOID base) {
    invalidate_maps();
    auto s = lookup<SectionObj>(section, Kind::Section);
    if (!s) { SetLastError(ERROR_INVALID_HANDLE); return nullptr; }
    const uint64_t off = (static_cast<uint64_t>(off_hi) << 32) | off_lo;
    if (!(access & (FILE_MAP_WRITE | FILE_MAP_ALL_ACCESS))) access = FILE_MAP_READ;
    int prot = (access & (FILE_MAP_WRITE | FILE_MAP_ALL_ACCESS)) ? PROT_READ | PROT_WRITE : PROT_READ;
    if (access & FILE_MAP_EXECUTE) prot |= PROT_EXEC;
    uint64_t want = size;
    if (s->reserve_only) {
        if (want == 0) want = s->size - off;
        if (::ftruncate(s->fd, static_cast<off_t>(std::max<uint64_t>(s->size, off + want))) != 0) { /* best effort */ }
    } else {
        if (want == 0) want = (s->size > off) ? s->size - off : 0;
        if (off + want > s->size) {
            if (::ftruncate(s->fd, static_cast<off_t>(off + want)) != 0) { set_error_from_errno(); return nullptr; }
            s->size = off + want;
        }
    }
    if (want == 0) { SetLastError(ERROR_INVALID_PARAMETER); return nullptr; }
    int flags = MAP_SHARED;
    if (base) flags |= MAP_FIXED_NOREPLACE;
    const int view_prot = prot;
    if (s->reserve_only) prot = PROT_NONE;
    void* p = ::mmap(base, want, prot, flags, s->fd, static_cast<off_t>(off));
    if (p == MAP_FAILED) { set_error_from_errno(); return nullptr; }
    if (base && p != base) { ::munmap(p, want); SetLastError(ERROR_INVALID_ADDRESS); return nullptr; }
    {
        std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
        if (s->reserve_only) {
            // A view of a SEC_RESERVE section sees the pages already committed through other views; the rest are
            // inaccessible until committed. Apply the section page table run by run.
            const size_t pages = static_cast<size_t>((s->size + 4095) / 4096);
            if (s->page_prot.size() < pages) s->page_prot.resize(pages, 0);
            const uint64_t p0 = off / 4096, p1 = (off + want + 4095) / 4096;
            uint64_t q = p0;
            while (q < p1 && q < pages) {
                const uint8_t pp = s->page_prot[q];
                uint64_t e = q + 1;
                while (e < p1 && e < pages && s->page_prot[e] == pp) ++e;
                int mp = pp ? posix_from_prot(pp) : 0;
                if (!(view_prot & PROT_WRITE)) mp &= ~PROT_WRITE;
                if (!(view_prot & PROT_READ)) mp &= ~(PROT_READ | PROT_EXEC);
                const uint64_t addr = reinterpret_cast<uint64_t>(p) + (q * 4096 - off);
                const uint64_t len = std::min<uint64_t>((e - q) * 4096, want - (q * 4096 - off));
                if (::mprotect(reinterpret_cast<void*>(addr), len, mp) != 0) {
                    set_error_from_errno();
                    ::munmap(p, want);
                    return nullptr;
                }
                q = e;
            }
        }
        record_region(reinterpret_cast<uint64_t>(p), want, true, MEM_MAPPED, false,
                      reinterpret_cast<uint64_t>(p), want,
                      s->reserve_only ? PAGE_NOACCESS : (view_prot & PROT_WRITE ? PAGE_READWRITE : PAGE_READONLY),
                      s, off, true, view_prot);
    }
    return p;
}

LPVOID MapViewOfFile(HANDLE section, DWORD access, DWORD off_hi, DWORD off_lo, SIZE_T size) {
    return MapViewOfFileEx(section, access, off_hi, off_lo, size, nullptr);
}

BOOL UnmapViewOfFile(LPCVOID addr) {
    invalidate_maps();
    if (!addr) return FALSE;
    const uint64_t a = reinterpret_cast<uint64_t>(addr);
    std::lock_guard<std::recursive_mutex> lk(g_mem_mu);
    MemRegion* r = find_region_locked(a);
    if (r && r->base == a) {
        ::munmap(reinterpret_cast<void*>(r->base), r->size);
        MemRegion copy = *r;
        g_mem.erase(r->base);
        section_remove_view_locked(copy);
        invalidate_maps();
        return TRUE;
    }
    for (const auto& m : read_maps()) {
        if (m.start == a) {
            if (::munmap(reinterpret_cast<void*>(m.start), m.end - m.start) == 0) return TRUE;
            set_error_from_errno();
            return FALSE;
        }
    }
    SetLastError(ERROR_INVALID_ADDRESS);
    return FALSE;
}

BOOL FlushViewOfFile(LPCVOID addr, SIZE_T size) {
    const uint64_t a = reinterpret_cast<uint64_t>(addr) & ~uint64_t{0xFFF};
    const size_t n = (size + (reinterpret_cast<uint64_t>(addr) & 0xFFF) + 0xFFF) & ~size_t{0xFFF};
    return ::msync(reinterpret_cast<void*>(a), n, MS_SYNC) == 0 ? TRUE : FALSE;
}

// A C-level fault guard for tests and host probes: runs fn(arg) and returns 0, or 1 when it raised a fault signal
// (restored to execute after fn). The signal handler longjmps here before any Win32 vectored handler runs.
int nxrt_fault_catch(void (*fn)(void*), void* arg) {
    install_signal_handlers();
    sigjmp_buf jb;
    sigjmp_buf* prev = t_fault_catch;
    if (sigsetjmp(jb, 1) == 0) {
        t_fault_catch = &jb;
        fn(arg);
        t_fault_catch = prev;
        return 0;
    }
    t_fault_catch = prev;
    return 1;
}

// ---- exceptions -------------------------------------------------------------------------------------------------
PVOID AddVectoredExceptionHandler(ULONG first, PVECTORED_EXCEPTION_HANDLER handler) {
    install_signal_handlers();
    static std::atomic<uint64_t> id{1};
    const uint64_t h = id.fetch_add(1);
    std::lock_guard lk(g_veh_mu);
    VectoredHandler vh{handler, reinterpret_cast<PVOID>(static_cast<uintptr_t>(h)), true};
    if (first) g_veh.insert(g_veh.begin(), vh); else g_veh.push_back(vh);
    return reinterpret_cast<PVOID>(static_cast<uintptr_t>(h));
}

ULONG RemoveVectoredExceptionHandler(PVOID handle) {
    std::lock_guard lk(g_veh_mu);
    for (auto it = g_veh.begin(); it != g_veh.end(); ++it) {
        if (it->handle == handle) { g_veh.erase(it); return 1; }
    }
    return 0;
}

LPTOP_LEVEL_EXCEPTION_FILTER SetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER filter) {
    install_signal_handlers();
    return g_top_filter.exchange(filter);
}

void RaiseException(DWORD code, DWORD flags, DWORD nargs, const ULONG_PTR* args) {
    EXCEPTION_RECORD rec{};
    rec.ExceptionCode = code;
    rec.ExceptionFlags = flags;
    rec.NumberParameters = std::min<DWORD>(nargs, EXCEPTION_MAXIMUM_PARAMETERS);
    for (DWORD i = 0; i < rec.NumberParameters && args; ++i) rec.ExceptionInformation[i] = args[i];
    rec.ExceptionAddress = __builtin_return_address(0);
    CONTEXT ctx{};
    RtlCaptureContext(&ctx);
    if (dispatch_exception(rec, ctx) == EXCEPTION_CONTINUE_EXECUTION) return;
    std::fprintf(stderr, "nxrt: RaiseException 0x%08x unhandled\n", code);
    std::fflush(stderr);
    ::_exit(1);
}

void RtlCaptureContext(PCONTEXT ctx) {
    std::memset(ctx, 0, sizeof *ctx);
    ctx->ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    // Conservative snapshot for the diagnostics: the frame pointer and return address define the stack walk.
    ctx->Rbp = reinterpret_cast<DWORD64>(__builtin_frame_address(0));
    ctx->Rsp = ctx->Rbp;
    ctx->Rip = reinterpret_cast<DWORD64>(__builtin_return_address(0));
}

void RaiseFailFastException(PEXCEPTION_RECORD, PCONTEXT, DWORD) { ::_exit(1); }
LONG UnhandledExceptionFilter(PEXCEPTION_POINTERS ep) {
    auto f = g_top_filter.load();
    return f ? f(ep) : EXCEPTION_CONTINUE_SEARCH;
}
BOOL SetThreadErrorMode(DWORD, PDWORD old) { if (old) *old = 0; return TRUE; }
DWORD SetErrorMode(DWORD) { return 0; }
DWORD GetThreadErrorMode(void) { return 0; }

// ---- processes --------------------------------------------------------------------------------------------------
struct ProcessObj : Obj {
    explicit ProcessObj(pid_t p) : Obj(Kind::Process), pid(p) {}
    pid_t pid;
    std::mutex mu;
    std::condition_variable cv;
    bool done = false;
    int exit_code = 0;
    bool poll(bool block, DWORD ms);
};

std::shared_ptr<ProcessObj> make_process(pid_t pid) { return std::make_shared<ProcessObj>(pid); }

bool ProcessObj::poll(bool block, DWORD ms) {
    int status = 0;
    for (;;) {
        {
            std::lock_guard lk(mu);
            if (done) return true;
        }
        const pid_t r = ::waitpid(pid, &status, WNOHANG);
        if (r == pid) {
            std::lock_guard lk(mu);
            done = true;
            exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1);
            return true;
        }
        if (r < 0) {
            std::lock_guard lk(mu);
            done = true;
            exit_code = 0;
            return true;
        }
        if (!block) return false;
        if (ms != INFINITE) {
            // Simple bounded polling for child processes; the only caller is the shader translator helper.
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
            while (std::chrono::steady_clock::now() < deadline) {
                ::usleep(2000);
                const pid_t rr = ::waitpid(pid, &status, WNOHANG);
                if (rr == pid) {
                    std::lock_guard lk(mu);
                    done = true;
                    exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
                    return true;
                }
                if (rr < 0) { std::lock_guard lk(mu); done = true; return true; }
            }
            return false;
        }
        ::usleep(2000);
    }
}

// ---- threads ----------------------------------------------------------------------------------------------------
namespace {

// Park/resume support for SuspendThread/GetThreadContext (watchdog, freeze report, sampler). The registry maps a
// Linux tid to the ThreadObj a signal handler may park; the handler uses only atomics and futexes, never a lock.
constexpr int kTidSlots = 256;
struct TidSlot {
    std::atomic<uint32_t> tid{0};
    std::atomic<ThreadObj*> obj{nullptr};
};
TidSlot g_tid_slots[kTidSlots];
std::mutex g_tid_slots_mu;

void register_thread_obj(ThreadObj* t) {
    if (!t || !t->tid) return;
    std::lock_guard lk(g_tid_slots_mu);
    int free_slot = -1;
    for (int i = 0; i < kTidSlots; ++i) {
        const uint32_t cur = g_tid_slots[i].tid.load(std::memory_order_acquire);
        if (cur == t->tid) { g_tid_slots[i].obj.store(t, std::memory_order_release); return; }
        if (cur == 0 && free_slot < 0) free_slot = i;
    }
    if (free_slot >= 0) {
        g_tid_slots[free_slot].obj.store(t, std::memory_order_release);
        g_tid_slots[free_slot].tid.store(t->tid, std::memory_order_release);
    }
}

ThreadObj* find_thread_obj(uint32_t tid) {
    for (int i = 0; i < kTidSlots; ++i) {
        const uint32_t cur = g_tid_slots[i].tid.load(std::memory_order_acquire);
        if (cur == tid) return g_tid_slots[i].obj.load(std::memory_order_acquire);
    }
    return nullptr;
}

void suspend_signal(int, siginfo_t*, void* ucontext) {
    const uint32_t tid = static_cast<uint32_t>(::syscall(SYS_gettid));
    ThreadObj* t = find_thread_obj(tid);
    if (!t) return;
    context_from_ucontext(&t->ctx_snapshot, static_cast<ucontext_t*>(ucontext));
    t->has_ctx = true;
    t->parked.store(true, std::memory_order_release);
    // Park until ResumeThread sets the state to 2 and wakes the futex.
    while (t->suspend_state.load(std::memory_order_acquire) == 1) {
        ::syscall(SYS_futex, reinterpret_cast<uint32_t*>(&t->suspend_state), FUTEX_WAIT_PRIVATE, 1, nullptr, nullptr, 0);
    }
    t->parked.store(false, std::memory_order_release);
    __atomic_store_n(reinterpret_cast<uint32_t*>(&t->suspend_state), 0, __ATOMIC_RELEASE);
    ::syscall(SYS_futex, reinterpret_cast<uint32_t*>(&t->suspend_state), FUTEX_WAKE_PRIVATE, 1, nullptr, nullptr, 0);
}

void install_suspend_signal() {
    static std::once_flag once;
    std::call_once(once, [] {
        struct sigaction sa{};
        sa.sa_sigaction = suspend_signal;
        sa.sa_flags = SA_SIGINFO | SA_NODEFER;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGUSR1, &sa, nullptr);
    });
}

void thread_trampoline(std::shared_ptr<ThreadObj> t, uint32_t (__stdcall* start)(LPVOID), LPVOID param) {
    t->native = pthread_self();
    t->tid = static_cast<uint32_t>(::syscall(SYS_gettid));
    install_suspend_signal();
    register_thread_obj(t.get());
    t_current_thread_obj = t.get();
    if (!t->name.empty()) ::pthread_setname_np(pthread_self(), t->name.substr(0, 15).c_str());
    {
        std::unique_lock<std::mutex> lk(t->mu);
        t->started = true;
        t->cv.notify_all();
        t->cv.wait(lk, [&] { return t->suspend_count <= 0; });
    }
    const uint32_t rc = start ? start(param) : 0;
    {
        std::lock_guard<std::mutex> lk(t->mu);
        t->exit_code = rc;
        t->finished = true;
        t->cv.notify_all();
    }
}

}  // namespace

HANDLE CreateThread(LPSECURITY_ATTRIBUTES, SIZE_T stack, uint32_t (__stdcall* start)(LPVOID), LPVOID param, DWORD flags, LPDWORD tid_out) {
    auto t = std::make_shared<ThreadObj>();
    if (flags & CREATE_SUSPENDED) t->suspend_count = 1;
    t->thread = std::thread([t, start, param, stack, flags] {
        if (stack > 0) {
            const size_t need = std::max<size_t>(stack, 1 << 20);
            pthread_attr_t attr;
            pthread_attr_init(&attr);
            if (flags & STACK_SIZE_PARAM_IS_A_RESERVATION) pthread_attr_setstacksize(&attr, need);
            // The std::thread already started with the default stack; a guest stack of the requested size is reserved
            // by the guest memory layer, not here.
            pthread_attr_destroy(&attr);
        }
        thread_trampoline(t, start, param);
    });
    // Wait until the thread knows its tid (so OpenThread / GetThreadId see it), unless it is suspended at start.
    {
        std::unique_lock<std::mutex> lk(t->mu);
        t->cv.wait(lk, [&] { return t->started; });
    }
    {
        std::lock_guard lk(g_threads_mu);
        g_threads[t->tid] = t;
    }
    if (tid_out) *tid_out = t->tid;
    t->thread.detach();
    return add_obj(t);
}

DWORD ResumeThread(HANDLE h) {
    ThreadObj* tp = peek_thread(h);
    if (!tp) { SetLastError(ERROR_INVALID_HANDLE); return static_cast<DWORD>(-1); }
    ThreadObj* t = tp;  // watched by the handle box; no shared_ptr/lock allocation while threads are parked
    int prev;
    {
        std::lock_guard lk(t->mu);
        prev = t->suspend_count;
        if (t->suspend_count > 0) --t->suspend_count;
        t->cv.notify_all();
        if (t->suspend_count > 0) return static_cast<DWORD>(prev);
    }
    // Wake a parked thread (created-suspended threads are not parked in the signal handler; they wait on their cv).
    if (t->parked.load(std::memory_order_acquire) || t->suspend_state.load(std::memory_order_acquire) == 1) {
        t->suspend_state.store(2, std::memory_order_release);
        ::syscall(SYS_futex, reinterpret_cast<uint32_t*>(&t->suspend_state), FUTEX_WAKE_PRIVATE, 1, nullptr, nullptr, 0);
        for (int i = 0; i < 2000 && t->parked.load(std::memory_order_acquire); ++i) ::sched_yield();
    }
    return static_cast<DWORD>(prev);
}

DWORD SuspendThread(HANDLE h) {
    ThreadObj* t = peek_thread(h);
    if (!t) { SetLastError(ERROR_INVALID_HANDLE); return static_cast<DWORD>(-1); }
    if (t->tid == static_cast<uint32_t>(::syscall(SYS_gettid))) {
        std::lock_guard lk(t->mu);
        return static_cast<DWORD>(t->suspend_count++);
    }
    int prev;
    {
        std::lock_guard lk(t->mu);
        prev = t->suspend_count++;
    }
    if (prev == 0 && t->tid) {
        install_suspend_signal();
        register_thread_obj(t);
        t->suspend_state.store(1, std::memory_order_release);
        if (::syscall(SYS_tgkill, ::getpid(), static_cast<pid_t>(t->tid), SIGUSR1) != 0) {
            t->suspend_state.store(0, std::memory_order_release);
            return static_cast<DWORD>(prev);
        }
        // Wait briefly for the target to reach the handler so an immediate GetThreadContext sees the snapshot.
        for (int i = 0; i < 5000 && !t->parked.load(std::memory_order_acquire); ++i) {
            const pid_t alive = ::syscall(SYS_tgkill, ::getpid(), static_cast<pid_t>(t->tid), 0);
            if (alive != 0) break;
            ::sched_yield();
        }
    }
    return static_cast<DWORD>(prev);
}

BOOL TerminateThread(HANDLE h, DWORD code) {
    auto t = lookup<ThreadObj>(h, Kind::Thread);
    if (!t) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (t->tid == static_cast<uint32_t>(::syscall(SYS_gettid))) { ExitThread(code); }
    {
        std::lock_guard lk(t->mu);
        t->exit_code = code;
        t->finished = true;
        t->cv.notify_all();
    }
    if (t->native) ::pthread_cancel(t->native);
    return TRUE;
}

void ExitThread(DWORD code) {
    t_last_error = 0;
    // pthread_exit skips thread_trampoline's epilogue, so mark the ThreadObj finished here; handles waiting on this
    // thread (WaitForSingleObject, guest thread joins) wake on finished.
    if (ThreadObj* t = t_current_thread_obj) {
        std::lock_guard<std::mutex> lk(t->mu);
        t->exit_code = code;
        t->finished = true;
        t->cv.notify_all();
    }
    pthread_exit(reinterpret_cast<void*>(static_cast<uintptr_t>(code)));
}

DWORD GetThreadId(HANDLE h) {
    auto t = lookup<ThreadObj>(h, Kind::Thread);
    if (!t) { SetLastError(ERROR_INVALID_HANDLE); return 0; }
    return t->tid;
}

HANDLE OpenThread(DWORD, BOOL, DWORD tid) {
    {
        std::lock_guard lk(g_threads_mu);
        auto it = g_threads.find(tid);
        if (it != g_threads.end()) {
            if (auto t = it->second.lock()) return add_obj(t);
        }
    }
    // A host thread the runtime did not create through CreateThread (e.g. nvn-render): a ThreadObj for the tid lets the
    // watchdog suspend it and read its context; the SIGUSR1 handler finds it in the tid registry.
    char path[64];
    std::snprintf(path, sizeof path, "/proc/self/task/%u", tid);
    if (::access(path, F_OK) != 0) { SetLastError(ERROR_INVALID_PARAMETER); return nullptr; }
    auto t = std::make_shared<ThreadObj>();
    t->tid = tid;
    {
        std::lock_guard lk(g_threads_mu);
        g_threads[tid] = t;
    }
    register_thread_obj(t.get());
    return add_obj(t);
}

HANDLE GetCurrentThread(void) { return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-2)); }
HANDLE GetCurrentProcess(void) { return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-1)); }
DWORD GetCurrentThreadId(void) {
    thread_local uint32_t cached = 0;
    if (cached == 0) {
        cached = static_cast<uint32_t>(::syscall(SYS_gettid));
        if (ThreadObj* t = find_thread_obj(cached)) (void)t;
    }
    return cached;
}
DWORD GetCurrentProcessId(void) { return static_cast<DWORD>(::getpid()); }

BOOL GetExitCodeThread(HANDLE h, LPDWORD code) {
    auto t = lookup<ThreadObj>(h, Kind::Thread);
    if (!t) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    std::lock_guard lk(t->mu);
    if (code) *code = t->finished ? t->exit_code : STILL_ACTIVE;
    return TRUE;
}

BOOL GetThreadContext(HANDLE h, PCONTEXT ctx) {
    ThreadObj* t = peek_thread(h);
    if (!t || !ctx) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (t->tid == static_cast<uint32_t>(::syscall(SYS_gettid))) {
        RtlCaptureContext(ctx);
        return TRUE;
    }
    if (!t->parked.load(std::memory_order_acquire) && t->suspend_state.load(std::memory_order_acquire) != 1)
        { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    *ctx = t->ctx_snapshot;
    return t->has_ctx ? TRUE : FALSE;
}

BOOL SetThreadContext(HANDLE, const CONTEXT*) { return FALSE; }

DWORD GetThreadPriority(HANDLE h) {
    auto t = lookup<ThreadObj>(h, Kind::Thread);
    if (!t) return THREAD_PRIORITY_NORMAL;
    return static_cast<DWORD>(t->priority);
}

BOOL SetThreadPriority(HANDLE h, int prio) {
    auto t = lookup<ThreadObj>(h, Kind::Thread);
    if (!t) return FALSE;
    t->priority = prio;
    return TRUE;
}

BOOL SetThreadPriorityBoost(HANDLE, BOOL) { return TRUE; }
BOOL GetThreadPriorityBoost(HANDLE, PBOOL disable) { if (disable) *disable = TRUE; return TRUE; }
BOOL SetThreadDescription(HANDLE h, LPCWSTR desc) {
    if (auto t = lookup<ThreadObj>(h, Kind::Thread)) t->name = desc ? narrow(desc) : "";
    return TRUE;
}
HRESULT GetThreadDescription(HANDLE h, LPWSTR* desc) {
    if (!desc) return -1;
    auto t = lookup<ThreadObj>(h, Kind::Thread);
    std::wstring w = t ? widen(t->name) : L"";
    wchar_t* buf = static_cast<wchar_t*>(std::malloc((w.size() + 1) * sizeof(wchar_t)));
    if (!buf) return -1;
    std::memcpy(buf, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
    *desc = buf;
    return 0;
}

BOOL IsDebuggerPresent(void) { return FALSE; }
void DebugBreak(void) { __builtin_trap(); }
BOOL SetThreadStackGuarantee(PULONG) { return TRUE; }

void Sleep(DWORD ms) {
    if (ms == 0) { ::sched_yield(); return; }
    struct timespec ts{static_cast<time_t>(ms / 1000), static_cast<long>((ms % 1000) * 1000000L)};
    while (::nanosleep(&ts, &ts) != 0 && errno == EINTR) {}
}
BOOL SwitchToThread(void) { return ::sched_yield() == 0 ? TRUE : FALSE; }

// ---- TLS --------------------------------------------------------------------------------------------------------
namespace {
std::atomic<uint32_t> g_tls_next{1};
thread_local void* t_tls_values[256] = {};
}  // namespace

DWORD TlsAlloc(void) {
    const uint32_t i = g_tls_next.fetch_add(1);
    return i < 256 ? i : TLS_OUT_OF_INDEXES;
}
BOOL TlsFree(DWORD) { return TRUE; }
LPVOID TlsGetValue(DWORD index) { return index < 256 ? t_tls_values[index] : nullptr; }
BOOL TlsSetValue(DWORD index, LPVOID value) {
    if (index >= 256) return FALSE;
    t_tls_values[index] = value;
    return TRUE;
}
DWORD FlsAlloc(PVOID(CALLBACK*)(PVOID)) { return TlsAlloc(); }
BOOL FlsFree(DWORD i) { return TlsFree(i); }
LPVOID FlsGetValue(DWORD i) { return TlsGetValue(i); }
BOOL FlsSetValue(DWORD i, LPVOID v) { return TlsSetValue(i, v); }

// ---- process ----------------------------------------------------------------------------------------------------
HANDLE OpenProcess(DWORD, BOOL, DWORD pid) {
    if (pid == static_cast<DWORD>(::getpid())) return GetCurrentProcess();
    return nullptr;
}

BOOL TerminateProcess(HANDLE h, UINT code) {
    if (h == GetCurrentProcess() || h == nullptr) ::_exit(static_cast<int>(code));
    if (auto p = lookup<ProcessObj>(h, Kind::Process)) { ::kill(p->pid, SIGKILL); return TRUE; }
    return FALSE;
}

void ExitProcess(UINT code) { ::_exit(static_cast<int>(code)); }

BOOL GetExitCodeProcess(HANDLE h, LPDWORD code) {
    if (h == GetCurrentProcess()) { if (code) *code = STILL_ACTIVE; return TRUE; }
    if (auto p = lookup<ProcessObj>(h, Kind::Process)) {
        p->poll(false, 0);
        std::lock_guard lk(p->mu);
        if (code) *code = p->done ? static_cast<DWORD>(p->exit_code) : STILL_ACTIVE;
        return TRUE;
    }
    return FALSE;
}

BOOL ReadProcessMemory(HANDLE h, LPCVOID addr, LPVOID buf, SIZE_T size, SIZE_T* read) {
    if (h != GetCurrentProcess() && h != nullptr) return FALSE;
    if (read) *read = size;
    std::memcpy(buf, addr, size);
    return TRUE;
}

BOOL WriteProcessMemory(HANDLE h, LPVOID addr, LPCVOID buf, SIZE_T size, SIZE_T* wrote) {
    if (h != GetCurrentProcess() && h != nullptr) return FALSE;
    if (wrote) *wrote = size;
    std::memcpy(addr, buf, size);
    return TRUE;
}

BOOL IsBadReadPtr(LPCVOID addr, UINT_PTR size) {
    if (!addr) return TRUE;
    // Probe by checking the maps; no signal is raised for a mapped range.
    const uint64_t a = reinterpret_cast<uint64_t>(addr);
    for (const auto& m : read_maps()) {
        if (a >= m.start && a + size <= m.end) return m.perms[0] != 'r' ? TRUE : FALSE;
        if (a >= m.start && a < m.end) return FALSE;
    }
    return TRUE;
}
BOOL IsBadWritePtr(LPVOID addr, UINT_PTR size) {
    if (!addr) return TRUE;
    const uint64_t a = reinterpret_cast<uint64_t>(addr);
    for (const auto& m : read_maps()) {
        if (a >= m.start && a + size <= m.end) return m.perms[1] != 'w' ? TRUE : FALSE;
        if (a >= m.start && a < m.end) return FALSE;
    }
    return TRUE;
}
BOOL IsBadCodePtr(FARPROC p) { return IsBadReadPtr(reinterpret_cast<LPCVOID>(p), 1); }

}  // extern "C"
