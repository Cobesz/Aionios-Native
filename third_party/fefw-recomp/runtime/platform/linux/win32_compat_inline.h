// SPDX-License-Identifier: GPL-3.0-or-later
// Linux build only: inline interlocked operations and the string-safety helpers, in the Win32 spellings the runtime
// uses. Included at the end of win32_compat.h.
#pragma once

#include <sys/mman.h>

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include <cwchar>

inline LONG _InterlockedIncrement(LONG volatile* p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline LONG _InterlockedDecrement(LONG volatile* p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline LONG _InterlockedExchange(LONG volatile* p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
inline LONG _InterlockedCompareExchange(LONG volatile* p, LONG exch, LONG comp) {
    return __atomic_compare_exchange_n(p, &comp, exch, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) ? comp : __atomic_load_n(p, __ATOMIC_SEQ_CST);
}
inline LONG _InterlockedExchangeAdd(LONG volatile* p, LONG v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }
inline LONG _InterlockedAnd(LONG volatile* p, LONG v) { return __atomic_fetch_and(p, v, __ATOMIC_SEQ_CST); }
inline LONG _InterlockedOr(LONG volatile* p, LONG v) { return __atomic_fetch_or(p, v, __ATOMIC_SEQ_CST); }
inline LONG _InterlockedXor(LONG volatile* p, LONG v) { return __atomic_fetch_xor(p, v, __ATOMIC_SEQ_CST); }

inline LONG64 _InterlockedIncrement64(LONG64 volatile* p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline LONG64 _InterlockedDecrement64(LONG64 volatile* p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline LONG64 _InterlockedExchange64(LONG64 volatile* p, LONG64 v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
inline LONG64 _InterlockedCompareExchange64(LONG64 volatile* p, LONG64 exch, LONG64 comp) {
    return __atomic_compare_exchange_n(p, &comp, exch, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) ? comp : __atomic_load_n(p, __ATOMIC_SEQ_CST);
}
inline LONG64 _InterlockedExchangeAdd64(LONG64 volatile* p, LONG64 v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }
inline LONG64 _InterlockedAnd64(LONG64 volatile* p, LONG64 v) { return __atomic_fetch_and(p, v, __ATOMIC_SEQ_CST); }
inline LONG64 _InterlockedOr64(LONG64 volatile* p, LONG64 v) { return __atomic_fetch_or(p, v, __ATOMIC_SEQ_CST); }

inline void* _InterlockedExchangePointer(void* volatile* p, void* v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
inline void* _InterlockedCompareExchangePointer(void* volatile* p, void* exch, void* comp) {
    return __atomic_compare_exchange_n(p, &comp, exch, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) ? comp : __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

inline LONG InterlockedIncrement(LONG volatile* p) { return _InterlockedIncrement(p); }
inline LONG InterlockedDecrement(LONG volatile* p) { return _InterlockedDecrement(p); }
inline LONG InterlockedExchange(LONG volatile* p, LONG v) { return _InterlockedExchange(p, v); }
inline LONG InterlockedCompareExchange(LONG volatile* p, LONG exch, LONG comp) { return _InterlockedCompareExchange(p, exch, comp); }
inline LONG InterlockedExchangeAdd(LONG volatile* p, LONG v) { return _InterlockedExchangeAdd(p, v); }
inline LONG64 InterlockedIncrement64(LONG64 volatile* p) { return _InterlockedIncrement64(p); }
inline LONG64 InterlockedDecrement64(LONG64 volatile* p) { return _InterlockedDecrement64(p); }
inline LONG64 InterlockedExchange64(LONG64 volatile* p, LONG64 v) { return _InterlockedExchange64(p, v); }
inline LONG64 InterlockedCompareExchange64(LONG64 volatile* p, LONG64 exch, LONG64 comp) { return _InterlockedCompareExchange64(p, exch, comp); }
inline LONG64 InterlockedExchangeAdd64(LONG64 volatile* p, LONG64 v) { return _InterlockedExchangeAdd64(p, v); }
inline LONG64 InterlockedAnd64(LONG64 volatile* p, LONG64 v) { return _InterlockedAnd64(p, v); }
inline LONG64 InterlockedOr64(LONG64 volatile* p, LONG64 v) { return _InterlockedOr64(p, v); }
inline PVOID InterlockedExchangePointer(PVOID volatile* p, PVOID v) { return _InterlockedExchangePointer(p, v); }
inline PVOID InterlockedCompareExchangePointer(PVOID volatile* p, PVOID exch, PVOID comp) { return _InterlockedCompareExchangePointer(p, exch, comp); }

inline void _ReadWriteBarrier(void) { __asm__ __volatile__("" ::: "memory"); }
inline void MemoryBarrier(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
inline void YieldProcessor(void) { __builtin_ia32_pause(); }

inline unsigned char _BitScanForward(unsigned long* index, unsigned long mask) {
    if (!mask) return 0;
    *index = static_cast<unsigned long>(__builtin_ctzl(mask));
    return 1;
}
inline unsigned char _BitScanReverse(unsigned long* index, unsigned long mask) {
    if (!mask) return 0;
    *index = 63u - static_cast<unsigned long>(__builtin_clzll(mask));
    return 1;
}
inline unsigned char _BitScanForward64(unsigned long* index, unsigned long long mask) {
    if (!mask) return 0;
    *index = static_cast<unsigned long>(__builtin_ctzll(mask));
    return 1;
}
inline unsigned char _BitScanReverse64(unsigned long* index, unsigned long long mask) {
    if (!mask) return 0;
    *index = 63u - static_cast<unsigned long>(__builtin_clzll(mask));
    return 1;
}

#ifndef _rotl
inline unsigned int _rotl(unsigned int v, int s) { s &= 31; return s ? ((v << s) | (v >> (32 - s))) : v; }
#endif
#ifndef _rotr
inline unsigned int _rotr(unsigned int v, int s) { s &= 31; return s ? ((v >> s) | (v << (32 - s))) : v; }
#endif
#ifndef _rotl64
inline unsigned long long _rotl64(unsigned long long v, int s) { s &= 63; return s ? ((v << s) | (v >> (64 - s))) : v; }
#endif
#ifndef _rotr64
inline unsigned long long _rotr64(unsigned long long v, int s) { s &= 63; return s ? ((v >> s) | (v << (64 - s))) : v; }
#endif

// CPUID (the MSVC spelling); clang's <x86intrin.h> has no __cpuid.
inline void __cpuid(int info[4], int leaf) {
    unsigned int a, b, c, d;
    __asm__ __volatile__("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(static_cast<unsigned int>(leaf)), "c"(0u));
    info[0] = static_cast<int>(a); info[1] = static_cast<int>(b); info[2] = static_cast<int>(c); info[3] = static_cast<int>(d);
}
inline void __cpuidex(int info[4], int leaf, int subleaf) {
    unsigned int a, b, c, d;
    __asm__ __volatile__("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d)
                         : "a"(static_cast<unsigned int>(leaf)), "c"(static_cast<unsigned int>(subleaf)));
    info[0] = static_cast<int>(a); info[1] = static_cast<int>(b); info[2] = static_cast<int>(c); info[3] = static_cast<int>(d);
}
inline int _abs64(long long v) { return static_cast<int>(v < 0 ? -v : v); }

inline uint16_t _byteswap_ushort(uint16_t v) { return __builtin_bswap16(v); }
inline uint32_t _byteswap_ulong(uint32_t v) { return __builtin_bswap32(v); }
inline uint64_t _byteswap_uint64(uint64_t v) { return __builtin_bswap64(v); }

// The *_s Microsoft string helpers, as inline overflow-checked wrappers.
inline int _nxrt_strcpy_s(char* dst, size_t cap, const char* src) {
    if (!dst || !src || cap == 0) return 22;
    const size_t n = std::strlen(src);
    if (n >= cap) { dst[0] = 0; return 34; }
    std::memcpy(dst, src, n + 1);
    return 0;
}
inline int _nxrt_strcat_s(char* dst, size_t cap, const char* src) {
    if (!dst || !src) return 22;
    const size_t d = std::strlen(dst), n = std::strlen(src);
    if (d + n >= cap) { dst[0] = 0; return 34; }
    std::memcpy(dst + d, src, n + 1);
    return 0;
}
inline int _nxrt_strncpy_s(char* dst, size_t cap, const char* src, size_t n) {
    if (!dst || !src || cap == 0) return 22;
    size_t len = 0;
    while (len < n && src[len]) ++len;
    if (len >= cap) { dst[0] = 0; return 34; }
    std::memcpy(dst, src, len);
    dst[len] = 0;
    return 0;
}
inline int _nxrt_memcpy_s(void* dst, size_t cap, const void* src, size_t n) {
    if (n == 0) return 0;
    if (!dst || !src || n > cap) return 34;
    std::memcpy(dst, src, n);
    return 0;
}
inline int _nxrt_wcscpy_s(wchar_t* dst, size_t cap, const wchar_t* src) {
    if (!dst || !src || cap == 0) return 22;
    const size_t n = std::wcslen(src);
    if (n >= cap) { dst[0] = 0; return 34; }
    std::memcpy(dst, src, (n + 1) * sizeof(wchar_t));
    return 0;
}
inline int _nxrt_wcscat_s(wchar_t* dst, size_t cap, const wchar_t* src) {
    if (!dst || !src) return 22;
    const size_t d = std::wcslen(dst), n = std::wcslen(src);
    if (d + n >= cap) { dst[0] = 0; return 34; }
    std::memcpy(dst + d, src, (n + 1) * sizeof(wchar_t));
    return 0;
}
inline int _nxrt_wcsncpy_s(wchar_t* dst, size_t cap, const wchar_t* src, size_t n) {
    if (!dst || !src || cap == 0) return 22;
    size_t len = 0;
    while (len < n && src[len]) ++len;
    if (len >= cap) { dst[0] = 0; return 34; }
    std::memcpy(dst, src, len * sizeof(wchar_t));
    dst[len] = 0;
    return 0;
}
inline int _nxrt_sprintf_s(char* buf, size_t cap, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = std::vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
    return (r < 0 || static_cast<size_t>(r) >= cap) ? -1 : r;
}
inline int _nxrt_swprintf_s(wchar_t* buf, size_t cap, const wchar_t* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = std::vswprintf(buf, cap, fmt, ap);
    va_end(ap);
    return (r < 0 || static_cast<size_t>(r) >= cap) ? -1 : r;
}

#define sprintf_s _nxrt_sprintf_s
#define swprintf_s _nxrt_swprintf_s
#define strcpy_s _nxrt_strcpy_s
#define strcat_s _nxrt_strcat_s
#define strncpy_s _nxrt_strncpy_s
#define memcpy_s _nxrt_memcpy_s
#define wcscpy_s _nxrt_wcscpy_s
#define wcscat_s _nxrt_wcscat_s
#define wcsncpy_s _nxrt_wcsncpy_s

inline unsigned long long _strtoui64(const char* s, char** end, int base) { return std::strtoull(s, end, base); }
inline long long _strtoi64(const char* s, char** end, int base) { return std::strtoll(s, end, base); }
inline long long _wtoi64(const wchar_t* s) { return std::wcstoll(s ? s : L"", nullptr, 10); }
inline int _wtoi(const wchar_t* s) { return static_cast<int>(std::wcstol(s ? s : L"", nullptr, 10)); }
inline long _wtol(const wchar_t* s) { return std::wcstol(s ? s : L"", nullptr, 10); }
inline long long _atoi64(const char* s) { return std::strtoll(s ? s : "", nullptr, 10); }

inline std::string nxrt_narrow_w(const std::wstring& w) {
    std::string out;
    out.reserve(w.size());
    for (wchar_t wc : w) {
        const uint32_t c = static_cast<uint32_t>(wc);
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0x800) { out.push_back(static_cast<char>(0xC0 | (c >> 6))); out.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
        else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else if (c <= 0x10FFFF) {
            out.push_back(static_cast<char>(0xF0 | (c >> 18)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else out.push_back('?');
    }
    return out;
}
inline std::wstring nxrt_widen_s(const std::string& s) {
    std::wstring out;
    out.reserve(s.size());
    auto take = [&](size_t& i) -> uint32_t { return static_cast<unsigned char>(s[i++]) & 0x3F; };
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i++]);
        uint32_t cp = c;
        if (c >= 0xC0 && c < 0xE0 && i < s.size()) cp = ((c & 0x1F) << 6) | take(i);
        else if (c >= 0xE0 && c < 0xF0 && i + 1 < s.size()) { cp = (c & 0x0F) << 12; cp |= take(i) << 6; cp |= take(i); }
        else if (c >= 0xF0 && i + 2 < s.size()) { cp = (c & 0x07) << 18; cp |= take(i) << 12; cp |= take(i) << 6; cp |= take(i); }
        out.push_back(static_cast<wchar_t>(cp));
    }
    return out;
}
inline HANDLE CreateFileW(const char* p, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags, HANDLE t) {
    return CreateFileW(nxrt_widen_s(p ? p : "").c_str(), access, share, sa, disposition, flags, t);
}
inline BOOL MoveFileExW(const char* from, const char* to, DWORD flags) {
    return MoveFileExW(nxrt_widen_s(from ? from : "").c_str(), nxrt_widen_s(to ? to : "").c_str(), flags);
}
inline BOOL DeleteFileW(const char* p) { return DeleteFileW(nxrt_widen_s(p ? p : "").c_str()); }
inline BOOL CreateDirectoryW(const char* p, LPSECURITY_ATTRIBUTES sa) { return CreateDirectoryW(nxrt_widen_s(p ? p : "").c_str(), sa); }
inline BOOL RemoveDirectoryW(const char* p) { return RemoveDirectoryW(nxrt_widen_s(p ? p : "").c_str()); }
inline DWORD GetFileAttributesW(const char* p) { return GetFileAttributesW(nxrt_widen_s(p ? p : "").c_str()); }
inline BOOL GetFileAttributesExW(const char* p, int level, void* info) { return GetFileAttributesExW(nxrt_widen_s(p ? p : "").c_str(), level, info); }
inline HANDLE FindFirstFileW(const char* spec, LPWIN32_FIND_DATAW data) { return FindFirstFileW(nxrt_widen_s(spec ? spec : "").c_str(), data); }
inline BOOL CopyFileW(const char* from, const char* to, BOOL fail_if_exists) {
    return CopyFileW(nxrt_widen_s(from ? from : "").c_str(), nxrt_widen_s(to ? to : "").c_str(), fail_if_exists);
}
inline BOOL MoveFileExW(const std::string& from, const std::string& to, DWORD flags) { return MoveFileExW(from.c_str(), to.c_str(), flags); }

#include <cstdlib>
inline int _putenv_s(const char* name, const char* value) {
    if (!name) return 22;
    return (value && *value) ? ::setenv(name, value, 1) : ::unsetenv(name);
}

inline const wchar_t* _wgetenv(const wchar_t* name) {
    static thread_local std::wstring buf;
    if (!name) return nullptr;
    const std::string n = nxrt_narrow_w(name);
    const char* v = ::getenv(n.c_str());
    if (!v) return nullptr;
    buf = nxrt_widen_s(v);
    return buf.c_str();
}
