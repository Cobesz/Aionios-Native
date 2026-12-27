// SPDX-License-Identifier: GPL-3.0-or-later
// Included from win32_compat.cpp: time, strings, locale, system information, diagnostics, registry, console and the
// remaining stubs.

extern "C" {

// ---- time -------------------------------------------------------------------------------------------------------
BOOL QueryPerformanceCounter(PLARGE_INTEGER c) {
    struct timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    if (c) c->QuadPart = static_cast<LONGLONG>(ts.tv_sec) * 1000000000ll + ts.tv_nsec;
    return TRUE;
}
BOOL QueryPerformanceFrequency(PLARGE_INTEGER f) {
    if (f) f->QuadPart = 1000000000ll;
    return TRUE;
}
ULONGLONG GetTickCount64(void) {
    struct timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<ULONGLONG>(ts.tv_sec) * 1000ull + static_cast<ULONGLONG>(ts.tv_nsec) / 1000000ull;
}
DWORD GetTickCount(void) { return static_cast<DWORD>(GetTickCount64()); }

static constexpr uint64_t kEpochDiffSec = 11644473600ull;
void GetSystemTimePreciseAsFileTime(PFILETIME ft) {
    if (!ft) return;
    struct timespec ts{};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    const uint64_t v = (static_cast<uint64_t>(ts.tv_sec) + kEpochDiffSec) * 10000000ull + static_cast<uint64_t>(ts.tv_nsec) / 100;
    ft->dwLowDateTime = static_cast<DWORD>(v & 0xFFFFFFFFu);
    ft->dwHighDateTime = static_cast<DWORD>(v >> 32);
}
void GetSystemTimeAsFileTime(PFILETIME ft) { GetSystemTimePreciseAsFileTime(ft); }

void GetSystemTime(LPSYSTEMTIME st) {
    if (!st) return;
    struct timespec ts{};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm{};
    ::gmtime_r(&ts.tv_sec, &tm);
    st->wYear = static_cast<WORD>(tm.tm_year + 1900);
    st->wMonth = static_cast<WORD>(tm.tm_mon + 1);
    st->wDayOfWeek = static_cast<WORD>(tm.tm_wday);
    st->wDay = static_cast<WORD>(tm.tm_mday);
    st->wHour = static_cast<WORD>(tm.tm_hour);
    st->wMinute = static_cast<WORD>(tm.tm_min);
    st->wSecond = static_cast<WORD>(tm.tm_sec);
    st->wMilliseconds = static_cast<WORD>(ts.tv_nsec / 1000000);
}
void GetLocalTime(LPSYSTEMTIME st) {
    if (!st) return;
    struct timespec ts{};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm{};
    ::localtime_r(&ts.tv_sec, &tm);
    st->wYear = static_cast<WORD>(tm.tm_year + 1900);
    st->wMonth = static_cast<WORD>(tm.tm_mon + 1);
    st->wDayOfWeek = static_cast<WORD>(tm.tm_wday);
    st->wDay = static_cast<WORD>(tm.tm_mday);
    st->wHour = static_cast<WORD>(tm.tm_hour);
    st->wMinute = static_cast<WORD>(tm.tm_min);
    st->wSecond = static_cast<WORD>(tm.tm_sec);
    st->wMilliseconds = static_cast<WORD>(ts.tv_nsec / 1000000);
}
BOOL SystemTimeToFileTime(const SYSTEMTIME* st, PFILETIME ft) {
    if (!st || !ft) return FALSE;
    struct tm tm{};
    tm.tm_year = st->wYear - 1900;
    tm.tm_mon = st->wMonth - 1;
    tm.tm_mday = st->wDay;
    tm.tm_hour = st->wHour;
    tm.tm_min = st->wMinute;
    tm.tm_sec = st->wSecond;
    tm.tm_isdst = 0;
    const time_t t = ::timegm(&tm);
    const uint64_t v = (static_cast<uint64_t>(t) + kEpochDiffSec) * 10000000ull + static_cast<uint64_t>(st->wMilliseconds) * 10000ull;
    ft->dwLowDateTime = static_cast<DWORD>(v & 0xFFFFFFFFu);
    ft->dwHighDateTime = static_cast<DWORD>(v >> 32);
    return TRUE;
}
BOOL FileTimeToSystemTime(const FILETIME* ft, LPSYSTEMTIME st) {
    if (!ft || !st) return FALSE;
    const uint64_t v = (static_cast<uint64_t>(ft->dwHighDateTime) << 32) | ft->dwLowDateTime;
    const int64_t secs = static_cast<int64_t>(v / 10000000ull) - static_cast<int64_t>(kEpochDiffSec);
    const time_t t = static_cast<time_t>(secs);
    struct tm tm{};
    ::gmtime_r(&t, &tm);
    st->wYear = static_cast<WORD>(tm.tm_year + 1900);
    st->wMonth = static_cast<WORD>(tm.tm_mon + 1);
    st->wDayOfWeek = static_cast<WORD>(tm.tm_wday);
    st->wDay = static_cast<WORD>(tm.tm_mday);
    st->wHour = static_cast<WORD>(tm.tm_hour);
    st->wMinute = static_cast<WORD>(tm.tm_min);
    st->wSecond = static_cast<WORD>(tm.tm_sec);
    st->wMilliseconds = static_cast<WORD>((v / 10000ull) % 1000ull);
    return TRUE;
}
BOOL FileTimeToLocalFileTime(const FILETIME* ft, PFILETIME local) {
    if (!ft || !local) return FALSE;
    const uint64_t v = (static_cast<uint64_t>(ft->dwHighDateTime) << 32) | ft->dwLowDateTime;
    const int64_t secs = static_cast<int64_t>(v / 10000000ull) - static_cast<int64_t>(kEpochDiffSec);
    const time_t t = static_cast<time_t>(secs);
    struct tm lt{};
    ::localtime_r(&t, &lt);
    const time_t local_t = t + lt.tm_gmtoff;
    const uint64_t lv = static_cast<uint64_t>(local_t + static_cast<int64_t>(kEpochDiffSec)) * 10000000ull +
                        (v % 10000000ull);
    local->dwLowDateTime = static_cast<DWORD>(lv & 0xFFFFFFFFu);
    local->dwHighDateTime = static_cast<DWORD>(lv >> 32);
    return TRUE;
}
BOOL LocalFileTimeToFileTime(const FILETIME* local, PFILETIME ft) {
    if (!local || !ft) return FALSE;
    const uint64_t v = (static_cast<uint64_t>(local->dwHighDateTime) << 32) | local->dwLowDateTime;
    const int64_t secs = static_cast<int64_t>(v / 10000000ull) - static_cast<int64_t>(kEpochDiffSec);
    const time_t t = static_cast<time_t>(secs);
    struct tm lt{};
    ::localtime_r(&t, &lt);
    const time_t utc_t = t - lt.tm_gmtoff;
    const uint64_t uv = static_cast<uint64_t>(utc_t + static_cast<int64_t>(kEpochDiffSec)) * 10000000ull + (v % 10000000ull);
    ft->dwLowDateTime = static_cast<DWORD>(uv & 0xFFFFFFFFu);
    ft->dwHighDateTime = static_cast<DWORD>(uv >> 32);
    return TRUE;
}
LONG CompareFileTime(const FILETIME* a, const FILETIME* b) {
    const uint64_t va = (static_cast<uint64_t>(a->dwHighDateTime) << 32) | a->dwLowDateTime;
    const uint64_t vb = (static_cast<uint64_t>(b->dwHighDateTime) << 32) | b->dwLowDateTime;
    return va < vb ? -1 : (va > vb ? 1 : 0);
}
BOOL SystemTimeToTzSpecificLocalTime(const void*, const SYSTEMTIME* utc, LPSYSTEMTIME local) {
    if (!utc || !local) return FALSE;
    FILETIME f{};
    if (!SystemTimeToFileTime(utc, &f)) return FALSE;
    FILETIME lf{};
    FileTimeToLocalFileTime(&f, &lf);
    return FileTimeToSystemTime(&lf, local);
}

// TIME_ZONE_INFORMATION and DYNAMIC_TIME_ZONE_INFORMATION layouts: the runtime only reads a couple of fields
// (bias and the standard name); a minimal compatible layout covers them.
struct TimeZoneInfoCompat {
    int32_t Bias;
    wchar_t StandardName[32];
    SYSTEMTIME StandardDate;
    int32_t StandardBias;
    wchar_t DaylightName[32];
    SYSTEMTIME DaylightDate;
    int32_t DaylightBias;
};
BOOL GetTimeZoneInformation(void* tz) {
    if (tz) {
        std::memset(tz, 0, sizeof(TimeZoneInfoCompat));
        struct timezone tzi{};
        if (::gettimeofday(nullptr, &tzi) == 0) static_cast<TimeZoneInfoCompat*>(tz)->Bias = tzi.tz_minuteswest;
    }
    return 0;   // TIME_ZONE_ID_UNKNOWN
}
BOOL GetDynamicTimeZoneInformation(void* tz) {
    if (tz) {
        std::memset(tz, 0, sizeof(TimeZoneInfoCompat));
        struct timezone tzi{};
        if (::gettimeofday(nullptr, &tzi) == 0) static_cast<TimeZoneInfoCompat*>(tz)->Bias = tzi.tz_minuteswest;
    }
    return 0;
}
BOOL GetTimeZoneInformationForYear(WORD, void*, void* tz) { return GetTimeZoneInformation(tz); }
UINT timeBeginPeriod(UINT) { return 0; }
UINT timeEndPeriod(UINT) { return 0; }

// ---- strings ----------------------------------------------------------------------------------------------------
int MultiByteToWideChar(UINT cp, DWORD, LPCSTR src, int srclen, LPWSTR dst, int dstlen) {
    if (!src) return 0;
    (void)cp;
    const size_t n = srclen < 0 ? std::strlen(src) + 1 : static_cast<size_t>(srclen);
    std::wstring w = widen(src, n);
    if (srclen < 0 && (w.empty() || w.back() != 0)) {
        // widen(src, strlen+1) already included the terminator
    }
    if (!dst || dstlen == 0) return static_cast<int>(w.size());
    const size_t cnt = std::min(w.size(), static_cast<size_t>(dstlen));
    std::memcpy(dst, w.data(), cnt * sizeof(wchar_t));
    if (cnt < static_cast<size_t>(dstlen)) dst[cnt] = 0;
    return static_cast<int>(cnt);
}
int WideCharToMultiByte(UINT cp, DWORD, LPCWSTR src, int srclen, LPSTR dst, int dstlen, LPCSTR, BOOL*) {
    if (!src) return 0;
    (void)cp;
    const size_t n = srclen < 0 ? std::wcslen(src) + 1 : static_cast<size_t>(srclen);
    std::string s = narrow(src, n);
    if (srclen < 0 && (s.empty() || s.back() != 0)) s.push_back(0);
    if (!dst || dstlen == 0) return static_cast<int>(s.size());
    const size_t cnt = std::min(s.size(), static_cast<size_t>(dstlen));
    std::memcpy(dst, s.data(), cnt);
    if (cnt < static_cast<size_t>(dstlen)) dst[cnt] = 0;
    return static_cast<int>(cnt);
}
int lstrlenA(LPCSTR s) { return s ? static_cast<int>(std::strlen(s)) : 0; }
int lstrlenW(LPCWSTR s) { return s ? static_cast<int>(std::wcslen(s)) : 0; }
LPSTR lstrcpyA(LPSTR d, LPCSTR s) { return s ? (std::strcpy(d, s), d) : d; }
LPWSTR lstrcpyW(LPWSTR d, LPCWSTR s) { return s ? (std::wcscpy(d, s), d) : d; }
LPSTR lstrcpynA(LPSTR d, LPCSTR s, int n) {
    if (n <= 0) return d;
    size_t i = 0;
    for (; i + 1 < static_cast<size_t>(n) && s && s[i]; ++i) d[i] = s[i];
    d[i] = 0;
    return d;
}
LPWSTR lstrcpynW(LPWSTR d, LPCWSTR s, int n) {
    if (n <= 0) return d;
    size_t i = 0;
    for (; i + 1 < static_cast<size_t>(n) && s && s[i]; ++i) d[i] = s[i];
    d[i] = 0;
    return d;
}
LPSTR lstrcatA(LPSTR d, LPCSTR s) { return s ? (std::strcat(d, s), d) : d; }
LPWSTR lstrcatW(LPWSTR d, LPCWSTR s) { return s ? (std::wcscat(d, s), d) : d; }
int lstrcmpA(LPCSTR a, LPCSTR b) { return std::strcmp(a ? a : "", b ? b : ""); }
int lstrcmpW(LPCWSTR a, LPCWSTR b) { return std::wcscmp(a ? a : L"", b ? b : L""); }
int lstrcmpiA(LPCSTR a, LPCSTR b) { return ::_stricmp(a, b); }
int lstrcmpiW(LPCWSTR a, LPCWSTR b) { return ::_wcsicmp(a, b); }
int _stricmp(const char* a, const char* b) {
    while (*a && *b) {
        const int ca = std::tolower(static_cast<unsigned char>(*a)), cb = std::tolower(static_cast<unsigned char>(*b));
        if (ca != cb) return ca - cb;
        ++a; ++b;
    }
    return std::tolower(static_cast<unsigned char>(*a)) - std::tolower(static_cast<unsigned char>(*b));
}
int _strnicmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        const int ca = std::tolower(static_cast<unsigned char>(a[i])), cb = std::tolower(static_cast<unsigned char>(b[i]));
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
    }
    return 0;
}
int _wcsicmp(const wchar_t* a, const wchar_t* b) {
    while (*a && *b) {
        const int ca = std::towlower(static_cast<wint_t>(*a)), cb = std::towlower(static_cast<wint_t>(*b));
        if (ca != cb) return ca - cb;
        ++a; ++b;
    }
    return std::towlower(static_cast<wint_t>(*a)) - std::towlower(static_cast<wint_t>(*b));
}
int _wcsnicmp(const wchar_t* a, const wchar_t* b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        const int ca = std::towlower(static_cast<wint_t>(a[i])), cb = std::towlower(static_cast<wint_t>(b[i]));
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
    }
    return 0;
}
wchar_t* _wcsdup(const wchar_t* s) {
    if (!s) return nullptr;
    const size_t n = std::wcslen(s) + 1;
    auto* p = static_cast<wchar_t*>(std::malloc(n * sizeof(wchar_t)));
    if (p) std::memcpy(p, s, n * sizeof(wchar_t));
    return p;
}
wchar_t* _wcslwr(wchar_t* s) {
    if (s) for (wchar_t* p = s; *p; ++p) *p = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(*p)));
    return s;
}
long _wcslwr_s(wchar_t* s, size_t) { _wcslwr(s); return 0; }
FILE* _wfopen(const wchar_t* path, const wchar_t* mode) {
    if (!path || !mode) return nullptr;
    return std::fopen(path_of(path).c_str(), narrow(mode).c_str());
}
FILE* _wfreopen(const wchar_t* path, const wchar_t* mode, FILE* f) {
    if (!path || !mode) return nullptr;
    return std::freopen(path_of(path).c_str(), narrow(mode).c_str(), f);
}
int _waccess(const wchar_t* path, int mode) { return path ? ::access(path_of(path).c_str(), mode) : -1; }
int _wmkdir(const wchar_t* path) { return path ? ::mkdir(path_of(path).c_str(), 0777) : -1; }
int _wremove(const wchar_t* path) { return path ? ::remove(path_of(path).c_str()) : -1; }
int _wrename(const wchar_t* from, const wchar_t* to) { return from && to ? ::rename(path_of(from).c_str(), path_of(to).c_str()) : -1; }
int _setmode(int fd, int) { (void)fd; return 0; }

// ---- locale -----------------------------------------------------------------------------------------------------
WORD LANGIDFROMLCID(LCID lcid) { return static_cast<WORD>(lcid & 0xFFFF); }
LANGID GetUserDefaultUILanguage(void) { return 0x0409; }
LANGID GetSystemDefaultUILanguage(void) { return 0x0409; }
LANGID GetUserDefaultLangID(void) { return 0x0409; }
int GetUserDefaultLocaleName(LPWSTR buf, int cap) {
    const std::wstring w = L"en-US";
    if (buf && cap > static_cast<int>(w.size())) std::wcscpy(buf, w.c_str());
    return static_cast<int>(w.size() + 1);
}
int GetSystemDefaultLocaleName(LPWSTR buf, int cap) { return GetUserDefaultLocaleName(buf, cap); }
BOOL IsValidLocaleName(LPCWSTR name) { return name && *name ? TRUE : FALSE; }
int LCIDToLocaleName(LCID, LPWSTR name, int cap, DWORD) {
    const std::wstring w = L"en-US";
    if (name && cap > static_cast<int>(w.size())) std::wcscpy(name, w.c_str());
    return static_cast<int>(w.size() + 1);
}
LCID LocaleNameToLCID(LPCWSTR, DWORD) { return 0x0409; }
BOOL GetLocaleInfoW(LCID, DWORD type, LPWSTR buf, int cap) {
    const wchar_t* val = L"en";
    switch (type & 0xFFFF) {
        case 0x000E: val = L"US"; break;   // LOCALE_SCOUNTRY
        case 0x0002: val = L"English"; break;
        default: val = L"en"; break;
    }
    const size_t n = std::wcslen(val);
    if (buf && cap > static_cast<int>(n)) std::wcscpy(buf, val);
    return static_cast<int>(n + 1);
}
BOOL GetLocaleInfoEx(LPCWSTR locale, DWORD type, LPWSTR buf, int cap) { return GetLocaleInfoW(0x0409, type, buf, cap); }
int GetLocaleInfoA(LCID locale, DWORD type, LPSTR buf, int cap) {
    wchar_t tmp[128] = {};
    GetLocaleInfoW(locale, type, tmp, 128);
    const std::string s = narrow(tmp);
    if (buf && cap > static_cast<int>(s.size())) std::memcpy(buf, s.c_str(), s.size() + 1);
    return static_cast<int>(s.size() + 1);
}
int GetDateFormatEx(LPCWSTR, DWORD, const SYSTEMTIME*, LPCWSTR, LPWSTR out, int cap, LPCWSTR) {
    if (out && cap > 0) out[0] = 0;
    return 1;
}
int GetTimeFormatEx(LPCWSTR, DWORD, const SYSTEMTIME*, LPCWSTR, LPWSTR out, int cap) {
    if (out && cap > 0) out[0] = 0;
    return 1;
}
int CompareStringEx(LPCWSTR, DWORD flags, LPCWSTR a, int ca, LPCWSTR b, int cb, void*, void*, LPARAM) {
    const bool ignore = (flags & NORM_IGNORECASE) != 0;
    const size_t na = ca < 0 ? std::wcslen(a) : static_cast<size_t>(ca);
    const size_t nb = cb < 0 ? std::wcslen(b) : static_cast<size_t>(cb);
    const size_t n = std::min(na, nb);
    for (size_t i = 0; i < n; ++i) {
        int x = a[i], y = b[i];
        if (ignore) { x = std::towlower(static_cast<wint_t>(x)); y = std::towlower(static_cast<wint_t>(y)); }
        if (x != y) return x < y ? CSTR_LESS_THAN : CSTR_GREATER_THAN;
    }
    return na == nb ? CSTR_EQUAL : (na < nb ? CSTR_LESS_THAN : CSTR_GREATER_THAN);
}
int CompareStringW(LCID, DWORD flags, LPCWSTR a, int ca, LPCWSTR b, int cb) {
    return CompareStringEx(nullptr, flags, a, ca, b, cb, nullptr, nullptr, 0);
}
int CompareStringOrdinal(LPCWSTR a, int ca, LPCWSTR b, int cb, BOOL ignore_case) {
    return CompareStringEx(nullptr, ignore_case ? NORM_IGNORECASE : 0, a, ca, b, cb, nullptr, nullptr, 0);
}
int LCMapStringEx(LPCWSTR, DWORD flags, LPCWSTR src, int csrc, LPWSTR dst, int cdst, void*, void*, LPARAM) {
    if (!src || !dst || cdst <= 0) return 0;
    const size_t n = csrc < 0 ? std::wcslen(src) + 1 : static_cast<size_t>(csrc);
    const size_t cnt = std::min(n, static_cast<size_t>(cdst));
    for (size_t i = 0; i < cnt; ++i) {
        wchar_t c = src[i];
        if (flags & LCMAP_UPPERCASE) c = static_cast<wchar_t>(std::towupper(static_cast<wint_t>(c)));
        else if (flags & LCMAP_LOWERCASE) c = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(c)));
        dst[i] = c;
    }
    return static_cast<int>(cnt);
}
int LCMapStringW(LCID, DWORD flags, LPCWSTR src, int csrc, LPWSTR dst, int cdst) {
    return LCMapStringEx(nullptr, flags, src, csrc, dst, cdst, nullptr, nullptr, 0);
}
int FoldStringW(DWORD flags, LPCWSTR src, int csrc, LPWSTR dst, int cdst) {
    return LCMapStringEx(nullptr, flags & (LCMAP_LOWERCASE | LCMAP_UPPERCASE), src, csrc, dst, cdst, nullptr, nullptr, 0);
}
int GetStringTypeW(DWORD, LPCWSTR src, int csrc, uint16_t* out) {
    const size_t n = csrc < 0 ? std::wcslen(src) + 1 : static_cast<size_t>(csrc);
    for (size_t i = 0; i < n; ++i) {
        const wchar_t c = src[i];
        out[i] = std::isalpha(static_cast<wint_t>(c)) ? 1 : (std::isdigit(static_cast<wint_t>(c)) ? 2 : (std::isspace(static_cast<wint_t>(c)) ? 8 : 4));
    }
    return 1;
}

// ---- system information ------------------------------------------------------------------------------------------
void GetSystemInfo(LPSYSTEM_INFO info) {
    if (!info) return;
    std::memset(info, 0, sizeof *info);
    info->wProcessorArchitecture = 9;   // PROCESSOR_ARCHITECTURE_AMD64
    info->dwPageSize = 4096;
    info->lpMinimumApplicationAddress = reinterpret_cast<LPVOID>(0x10000);
    info->lpMaximumApplicationAddress = reinterpret_cast<LPVOID>(0x7FFFFFFEFFFFull);
    info->dwActiveProcessorMask = 0xFFFF;
    info->dwNumberOfProcessors = std::max(1u, std::thread::hardware_concurrency());
    info->dwAllocationGranularity = 65536;
    info->wProcessorLevel = 6;
}
void GetNativeSystemInfo(LPSYSTEM_INFO info) { GetSystemInfo(info); }

void GlobalMemoryStatus(LPVOID lp) {
    if (!lp) return;
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    GlobalMemoryStatusEx(&ms);
    auto* out = static_cast<DWORD*>(lp);
    out[0] = sizeof(DWORD) * 8;
    out[1] = ms.dwMemoryLoad;
    out[2] = static_cast<DWORD>(ms.ullTotalPhys);
    out[3] = static_cast<DWORD>(ms.ullAvailPhys);
}
BOOL GlobalMemoryStatusEx(LPMEMORYSTATUSEX ms) {
    if (!ms) return FALSE;
    // /proc/meminfo
    unsigned long long total = 0, avail = 0;
    FILE* f = std::fopen("/proc/meminfo", "r");
    if (f) {
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            if (std::sscanf(line, "MemTotal: %llu kB", &total) == 1) continue;
            std::sscanf(line, "MemAvailable: %llu kB", &avail);
        }
        std::fclose(f);
    }
    if (!total) { total = 16ull << 20; avail = 8ull << 20; }
    ms->ullTotalPhys = total * 1024;
    ms->ullAvailPhys = avail * 1024;
    ms->ullTotalPageFile = ms->ullTotalPhys * 2;
    ms->ullAvailPageFile = ms->ullAvailPhys * 2;
    ms->ullTotalVirtual = 1ull << 47;
    ms->ullAvailVirtual = 1ull << 46;
    ms->dwMemoryLoad = total ? static_cast<DWORD>(100 - (avail * 100 / total)) : 0;
    return TRUE;
}

BOOL GetProcessMemoryInfo(HANDLE h, PPROCESS_MEMORY_COUNTERS c, DWORD cb) {
    if (!c || cb < sizeof *c) return FALSE;
    (void)h;
    const DWORD cb_in = cb;
    std::memset(c, 0, cb);
    c->cb = sizeof(PROCESS_MEMORY_COUNTERS);
    FILE* f = std::fopen("/proc/self/statm", "r");
    unsigned long long size = 0, resident = 0, shared = 0;
    if (f) { if (std::fscanf(f, "%llu %llu %llu", &size, &resident, &shared) != 3) { resident = 0; shared = 0; } std::fclose(f); }
    const size_t page = 4096;
    const uint64_t rss = resident * page;
    const uint64_t priv = resident > shared ? (resident - shared) * page : 0;
    uint64_t peak = rss;
    if (FILE* st = std::fopen("/proc/self/status", "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, st)) {
            unsigned long long kb = 0;
            if (std::sscanf(line, "VmHWM: %llu kB", &kb) == 1) peak = std::max<uint64_t>(peak, kb * 1024);
        }
        std::fclose(st);
    }
    c->WorkingSetSize = rss;
    c->PeakWorkingSetSize = peak;
    c->PagefileUsage = priv;
    c->PeakPagefileUsage = priv;
    if (cb_in >= sizeof(PROCESS_MEMORY_COUNTERS_EX))
        reinterpret_cast<PROCESS_MEMORY_COUNTERS_EX*>(c)->PrivateUsage = priv;
    return TRUE;
}

HANDLE CreateToolhelp32Snapshot(DWORD flags, DWORD) {
    auto s = std::make_shared<SnapshotObj>();
    if (flags & TH32CS_SNAPTHREAD) {
        DIR* d = ::opendir("/proc/self/task");
        if (d) {
            while (const struct dirent* e = ::readdir(d)) {
                if (e->d_name[0] == '.') continue;
                s->tids.push_back(static_cast<uint32_t>(std::strtoul(e->d_name, nullptr, 10)));
            }
            ::closedir(d);
        }
        std::sort(s->tids.begin(), s->tids.end());
    }
    if (flags & TH32CS_SNAPPROCESS) {
        s->pids.push_back(static_cast<uint32_t>(::getpid()));
    }
    s->index = 0;
    return add_obj(s);
}
BOOL Thread32First(HANDLE snap, LPTHREADENTRY32 e) {
    auto s = lookup<SnapshotObj>(snap, Kind::Snapshot);
    if (!s || !e) return FALSE;
    s->index = 0;
    if (s->tids.empty()) { SetLastError(ERROR_NO_MORE_FILES); return FALSE; }
    std::memset(e, 0, sizeof *e);
    e->dwSize = sizeof *e;
    e->th32ThreadID = s->tids[s->index++];
    e->th32OwnerProcessID = static_cast<DWORD>(::getpid());
    return TRUE;
}
BOOL Thread32Next(HANDLE snap, LPTHREADENTRY32 e) {
    auto s = lookup<SnapshotObj>(snap, Kind::Snapshot);
    if (!s || !e) return FALSE;
    if (s->index >= s->tids.size()) { SetLastError(ERROR_NO_MORE_FILES); return FALSE; }
    std::memset(e, 0, sizeof *e);
    e->dwSize = sizeof *e;
    e->th32ThreadID = s->tids[s->index++];
    e->th32OwnerProcessID = static_cast<DWORD>(::getpid());
    return TRUE;
}
BOOL Process32First(HANDLE snap, LPPROCESSENTRY32W e) {
    auto s = lookup<SnapshotObj>(snap, Kind::Snapshot);
    if (!s || !e || s->pids.empty()) return FALSE;
    s->index = 0;
    std::memset(e, 0, sizeof *e);
    e->dwSize = sizeof *e;
    e->th32ProcessID = s->pids[s->index++];
    return TRUE;
}
BOOL Process32Next(HANDLE snap, LPPROCESSENTRY32W e) {
    auto s = lookup<SnapshotObj>(snap, Kind::Snapshot);
    if (!s || !e) return FALSE;
    if (s->index >= s->pids.size()) { SetLastError(ERROR_NO_MORE_FILES); return FALSE; }
    std::memset(e, 0, sizeof *e);
    e->dwSize = sizeof *e;
    e->th32ProcessID = s->pids[s->index++];
    return TRUE;
}

BOOL GetProcessTimes(HANDLE, PFILETIME creation, PFILETIME exit, PFILETIME kernel, PFILETIME user) {
    struct rusage ru{};
    ::getrusage(RUSAGE_SELF, &ru);
    struct timespec now{};
    ::clock_gettime(CLOCK_REALTIME, &now);
    const auto tv_to_ft = [](const struct timeval& tv) {
        const uint64_t v = (static_cast<uint64_t>(tv.tv_sec) + kEpochDiffSec) * 10000000ull + static_cast<uint64_t>(tv.tv_usec) * 10ull;
        FILETIME f{static_cast<DWORD>(v), static_cast<DWORD>(v >> 32)};
        return f;
    };
    if (creation) *creation = ft_from_timespec(now);
    if (exit) *exit = FILETIME{};
    if (kernel) *kernel = tv_to_ft(ru.ru_stime);
    if (user) *user = tv_to_ft(ru.ru_utime);
    return TRUE;
}
BOOL GetThreadTimes(HANDLE h, PFILETIME creation, PFILETIME exit, PFILETIME kernel, PFILETIME user) {
    if (creation) { struct timespec now{}; ::clock_gettime(CLOCK_REALTIME, &now); *creation = ft_from_timespec(now); }
    if (exit) *exit = FILETIME{};
    if (kernel) *kernel = FILETIME{};
    if (user) *user = FILETIME{};
    DWORD tid = static_cast<DWORD>(::syscall(SYS_gettid));
    if (h) {
        if (ThreadObj* t = peek_thread(h)) tid = t->tid;   // lock-free: called by the watchdog while threads are parked
    }
    char path[64];
    std::snprintf(path, sizeof path, "/proc/self/task/%u/stat", tid);
    FILE* f = std::fopen(path, "r");
    if (!f) return TRUE;
    char buf[1024];
    const size_t n = std::fread(buf, 1, sizeof buf - 1, f);
    std::fclose(f);
    buf[n] = 0;
    // Fields after the comm (which may contain spaces): state is field 3; utime is field 14, stime 15.
    const char* p = std::strrchr(buf, ')');
    if (!p) return TRUE;
    ++p;
    long long fields[20] = {};
    int count = 0;
    char* cur = const_cast<char*>(p);
    while (count < 20) {
        while (*cur == ' ') ++cur;
        if (!*cur) break;
        char* end = nullptr;
        fields[count++] = std::strtoll(cur, &end, 10);
        if (end == cur) { while (*cur && *cur != ' ') ++cur; } else cur = end;
    }
    // fields[0] is state (field 3). utime (field 14) => index 11, stime (15) => index 12.
    const long hz = ::sysconf(_SC_CLK_TCK);
    const auto ticks_to_ft = [hz](long long ticks) {
        const uint64_t v = hz > 0 ? static_cast<uint64_t>(ticks) * 10000000ull / static_cast<uint64_t>(hz) : 0;
        FILETIME ft{static_cast<DWORD>(v & 0xFFFFFFFFu), static_cast<DWORD>(v >> 32)};
        return ft;
    };
    if (count > 12) {
        if (user) *user = ticks_to_ft(fields[11]);
        if (kernel) *kernel = ticks_to_ft(fields[12]);
    }
    return TRUE;
}
BOOL QueryThreadCycleTime(HANDLE, PULONGLONG cycles) {
    if (cycles) *cycles = GetTickCount64() * 1000000ull;
    return TRUE;
}
BOOL QueryProcessCycleTime(HANDLE, PULONGLONG cycles) { return QueryThreadCycleTime(nullptr, cycles); }
BOOL GetSystemTimes(PFILETIME idle, PFILETIME kernel, PFILETIME user) {
    if (idle) *idle = FILETIME{};
    if (kernel) *kernel = FILETIME{};
    if (user) *user = FILETIME{};
    return TRUE;
}

// ---- console / messages / environment bits ----------------------------------------------------------------------
HANDLE GetStdHandle(DWORD which) {
    switch (which) {
        case (DWORD)-10: return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-10));
        case (DWORD)-11: return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-11));
        case (DWORD)-12: return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-12));
        default: return INVALID_HANDLE_VALUE;
    }
}
BOOL SetStdHandle(DWORD, HANDLE) { return TRUE; }
BOOL AllocConsole(void) { return TRUE; }
BOOL FreeConsole(void) { return TRUE; }
BOOL AttachConsole(DWORD) { return FALSE; }
BOOL SetConsoleCtrlHandler(void*, BOOL) { return TRUE; }
BOOL SetConsoleMode(HANDLE, DWORD) { return TRUE; }
BOOL GetConsoleMode(HANDLE, PDWORD mode) { if (mode) *mode = 0; return TRUE; }
DWORD GetConsoleOutputCP(void) { return 65001; }
BOOL SetConsoleOutputCP(UINT) { return TRUE; }
BOOL WriteConsoleW(HANDLE, LPCVOID buf, DWORD n, LPDWORD wrote, LPVOID) {
    const std::string s = narrow(static_cast<const wchar_t*>(buf), n);
    if (wrote) *wrote = static_cast<DWORD>(s.size());
    std::fwrite(s.data(), 1, s.size(), stderr);
    return TRUE;
}
BOOL WriteConsoleA(HANDLE, LPCVOID buf, DWORD n, LPDWORD wrote, LPVOID) {
    if (wrote) *wrote = n;
    std::fwrite(buf, 1, n, stderr);
    return TRUE;
}
BOOL SetConsoleTitleW(LPCWSTR) { return TRUE; }
void OutputDebugStringA(LPCSTR s) { if (s) std::fputs(s, stderr); }
void OutputDebugStringW(LPCWSTR s) { if (s) { const std::string t = narrow(s); std::fputs(t.c_str(), stderr); } }
int MessageBoxA(HWND, LPCSTR text, LPCSTR caption, UINT) {
    std::fprintf(stderr, "nxrt: %s: %s\n", caption ? caption : "", text ? text : "");
    return 1;
}
int MessageBoxW(HWND h, LPCWSTR text, LPCWSTR caption, UINT type) {
    const std::string t = text ? narrow(text) : "", c = caption ? narrow(caption) : "";
    return MessageBoxA(h, t.c_str(), c.c_str(), type);
}
HWND GetForegroundWindow(void) { return nullptr; }
HWND GetDesktopWindow(void) { return nullptr; }
HWND GetShellWindow(void) { return nullptr; }
HWND GetActiveWindow(void) { return nullptr; }
HWND GetConsoleWindow(void) { return nullptr; }
BOOL GetCursorPos(LPPOINT p) { if (p) { p->x = 0; p->y = 0; } return TRUE; }
BOOL SetCursorPos(int, int) { return TRUE; }
short GetAsyncKeyState(int) { return 0; }
short GetKeyState(int) { return 0; }
UINT MapVirtualKeyW(UINT code, UINT) { return code; }
int GetSystemMetrics(int index) {
    if (index == SM_CXSCREEN || index == SM_CYSCREEN) {
        int w = 0, h = 0;
        if (nxrt_linux_display_size) nxrt_linux_display_size(&w, &h);
        if (w > 0 && h > 0) return index == SM_CXSCREEN ? w : h;
        return index == SM_CXSCREEN ? 1920 : 1080;
    }
    if (index == SM_CXICON || index == SM_CYICON) return 32;
    if (index == SM_CXSMICON || index == SM_CYSMICON) return 16;
    return 0;
}
int GetSystemMetricsForDpi(int index, UINT) { return GetSystemMetrics(index); }
BOOL SendMessageW(HWND, UINT, WPARAM, LPARAM) { return 0; }
LRESULT SendMessageA(HWND, UINT, WPARAM, LPARAM) { return 0; }
BOOL GetClientRect(HWND, LPRECT rc) { if (rc) { rc->left = rc->top = 0; rc->right = 1920; rc->bottom = 1080; } return TRUE; }
BOOL GetWindowRect(HWND, LPRECT rc) { return GetClientRect(nullptr, rc); }
BOOL TextOutW(HDC, int, int, LPCWSTR, int) { return FALSE; }
BOOL PatBlt(HDC, int, int, int, int, DWORD) { return TRUE; }
BOOL GdiFlush(void) { return TRUE; }
HICON LoadImageA(HINSTANCE, LPCSTR, UINT, int, int, UINT) { return nullptr; }
BOOL ScreenToClient(HWND, LPPOINT) { return TRUE; }
BOOL ClientToScreen(HWND, LPPOINT) { return TRUE; }
DWORD GetTempFileNameA(LPCSTR path, LPCSTR prefix, UINT unique, LPSTR out) {
    if (!out) return 0;
    const std::string dir = path && *path ? path : "/tmp";
    static std::atomic<unsigned> counter{1};
    for (int tries = 0; tries < 1000; ++tries) {
        const unsigned n = unique ? unique : counter.fetch_add(1);
        char name[64];
        std::snprintf(name, sizeof name, "%s%s%04x.tmp", dir.c_str(),
                      (dir.empty() || dir.back() == '/') ? "" : "/", n & 0xFFFFu);
        const int fd = ::open(name, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0666);
        if (fd >= 0) {
            ::close(fd);
            std::snprintf(out, MAX_PATH, "%s", name);
            return n & 0xFFFFu;
        }
        if (unique) break;
    }
    return 0;
}
BOOL GetThreadGroupAffinity(HANDLE h, PGROUP_AFFINITY ga) {
    if (!ga) return FALSE;
    std::memset(ga, 0, sizeof *ga);
    auto t = lookup<ThreadObj>(h, Kind::Thread);
    const pid_t tid = t && t->tid ? static_cast<pid_t>(t->tid) : 0;
    cpu_set_t set;
    CPU_ZERO(&set);
    if (::sched_getaffinity(tid, sizeof set, &set) != 0) return FALSE;
    DWORD_PTR mask = 0;
    for (int i = 0; i < CPU_SETSIZE && i < 64; ++i)
        if (CPU_ISSET(i, &set)) mask |= 1ull << i;
    ga->Mask = mask;
    ga->Group = 0;
    return TRUE;
}
BOOL SetThreadGroupAffinity(HANDLE h, const GROUP_AFFINITY* ga, GROUP_AFFINITY* prev) {
    if (prev) GetThreadGroupAffinity(h, prev);
    return ga ? SetThreadAffinityMask(h, ga->Mask) != 0 : FALSE;
}
DWORD GetActiveProcessorCount(WORD) {
    return std::max(1u, std::thread::hardware_concurrency());
}
WORD GetActiveProcessorGroupCount(void) { return 1; }
BOOL DeviceIoControl(HANDLE, DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD returned, LPOVERLAPPED) {
    if (returned) *returned = 0;
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

BOOL GetComputerNameW(LPWSTR buf, LPDWORD size) {
    char name[256] = "bazzite";
    ::gethostname(name, sizeof name - 1);
    const std::wstring w = widen(name);
    if (buf && size && *size > w.size()) std::wcscpy(buf, w.c_str());
    if (size) *size = static_cast<DWORD>(w.size());
    return TRUE;
}
BOOL GetUserNameW(LPWSTR buf, LPDWORD size) {
    const char* u = std::getenv("USER");
    if (!u) u = "player";
    const std::wstring w = widen(u);
    if (buf && size && *size > w.size()) std::wcscpy(buf, w.c_str());
    if (size) *size = static_cast<DWORD>(w.size() + 1);
    return TRUE;
}
BOOL GetVolumeInformationW(LPCWSTR, LPWSTR volume, DWORD vcap, PDWORD serial, PDWORD maxcomp, PDWORD flags, LPWSTR fs, DWORD fcap) {
    if (volume && vcap) volume[0] = 0;
    if (serial) *serial = 0;
    if (maxcomp) *maxcomp = 255;
    if (flags) *flags = 0;
    if (fs && fcap) std::wcsncpy(fs, L"ext4", fcap - 1);
    return TRUE;
}
BOOL GetDiskFreeSpaceExW(LPCWSTR path, void* avail, void* total, void* free) {
    struct statvfs st{};
    if (::statvfs(path ? path_of(narrow(path)).c_str() : ".", &st) != 0) return FALSE;
    const uint64_t bytes = static_cast<uint64_t>(st.f_frsize) * st.f_blocks;
    const uint64_t freeb = static_cast<uint64_t>(st.f_frsize) * st.f_bavail;
    if (avail) *static_cast<ULARGE_INTEGER*>(avail) = ULARGE_INTEGER{static_cast<DWORD>(freeb), static_cast<DWORD>(freeb >> 32)};
    if (total) *static_cast<ULARGE_INTEGER*>(total) = ULARGE_INTEGER{static_cast<DWORD>(bytes), static_cast<DWORD>(bytes >> 32)};
    if (free) *static_cast<ULARGE_INTEGER*>(free) = ULARGE_INTEGER{static_cast<DWORD>(freeb), static_cast<DWORD>(freeb >> 32)};
    return TRUE;
}
UINT GetDriveTypeW(LPCWSTR) { return 3; }   // DRIVE_FIXED
UINT GetACP(void) { return 65001; }
UINT GetOEMCP(void) { return 65001; }
BOOL IsValidCodePage(UINT) { return TRUE; }
DWORD GetVersion(void) { return 0x000A0000u; }
BOOL GetVersionExW(void* v) { if (v) { auto* d = static_cast<DWORD*>(v); d[1] = 10; d[2] = 0; d[3] = 22631; d[4] = 2; } return TRUE; }
BOOL VerifyVersionInfoW(void*, DWORD, ULONGLONG) { return TRUE; }
DWORD GetProcessId(HANDLE h) {
    if (h == GetCurrentProcess() || h == nullptr) return static_cast<DWORD>(::getpid());
    if (auto t = lookup<ThreadObj>(h, Kind::Thread)) return static_cast<DWORD>(::getpid());
    return 0;
}
DWORD GetProcessIdOfThread(HANDLE h) { return GetProcessId(h); }
BOOL GetProcessHandleCount(HANDLE, PDWORD count) {
    if (count) {
        size_t n = g_handles.size();
        *count = static_cast<DWORD>(n);
    }
    return TRUE;
}
BOOL GetGuiResources(HANDLE, DWORD) { return 0; }
BOOL SetProcessWorkingSetSize(HANDLE, SIZE_T, SIZE_T) { return TRUE; }

// ---- registry / INI ---------------------------------------------------------------------------------------------
LSTATUS RegOpenKeyExW(HKEY, LPCWSTR, DWORD, DWORD, PHKEY) { return ERROR_FILE_NOT_FOUND; }
LSTATUS RegQueryValueExW(HKEY, LPCWSTR, PDWORD, PDWORD, LPBYTE, PDWORD) { return ERROR_FILE_NOT_FOUND; }
LSTATUS RegGetValueA(HKEY, LPCSTR, LPCSTR, DWORD, PDWORD, PVOID, PDWORD) { return ERROR_FILE_NOT_FOUND; }
LSTATUS RegCloseKey(HKEY) { return ERROR_SUCCESS; }

DWORD GetPrivateProfileStringA(LPCSTR app, LPCSTR key, LPCSTR def, LPSTR out, DWORD cap, LPCSTR file) {
    std::string result = def ? def : "";
    if (file && app && key) {
        FILE* f = std::fopen(file, "r");
        if (f) {
            char line[1024];
            std::string cur;
            while (std::fgets(line, sizeof line, f)) {
                std::string s(line);
                while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
                size_t i = 0;
                while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
                if (i >= s.size() || s[i] == ';' || s[i] == '#') continue;
                if (s[i] == '[') {
                    const size_t e = s.find(']', i);
                    if (e != std::string::npos) cur = s.substr(i + 1, e - i - 1);
                    continue;
                }
                if (!::_stricmp(cur.c_str(), app)) continue;
                const size_t eq = s.find('=', i);
                if (eq == std::string::npos) continue;
                std::string k = s.substr(i, eq - i);
                while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
                if (::_stricmp(k.c_str(), key) != 0) continue;
                std::string v = s.substr(eq + 1);
                while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
                if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
                result = v;
                break;
            }
            std::fclose(f);
        }
    }
    if (out && cap) {
        std::snprintf(out, cap, "%s", result.c_str());
    }
    return static_cast<DWORD>(result.size());
}
UINT GetPrivateProfileIntA(LPCSTR app, LPCSTR key, INT def, LPCSTR file) {
    char buf[64] = {};
    GetPrivateProfileStringA(app, key, "", buf, sizeof buf, file);
    if (!buf[0]) return static_cast<UINT>(def);
    return static_cast<UINT>(std::strtol(buf, nullptr, 10));
}
BOOL WritePrivateProfileStringA(LPCSTR, LPCSTR, LPCSTR, LPCSTR) { return FALSE; }

// ---- extra Win32 names the runtime calls ------------------------------------------------------------------------
NTSTATUS BCryptGenRandom(void*, uint8_t* buf, uint32_t len, uint32_t) {
    // getrandom(2) is available on every target (kernel 3.17+); fall back to /dev/urandom through std::random_device.
    size_t off = 0;
    while (off < len) {
        const ssize_t r = ::getrandom(buf + off, len - off, 0);
        if (r > 0) { off += static_cast<size_t>(r); continue; }
        if (r < 0 && errno == EINTR) continue;
        std::random_device rd;
        for (size_t i = off; i < len; ++i) buf[i] = static_cast<uint8_t>(rd());
        break;
    }
    return 0;
}
HANDLE AvSetMmThreadCharacteristicsW(LPCWSTR, PDWORD index) { if (index) *index = 0; return reinterpret_cast<HANDLE>(static_cast<uintptr_t>(1)); }
BOOL AvSetMmThreadPriority(HANDLE, int) { return TRUE; }
BOOL AvRevertMmThreadCharacteristics(HANDLE) { return TRUE; }
void CoUninitialize(void) {}
void CoTaskMemFree(void* p) { std::free(p); }
HRESULT CoInitializeEx(void*, DWORD) { return S_OK; }
HRESULT CoCreateInstance(const GUID*, void*, DWORD, const GUID*, void** out) { if (out) *out = nullptr; return E_NOINTERFACE; }
HRESULT CLSIDFromString(const wchar_t*, GUID* out) { if (out) std::memset(out, 0, sizeof *out); return E_INVALIDARG; }

// ---- GDI / icons: no-ops on Linux (the window icon/title are driven by the launcher and SDL) ---------------------
HDC GetDC(HWND) { return nullptr; }
int ReleaseDC(HWND, HDC) { return 0; }
HDC CreateCompatibleDC(HDC) { return nullptr; }
BOOL DeleteDC(HDC) { return TRUE; }
HBITMAP CreateDIBSection(HDC, const BITMAPINFO*, UINT, void** bits, HANDLE, DWORD) { if (bits) *bits = nullptr; return nullptr; }
HGDIOBJ SelectObject(HDC, HGDIOBJ) { return nullptr; }
BOOL DeleteObject(HGDIOBJ) { return TRUE; }
HGDIOBJ GetStockObject(int) { return nullptr; }
HFONT CreateFontW(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCWSTR) { return nullptr; }
COLORREF SetBkColor(HDC, COLORREF c) { return c; }
COLORREF SetTextColor(HDC, COLORREF c) { return c; }
int SetBkMode(HDC, int) { return 1; }
HICON LoadImageW(HINSTANCE, LPCWSTR, UINT, int, int, UINT) { return nullptr; }
HICON LoadIconW(HINSTANCE, LPCWSTR) { return nullptr; }
ULONG_PTR SetClassLongPtrW(HWND, int, LONG_PTR) { return 0; }
ULONG_PTR GetClassLongPtrW(HWND, int) { return 0; }
BOOL DestroyIcon(HICON) { return TRUE; }
BOOL DrawTextW(HDC, LPCWSTR, int, LPRECT, UINT) { return TRUE; }
int FillRect(HDC, const RECT*, HBRUSH) { return 1; }
BOOL EnumDisplayMonitors(HDC, const RECT*, void*, LPARAM) { return TRUE; }
BOOL GetMonitorInfoW(HMONITOR, void*) { return FALSE; }

}  // extern "C"
