// modules: GetModuleHandle, GetModuleFileName, GetProcAddress, LoadLibrary, FreeLibrary and the resources
//
// a module is its load address, as ViceHook has it. a linux library is counted as windows counts a dll: a reference is
// a dlopen of the loaded library (RTLD_NOLOAD) and FreeLibrary is its dlclose. the game's image and the program never
// go, so they need none. the program (GetModuleHandle(null)) is pengvin's, as on windows it is the layer's, not the game
#include "modules.h"

#include "paths.h"
#include "text.h"

#include <dlfcn.h>
#include <link.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>

#include <windows.h>

// the resources Kerosene.rc builds in (resources.S)
extern "C" const unsigned char kero_res_npclist[], kero_res_npclist_end[], kero_res_npcpics[], kero_res_npcpics_end[];

namespace kero::modules {

namespace {

constexpr DWORD kResourceNotFound = 1814;  // ERROR_RESOURCE_NAME_NOT_FOUND

struct Resource {
    const wchar_t* name;
    const unsigned char* begin;
    const unsigned char* end;
};

const Resource kResources[] = {
    {L"NPCLIST", kero_res_npclist, kero_res_npclist_end},
    {L"NPCPICS", kero_res_npcpics, kero_res_npcpics_end},
};

/** the library a module is: its file and whether that's what's at the address */
bool library(HMODULE module, Dl_info* info) {
    return module && module != game() && module != process() && dladdr(module, info) && info->dli_fbase == module &&
           info->dli_fname;
}

/** whether a module needs no references: it never goes */
bool lasting(HMODULE module) { return module && (module == game() || module == process()); }

/** the program's file (/proc/self/exe) */
const std::string& programFile() {
    static const std::string file = [] {
        char path[4096];
        const ssize_t n = readlink("/proc/self/exe", path, sizeof path);
        return n > 0 && n < static_cast<ssize_t>(sizeof path) ? std::string(path, static_cast<size_t>(n)) : std::string();
    }();
    return file;
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

std::string baseName(const std::string& path) {
    const size_t at = path.find_last_of("\\/");
    return at == std::string::npos ? path : path.substr(at + 1);
}

/** the game's exe: the file its image is mapped from, else beside ViceHook's mods folder */
std::string findGameExe() {
    const auto base = reinterpret_cast<uintptr_t>(game());
    if (FILE* f = fopen("/proc/self/maps", "r")) {
        char line[4096];
        std::string found;
        while (found.empty() && fgets(line, sizeof line, f)) {
            unsigned long lo = 0, hi = 0;
            int path = 0;
            if (sscanf(line, "%lx-%lx %*s %*s %*s %*s %n", &lo, &hi, &path) < 2 || base < lo || base >= hi || !path) continue;
            std::string p(line + path);
            while (!p.empty() && (p.back() == '\n' || p.back() == ' ')) p.pop_back();
            if (!p.empty() && p[0] == '/') found = p;
        }
        fclose(f);
        if (!found.empty()) return found;
    }
    // ViceHook's folder is <game>/mods/ViceHook
    std::string dir = vicehookDir();
    for (int up = 0; up < 2 && !dir.empty(); ++up) dir = dir.substr(0, dir.find_last_of('/'));
    return dir.empty() ? "" : dir + "/game_scarlett_master.exe";
}

const std::string& gameExe() {
    static const std::string exe = findGameExe();
    return exe;
}

/**
 * the module of a name, as GetModuleHandle finds it
 *
 * @param name a file name, with or without its folder, in any case
 *
 * @returns {HMODULE} the module, or null
 */
HMODULE byName(const std::string& name) {
    std::string n = lower(baseName(name));
    while (!n.empty() && n.back() == '.') n.pop_back();
    if (n == "vicehook.dll" || n == "vicehook" || n == "libvicehook.so") return vicehook();
    if (n == "kerosene.asi" || n == "kerosene.dll" || n == "kerosene.so" || n == "kerosene") return self();
    Dl_info info{};
    if (library(self(), &info) && n == lower(baseName(info.dli_fname))) return self();
    if (n == "game_scarlett_master.exe" || n == lower(baseName(gameExe()))) return game();
    if (!programFile().empty() && n == lower(baseName(programFile()))) return process();
    return nullptr;
}

}  // namespace

HMODULE self() { return vhThisModule(); }

HMODULE game() { return getGameBase(); }

HMODULE process() {
    // the first object dl_iterate_phdr walks: its lowest segment, as dladdr has it
    static HMODULE const base = [] {
        uintptr_t lowest = 0;
        dl_iterate_phdr(
            [](dl_phdr_info* info, size_t, void* out) {
                uintptr_t low = UINTPTR_MAX;
                for (ElfW(Half) i = 0; i < info->dlpi_phnum; ++i)
                    if (info->dlpi_phdr[i].p_type == PT_LOAD && info->dlpi_phdr[i].p_vaddr < low) low = info->dlpi_phdr[i].p_vaddr;
                if (low != UINTPTR_MAX)
                    *static_cast<uintptr_t*>(out) = (info->dlpi_addr + low) & ~static_cast<uintptr_t>(getpagesize() - 1);
                return 1;
            },
            &lowest);
        return reinterpret_cast<HMODULE>(lowest);
    }();
    return base;
}

HMODULE vicehook() {
    Dl_info info{};
    return dladdr(reinterpret_cast<void*>(&getGameBase), &info) ? info.dli_fbase : nullptr;
}

HMODULE at(const void* address) {
    size_t size = 0;
    const auto a = reinterpret_cast<uintptr_t>(address);
    const auto image = reinterpret_cast<uintptr_t>(getGameImage(&size));
    if (image && a >= image && a - image < size) return game();
    Dl_info info{};
    return address && dladdr(address, &info) ? info.dli_fbase : nullptr;
}

void* handleOf(HMODULE module) {
    Dl_info info{};
    if (!library(module, &info)) return nullptr;
    void* h = dlopen(info.dli_fname, RTLD_LAZY | RTLD_NOLOAD);
    if (h) dlclose(h);  // the one just taken: the library holds its own
    return h;
}

bool take(HMODULE module, bool pin) {
    if (lasting(module)) return true;
    Dl_info info{};
    return library(module, &info) && dlopen(info.dli_fname, RTLD_LAZY | RTLD_NOLOAD | (pin ? RTLD_NODELETE : 0));
}

std::string fileOf(HMODULE module) {
    if (!module || module == process()) return programFile();
    if (module == game()) return gameExe();
    Dl_info info{};
    if (!library(module, &info)) return "";
    std::string path = info.dli_fname;
    // ViceHook runs a plugin from copies/<name>~<n>.so in its data folder: windows' ViceHook names the plugin's own file
    const std::string name = baseName(path);
    const size_t tilde = name.rfind('~');
    if (module == self() && tilde != std::string::npos && name.size() > 3 && name.compare(name.size() - 3, 3, ".so") == 0 &&
        name.find_first_not_of("0123456789", tilde + 1) == name.size() - 3) {
        const std::string dir = vicehookDir();
        if (!dir.empty()) path = dir + "/plugins/" + name.substr(0, tilde) + ".so";
    }
    return path;
}

std::string vicehookDir() {
    char log[4096] = "";
    const int n = getLogPath(log, sizeof log);
    if (n <= 0 || n >= static_cast<int>(sizeof log)) return "";
    std::string p(log, static_cast<size_t>(n));
    const size_t slash = p.find_last_of('/');
    return slash == std::string::npos ? "" : p.substr(0, slash);
}

}  // namespace kero::modules

using namespace kero;

namespace {

/**
 * a path into a caller's buffer, as GetModuleFileName gives it: cut to fit, always ended
 *
 * @returns {DWORD} the length copied, or SIZE when cut (ERROR_INSUFFICIENT_BUFFER)
 */
template <typename C>
DWORD givePath(const std::basic_string<C>& path, C* out, DWORD size) {
    if (!out || !size) {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    if (path.empty()) {
        out[0] = 0;
        SetLastError(ERROR_MOD_NOT_FOUND);
        return 0;
    }
    if (path.size() >= size) {
        std::memcpy(out, path.data(), (size - 1) * sizeof(C));
        out[size - 1] = 0;
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return size;
    }
    std::memcpy(out, path.data(), path.size() * sizeof(C));
    out[path.size()] = 0;
    SetLastError(ERROR_SUCCESS);
    return static_cast<DWORD>(path.size());
}

HMODULE named(const std::string& name) {
    HMODULE m = modules::byName(name);
    if (!m) SetLastError(ERROR_MOD_NOT_FOUND);
    return m;
}

BOOL handleEx(DWORD flags, const void* name, bool wide, HMODULE* out) {
    if (out) *out = nullptr;
    if (!out) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    HMODULE m = nullptr;
    if (flags & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS) m = modules::at(name);
    else if (!name) m = modules::process();
    else m = modules::byName(wide ? text::utf8(static_cast<const wchar_t*>(name)) : static_cast<const char*>(name));
    if (!m || (!(flags & GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT) &&
               !modules::take(m, (flags & GET_MODULE_HANDLE_EX_FLAG_PIN) != 0))) {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return FALSE;
    }
    *out = m;
    return TRUE;
}

HMODULE load(const std::string& name) {
    HMODULE m = modules::byName(name);
    if (m && modules::take(m, false)) return m;
    SetLastError(ERROR_MOD_NOT_FOUND);
    return nullptr;
}

}  // namespace

HMODULE GetModuleHandleW(LPCWSTR name) { return name ? named(text::utf8(name)) : modules::process(); }

HMODULE GetModuleHandleA(LPCSTR name) { return name ? named(name) : modules::process(); }

BOOL GetModuleHandleExW(DWORD flags, LPCWSTR name, HMODULE* out) { return handleEx(flags, name, true, out); }

BOOL GetModuleHandleExA(DWORD flags, LPCSTR name, HMODULE* out) { return handleEx(flags, name, false, out); }

DWORD GetModuleFileNameW(HMODULE module, LPWSTR out, DWORD size) {
    return givePath(paths::windows(modules::fileOf(module)), out, size);
}

DWORD GetModuleFileNameA(HMODULE module, LPSTR out, DWORD size) {
    const std::wstring w = paths::windows(modules::fileOf(module));
    return givePath(text::utf8(w), out, size);
}

FARPROC GetProcAddress(HMODULE module, LPCSTR name) {
    void* h = modules::handleOf(module);
    // a name under 0x10000 is an ordinal: linux libraries have none
    void* f = h && reinterpret_cast<uintptr_t>(name) >= 0x10000 ? dlsym(h, name) : nullptr;
    if (!f) SetLastError(ERROR_PROC_NOT_FOUND);
    return reinterpret_cast<FARPROC>(f);
}

HMODULE LoadLibraryW(LPCWSTR name) { return name ? load(text::utf8(name)) : nullptr; }

HMODULE LoadLibraryA(LPCSTR name) { return name ? load(name) : nullptr; }

HMODULE LoadLibraryExW(LPCWSTR name, HANDLE file, DWORD flags) { return LoadLibraryW(name); }

BOOL FreeLibrary(HMODULE module) {
    if (modules::lasting(module)) return TRUE;
    void* h = modules::handleOf(module);
    if (!h || dlclose(h) != 0) {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return FALSE;
    }
    return TRUE;
}

HRSRC FindResourceW(HMODULE module, LPCWSTR name, LPCWSTR type) {
    // kerosene's own, of RT_RCDATA by name
    if (module == modules::self() && type == RT_RCDATA && reinterpret_cast<uintptr_t>(name) >= 0x10000)
        for (const auto& r : modules::kResources)
            if (wcscasecmp(r.name, name) == 0) return reinterpret_cast<HRSRC>(const_cast<modules::Resource*>(&r));
    SetLastError(modules::kResourceNotFound);
    return nullptr;
}

HGLOBAL LoadResource(HMODULE module, HRSRC resource) {
    return resource ? const_cast<unsigned char*>(static_cast<modules::Resource*>(resource)->begin) : nullptr;
}

LPVOID LockResource(HGLOBAL resource) { return resource; }

DWORD SizeofResource(HMODULE module, HRSRC resource) {
    const auto* r = static_cast<const modules::Resource*>(resource);
    return r ? static_cast<DWORD>(r->end - r->begin) : 0;
}
