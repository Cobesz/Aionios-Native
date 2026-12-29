// SPDX-License-Identifier: GPL-3.0-or-later
// NVNformat -> storage facts and Vulkan formats (S4d). The table is nvn_format.cpp.
#pragma once
#include <cstdint>

#include <volk.h>
#include <nvn/nvn.h>

namespace nxrt::nvn {

enum FormatAspect : uint8_t { kAspectColor = 0, kAspectDepth = 1, kAspectStencil = 2, kAspectDepthStencil = 3 };

struct FormatInfo {
    const char* name;            // NVN enum name without the NVN_FORMAT_ prefix, e.g. "RGBA8", "RGBA_ASTC_5x4"
    int nvn;                     // the NVNformat value
    uint8_t bytes;               // bytes of one texel (uncompressed) or of one block (compressed): the NVN storage unit
    uint8_t block_w, block_h;    // texels per block (1x1 for uncompressed)
    uint8_t aspect;              // FormatAspect
    uint8_t channels;            // 1..4
    bool srgb;                   // sRGB encoded colour
    bool compressed;             // block compressed (BCn, ASTC, ETC)
    bool astc;                   // ASTC LDR (astc_w x astc_h are block_w x block_h)
    bool bc;                     // BC1..BC7
    bool is_float, is_snorm, is_int, is_uint;   // numeric class of a colour format (all false: unorm)
    VkFormat vk;                 // the Vulkan format with the same texel layout and numeric class; VK_FORMAT_UNDEFINED if none
                                 // (for ASTC this is the ASTC Vulkan format; the BC7 stand-in is chosen by the image code)
    VkFormat vk_fallback;        // used when the GPU lacks `vk` (D24S8 -> D32_SFLOAT_S8_UINT, ...); UNDEFINED if none
};

// Null for NVN_FORMAT_NONE, out-of-range values and values the table does not know.
const FormatInfo* format_info(int nvn_format);
// Number of formats in the table (every NVN_FORMAT_* of nvn.h except NONE and LARGE).
int format_count();
const FormatInfo* format_at(int index);

// The format of a vertex attribute (nvnVertexAttribStateSetFormat): the Vulkan vertex-buffer format, VK_FORMAT_UNDEFINED
// for a value that is not a vertex format. Includes the integer, scaled (USCALED/SSCALED) and normalised forms NVN offers.
VkFormat vertex_format(int nvn_format);
// A Vulkan integer colour/vertex format (UINT or SINT of 8, 16 or 32 bits and the packed 2-10-10-10 forms), and whether it is the signed one.
bool vk_format_is_integer(VkFormat f);
bool vk_format_is_signed_int(VkFormat f);

using VertexFormatSupportedFn = bool (*)(VkFormat);

// One exact-width vertex fetch (VkVertexInputAttributeDescription) for an attribute.
struct VertexFetchPart {
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint8_t offset = 0;                     // byte offset from the start of the attribute
};

// How a vertex attribute of `f` is fetched when the device's bufferFeatures has (or lacks) VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT.
// 3-component 8/16-bit formats (and 32-bit RGB where that is unsupported) cannot be fetched by AMD's hardware and amdvlk64.dll
// crashes on them (#80). Such an attribute is fetched as two exact-width parts (two components + one component), so a tightly
// packed vertex is never read past its end; the shader combines the parts and supplies the missing fourth component as 1.
// Every format consulted, including the replacement parts, must have VERTEX_BUFFER_BIT.
struct VertexFormatFix {
    VkFormat source = VK_FORMAT_UNDEFINED;
    VertexFetchPart parts[2];
    uint8_t part_count = 0;                 // 1 for a normal fetch, 2 for an exact-width 3-component split
    bool pad_alpha = false;                 // the shader sets component 3 to 1 (Console: (0,0,0,1))
    bool swap_rb = false;                   // BGR8 split: low = (B,G), high = R
    bool ok = false;                        // false: no VERTEX_BUFFER_BIT and no supported exact-width plan
};
// `supported`: VERTEX_BUFFER_BIT predicate; null treats every format as supported (pure helpers/tests).
VertexFormatFix vertex_format_fix(VkFormat f, VertexFormatSupportedFn supported);
// NVN format name whose Vulkan format is f (for diagnostics), or "" when none maps to it.
const char* nvn_name_for_vk(VkFormat f);

}  // namespace nxrt::nvn
