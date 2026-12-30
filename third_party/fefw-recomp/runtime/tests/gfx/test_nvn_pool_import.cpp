// SPDX-License-Identifier: GPL-3.0-or-later
// Pool import / destruction policy and live Vulkan external-host-memory re-import tests (issues #162, #163).
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cstdlib>
#endif

#include "nvn_core.h"
#include "nvn_enums.h"
#include "nvn_gpu.h"
#include "nvn_gpu_internal.h"
#include "nvn_pool_policy.h"
#include "nxrt/gfx.h"
#include "nxrt/abi.h"
#include "nxrt/kernel.h"
#include "nxrt/memory.h"
#include "nxrt/svc.h"
#include "test_framework.h"

NXTEST_GROUP(gfx_nvn_pool_import)

using nxrt::gfx::Device;
using nxrt::gfx::DeviceDesc;
using nxrt::gfx::ValidationStats;
using nxrt::nvn::be::MemoryPool;
using nxrt::nvn::be::Ref;
using nxrt::nvn::be::pool_register;
using nxrt::nvn::be::pool_unregister;
namespace gpu = nxrt::nvn::be::gpu;

namespace {

constexpr uint64_t MiB = 1ull << 20;

struct Rig {
    std::unique_ptr<Device> dev;
    uint64_t baseline_allocs = 0;
};

bool bring_up(Rig& r) {
    DeviceDesc dd;
    dd.validation = 1;
    dd.headless = 1;
    std::string err;
    r.dev = Device::create(dd, &err);
    if (!r.dev) {
        std::printf("    device: %s\n", err.c_str());
        return false;
    }
    CHECK(r.dev->validation_enabled());
    r.baseline_allocs = r.dev->memory_stats().allocations;
    if (!gpu::init_for_test(*r.dev, nullptr)) {
        std::printf("    back end did not start\n");
        return false;
    }
    return true;
}

void teardown(Rig& r) {
    if (!r.dev) return;
    gpu::finish();
    gpu::run_on_render_thread([] { gpu::flush_deferred_destroys(); });
    gpu::shutdown_for_test();
    const ValidationStats v = r.dev->validation_stats();
    std::printf("    validation: %llu errors, %llu warnings\n",
                static_cast<unsigned long long>(v.errors), static_cast<unsigned long long>(v.warnings));
    if (!v.first_error.empty()) std::printf("      first error: %s\n", v.first_error.c_str());
    CHECK_EQ(v.errors, 0ull);
    CHECK_EQ(v.warnings, 0ull);
    CHECK_EQ(r.dev->memory_stats().allocations, r.baseline_allocs);
    r.dev.reset();
}

void* alloc_page_aligned(size_t bytes) {
#ifdef _WIN32
    return VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    void* p = nullptr;
    if (posix_memalign(&p, 4096, bytes) != 0) return nullptr;
    std::memset(p, 0, bytes);
    return p;
#endif
}

void free_page_aligned(void* p) {
    if (!p) return;
#ifdef _WIN32
    VirtualFree(p, 0, MEM_RELEASE);
#else
    std::free(p);
#endif
}

}  // namespace

NXTEST(capture_host_stride_preserves_overrides_and_other_import_paths) {
    constexpr uint64_t size = 128 * MiB;
    CHECK(gpu::pool_host_stride(size, false, true, 0x10DE, false) == 32 * MiB);
    CHECK(gpu::pool_host_stride(size, true, true, 0x10DE, false) == size);
    CHECK(gpu::pool_host_stride(size, false, false, 0x10DE, false) == size);
    CHECK(gpu::pool_host_stride(size, false, true, 0x10DE, true) == size);
    CHECK(gpu::pool_host_stride(size, false, true, 0x1002, false) == size);
    CHECK(gpu::pool_host_stride(0, false, true, 0x10DE, false) == 0);
    CHECK(gpu::pool_host_stride(64 * MiB, false, true, 0x10DE, false) == 64 * MiB);
}

NXTEST(chunk_unviewed_auto_enables_for_nvidia_and_mirror_capture) {
    // NVIDIA always allows unviewed chunking (even without mirror_capture).
    CHECK(gpu::pool_chunk_unviewed_auto(0x10DE, false));
    CHECK(gpu::pool_chunk_unviewed_auto(0x10DE, true));
    // Non-NVIDIA (AMD 0x1002, Intel 0x8086) enables disjoint unviewed chunking when mirror_capture is active,
    // staying whole-pool when mirror_capture is off.
    CHECK(!gpu::pool_chunk_unviewed_auto(0x1002, false));
    CHECK(gpu::pool_chunk_unviewed_auto(0x1002, true));
    CHECK(!gpu::pool_chunk_unviewed_auto(0x8086, false));
    CHECK(gpu::pool_chunk_unviewed_auto(0x8086, true));
}

NXTEST(span_overlap_guard_blocks_amd_when_chunk_imported) {
    const std::vector<bool> imported = {true, false, false, true};
    auto has_chunk = [&](size_t k) { return k < imported.size() && imported[k]; };
    const uint64_t stride = 32 * MiB;

    // Disjoint AMD span touching chunk 0 (imported) or chunk 3 (imported) must be skipped to avoid -1000072003.
    CHECK(gpu::pool_span_overlaps_disjoint_chunk(false, stride, stride, 0x1002, 0, 2 * stride, imported.size(), has_chunk));
    CHECK(gpu::pool_span_overlaps_disjoint_chunk(false, stride, stride, 0x1002, 2 * stride, 4 * stride, imported.size(), has_chunk));
    // Non-overlapping span across untouched chunks [1, 3) is allowed.
    CHECK(!gpu::pool_span_overlaps_disjoint_chunk(false, stride, stride, 0x1002, stride, 3 * stride, imported.size(), has_chunk));
    // Intel obeys the same disjoint guard.
    CHECK(gpu::pool_span_overlaps_disjoint_chunk(false, stride, stride, 0x8086, 0, 2 * stride, imported.size(), has_chunk));
    // NVIDIA, viewed pools (private section views), and overlapping-chunk mode do not trip the guard.
    CHECK(!gpu::pool_span_overlaps_disjoint_chunk(false, stride, stride, 0x10DE, 0, 2 * stride, imported.size(), has_chunk));
    CHECK(!gpu::pool_span_overlaps_disjoint_chunk(true, stride, stride, 0x1002, 0, 2 * stride, imported.size(), has_chunk));
    CHECK(!gpu::pool_span_overlaps_disjoint_chunk(false, stride + 8 * MiB, stride, 0x1002, 0, 2 * stride, imported.size(), has_chunk));
}

NXTEST(destroy_spread_skips_single_chunk_pool) {
    CHECK(!gpu::pool_destroy_should_spread(false, true, 0, 0));
    CHECK(!gpu::pool_destroy_should_spread(false, true, 1, 0));
    CHECK(!gpu::pool_destroy_should_spread(false, true, 0, 1));
    CHECK(gpu::pool_destroy_should_spread(false, true, 2, 0));
    CHECK(gpu::pool_destroy_should_spread(false, true, 1, 1));
    CHECK(!gpu::pool_destroy_should_spread(true, true, 4, 2));
    CHECK(!gpu::pool_destroy_should_spread(false, false, 4, 2));
}

NXTEST(range_crosses_chunk_detects_disjoint_and_film_boundaries) {
    const uint64_t stride = 32 * MiB;
    const uint64_t overlap = 8 * MiB;
    const uint64_t pool_size = 1024 * MiB;

    // Wholly inside chunk 0 or fitting inside the 8 MiB overlap tail when chunks overlap.
    CHECK(!gpu::pool_range_crosses_chunk(0, 16 * MiB, stride, stride, pool_size));
    CHECK(!gpu::pool_range_crosses_chunk(stride - 4096, 4096, stride, stride, pool_size));
    CHECK(!gpu::pool_range_crosses_chunk(stride - 4 * MiB, 8 * MiB, stride, stride + overlap, pool_size));
    // Longer than the 8 MiB overlap crosses even with overlapping chunks.
    CHECK(gpu::pool_range_crosses_chunk(stride - 4 * MiB, 16 * MiB, stride, stride + overlap, pool_size));

    // Disjoint chunks (clen == stride): crossing the 32 MiB boundary is detected, including XC2's 3840x2160
    // RGBA8 film texture storage at offset 0x0AB5A000 (+0x01FE0000 -> 0x0CB3A000 across 0x0C000000).
    CHECK(gpu::pool_range_crosses_chunk(stride - 4096, 8192, stride, stride, pool_size));
    CHECK(gpu::pool_range_crosses_chunk(0x0AB5A000ull, 0x01FE0000ull, stride, stride, pool_size));
    CHECK(!gpu::pool_range_crosses_chunk(0x0A000000ull, 0x01FE0000ull, stride, stride, pool_size));

    // Zero size, zero stride, or out-of-bounds ranges return false (handled as unresolved elsewhere).
    CHECK(!gpu::pool_range_crosses_chunk(0, 0, stride, stride, pool_size));
    CHECK(!gpu::pool_range_crosses_chunk(0, 4096, 0, 0, pool_size));
    CHECK(!gpu::pool_range_crosses_chunk(pool_size, 4096, stride, stride, pool_size));
    CHECK(!gpu::pool_range_crosses_chunk(pool_size - 4096, 8192, stride, stride, pool_size));
}

NXTEST(flush_deferred_destroys_drains_chained_closures_and_is_noop_off_render_thread) {
    Rig r;
    if (!bring_up(r)) {
        CHECK(false);
        return;
    }
    std::atomic<int> stage1{0};
    std::atomic<int> stage2{0};
    gpu::defer_destroy([&] {
        stage1.fetch_add(1);
        gpu::defer_destroy([&] { stage2.fetch_add(1); });
    });

    // Calling outside the render thread must safely no-op without deadlocking.
    gpu::flush_deferred_destroys();
    CHECK_EQ(stage1.load(), 0);
    CHECK_EQ(stage2.load(), 0);

    // Calling on the render thread drains both the outer closure and the closure it chained.
    gpu::run_on_render_thread([&] { gpu::flush_deferred_destroys(); });
    CHECK_EQ(stage1.load(), 1);
    CHECK_EQ(stage2.load(), 1);
    teardown(r);
}

NXTEST(import_retry_keeps_the_current_recording_alive) {
    Rig r;
    if (!bring_up(r)) {
        CHECK(false);
        return;
    }
    std::atomic<int> released{0};
    int during_recording = -1;
    gpu::run_frame_sync([&](gpu::Frame& f) {
        f.defer([&] { ++released; });
        gpu::defer_destroy([&] { ++released; });
        // The host import retry idles the device before recording has ended.
        gpu::flush_deferred_destroys();
        during_recording = released.load();
    });
    CHECK_EQ(during_recording, 0);
    CHECK_EQ(released.load(), 2);
    teardown(r);
}

NXTEST(separate_present_protects_deferred_resources_until_its_own_signal) {
    Rig r;
    if (!bring_up(r)) {
        CHECK(false);
        return;
    }
    // No swapchain or driver fault needed. Hold the signal for one present
    // while empty render work completes on the independent render timeline.
    std::vector<VkCommandBuffer> cmds;
    nxrt::gfx::Renderer::SubmitPrefix pre;
    std::atomic<int> released{0};
    gpu::run_frame_sync([](gpu::Frame&) {});
    gpu::run_on_render_thread([&] {
        const bool merged = gpu::take_batch_for_present(&cmds, &pre);
        pre.submitted = true;
        gpu::present_batch_done(pre, merged, VK_NULL_HANDLE);
        gpu::defer_destroy([&] { ++released; });
    });
    gpu::run_frame_sync([](gpu::Frame&) {});
    CHECK_EQ(released.load(), 0);
    VkSemaphoreSignalInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO};
    signal.semaphore = pre.extra_signal;
    signal.value = pre.extra_signal_value;
    const VkResult result = vkSignalSemaphore(r.dev->device(), &signal);
    r.dev->note_device_lost(result, "test present signal");
    CHECK_EQ(result, VK_SUCCESS);
    gpu::finish();
    CHECK_EQ(released.load(), 1);

    // A refused submission must not publish a wait for a nonexistent signal.
    nxrt::gfx::Renderer::SubmitPrefix refused, retry;
    gpu::run_on_render_thread([&] {
        for (auto* next : {&refused, &retry}) {
            const bool merged = gpu::take_batch_for_present(&cmds, next);
            gpu::present_batch_done(*next, merged, VK_NULL_HANDLE);
        }
    });
    CHECK_EQ(refused.extra_signal_value, pre.extra_signal_value + 1);
    CHECK_EQ(retry.extra_signal_value, refused.extra_signal_value);
    teardown(r);
}

NXTEST(physical_unmap_waits_for_vulkan_pool_destruction) {
    namespace mem = nxrt::mem;
    Rig r;
    REQUIRE(bring_up(r));
    if (!r.dev->features().external_memory_host) {
        teardown(r);
        nxtest::skip("VK_EXT_external_memory_host is not available on this GPU");
        return;
    }
    if (!mem::init()) {
        teardown(r);
        CHECK(false);
        return;
    }
    nxrt::svc_init();
    const uint64_t addr = mem::alias_base() + 0x4000000;
    constexpr uint64_t bytes = 64 * 1024;
    auto call = [&](uint32_t op) {
        ::Ctx c{};
        c.x[0] = addr;
        c.x[1] = bytes;
        nxrt::svc_dispatch(&c, op);
        return static_cast<uint32_t>(c.x[0]);
    };
    for (int iter = 0; iter < 2; ++iter) {
        if (call(0x2C) != 0) {
            CHECK(false);
            break;
        }
        Ref<MemoryPool> p(new MemoryPool());
        p->base = reinterpret_cast<uint8_t*>(addr);
        p->gpu_base = addr;
        p->size = bytes;
        p->flags = NVN_MEMORY_POOL_FLAGS_CPU_UNCACHED | NVN_MEMORY_POOL_FLAGS_GPU_CACHED;
        pool_register(p.get());
        if (iter) gpu::prefetch_pool(p.get());
        gpu::BufRef resolved;
        gpu::run_on_render_thread([&] { resolved = gpu::resolve_buffer(addr, bytes); });
        CHECK(resolved.ok);
        // A live pool cannot be unmapped even after every draw has completed.
        const auto rc = call(0x2D);
        CHECK_EQ(rc, nxrt::kernel::kInvalidMemoryState);
        CHECK(mem::is_mapped(addr, bytes));
        pool_unregister(p.get());
        p->dead.store(true);
        p = nullptr;
        // There is no intervening frame to retire the queued Vulkan objects.
        CHECK_EQ(call(0x2D), 0u);
        CHECK(!mem::is_mapped(addr, bytes));
    }
    teardown(r);
    mem::shutdown();
}

NXTEST(same_host_va_pool_reimport_succeeds_without_dummy_fallback) {
    Rig r;
    if (!bring_up(r)) {
        CHECK(false);
        return;
    }
    if (!r.dev->features().external_memory_host) {
        teardown(r);
        nxtest::skip("VK_EXT_external_memory_host is not available on this GPU");
        return;
    }

    constexpr size_t kBytes = 64 * 1024;
    void* mem = alloc_page_aligned(kBytes);
    CHECK(mem != nullptr);
    if (!mem) {
        teardown(r);
        return;
    }

    const uint64_t addr = reinterpret_cast<uint64_t>(mem);
    for (int iter = 0; iter < 3; ++iter) {
        Ref<MemoryPool> p(new MemoryPool());
        p->base = static_cast<uint8_t*>(mem);
        p->gpu_base = addr;
        p->size = kBytes;
        p->flags = NVN_MEMORY_POOL_FLAGS_CPU_UNCACHED | NVN_MEMORY_POOL_FLAGS_GPU_CACHED;
        pool_register(p.get());

        gpu::BufRef resolved;
        VkBuffer dummy = VK_NULL_HANDLE;
        gpu::run_on_render_thread([&] {
            dummy = gpu::dummy_buffer();
            resolved = gpu::resolve_buffer(addr, 4096);
        });
        CHECK(resolved.ok);
        CHECK(resolved.buffer != VK_NULL_HANDLE);
        CHECK(resolved.buffer != dummy);
        CHECK_EQ(resolved.offset, 0ull);
        CHECK_EQ(resolved.avail, static_cast<VkDeviceSize>(kBytes));

        pool_unregister(p.get());
        p->dead.store(true);
        // Drop the pool immediately before the next same-VA iteration without manually calling gpu::finish()
        // so deferred pool teardown + render-thread flush/retry paths are exercised cleanly.
        p = Ref<MemoryPool>();
    }

    teardown(r);
    free_page_aligned(mem);
}

NXTEST(pool_budget_only_defers_speculative_integrated_radeon_imports) {
    constexpr auto apu = VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    CHECK(gpu::pool_defer_prefetch(0x1002, apu, 640 * MiB, 4725374976ull, 5374587904ull));
    CHECK(!gpu::pool_defer_prefetch(0x1002, apu, 640 * MiB, 3651633152ull, 5374587904ull));
    CHECK(!gpu::pool_defer_prefetch(0x1002, apu, 512, 512, 1024));
    CHECK(!gpu::pool_defer_prefetch(0x1002, apu, 512, 512, 0));
    CHECK(gpu::pool_defer_prefetch(0x1002, apu, 1, 2048, 1024));
    CHECK(!gpu::pool_defer_prefetch(0x10de, apu, 512, 1024, 1024));
    CHECK(!gpu::pool_defer_prefetch(0x1002, VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, 512, 1024, 1024));
}

NXTEST(host_import_checks_both_masks_and_excludes_special_types) {
    VkPhysicalDeviceMemoryProperties props{};
    props.memoryTypeCount = 5;
    props.memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_PROTECTED_BIT;
    props.memoryTypes[1].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD;
    CHECK_EQ(gpu::pool_host_type(props, 0x1b, 0xf), 3u);
    CHECK_EQ(gpu::pool_host_type(props, 0x7, 0xb), UINT32_MAX);
    CHECK_EQ(gpu::pool_host_type(props, 0, 0xf), UINT32_MAX);
    CHECK_EQ(gpu::pool_host_type(props, 0xaaaa, 0xa), 3u);
    props.memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    CHECK_EQ(gpu::pool_host_type(props, 0xf, 0xf), 0u);
    CHECK_EQ(gpu::pool_import_limit(2048 * MiB, 4096 * MiB, 4096), 2048 * MiB);
    CHECK_EQ(gpu::pool_import_limit(0, 2048 * MiB + 4095, 4096), 2048 * MiB);
    CHECK_EQ(gpu::pool_import_limit(0, 0, 4096), UINT64_MAX);
}

NXTEST(oversized_pool_keeps_prefix_and_last_page) {
    Rig r;
    if (!bring_up(r)) { CHECK(false); return; }
    if (!r.dev->features().external_memory_host || r.dev->limits_ext().min_imported_host_alignment > 4096) {
        teardown(r);
        nxtest::skip("requires 4 KiB host import alignment");
        return;
    }
    // Model the hardware cap at a small size. Actual buffer creation, imports and writes use the driver.
    auto& limits = const_cast<nxrt::gfx::DeviceLimitsExt&>(r.dev->limits_ext());
    const auto saved = limits.max_buffer_size;
    constexpr uint64_t prefix = 2 * MiB, bytes = prefix + 65536;
    void* mem = alloc_page_aligned(bytes);
    CHECK(mem != nullptr);
    if (!mem) { teardown(r); return; }
    limits.max_buffer_size = prefix;
    Ref<MemoryPool> p(new MemoryPool());
    const auto addr = reinterpret_cast<uint64_t>(mem);
    p->base = static_cast<uint8_t*>(mem);
    p->gpu_base = addr;
    p->size = bytes;
    p->flags = NVN_MEMORY_POOL_FLAGS_CPU_UNCACHED | NVN_MEMORY_POOL_FLAGS_GPU_CACHED;
    pool_register(p.get());
    gpu::BufRef a, b, last, across;
    gpu::run_on_render_thread([&] {
        a = gpu::resolve_buffer(addr, prefix);
        b = gpu::resolve_buffer(addr + prefix, 4096);
        last = gpu::resolve_buffer(addr + bytes - 4096, 4096);
        across = gpu::resolve_buffer(addr + prefix - 4096, 8192);
    });
    CHECK(a.ok && b.ok && last.ok);
    CHECK(a.buffer != b.buffer && b.buffer == last.buffer);
    CHECK_EQ(a.avail, prefix);
    CHECK_EQ(last.avail, 4096ull);
    CHECK_EQ(last.offset, 61440ull);
    CHECK(!across.ok && across.avail == 4096);
    if (a.ok && b.ok && last.ok) {
        CHECK(r.dev->submit_once([&](VkCommandBuffer cmd) {
            vkCmdFillBuffer(cmd, a.buffer, prefix - 4, 4, 11);
            vkCmdFillBuffer(cmd, b.buffer, 0, 4, 22);
            vkCmdFillBuffer(cmd, last.buffer, last.offset + 4092, 4, 33);
            VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
        }));
        auto* words = static_cast<uint32_t*>(mem);
        CHECK_EQ(words[prefix / 4 - 1], 11u);
        CHECK_EQ(words[prefix / 4], 22u);
        CHECK_EQ(words[bytes / 4 - 1], 33u);
    }
    limits.max_buffer_size = saved;
    pool_unregister(p.get());
    p->dead.store(true);
    p = Ref<MemoryPool>();
    teardown(r);
    free_page_aligned(mem);
}

NXTEST(submit_memory_failure_retries_once_without_losing_the_signal) {
    DeviceDesc desc;
    desc.validation = 1;
    desc.headless = 1;
    std::string err;
    auto dev = Device::create(desc, &err);
    CHECK(dev != nullptr);
    if (!dev) return;
    VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
    VkSemaphore timeline = VK_NULL_HANDLE;
    CHECK(vkCreateSemaphore(dev->device(), &sci, nullptr, &timeline) == VK_SUCCESS);
    if (!timeline) return;
    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = timeline;
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    signal.value = 1;
    VkSubmitInfo2 info{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    info.signalSemaphoreInfoCount = 1;
    info.pSignalSemaphoreInfos = &signal;
    // No render worker in this test. Refuse before the call reaches Vulkan, then let the real driver signal.
    static PFN_vkQueueSubmit2 real;
    static int calls;
    static VkResult refusal;
    real = vkQueueSubmit2;
    const auto submit = [&](VkResult result, bool persistent) {
        calls = 0;
        refusal = result;
        vkQueueSubmit2 = [](VkQueue q, uint32_t count, const VkSubmitInfo2* submits, VkFence fence) -> VkResult {
            if (++calls == 1 || submits->pSignalSemaphoreInfos->value == 2) return refusal;
            return real(q, count, submits, fence);
        };
        signal.value = persistent ? 2 : 1;
        std::lock_guard<std::mutex> lock(dev->queue_mutex());
        VkResult rc = dev->submit_locked(info, VK_NULL_HANDLE, timeline, "test");
        vkQueueSubmit2 = real;
        return rc;
    };
    CHECK(submit(VK_ERROR_DEVICE_LOST, false) == VK_ERROR_DEVICE_LOST);
    CHECK_EQ(calls, 1);
    CHECK(submit(VK_ERROR_OUT_OF_DEVICE_MEMORY, false) == VK_SUCCESS);
    CHECK_EQ(calls, 2);
    dev->wait_idle();
    uint64_t value = 0;
    CHECK(vkGetSemaphoreCounterValue(dev->device(), timeline, &value) == VK_SUCCESS);
    CHECK_EQ(value, 1ull);
    CHECK(submit(VK_ERROR_OUT_OF_HOST_MEMORY, true) == VK_ERROR_OUT_OF_HOST_MEMORY);
    CHECK_EQ(calls, 2);
    CHECK(dev->device_lost());
    CHECK(dev->query_device_fault().empty());
    CHECK(submit(VK_ERROR_OUT_OF_DEVICE_MEMORY, true) != VK_SUCCESS);
    CHECK_EQ(calls, 0);
    CHECK(vkGetSemaphoreCounterValue(dev->device(), timeline, &value) == VK_SUCCESS);
    CHECK_EQ(value, 1ull);
    vkDestroySemaphore(dev->device(), timeline, nullptr);
    CHECK_EQ(dev->validation_stats().errors, 0ull);
}
