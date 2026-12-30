// files and folders: CreateFile and its handles, attributes, searches, moves, folders, and the named mappings
//
// every path goes through paths::native: \ as /, found whatever its case
#include "handles.h"
#include "kept.h"
#include "paths.h"
#include "text.h"

#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <limits.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include <windows.h>

using namespace kero;

namespace {

// from 1601, windows' epoch, to 1970 in 100 ns steps
constexpr uint64_t kEpochDiff = 11644473600ull * 10000000ull;
constexpr DWORD kDirNotEmpty = 145;  // ERROR_DIR_NOT_EMPTY

struct File : handles::Object {
    static constexpr handles::Kind kKind = handles::Kind::File;
    explicit File(int f) : Object(kKind), fd(f) {}
    ~File() override { close(fd); }

    const int fd;
};

struct Find : handles::Object {
    static constexpr handles::Kind kKind = handles::Kind::Find;
    Find(DIR* d, std::string f, std::string m) : Object(kKind), dir(d), folder(std::move(f)), mask(std::move(m)) {}
    ~Find() override { closedir(dir); }

    DIR* const dir;
    const std::string folder, mask;
};

struct Mapping : handles::Object {
    static constexpr handles::Kind kKind = handles::Kind::Mapping;
    Mapping(void* a, size_t n) : Object(kKind), at(a), size(n) {}

    void* const at;  // kept: a view of it stays after the handle closes, as on windows
    const size_t size;
};

/** the windows error of an errno */
DWORD errorOf(int e) {
    switch (e) {
        case ENOENT: return ERROR_FILE_NOT_FOUND;
        case ENOTDIR: return ERROR_PATH_NOT_FOUND;
        case EACCES:
        case EPERM:
        case EROFS:
        case EISDIR: return ERROR_ACCESS_DENIED;
        case EEXIST: return ERROR_ALREADY_EXISTS;
        case ENOTEMPTY: return kDirNotEmpty;
        case ENOMEM: return ERROR_NOT_ENOUGH_MEMORY;
        case EBADF: return ERROR_INVALID_HANDLE;
        default: return ERROR_INVALID_PARAMETER;
    }
}

BOOL failed() {
    SetLastError(errorOf(errno));
    return FALSE;
}

FILETIME fileTime(const timespec& t) {
    const uint64_t s = kEpochDiff + static_cast<uint64_t>(t.tv_sec) * 10000000ull + static_cast<uint64_t>(t.tv_nsec) / 100;
    return {static_cast<DWORD>(s), static_cast<DWORD>(s >> 32)};
}

/** windows' attributes of a file: a link is a reparse point, a file nobody may write read-only */
DWORD attributesOf(const struct stat& st, bool link) {
    DWORD a = 0;
    if (S_ISDIR(st.st_mode)) a |= FILE_ATTRIBUTE_DIRECTORY;
    if (!(st.st_mode & S_IWUSR)) a |= FILE_ATTRIBUTE_READONLY;
    if (link) a |= FILE_ATTRIBUTE_REPARSE_POINT;
    return a ? a : FILE_ATTRIBUTE_NORMAL;
}

/** the attributes, times and size of a path: windows looks at a link's target, and says it's a link */
bool describe(const std::string& path, DWORD* attributes, FILETIME* created, FILETIME* accessed, FILETIME* written,
              uint64_t* size) {
    struct stat st, ls;
    if (lstat(path.c_str(), &ls) != 0) return false;
    const bool link = S_ISLNK(ls.st_mode);
    if (link && stat(path.c_str(), &st) != 0) st = ls;
    else if (!link) st = ls;
    *attributes = attributesOf(st, link);
    *created = fileTime(st.st_ctim);
    *accessed = fileTime(st.st_atim);
    *written = fileTime(st.st_mtim);
    *size = S_ISDIR(st.st_mode) ? 0 : static_cast<uint64_t>(st.st_size);
    return true;
}

/** the next entry of a search that fits its mask, into OUT */
bool next(Find* f, LPWIN32_FIND_DATAW out) {
    while (const dirent* e = readdir(f->dir)) {
        if (fnmatch(f->mask.c_str(), e->d_name, FNM_CASEFOLD) != 0) continue;
        std::memset(out, 0, sizeof *out);
        uint64_t size = 0;
        if (!describe(f->folder + "/" + e->d_name, &out->dwFileAttributes, &out->ftCreationTime, &out->ftLastAccessTime,
                      &out->ftLastWriteTime, &size))
            continue;
        out->nFileSizeHigh = static_cast<DWORD>(size >> 32);
        out->nFileSizeLow = static_cast<DWORD>(size);
        wcsncpy(out->cFileName, text::wide(e->d_name).c_str(), MAX_PATH - 1);
        return true;
    }
    return false;
}

/** the mapping's name, without windows' Local\ or Global\ */
std::string mappingName(LPCWSTR name) {
    std::string n = text::utf8(name);
    for (const char* prefix : {"Local\\", "Global\\"})
        if (n.rfind(prefix, 0) == 0) n.erase(0, std::strlen(prefix));
    return n;
}

BOOL move(LPCWSTR from, LPCWSTR to, bool replace, bool copy) {
    const std::string a = paths::native(from), b = paths::native(to);
    if (!replace) {
        if (renameat2(AT_FDCWD, a.c_str(), AT_FDCWD, b.c_str(), RENAME_NOREPLACE) == 0) return TRUE;
        if (errno != EXDEV || !copy) return failed();
        struct stat st;
        if (lstat(b.c_str(), &st) == 0) {
            SetLastError(ERROR_ALREADY_EXISTS);
            return FALSE;
        }
    } else if (rename(a.c_str(), b.c_str()) == 0) {
        return TRUE;
    } else if (errno != EXDEV || !copy) {
        return failed();
    }
    // another file system: a copy, then the original goes
    std::error_code e;
    std::filesystem::copy(a, b, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, e);
    if (e || !std::filesystem::remove_all(a, e) || e) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    return TRUE;
}

}  // namespace

// ---- files ----------------------------------------------------------------------------------------------------------

HANDLE CreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition,
                   DWORD flags, HANDLE templ) {
    if (!path || (flags & FILE_FLAG_OVERLAPPED)) {  // overlapped files are devices: none here
        SetLastError(path ? ERROR_FILE_NOT_FOUND : ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    const std::string p = paths::native(path);
    int how = !(access & GENERIC_WRITE) ? O_RDONLY : (access & GENERIC_READ) ? O_RDWR : O_WRONLY;
    struct stat st;
    const bool there = stat(p.c_str(), &st) == 0;
    switch (disposition) {
        case CREATE_NEW: how |= O_CREAT | O_EXCL; break;
        case CREATE_ALWAYS: how |= O_CREAT | O_TRUNC; break;
        case OPEN_ALWAYS: how |= O_CREAT; break;
        case TRUNCATE_EXISTING: how |= O_TRUNC; break;
        case OPEN_EXISTING: break;
        default: SetLastError(ERROR_INVALID_PARAMETER); return INVALID_HANDLE_VALUE;
    }
    // a folder opens for its attributes, with FILE_FLAG_BACKUP_SEMANTICS as on windows
    if (there && S_ISDIR(st.st_mode) && !(flags & FILE_FLAG_BACKUP_SEMANTICS)) {
        SetLastError(ERROR_ACCESS_DENIED);
        return INVALID_HANDLE_VALUE;
    }
    const int fd = open(p.c_str(), how | O_CLOEXEC, 0644);
    if (fd < 0) {
        failed();
        return INVALID_HANDLE_VALUE;
    }
    SetLastError(there && (disposition == CREATE_ALWAYS || disposition == OPEN_ALWAYS) ? ERROR_ALREADY_EXISTS
                                                                                     : ERROR_SUCCESS);
    return handles::add(new File(fd));
}

BOOL ReadFile(HANDLE file, LPVOID out, DWORD size, LPDWORD read, LPOVERLAPPED overlapped) {
    if (read) *read = 0;
    File* f = overlapped ? nullptr : handles::take<File>(file);
    if (!f) return FALSE;
    // the end of the file is no error: fewer bytes, or none
    size_t done = 0;
    int e = 0;
    while (done < size) {
        const ssize_t n = ::read(f->fd, static_cast<char*>(out) + done, size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) e = errno;
        if (n <= 0) break;
        done += static_cast<size_t>(n);
    }
    handles::release(f);
    if (read) *read = static_cast<DWORD>(done);
    if (e) {
        SetLastError(errorOf(e));
        return FALSE;
    }
    return TRUE;
}

BOOL WriteFile(HANDLE file, LPCVOID in, DWORD size, LPDWORD written, LPOVERLAPPED overlapped) {
    if (written) *written = 0;
    File* f = overlapped ? nullptr : handles::take<File>(file);
    if (!f) return FALSE;
    size_t done = 0;
    while (done < size) {
        const ssize_t n = ::write(f->fd, static_cast<const char*>(in) + done, size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        done += static_cast<size_t>(n);
    }
    const int e = errno;
    handles::release(f);
    if (written) *written = static_cast<DWORD>(done);
    if (done < size) {
        SetLastError(errorOf(e));
        return FALSE;
    }
    return TRUE;
}

BOOL FlushFileBuffers(HANDLE file) {
    File* f = handles::take<File>(file);
    if (!f) return FALSE;
    const bool ok = fsync(f->fd) == 0;
    handles::release(f);
    return ok;
}

BOOL SetFilePointerEx(HANDLE file, LARGE_INTEGER distance, PLARGE_INTEGER position, DWORD method) {
    File* f = handles::take<File>(file);
    if (!f) return FALSE;
    const int whence = method == FILE_BEGIN ? SEEK_SET : method == FILE_CURRENT ? SEEK_CUR : SEEK_END;
    const off_t at = lseek(f->fd, distance.QuadPart, whence);
    handles::release(f);
    if (at < 0) return failed();
    if (position) position->QuadPart = at;
    return TRUE;
}

BOOL GetFileSizeEx(HANDLE file, PLARGE_INTEGER size) {
    File* f = handles::take<File>(file);
    if (!f) return FALSE;
    struct stat st;
    const bool ok = fstat(f->fd, &st) == 0;
    handles::release(f);
    if (!ok) return failed();
    size->QuadPart = st.st_size;
    return TRUE;
}

DWORD GetFileType(HANDLE file) {
    File* f = handles::take<File>(file);
    if (!f) return FILE_TYPE_UNKNOWN;
    struct stat st;
    const bool ok = fstat(f->fd, &st) == 0;
    handles::release(f);
    if (!ok) return FILE_TYPE_UNKNOWN;
    SetLastError(ERROR_SUCCESS);
    if (S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode)) return FILE_TYPE_PIPE;
    return S_ISCHR(st.st_mode) ? FILE_TYPE_CHAR : FILE_TYPE_DISK;
}

BOOL GetFileInformationByHandle(HANDLE file, LPBY_HANDLE_FILE_INFORMATION out) {
    File* f = handles::take<File>(file);
    if (!f) return FALSE;
    struct stat st;
    const bool ok = fstat(f->fd, &st) == 0;
    handles::release(f);
    if (!ok) return failed();
    std::memset(out, 0, sizeof *out);
    out->dwFileAttributes = attributesOf(st, false);
    out->ftCreationTime = fileTime(st.st_ctim);
    out->ftLastAccessTime = fileTime(st.st_atim);
    out->ftLastWriteTime = fileTime(st.st_mtim);
    out->dwVolumeSerialNumber = static_cast<DWORD>(st.st_dev);
    out->nFileSizeHigh = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) >> 32);
    out->nFileSizeLow = static_cast<DWORD>(st.st_size);
    out->nNumberOfLinks = static_cast<DWORD>(st.st_nlink);
    out->nFileIndexHigh = static_cast<DWORD>(static_cast<uint64_t>(st.st_ino) >> 32);
    out->nFileIndexLow = static_cast<DWORD>(st.st_ino);
    return TRUE;
}

DWORD GetFinalPathNameByHandleW(HANDLE file, LPWSTR out, DWORD size, DWORD flags) {
    File* f = handles::take<File>(file);
    if (!f) return 0;
    char link[64], target[PATH_MAX];
    snprintf(link, sizeof link, "/proc/self/fd/%d", f->fd);
    handles::release(f);
    const ssize_t n = readlink(link, target, sizeof target - 1);
    if (n <= 0) return failed();
    target[n] = '\0';
    const std::wstring w = paths::windows(target);
    if (!out || w.size() >= size) return static_cast<DWORD>(w.size() + 1);
    std::wmemcpy(out, w.c_str(), w.size() + 1);
    return static_cast<DWORD>(w.size());
}

// overlapped reads are for devices, which aren't opened here
BOOL GetOverlappedResult(HANDLE file, LPOVERLAPPED overlapped, LPDWORD done, BOOL wait) {
    SetLastError(ERROR_INVALID_HANDLE);
    return FALSE;
}

BOOL CancelIoEx(HANDLE file, LPOVERLAPPED overlapped) {
    SetLastError(ERROR_INVALID_HANDLE);
    return FALSE;
}

// ---- attributes and searches --------------------------------------------------------------------------------------

DWORD GetFileAttributesW(LPCWSTR path) {
    DWORD a = 0;
    FILETIME c, r, w;
    uint64_t size = 0;
    if (!path || !describe(paths::native(path), &a, &c, &r, &w, &size)) {
        SetLastError(path ? errorOf(errno) : ERROR_INVALID_PARAMETER);
        return INVALID_FILE_ATTRIBUTES;
    }
    return a;
}

BOOL GetFileAttributesExW(LPCWSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID out) {
    auto* d = static_cast<LPWIN32_FILE_ATTRIBUTE_DATA>(out);
    uint64_t size = 0;
    if (!path || !d || !describe(paths::native(path), &d->dwFileAttributes, &d->ftCreationTime, &d->ftLastAccessTime,
                                 &d->ftLastWriteTime, &size))
        return failed();
    d->nFileSizeHigh = static_cast<DWORD>(size >> 32);
    d->nFileSizeLow = static_cast<DWORD>(size);
    return TRUE;
}

HANDLE FindFirstFileW(LPCWSTR pattern, LPWIN32_FIND_DATAW out) {
    if (!pattern || !out) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    std::string p = text::utf8(pattern);
    const size_t slash = p.find_last_of("\\/");
    std::string folder = slash == std::string::npos ? "." : paths::native(p.substr(0, slash).c_str());
    std::string mask = slash == std::string::npos ? p : p.substr(slash + 1);
    if (folder.empty()) folder = "/";
    if (mask == "*.*") mask = "*";  // windows' everything, names without a dot too
    DIR* d = opendir(folder.c_str());
    if (!d) {
        SetLastError(errno == ENOENT ? ERROR_PATH_NOT_FOUND : errorOf(errno));
        return INVALID_HANDLE_VALUE;
    }
    auto* f = new Find(d, folder, mask);
    if (!next(f, out)) {
        delete f;
        SetLastError(ERROR_FILE_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    return handles::add(f);
}

BOOL FindNextFileW(HANDLE find, LPWIN32_FIND_DATAW out) {
    Find* f = handles::take<Find>(find);
    if (!f) return FALSE;
    const bool found = next(f, out);
    handles::release(f);
    if (!found) SetLastError(ERROR_NO_MORE_FILES);
    return found;
}

BOOL FindClose(HANDLE find) {
    Find* f = handles::take<Find>(find);
    if (!f) return FALSE;
    handles::release(f);
    return handles::close(find);
}

// ---- moves, copies and folders ------------------------------------------------------------------------------------

BOOL DeleteFileW(LPCWSTR path) { return path && unlink(paths::native(path).c_str()) == 0 ? TRUE : failed(); }

BOOL MoveFileW(LPCWSTR from, LPCWSTR to) { return move(from, to, false, true); }

BOOL MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags) {
    if (!to) return DeleteFileW(from);  // MOVEFILE_DELAY_UNTIL_REBOOT's deletion, done now
    return move(from, to, flags & MOVEFILE_REPLACE_EXISTING, flags & MOVEFILE_COPY_ALLOWED);
}

BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL failIfExists) {
    std::error_code e;
    const auto how = failIfExists ? std::filesystem::copy_options::none : std::filesystem::copy_options::overwrite_existing;
    if (std::filesystem::copy_file(paths::native(from), paths::native(to), how, e) && !e) return TRUE;
    SetLastError(e == std::errc::file_exists ? ERROR_FILE_EXISTS : errorOf(e.value()));
    return FALSE;
}

BOOL CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES security) {
    return path && mkdir(paths::native(path).c_str(), 0755) == 0 ? TRUE : failed();
}

BOOL RemoveDirectoryW(LPCWSTR path) { return path && rmdir(paths::native(path).c_str()) == 0 ? TRUE : failed(); }

DWORD GetCurrentDirectoryW(DWORD size, LPWSTR out) {
    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof cwd)) return failed();
    const std::wstring w = paths::windows(cwd);
    if (!out || w.size() >= size) return static_cast<DWORD>(w.size() + 1);
    std::wmemcpy(out, w.c_str(), w.size() + 1);
    return static_cast<DWORD>(w.size());
}

DWORD GetTempPathW(DWORD size, LPWSTR out) {
    const char* tmp = getenv("TMPDIR");
    std::wstring w = paths::windows(tmp && *tmp ? tmp : "/tmp");
    if (w.empty() || w.back() != L'\\') w += L'\\';
    if (!out || w.size() >= size) return static_cast<DWORD>(w.size() + 1);
    std::wmemcpy(out, w.c_str(), w.size() + 1);
    return static_cast<DWORD>(w.size());
}

// no drive letters or dos devices on linux
DWORD GetLogicalDriveStringsW(DWORD size, LPWSTR out) { return 0; }

DWORD QueryDosDeviceW(LPCWSTR device, LPWSTR out, DWORD size) {
    SetLastError(ERROR_FILE_NOT_FOUND);
    return 0;
}

// ---- the c library's wide file functions -----------------------------------------------------------------------------

FILE* _wfopen(const wchar_t* path, const wchar_t* mode) {
    if (!path || !mode) return nullptr;
    // msvc's t (text) and ,ccs=: linux reads every file as bytes
    std::string m;
    for (const wchar_t* c = mode; *c && *c != L','; ++c)
        if (*c != L't') m += static_cast<char>(*c);
    return fopen(paths::native(path).c_str(), m.c_str());
}

int _wfopen_s(FILE** out, const wchar_t* path, const wchar_t* mode) {
    if (!out) return EINVAL;
    *out = _wfopen(path, mode);
    return *out ? 0 : errno;
}

int fopen_s(FILE** out, const char* path, const char* mode) {
    if (!out || !path || !mode) return EINVAL;
    *out = fopen(paths::native(path).c_str(), mode);
    return *out ? 0 : errno;
}

int _wremove(const wchar_t* path) { return remove(paths::native(path).c_str()); }

int _wrename(const wchar_t* from, const wchar_t* to) {
    return renameat2(AT_FDCWD, paths::native(from).c_str(), AT_FDCWD, paths::native(to).c_str(), RENAME_NOREPLACE);
}

// ---- mappings: of memory, by name -----------------------------------------------------------------------------------

HANDLE CreateFileMappingW(HANDLE file, LPSECURITY_ATTRIBUTES security, DWORD protect, DWORD sizeHigh, DWORD sizeLow,
                          LPCWSTR name) {
    const size_t size = (static_cast<size_t>(sizeHigh) << 32) | sizeLow;
    if (file != INVALID_HANDLE_VALUE) {  // a file's mapping: kerosene maps only memory
        SetLastError(ERROR_NOT_SUPPORTED);
        return nullptr;
    }
    void* at = nullptr;
    size_t have = size;
    bool made = true;
    if (name) {
        at = kept::namedMapping(mappingName(name).c_str(), size, &made, &have);
    } else if (size) {
        void* m = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        at = m == MAP_FAILED ? nullptr : m;
    }
    if (!at) {
        SetLastError(size ? ERROR_NOT_ENOUGH_MEMORY : ERROR_INVALID_PARAMETER);
        return nullptr;
    }
    HANDLE h = handles::add(new Mapping(at, have));
    SetLastError(made ? ERROR_SUCCESS : ERROR_ALREADY_EXISTS);
    return h;
}

LPVOID MapViewOfFile(HANDLE mapping, DWORD access, DWORD offsetHigh, DWORD offsetLow, SIZE_T size) {
    Mapping* m = handles::take<Mapping>(mapping);
    if (!m) return nullptr;
    const size_t offset = (static_cast<size_t>(offsetHigh) << 32) | offsetLow;
    void* view = offset < m->size && size <= m->size - offset ? static_cast<char*>(m->at) + offset : nullptr;
    handles::release(m);
    if (!view) SetLastError(ERROR_ACCESS_DENIED);
    return view;
}

// a view is the mapping itself, kept for the next copy
BOOL UnmapViewOfFile(LPCVOID view) { return view != nullptr; }
