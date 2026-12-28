// SPDX-License-Identifier: GPL-3.0-or-later
// Included from win32_compat.cpp: handles, files, directories, find, module loading, process creation.

extern "C" {

BOOL CloseHandle(HANDLE h) {
    if (!h || h == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-1)) || h == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-2))) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    HandleBox* box = nullptr;
    {
        std::lock_guard lk(g_handles_mu);
        auto it = g_handles.find(h);
        if (it == g_handles.end()) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
        box = it->second;
        g_handles.erase(it);
    }
    delete box;   // the Obj dies here when no wait or registry still holds it
    return TRUE;
}

BOOL DuplicateHandle(HANDLE, HANDLE src, HANDLE, PHANDLE out, DWORD, BOOL, DWORD options) {
    if (!out) return FALSE;
    if (src == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-2))) {
        auto t = self_thread();
        {
            std::lock_guard lk(g_threads_mu);
            g_threads[t->tid] = t;
        }
        *out = add_obj(t);
        return TRUE;
    }
    if (src == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-1))) {
        struct ProcessObj : Obj { ProcessObj() : Obj(Kind::Process) {} };
        *out = add_obj(std::make_shared<ProcessObj>());
        return TRUE;
    }
    std::shared_ptr<Obj> o;
    {
        std::lock_guard lk(g_handles_mu);
        auto it = g_handles.find(src);
        if (it != g_handles.end()) o = it->second->obj;
    }
    if (!o) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    *out = add_obj(o);
    if (options & DUPLICATE_CLOSE_SOURCE) CloseHandle(src);
    return TRUE;
}

// ---- files ------------------------------------------------------------------------------------------------------
namespace {
int open_flags(DWORD access, DWORD disposition) {
    const bool read = (access & (GENERIC_READ | GENERIC_ALL)) != 0;
    const bool write = (access & (GENERIC_WRITE | GENERIC_ALL)) != 0;
    int of = 0;
    switch (disposition) {
        case CREATE_NEW: of = O_CREAT | O_EXCL | (write ? O_RDWR : O_RDONLY); break;
        case CREATE_ALWAYS: of = O_CREAT | O_TRUNC | O_RDWR; break;
        case OPEN_EXISTING: of = read && write ? O_RDWR : (write ? O_WRONLY : O_RDONLY); break;
        case OPEN_ALWAYS: of = O_CREAT | (read && write ? O_RDWR : (write ? O_WRONLY : O_RDONLY)); break;
        case TRUNCATE_EXISTING: of = O_TRUNC | (read && write ? O_RDWR : O_WRONLY); break;
        default: of = O_RDONLY; break;
    }
    return of | O_CLOEXEC;
}
HANDLE create_file_impl(const std::string& raw, DWORD access, DWORD disposition, DWORD flags) {
    const std::string p = path_of(raw);
    int fd = ::open(p.c_str(), open_flags(access, disposition), 0666);
    if (fd < 0 && (flags & FILE_FLAG_BACKUP_SEMANTICS) && disposition == OPEN_EXISTING) {
        fd = ::open(p.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    }
    if (fd < 0) { set_error_from_errno(); return INVALID_HANDLE_VALUE; }
    if (disposition == OPEN_ALWAYS) t_last_error = 0;
    return add_obj(std::make_shared<FileObj>(fd));
}
DWORD file_attr_from_stat(const struct stat& st) {
    DWORD a = 0;
    if (S_ISDIR(st.st_mode)) a |= FILE_ATTRIBUTE_DIRECTORY;
    else a |= FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_NORMAL;
    if (!(st.st_mode & S_IWUSR)) a |= FILE_ATTRIBUTE_READONLY;
    if (S_ISLNK(st.st_mode)) a |= FILE_ATTRIBUTE_REPARSE_POINT;
    return a;
}
FILETIME ft_from_timespec(const struct timespec& ts) {
    const uint64_t v = static_cast<uint64_t>(ts.tv_sec) * 10000000ull + 116444736000000000ull + static_cast<uint64_t>(ts.tv_nsec) / 100;
    FILETIME f;
    f.dwLowDateTime = static_cast<DWORD>(v & 0xFFFFFFFFu);
    f.dwHighDateTime = static_cast<DWORD>(v >> 32);
    return f;
}
struct timespec timespec_from_ft(const FILETIME& f) {
    const uint64_t v = (static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
    const int64_t unix100ns = static_cast<int64_t>(v) - 116444736000000000ll;
    struct timespec ts{};
    ts.tv_sec = static_cast<time_t>(unix100ns / 10000000ll);
    ts.tv_nsec = static_cast<long>((unix100ns % 10000000ll) * 100);
    if (ts.tv_nsec < 0) { ts.tv_nsec += 1000000000L; --ts.tv_sec; }
    return ts;
}
}  // namespace

HANDLE CreateFileW(LPCWSTR path, DWORD access, DWORD, LPSECURITY_ATTRIBUTES, DWORD disposition, DWORD flags, HANDLE) {
    if (!path) { SetLastError(ERROR_INVALID_PARAMETER); return INVALID_HANDLE_VALUE; }
    return create_file_impl(narrow(path), access, disposition, flags);
}
HANDLE CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags, HANDLE t) {
    if (!path) { SetLastError(ERROR_INVALID_PARAMETER); return INVALID_HANDLE_VALUE; }
    return CreateFileW(widen(path).c_str(), access, share, sa, disposition, flags, t);
}

BOOL ReadFile(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPOVERLAPPED ov) {
    int fd = -1;
    if (h == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-10))) fd = 0;
    else if (auto f = lookup<FileObj>(h, Kind::File)) fd = f->fd;
    else { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    ssize_t r;
    // OVERLAPPED carries the file offset for positioned reads (the RomFS image reads one handle from several threads);
    // without it the read continues at the descriptor's current position.
    if (ov && fd >= 0) {
        const off_t ofs = static_cast<off_t>((static_cast<uint64_t>(ov->OffsetHigh) << 32) | ov->Offset);
        do { r = ::pread(fd, buf, n, ofs); } while (r < 0 && errno == EINTR);
    } else {
        do { r = ::read(fd, buf, n); } while (r < 0 && errno == EINTR);
    }
    if (r < 0) { set_error_from_errno(); return FALSE; }
    if (got) *got = static_cast<DWORD>(r);
    return TRUE;
}

BOOL WriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD wrote, LPOVERLAPPED ov) {
    int fd = -1;
    if (h == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-11))) fd = 1;
    else if (h == reinterpret_cast<HANDLE>(static_cast<intptr_t>(-12))) fd = 2;
    else if (auto f = lookup<FileObj>(h, Kind::File)) fd = f->fd;
    else { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    size_t done = 0;
    const off_t base = ov && fd >= 0 ? static_cast<off_t>((static_cast<uint64_t>(ov->OffsetHigh) << 32) | ov->Offset) : 0;
    while (done < n) {
        ssize_t r;
        if (ov && fd >= 0) r = ::pwrite(fd, static_cast<const char*>(buf) + done, n - done, base + static_cast<off_t>(done));
        else r = ::write(fd, static_cast<const char*>(buf) + done, n - done);
        if (r < 0) { if (errno == EINTR) continue; set_error_from_errno(); return FALSE; }
        if (r == 0) break;
        done += static_cast<size_t>(r);
    }
    if (wrote) *wrote = static_cast<DWORD>(done);
    return TRUE;
}

BOOL FlushFileBuffers(HANDLE h) {
    auto f = lookup<FileObj>(h, Kind::File);
    if (!f) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    return ::fsync(f->fd) == 0 ? TRUE : FALSE;
}

BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER dist, PLARGE_INTEGER newpos, DWORD method) {
    auto f = lookup<FileObj>(h, Kind::File);
    if (!f) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    const int whence = method == FILE_BEGIN ? SEEK_SET : (method == FILE_CURRENT ? SEEK_CUR : SEEK_END);
    off_t r = ::lseek(f->fd, static_cast<off_t>(dist.QuadPart), whence);
    if (r == static_cast<off_t>(-1)) { set_error_from_errno(); return FALSE; }
    if (newpos) newpos->QuadPart = static_cast<LONGLONG>(r);
    return TRUE;
}

DWORD SetFilePointer(HANDLE h, LONG dist, PLONG high, DWORD method) {
    LARGE_INTEGER d{};
    d.QuadPart = (high ? (static_cast<int64_t>(*high) << 32) : 0) | static_cast<uint32_t>(dist);
    LARGE_INTEGER np{};
    if (!SetFilePointerEx(h, d, &np, method)) return INVALID_SET_FILE_POINTER;
    if (high) *high = static_cast<LONG>(np.QuadPart >> 32);
    return static_cast<DWORD>(np.QuadPart & 0xFFFFFFFFu);
}

BOOL GetFileSizeEx(HANDLE h, PLARGE_INTEGER size) {
    auto f = lookup<FileObj>(h, Kind::File);
    if (!f || !size) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    struct stat st{};
    if (::fstat(f->fd, &st) != 0) { set_error_from_errno(); return FALSE; }
    size->QuadPart = static_cast<LONGLONG>(st.st_size);
    return TRUE;
}
DWORD GetFileSize(HANDLE h, LPDWORD high) {
    LARGE_INTEGER s{};
    if (!GetFileSizeEx(h, &s)) return INVALID_FILE_SIZE;
    if (high) *high = static_cast<DWORD>(s.QuadPart >> 32);
    return static_cast<DWORD>(s.QuadPart & 0xFFFFFFFFu);
}
BOOL SetEndOfFile(HANDLE h) {
    auto f = lookup<FileObj>(h, Kind::File);
    if (!f) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    const off_t pos = ::lseek(f->fd, 0, SEEK_CUR);
    if (::ftruncate(f->fd, pos) != 0) { set_error_from_errno(); return FALSE; }
    return TRUE;
}
BOOL GetFileTime(HANDLE h, LPFILETIME creation, LPFILETIME access, LPFILETIME write) {
    auto f = lookup<FileObj>(h, Kind::File);
    if (!f) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    struct stat st{};
    if (::fstat(f->fd, &st) != 0) { set_error_from_errno(); return FALSE; }
    if (creation) *creation = ft_from_timespec(st.st_mtim);
    if (access) *access = ft_from_timespec(st.st_atim);
    if (write) *write = ft_from_timespec(st.st_mtim);
    return TRUE;
}
BOOL SetFileTime(HANDLE h, const FILETIME* creation, const FILETIME* access, const FILETIME* write) {
    auto f = lookup<FileObj>(h, Kind::File);
    if (!f) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    struct timespec ts[2]{};
    if (access) ts[0] = timespec_from_ft(*access);
    if (write) ts[1] = timespec_from_ft(*write);
    if (write) { if (::futimens(f->fd, ts) != 0) { set_error_from_errno(); return FALSE; } }
    (void)creation;
    return TRUE;
}
BOOL GetFileInformationByHandle(HANDLE h, LPBY_HANDLE_FILE_INFORMATION info) {
    auto f = lookup<FileObj>(h, Kind::File);
    if (!f || !info) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    struct stat st{};
    if (::fstat(f->fd, &st) != 0) { set_error_from_errno(); return FALSE; }
    std::memset(info, 0, sizeof *info);
    info->dwFileAttributes = file_attr_from_stat(st);
    info->ftCreationTime = ft_from_timespec(st.st_mtim);
    info->ftLastAccessTime = ft_from_timespec(st.st_atim);
    info->ftLastWriteTime = ft_from_timespec(st.st_mtim);
    info->nFileSizeHigh = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) >> 32);
    info->nFileSizeLow = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) & 0xFFFFFFFFu);
    info->nNumberOfLinks = static_cast<DWORD>(st.st_nlink);
    info->nFileIndexHigh = static_cast<DWORD>(static_cast<uint64_t>(st.st_ino) >> 32);
    info->nFileIndexLow = static_cast<DWORD>(st.st_ino & 0xFFFFFFFFu);
    return TRUE;
}

BOOL DeleteFileW(LPCWSTR path) {
    if (!path) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    if (::unlink(path_of(narrow(path)).c_str()) != 0) { set_error_from_errno(); return FALSE; }
    return TRUE;
}
BOOL DeleteFileA(LPCSTR path) { return path ? DeleteFileW(widen(path).c_str()) : FALSE; }
BOOL MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD) {
    if (!from || !to) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    if (::rename(path_of(narrow(from)).c_str(), path_of(narrow(to)).c_str()) != 0) { set_error_from_errno(); return FALSE; }
    return TRUE;
}
BOOL MoveFileExA(LPCSTR from, LPCSTR to, DWORD f) { return from && to ? MoveFileExW(widen(from).c_str(), widen(to).c_str(), f) : FALSE; }
BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL fail_if_exists) {
    if (!from || !to) return FALSE;
    auto src = lookup<FileObj>(CreateFileW(from, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr), Kind::File);
    if (!src) return FALSE;
    HANDLE dsth = create_file_impl(narrow(to), GENERIC_WRITE, fail_if_exists ? CREATE_NEW : CREATE_ALWAYS, 0);
    auto dst = lookup<FileObj>(dsth, Kind::File);
    if (!dst) return FALSE;
    char buf[65536];
    for (;;) {
        const ssize_t r = ::read(src->fd, buf, sizeof buf);
        if (r < 0) { set_error_from_errno(); return FALSE; }
        if (r == 0) break;
        size_t off = 0;
        while (off < static_cast<size_t>(r)) {
            const ssize_t w = ::write(dst->fd, buf + off, static_cast<size_t>(r) - off);
            if (w <= 0) { set_error_from_errno(); return FALSE; }
            off += static_cast<size_t>(w);
        }
    }
    return TRUE;
}
BOOL CopyFileA(LPCSTR from, LPCSTR to, BOOL fail_if_exists) {
    return from && to ? CopyFileW(widen(from).c_str(), widen(to).c_str(), fail_if_exists) : FALSE;
}
BOOL CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES) {
    if (!path) return FALSE;
    if (::mkdir(path_of(narrow(path)).c_str(), 0777) != 0) { set_error_from_errno(); return FALSE; }
    return TRUE;
}
BOOL CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES sa) { return path ? CreateDirectoryW(widen(path).c_str(), sa) : FALSE; }
BOOL RemoveDirectoryW(LPCWSTR path) {
    if (!path) return FALSE;
    if (::rmdir(path_of(narrow(path)).c_str()) != 0) { set_error_from_errno(); return FALSE; }
    return TRUE;
}
DWORD GetFileAttributesW(LPCWSTR path) {
    if (!path) { SetLastError(ERROR_INVALID_PARAMETER); return INVALID_FILE_ATTRIBUTES; }
    struct stat st{};
    if (::stat(path_of(narrow(path)).c_str(), &st) != 0) { set_error_from_errno(); return INVALID_FILE_ATTRIBUTES; }
    return file_attr_from_stat(st);
}
DWORD GetFileAttributesA(LPCSTR path) { return path ? GetFileAttributesW(widen(path).c_str()) : INVALID_FILE_ATTRIBUTES; }
BOOL GetFileAttributesExW(LPCWSTR path, int, LPVOID info) {
    if (!path || !info) return FALSE;
    struct stat st{};
    if (::stat(path_of(narrow(path)).c_str(), &st) != 0) { set_error_from_errno(); return FALSE; }
    auto* d = static_cast<WIN32_FILE_ATTRIBUTE_DATA*>(info);
    d->dwFileAttributes = file_attr_from_stat(st);
    d->ftCreationTime = ft_from_timespec(st.st_mtim);
    d->ftLastAccessTime = ft_from_timespec(st.st_atim);
    d->ftLastWriteTime = ft_from_timespec(st.st_mtim);
    d->nFileSizeHigh = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) >> 32);
    d->nFileSizeLow = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) & 0xFFFFFFFFu);
    return TRUE;
}
BOOL SetFileAttributesW(LPCWSTR, DWORD) { return TRUE; }

namespace {
struct FindState {
    std::vector<WIN32_FIND_DATAW> entries;
    size_t index = 0;
};
HANDLE find_impl(const std::wstring& spec) {
    const std::string full = path_of(narrow(spec));
    std::string dir = ".", pattern = full;
    const size_t slash = full.find_last_of('/');
    if (slash != std::string::npos) { dir = full.substr(0, slash); if (dir.empty()) dir = "/"; pattern = full.substr(slash + 1); }
    DIR* d = ::opendir(dir.c_str());
    if (!d) { set_error_from_errno(); return INVALID_HANDLE_VALUE; }
    auto fo = std::make_shared<FindObj>();
    std::vector<std::string> names;
    while (const struct dirent* e = ::readdir(d)) names.push_back(e->d_name);
    ::closedir(d);
    std::sort(names.begin(), names.end());
    for (const auto& n : names) {
        if (::fnmatch(pattern.c_str(), n.c_str(), 0) != 0) continue;
        const std::string p = dir + "/" + n;
        struct stat st{};
        if (::stat(p.c_str(), &st) != 0) continue;
        WIN32_FIND_DATAW w{};
        w.dwFileAttributes = file_attr_from_stat(st);
        w.ftCreationTime = w.ftLastWriteTime = ft_from_timespec(st.st_mtim);
        w.ftLastAccessTime = ft_from_timespec(st.st_atim);
        w.nFileSizeHigh = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) >> 32);
        w.nFileSizeLow = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) & 0xFFFFFFFFu);
        const std::wstring wn = widen(n);
        std::wcsncpy(w.cFileName, wn.c_str(), MAX_PATH - 1);
        fo->entries.push_back(w);
    }
    if (fo->entries.empty()) { SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_HANDLE_VALUE; }
    fo->index = 0;
    return add_obj(fo);
}
}  // namespace

HANDLE FindFirstFileW(LPCWSTR spec, LPWIN32_FIND_DATAW data) {
    if (!spec || !data) { SetLastError(ERROR_INVALID_PARAMETER); return INVALID_HANDLE_VALUE; }
    HANDLE h = find_impl(spec);
    if (h == INVALID_HANDLE_VALUE) return h;
    auto fo = lookup<FindObj>(h, Kind::Find);
    *data = fo->entries[0];
    fo->index = 1;
    return h;
}
HANDLE FindFirstFileA(LPCSTR spec, LPWIN32_FIND_DATAA data) {
    if (!spec || !data) return INVALID_HANDLE_VALUE;
    WIN32_FIND_DATAW w{};
    HANDLE h = FindFirstFileW(widen(spec).c_str(), &w);
    if (h == INVALID_HANDLE_VALUE) return h;
    std::memset(data, 0, sizeof *data);
    data->dwFileAttributes = w.dwFileAttributes;
    data->ftCreationTime = w.ftCreationTime;
    data->ftLastAccessTime = w.ftLastAccessTime;
    data->ftLastWriteTime = w.ftLastWriteTime;
    data->nFileSizeHigh = w.nFileSizeHigh;
    data->nFileSizeLow = w.nFileSizeLow;
    std::snprintf(data->cFileName, MAX_PATH, "%s", narrow(w.cFileName).c_str());
    return h;
}
BOOL FindNextFileW(HANDLE h, LPWIN32_FIND_DATAW data) {
    auto fo = lookup<FindObj>(h, Kind::Find);
    if (!fo) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (fo->index >= fo->entries.size()) { SetLastError(ERROR_NO_MORE_FILES); return FALSE; }
    *data = fo->entries[fo->index++];
    return TRUE;
}
BOOL FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA data) {
    WIN32_FIND_DATAW w{};
    if (!FindNextFileW(h, &w)) return FALSE;
    std::memset(data, 0, sizeof *data);
    data->dwFileAttributes = w.dwFileAttributes;
    data->ftCreationTime = w.ftCreationTime;
    data->ftLastAccessTime = w.ftLastAccessTime;
    data->ftLastWriteTime = w.ftLastWriteTime;
    data->nFileSizeHigh = w.nFileSizeHigh;
    data->nFileSizeLow = w.nFileSizeLow;
    std::snprintf(data->cFileName, MAX_PATH, "%s", narrow(w.cFileName).c_str());
    return TRUE;
}
BOOL FindClose(HANDLE h) { return CloseHandle(h); }

DWORD GetFinalPathNameByHandleW(HANDLE h, LPWSTR buf, DWORD cap, DWORD) {
    auto f = lookup<FileObj>(h, Kind::File);
    if (!f) { SetLastError(ERROR_INVALID_HANDLE); return 0; }
    char link[64], target[PATH_MAX];
    std::snprintf(link, sizeof link, "/proc/self/fd/%d", f->fd);
    const ssize_t n = ::readlink(link, target, sizeof target - 1);
    if (n < 0) { set_error_from_errno(); return 0; }
    target[n] = 0;
    const std::wstring w = widen(target);
    if (buf && cap > w.size()) { std::wcsncpy(buf, w.c_str(), cap - 1); buf[cap - 1] = 0; }
    return static_cast<DWORD>(w.size() + (buf && cap > w.size() ? 0 : 1));
}

DWORD GetFullPathNameW(LPCWSTR path, DWORD cap, LPWSTR buf, LPWSTR* part) {
    if (!path) { SetLastError(ERROR_INVALID_PARAMETER); return 0; }
    const std::string p = path_of(narrow(path));
    std::string out;
    if (p.empty()) out = "/";
    else if (p[0] == '/') out = p;
    else {
        char cwd[PATH_MAX];
        if (!::getcwd(cwd, sizeof cwd)) cwd[0] = 0;
        out = std::string(cwd) + "/" + p;
    }
    const std::wstring w = widen(out);
    if (buf && cap > w.size()) { std::wcsncpy(buf, w.c_str(), cap - 1); buf[cap - 1] = 0; }
    if (part) {
        const size_t s = w.find_last_of(L"/\\");
        *part = buf ? (s == std::wstring::npos ? buf : buf + s + 1) : nullptr;
    }
    return static_cast<DWORD>(w.size() + (buf && cap > w.size() ? 0 : 1));
}
DWORD GetFullPathNameA(LPCSTR path, DWORD cap, LPSTR buf, LPSTR* part) {
    if (!path) return 0;
    const std::wstring w = widen(path);
    std::vector<wchar_t> tmp(cap ? cap : 1);
    DWORD n = GetFullPathNameW(w.c_str(), cap, reinterpret_cast<LPWSTR>(tmp.data()), nullptr);
    if (buf && cap) std::snprintf(buf, cap, "%s", narrow(tmp.data()).c_str());
    if (part) *part = nullptr;
    return n;
}
DWORD GetCurrentDirectoryW(DWORD cap, LPWSTR buf) {
    char cwd[PATH_MAX];
    if (!::getcwd(cwd, sizeof cwd)) { set_error_from_errno(); return 0; }
    const std::wstring w = widen(cwd);
    if (buf && cap > w.size()) { std::wcsncpy(buf, w.c_str(), cap - 1); buf[cap - 1] = 0; }
    return static_cast<DWORD>(w.size() + (buf && cap > w.size() ? 0 : 1));
}
DWORD GetCurrentDirectoryA(DWORD cap, LPSTR buf) {
    char cwd[PATH_MAX];
    if (!::getcwd(cwd, sizeof cwd)) return 0;
    const size_t n = std::strlen(cwd);
    if (buf && cap > n) { std::memcpy(buf, cwd, n + 1); return static_cast<DWORD>(n); }
    return static_cast<DWORD>(n + 1);
}
BOOL SetCurrentDirectoryW(LPCWSTR path) {
    if (!path) return FALSE;
    if (::chdir(path_of(narrow(path)).c_str()) != 0) { set_error_from_errno(); return FALSE; }
    return TRUE;
}
BOOL SetCurrentDirectoryA(LPCSTR path) { return path ? SetCurrentDirectoryW(widen(path).c_str()) : FALSE; }
DWORD GetTempPathW(DWORD cap, LPWSTR buf) {
    const char* t = std::getenv("TMPDIR");
    if (!t || !*t) t = "/tmp";
    std::wstring w = widen(t);
    if (w.empty() || w.back() != L'/') w += L'/';
    const size_t n = w.size();
    if (buf && cap > n) { std::wcsncpy(buf, w.c_str(), n); buf[n] = 0; return static_cast<DWORD>(n); }
    return static_cast<DWORD>(n + 1);
}
DWORD GetTempPathA(DWORD cap, LPSTR buf) {
    const char* t = std::getenv("TMPDIR");
    if (!t || !*t) t = "/tmp";
    std::string s(t);
    if (s.empty() || s.back() != '/') s += '/';
    const size_t n = s.size();
    if (buf && cap > n) { std::memcpy(buf, s.c_str(), n + 1); return static_cast<DWORD>(n); }
    return static_cast<DWORD>(n + 1);
}

// ---- modules / process creation ---------------------------------------------------------------------------------
namespace {
std::mutex g_mod_mu;
std::unordered_map<HMODULE, std::string> g_modules;
HMODULE exe_base_handle() {
    static const HMODULE h = [] {
        HMODULE out = nullptr;
        ::dl_iterate_phdr([](struct dl_phdr_info* info, size_t, void* data) -> int {
            if (!info->dlpi_name || info->dlpi_name[0] == 0) {
                *static_cast<HMODULE*>(data) = reinterpret_cast<HMODULE>(info->dlpi_addr);
                return 1;
            }
            return 0;
        }, &out);
        return out ? out : reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x400000));
    }();
    return h;
}
std::string exe_path() {
    char buf[PATH_MAX];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n < 0) return "xc3_boot";
    buf[n] = 0;
    return buf;
}
}  // namespace

HMODULE GetModuleHandleW(LPCWSTR name) {
    if (!name) return exe_base_handle();
    const std::string n = narrow(name);
    std::string low = n;
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (low.size() >= 4 && low.compare(low.size() - 4, 4, ".dll") == 0) return nullptr;
    std::lock_guard lk(g_mod_mu);
    for (const auto& [h, p] : g_modules) if (p == n) return h;
    return nullptr;
}
HMODULE GetModuleHandleA(LPCSTR name) { return name ? GetModuleHandleW(widen(name).c_str()) : exe_base_handle(); }
HMODULE GetModuleHandleExW(DWORD flags, LPCWSTR name, HMODULE* out) {
    if (!out) return nullptr;
    if (flags & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS) {
        Dl_info di{};
        if (!::dladdr(name, &di) || !di.dli_fbase) { SetLastError(ERROR_MOD_NOT_FOUND); return nullptr; }
        *out = di.dli_fbase;
        return *out;
    }
    *out = GetModuleHandleW(name);
    if (!*out) { SetLastError(ERROR_MOD_NOT_FOUND); return nullptr; }
    return *out;
}
HMODULE GetModuleHandleExA(DWORD f, LPCSTR name, HMODULE* out) {
    if (f & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS) return GetModuleHandleExW(f, reinterpret_cast<LPCWSTR>(name), out);
    return name ? GetModuleHandleExW(f, widen(name).c_str(), out) : GetModuleHandleExW(f, nullptr, out);
}
static std::string module_path_of(HMODULE mod) {
    if (!mod || mod == exe_base_handle()) return exe_path();
    {
        std::lock_guard lk(g_mod_mu);
        auto it = g_modules.find(mod);
        if (it != g_modules.end()) return it->second;
    }
    Dl_info di{};
    if (::dladdr(mod, &di) && di.dli_fname) return di.dli_fname;
    return exe_path();
}
DWORD GetModuleFileNameW(HMODULE mod, LPWSTR buf, DWORD cap) {
    std::string path = module_path_of(mod);
    const std::wstring w = widen(path);
    if (buf && cap) { std::wcsncpy(buf, w.c_str(), cap - 1); buf[cap - 1] = 0; }
    return static_cast<DWORD>(w.size());
}
DWORD GetModuleFileNameA(HMODULE mod, LPSTR buf, DWORD cap) {
    std::string path = module_path_of(mod);
    if (buf && cap) { std::snprintf(buf, cap, "%s", path.c_str()); }
    return static_cast<DWORD>(path.size());
}
HMODULE LoadLibraryExW(LPCWSTR name, HANDLE, DWORD) {
    if (!name) return nullptr;
    const std::string n = narrow(name);
    std::string low = n;
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (low.size() >= 4 && low.compare(low.size() - 4, 4, ".dll") == 0) {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return nullptr;   // Windows-only libraries: callers take their fallback path
    }
    void* h = ::dlopen(n.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) { SetLastError(ERROR_MOD_NOT_FOUND); return nullptr; }
    {
        std::lock_guard lk(g_mod_mu);
        g_modules[h] = n;
    }
    return h;
}
HMODULE LoadLibraryW(LPCWSTR name) { return LoadLibraryExW(name, nullptr, 0); }
HMODULE LoadLibraryA(LPCSTR name) { return name ? LoadLibraryExW(widen(name).c_str(), nullptr, 0) : nullptr; }
HMODULE LoadLibraryExA(LPCSTR name, HANDLE file, DWORD flags) { return name ? LoadLibraryExW(widen(name).c_str(), file, flags) : nullptr; }
BOOL FreeLibrary(HMODULE mod) {
    if (!mod || mod == exe_base_handle()) return TRUE;
    bool ok = false;
    {
        std::lock_guard lk(g_mod_mu);
        ok = g_modules.erase(mod) != 0;
    }
    if (ok) return ::dlclose(mod) == 0 ? TRUE : FALSE;
    return FALSE;
}
FARPROC GetProcAddress(HMODULE mod, LPCSTR name) {
    if (!name) return nullptr;
    void* p = mod && mod != exe_base_handle() ? ::dlsym(mod, name) : ::dlsym(RTLD_DEFAULT, name);
    if (!p && name[0] == '_' && name[1] == '_') p = ::dlsym(RTLD_DEFAULT, name + 1);
    return reinterpret_cast<FARPROC>(p);
}

LPSTR GetCommandLineA(void) {
    static std::string cmd;
    static std::once_flag once;
    std::call_once(once, [] {
        FILE* f = std::fopen("/proc/self/cmdline", "rb");
        std::string line;
        if (f) {
            int c;
            bool first = true;
            while ((c = std::fgetc(f)) != EOF) {
                if (c == 0) {
                    if (!first) line.push_back(' ');
                    first = false;
                    continue;
                }
                line.push_back(static_cast<char>(c));
            }
            std::fclose(f);
        }
        cmd = "\"" + line + "\"";
    });
    return cmd.data();
}
LPWSTR GetCommandLineW(void) {
    static std::wstring cmd;
    static std::once_flag once;
    std::call_once(once, [] { cmd = widen(GetCommandLineA()); });
    return cmd.data();
}

DWORD GetEnvironmentVariableA(LPCSTR name, LPSTR buf, DWORD cap) {
    if (!name) return 0;
    const char* v = std::getenv(name);
    if (!v) { SetLastError(ERROR_ENVVAR_NOT_FOUND); return 0; }
    const size_t n = std::strlen(v);
    if (buf && cap > n) { std::memcpy(buf, v, n + 1); return static_cast<DWORD>(n); }
    return static_cast<DWORD>(n + 1);
}
DWORD GetEnvironmentVariableW(LPCWSTR name, LPWSTR buf, DWORD cap) {
    if (!name) return 0;
    const char* v = std::getenv(narrow(name).c_str());
    if (!v) { SetLastError(ERROR_ENVVAR_NOT_FOUND); return 0; }
    const std::wstring w = widen(v);
    if (buf && cap > w.size()) { std::wcsncpy(buf, w.c_str(), cap - 1); buf[cap - 1] = 0; return static_cast<DWORD>(w.size()); }
    return static_cast<DWORD>(w.size() + 1);
}
BOOL SetEnvironmentVariableA(LPCSTR name, LPCSTR val) {
    if (!name) return FALSE;
    return val ? (::setenv(name, val, 1) == 0 ? TRUE : FALSE) : (::unsetenv(name) == 0 ? TRUE : FALSE);
}
BOOL SetEnvironmentVariableW(LPCWSTR name, LPCWSTR val) {
    if (!name) return FALSE;
    return SetEnvironmentVariableA(narrow(name).c_str(), val ? narrow(val).c_str() : nullptr);
}
DWORD ExpandEnvironmentStringsW(LPCWSTR src, LPWSTR dst, DWORD cap) {
    if (!src) return 0;
    const std::wstring in = src;
    std::wstring out;
    for (size_t i = 0; i < in.size();) {
        if (in[i] == L'%') {
            const size_t j = in.find(L'%', i + 1);
            if (j != std::wstring::npos) {
                const std::string name = narrow(in.substr(i + 1, j - i - 1));
                const char* v = std::getenv(name.c_str());
                if (v) out += widen(v); else out.append(in, i, j - i + 1);
                i = j + 1;
                continue;
            }
        }
        out.push_back(in[i++]);
    }
    if (dst && cap > out.size()) { std::wcsncpy(dst, out.c_str(), cap - 1); dst[cap - 1] = 0; }
    return static_cast<DWORD>(out.size() + (dst && cap > out.size() ? 0 : 1));
}
DWORD ExpandEnvironmentStringsA(LPCSTR src, LPSTR dst, DWORD cap) {
    if (!src) return 0;
    const std::wstring in = widen(src);
    std::vector<wchar_t> tmp(cap ? cap : 2048, 0);
    const DWORD n = ExpandEnvironmentStringsW(in.c_str(), tmp.data(), static_cast<DWORD>(tmp.size()));
    const std::string s = narrow(tmp.data());
    if (dst && cap > s.size()) std::memcpy(dst, s.c_str(), s.size() + 1);
    return dst ? n : static_cast<DWORD>(s.size() + 1);
}

BOOL CreateProcessW(LPCWSTR app, LPWSTR cmdline, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD,
                    LPVOID, LPCWSTR cwd, LPSTARTUPINFOW, LPPROCESS_INFORMATION pi) {
    if (!pi) return FALSE;
    std::memset(pi, 0, sizeof *pi);
    // Split the command line (Windows quoting) into argv.
    const std::string cmd = cmdline ? narrow(cmdline) : (app ? narrow(app) : "");
    std::vector<std::string> argv;
    std::string cur;
    bool in_quote = false, has = false;
    for (size_t i = 0; i < cmd.size(); ++i) {
        const char c = cmd[i];
        if (c == '"') { in_quote = !in_quote; has = true; continue; }
        if (!in_quote && (c == ' ' || c == '\t')) {
            if (has) { argv.push_back(cur); cur.clear(); has = false; }
            continue;
        }
        cur.push_back(c);
        has = true;
    }
    if (has) argv.push_back(cur);
    if (argv.empty()) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    if (app) {
        std::string a = path_of(narrow(app));
        if (a != argv[0]) argv.insert(argv.begin(), a);
    }
    const pid_t pid = ::fork();
    if (pid < 0) { set_error_from_errno(); return FALSE; }
    if (pid == 0) {
        if (cwd) { if (::chdir(path_of(narrow(cwd)).c_str()) != 0) ::_exit(127); }
        std::vector<char*> av;
        for (auto& s : argv) av.push_back(s.data());
        av.push_back(nullptr);
        ::execvp(av[0], av.data());
        ::_exit(127);
    }
    pi->dwProcessId = static_cast<DWORD>(pid);
    pi->hProcess = add_obj(make_process(pid));
    pi->hThread = nullptr;
    return TRUE;
}
BOOL CreateProcessA(LPCSTR app, LPSTR cmdline, LPSECURITY_ATTRIBUTES psa, LPSECURITY_ATTRIBUTES tsa, BOOL inherit,
                    DWORD flags, LPVOID env, LPCSTR cwd, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi) {
    std::wstring wc = cmdline ? widen(cmdline) : L"";
    return CreateProcessW(app ? widen(app).c_str() : nullptr, wc.empty() ? nullptr : wc.data(), psa, tsa, inherit, flags, env,
                          cwd ? widen(cwd).c_str() : nullptr, si, pi);
}
DWORD WaitForInputIdle(HANDLE, DWORD) { return 0; }
void GetStartupInfoW(LPSTARTUPINFOW si) { if (si) { std::memset(si, 0, sizeof *si); si->cb = sizeof *si; } }

}  // extern "C"
