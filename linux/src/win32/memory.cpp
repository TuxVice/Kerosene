// memory: VirtualQuery, VirtualAlloc, VirtualProtect, ReadProcessMemory and WriteProcessMemory over ViceHook
//
// VirtualQuery is PengVIn's own table (memRegion). executable memory comes from codeAlloc, near the game as a jump
// from it needs; other memory is mapped here. the game's code can't be made writable: VirtualProtect on it fails, and
// WriteProcessMemory writes it through codeWrite, with the game's other threads stopped

#include <sys/mman.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

#include <windows.h>

namespace {

constexpr DWORD kExecutable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
constexpr size_t kPage = 4096;

struct Block {
    size_t size;
    bool code;  // codeAlloc's, else mapped here
};

std::mutex g_lock;
std::map<uintptr_t, Block> g_blocks;  // what VirtualAlloc gave, by address

int protectionOf(DWORD protect) {
    switch (protect & 0xFF) {
        case PAGE_NOACCESS: return PROT_NONE;
        case PAGE_READONLY: return PROT_READ;
        case PAGE_READWRITE:
        case PAGE_WRITECOPY: return PROT_READ | PROT_WRITE;
        case PAGE_EXECUTE: return PROT_EXEC;
        case PAGE_EXECUTE_READ: return PROT_READ | PROT_EXEC;
        default: return PROT_READ | PROT_WRITE | PROT_EXEC;
    }
}

/** the block of VirtualAlloc's an address is in, or the end */
std::map<uintptr_t, Block>::iterator blockAt(uintptr_t a) {
    auto it = g_blocks.upper_bound(a);
    if (it == g_blocks.begin()) return g_blocks.end();
    --it;
    return a - it->first < it->second.size ? it : g_blocks.end();
}

bool inGame(uintptr_t a, size_t n) {
    size_t size = 0;
    const auto image = reinterpret_cast<uintptr_t>(getGameImage(&size));
    return image && a >= image && a - image < size && n <= size - (a - image);
}

}  // namespace

SIZE_T VirtualQuery(LPCVOID address, PMEMORY_BASIC_INFORMATION out, SIZE_T size) {
    static_assert(sizeof(VhRegion) == sizeof(MEMORY_BASIC_INFORMATION), "memRegion answers as VirtualQuery");
    VhRegion r{};
    if (!out || size < sizeof(MEMORY_BASIC_INFORMATION) || !memRegion(address, &r)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    std::memset(out, 0, sizeof *out);
    out->BaseAddress = r.base;
    out->AllocationBase = r.allocationBase;
    out->AllocationProtect = r.allocationProtect;
    out->RegionSize = r.regionSize;
    out->State = r.state;
    out->Protect = r.protect;
    out->Type = r.type;
    return sizeof(MEMORY_BASIC_INFORMATION);
}

LPVOID VirtualAlloc(LPVOID address, SIZE_T size, DWORD type, DWORD protect) {
    if (!size) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(g_lock);
    // committing pages of a block already reserved: they're mapped, only their protection changes
    if (address && (type & MEM_COMMIT) && !(type & MEM_RESERVE)) {
        const auto it = blockAt(reinterpret_cast<uintptr_t>(address));
        if (it != g_blocks.end() && !it->second.code) {
            const uintptr_t page = reinterpret_cast<uintptr_t>(address) & ~(kPage - 1);
            if (mprotect(reinterpret_cast<void*>(page), size + (reinterpret_cast<uintptr_t>(address) - page),
                         protectionOf(protect)) == 0)
                return address;
        }
        SetLastError(ERROR_INVALID_ADDRESS);
        return nullptr;
    }
    const size_t whole = (size + kPage - 1) & ~(kPage - 1);
    void* at = nullptr;
    bool code = false;
    if (protect & kExecutable) {
        // near the game, wherever ADDRESS asked: a jump from the game's code reaches it
        at = codeAlloc(whole, TRUE);
        code = true;
    } else {
        const int prot = (type & MEM_COMMIT) ? protectionOf(protect) : PROT_NONE;
        void* m = mmap(address, whole, prot, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        at = m == MAP_FAILED ? nullptr : m;
    }
    if (!at) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return nullptr;
    }
    g_blocks[reinterpret_cast<uintptr_t>(at)] = {whole, code};
    return at;
}

BOOL VirtualFree(LPVOID address, SIZE_T size, DWORD type) {
    std::lock_guard<std::mutex> lock(g_lock);
    const auto it = g_blocks.find(reinterpret_cast<uintptr_t>(address));
    if (it == g_blocks.end()) {
        SetLastError(ERROR_INVALID_ADDRESS);
        return FALSE;
    }
    if (type & MEM_DECOMMIT) {
        // the pages stay reserved, their contents gone
        if (it->second.code) return FALSE;
        return madvise(address, size ? size : it->second.size, MADV_DONTNEED) == 0 &&
               mprotect(address, size ? size : it->second.size, PROT_NONE) == 0;
    }
    const bool ok = it->second.code ? codeFree(address) : munmap(address, it->second.size) == 0;
    g_blocks.erase(it);
    return ok;
}

BOOL VirtualProtect(LPVOID address, SIZE_T size, DWORD protect, PDWORD old) {
    const auto a = reinterpret_cast<uintptr_t>(address);
    VhRegion r{};
    if (!address || !size || !memRegion(address, &r) || r.state != MEM_COMMIT) {
        SetLastError(ERROR_INVALID_ADDRESS);
        return FALSE;
    }
    std::lock_guard<std::mutex> lock(g_lock);
    const auto it = blockAt(a);
    bool ok = false;
    if (it != g_blocks.end()) {
        const uintptr_t page = a & ~(kPage - 1);
        ok = it->second.code ? codeProtect(reinterpret_cast<void*>(page), size + (a - page), protect)
                             : mprotect(reinterpret_cast<void*>(page), size + (a - page), protectionOf(protect)) == 0;
    } else if (r.protect == protect && size <= r.regionSize - (a - reinterpret_cast<uintptr_t>(r.base))) {
        ok = true;  // already so: nothing to change
    }
    // the game's code and data, and others' memory: PengVIn's to protect (WriteProcessMemory writes the game's code)
    if (!ok) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    if (old) *old = r.protect;
    return TRUE;
}

BOOL ReadProcessMemory(HANDLE process, LPCVOID address, LPVOID out, SIZE_T size, SIZE_T* read) {
    if (read) *read = 0;
    if (process != GetCurrentProcess() || !memRead(address, out, size)) {
        SetLastError(ERROR_PARTIAL_COPY);
        return FALSE;
    }
    if (read) *read = size;
    return TRUE;
}

BOOL WriteProcessMemory(HANDLE process, LPVOID address, LPCVOID in, SIZE_T size, SIZE_T* written) {
    if (written) *written = 0;
    const auto a = reinterpret_cast<uintptr_t>(address);
    // windows writes read-only pages too: the game's code goes through codeWrite, the rest must be writable
    const bool ok = process == GetCurrentProcess() &&
                    (memWrite(address, in, size) || (inGame(a, size) && codeWrite(address, in, size, nullptr)));
    if (!ok) {
        SetLastError(ERROR_NOACCESS);
        return FALSE;
    }
    if (written) *written = size;
    return TRUE;
}

BOOL FlushInstructionCache(HANDLE process, LPCVOID address, SIZE_T size) { return TRUE; }

void GetSystemInfo(LPSYSTEM_INFO out) {
    std::memset(out, 0, sizeof *out);
    out->wProcessorArchitecture = 9;  // PROCESSOR_ARCHITECTURE_AMD64
    out->dwPageSize = kPage;
    out->lpMinimumApplicationAddress = reinterpret_cast<LPVOID>(0x10000);
    out->lpMaximumApplicationAddress = reinterpret_cast<LPVOID>(0x7FFFFFFEFFFFull);
    const long n = sysconf(_SC_NPROCESSORS_ONLN);
    out->dwNumberOfProcessors = n > 0 ? static_cast<DWORD>(n) : 1;
    out->dwActiveProcessorMask = out->dwNumberOfProcessors >= 64 ? ~DWORD_PTR{0} : (DWORD_PTR{1} << out->dwNumberOfProcessors) - 1;
    out->dwProcessorType = 8664;  // PROCESSOR_AMD_X8664
    out->dwAllocationGranularity = 0x10000;
}

void* _aligned_malloc(size_t size, size_t alignment) {
    void* p = nullptr;
    if (alignment < sizeof(void*)) alignment = sizeof(void*);
    return posix_memalign(&p, alignment, size ? size : 1) == 0 ? p : nullptr;
}

void _aligned_free(void* p) { free(p); }

// global memory, for the clipboard only (which linux doesn't give): plain blocks of the heap
HGLOBAL GlobalAlloc(UINT flags, SIZE_T size) { return (flags & GMEM_ZEROINIT) ? calloc(1, size ? size : 1) : malloc(size ? size : 1); }

LPVOID GlobalLock(HGLOBAL mem) { return mem; }

BOOL GlobalUnlock(HGLOBAL mem) { return TRUE; }

HGLOBAL GlobalFree(HGLOBAL mem) {
    free(mem);
    return nullptr;
}
