// SPDX-License-Identifier: GPL-3.0-or-later
// The [dlss] frame_gen words shared by the Windows (framegen.cpp) and Linux (framegen_linux.cpp) back ends.
#pragma once
#include <cctype>
#include <string>

namespace nxrt::extras {

// One FSR choice: fsr (and legacy fsr3/fsr4/3/5 from older configs) means FSR frame generation that uses FSR 4 when the
// device/provider offers it and falls back to FSR 3 elsewhere. Modes: 0 off, 1 DLSS-G, 2 DLSS-G loaded but off (test
// aid), 3 FSR, 4 DLSS-G dynamic (on only below the target frame rate).
inline int framegen_parse_word(std::string word, bool* known = nullptr) {
    for (char& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (known) *known = true;
    if (word.empty() || word == "0" || word == "off") return 0;
    if (word == "1" || word == "dlss" || word == "dlssg" || word == "on") return 1;
    if (word == "2") return 2;
    if (word == "3" || word == "5" || word == "fsr" || word == "fsr3" || word == "fsr4") return 3;
    if (word == "4" || word == "dynamic") return 4;
    if (known) *known = false;
    return 0;
}

}  // namespace nxrt::extras
