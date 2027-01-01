// SPDX-License-Identifier: GPL-3.0-or-later
// Copies a list of memory ranges with a few helper threads ([nvn] small_cpu_assist, off unless the player asks for it). The idea of
// sharing out the submit capture's large copies is Cobesz's (https://github.com/Cobesz, Aionios Native issue #92); the code is our own.
//
// The calling thread always takes part, so a helper that gets no processor only means less help, never a wait for a wake-up: what a
// helper has not taken, the caller copies itself. run() returns when every byte is in place.
#pragma once
#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace nxrt::nvn {

class CopyCrew {
public:
    static constexpr size_t kPart = size_t{1} << 20;        // one helping
    static constexpr size_t kWorthIt = size_t{2} << 20;     // less in all: the caller alone is as quick

    // `on_start` runs once on each helper (its place and priority). The helpers live as long as the process.
    CopyCrew(unsigned helpers, void (*on_start)()) {
        for (unsigned i = 0; i < helpers; ++i)
            std::thread([this, on_start] {
                if (on_start) on_start();
                std::unique_lock<std::mutex> lk(mu_);
                for (;;) {
                    work_.wait(lk, [this] { return next_ < parts_.size(); });
                    take_parts(lk);
                }
            }).detach();
    }
    CopyCrew(const CopyCrew&) = delete;
    CopyCrew& operator=(const CopyCrew&) = delete;

    void add(void* dst, const void* src, size_t size) {     // the ranges must not overlap
        total_ += size;
        for (size_t at = 0; at < size; at += kPart)
            adding_.push_back({static_cast<uint8_t*>(dst) + at, static_cast<const uint8_t*>(src) + at, std::min(kPart, size - at)});
    }

    void run() {
        const bool share = total_ >= kWorthIt;
        total_ = 0;
        if (!share) {
            for (const Part& p : adding_) std::memcpy(p.dst, p.src, p.size);
            adding_.clear();
            return;
        }
        std::unique_lock<std::mutex> lk(mu_);
        parts_.swap(adding_);
        next_ = 0;
        left_ = parts_.size();
        work_.notify_all();
        take_parts(lk);
        done_.wait(lk, [this] { return left_ == 0; });
        parts_.clear();
        next_ = 0;
        lk.unlock();
        adding_.clear();
    }

private:
    struct Part { uint8_t* dst; const uint8_t* src; size_t size; };

    void take_parts(std::unique_lock<std::mutex>& lk) {
        while (next_ < parts_.size()) {
            const Part p = parts_[next_++];
            lk.unlock();
            std::memcpy(p.dst, p.src, p.size);
            lk.lock();
            if (--left_ == 0) done_.notify_one();
        }
    }

    std::mutex mu_;
    std::condition_variable work_, done_;
    std::vector<Part> adding_, parts_;
    size_t total_ = 0, next_ = 0, left_ = 0;
};

}  // namespace nxrt::nvn
