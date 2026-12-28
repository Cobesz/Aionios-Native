// SPDX-License-Identifier: GPL-3.0-or-later
#include "nvn_pool_policy.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>

using namespace nxrt::nvn::be::gpu;

int main() {
    // Export requires both EXPORTABLE and a compatible dma-buf handle; dedicated-only is carried through.
    const auto ok = dmabuf_export_support(true, false, true);
    assert(ok.supported && !ok.dedicated_only);
    const auto dedicated = dmabuf_export_support(true, true, true);
    assert(dedicated.supported && dedicated.dedicated_only);
    assert(!dmabuf_export_support(false, false, true).supported);
    assert(!dmabuf_export_support(true, false, false).supported);
    std::printf("dmabuf policy: PASS\n");
    return 0;
}
