// SPDX-License-Identifier: GPL-3.0-or-later
// Which of Streamline's answers mean that the call did its work.
#pragma once

#include "../../../third_party/nvidia_streamline/include/sl_result.h"

namespace nxrt::extras {

// eWarnOutOfVRAM (39) says that the process holds more than the card's video memory budget at the moment. The call went through all
// the same: taken for a failure, it turned DLSS off until the next start (issue #1), and frame generation with it (an 8 GB RTX 4060).
inline bool streamline_over_budget(sl::Result r) { return r == sl::Result::eWarnOutOfVRAM; }
inline bool streamline_done(sl::Result r) { return r == sl::Result::eOk || streamline_over_budget(r); }

}  // namespace nxrt::extras
