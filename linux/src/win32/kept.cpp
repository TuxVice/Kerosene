// what outlives a copy of kerosene: a page of shared memory named for the process, found again by every copy
#include "kept.h"

#include <dirent.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <string>

#include <strings.h>

namespace kero::kept {

namespace {

// the layout below: a copy with another one keeps its own table (its name has the number)
constexpr uint32_t kVersion = 1;
constexpr uint32_t kMagic = 0x4F52454B;  // "KERO"
constexpr int kVars = 256, kNamed = 128;
constexpr uint32_t kMapping = 1;

struct Var {
    char name[kVarNameMost + 1];  // empty when the slot is free
    char* value;                  // malloc'd: null when cleared, which hides the real environment's
    size_t size;
};

struct Named {
    char name[kNameMost + 1];
    uint32_t kind;
    void* object;  // mapped: never given back
    size_t size;
};

struct Root {
    uint32_t magic, version;
    std::atomic<uint32_t> lock;
    Var vars[kVars];
    Named named[kNamed];
};

Root* g_root = nullptr;
size_t g_rootSize = 0;
bool g_rootShared = false;
std::once_flag g_once;

/** the tables of processes that are gone: /dev/shm/kerosene.<pid>.<version> */
void dropStale() {
    DIR* d = opendir("/dev/shm");
    if (!d) return;
    while (const dirent* e = readdir(d)) {
        int pid = 0;
        unsigned version = 0;
        if (sscanf(e->d_name, "kerosene.%d.%u", &pid, &version) != 2 || pid <= 0 || pid == getpid()) continue;
        if (kill(pid, 0) != 0 && errno == ESRCH) shm_unlink((std::string("/") + e->d_name).c_str());
    }
    closedir(d);
}

void open() {
    char name[64];
    snprintf(name, sizeof name, "/kerosene.%d.%u", static_cast<int>(getpid()), kVersion);
    const size_t size = (sizeof(Root) + 4095) & ~size_t{4095};
    const int fd = shm_open(name, O_RDWR | O_CREAT, 0600);
    struct stat st;
    void* at = MAP_FAILED;
    if (fd >= 0 && fstat(fd, &st) == 0 && (static_cast<size_t>(st.st_size) >= size || ftruncate(fd, size) == 0))
        at = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fd >= 0) close(fd);
    if (at != MAP_FAILED) {
        g_root = static_cast<Root*>(at);
        g_rootSize = size;
        g_rootShared = true;
    } else {
        // no shared memory: this copy's own table, so only what's kept across a reload is lost
        g_root = static_cast<Root*>(calloc(1, sizeof(Root)));
    }
    if (g_root && g_root->magic != kMagic) {
        g_root->magic = kMagic;
        g_root->version = kVersion;
        dropStale();
    }
}

Root* root() {
    std::call_once(g_once, open);
    return g_root;
}

/**
 * this copy's view of the table goes with it: what it holds stays for the next. static objects go after the
 * destructor functions, so DllMain's detach (entry.cpp) still has the table
 */
struct Unmap {
    ~Unmap() {
        if (g_rootShared) munmap(g_root, g_rootSize);
    }
} g_unmap;

struct Locked {
    Locked() { lock(); }
    ~Locked() { unlock(); }
};

void copyName(char* out, size_t size, const char* name) {
    std::memset(out, 0, size);
    std::strncpy(out, name, size - 1);
}

}  // namespace

void lock() {
    Root* r = root();
    while (r->lock.exchange(1, std::memory_order_acquire)) sched_yield();
}

void unlock() { root()->lock.store(0, std::memory_order_release); }

bool getVar(const char* name, char** out, size_t* size) {
    *out = nullptr;
    *size = 0;
    if (!name || !*name) return false;
    Locked locked;
    for (Var& v : root()->vars) {
        if (!v.name[0] || strcasecmp(v.name, name) != 0) continue;
        if (!v.value) return true;  // cleared
        *out = static_cast<char*>(malloc(v.size + 1));
        if (!*out) return false;
        std::memcpy(*out, v.value, v.size + 1);
        *size = v.size;
        return true;
    }
    return false;
}

bool setVar(const char* name, const char* value) {
    if (!name || !*name || std::strlen(name) > static_cast<size_t>(kVarNameMost)) return false;
    char* copy = nullptr;
    const size_t n = value ? std::strlen(value) : 0;
    if (value && !(copy = static_cast<char*>(malloc(n + 1)))) return false;
    if (copy) std::memcpy(copy, value, n + 1);
    Locked locked;
    Var* slot = nullptr;
    for (Var& v : root()->vars) {
        if (!v.name[0]) {
            if (!slot) slot = &v;
            continue;
        }
        if (strcasecmp(v.name, name) != 0) continue;
        std::free(v.value);
        v.value = copy;
        v.size = n;
        return true;
    }
    // one cleared that kerosene never set: kept as cleared too, as the real environment may have it
    if (!slot) {
        std::free(copy);
        return false;
    }
    copyName(slot->name, sizeof slot->name, name);
    slot->value = copy;
    slot->size = n;
    return true;
}

Event* newEvent(bool manual, bool initial) {
    auto* e = static_cast<Event*>(calloc(1, sizeof(Event)));
    if (!e) return nullptr;
    new (&e->state) std::atomic<uint32_t>(initial ? 1 : 0);
    e->manual = manual ? 1 : 0;
    e->refs = 1;
    return e;
}

Event* namedEvent(const char* name, bool manual, bool initial, bool make, bool* made) {
    if (made) *made = false;
    if (!name || !*name || std::strlen(name) > static_cast<size_t>(kNameMost)) return nullptr;
    Locked locked;
    Root* r = root();
    // named events are found by their names: a free slot is one whose object is null
    for (Named& n : r->named)
        if (n.object && n.kind != kMapping && std::strcmp(n.name, name) == 0) {
            auto* e = static_cast<Event*>(n.object);
            ++e->refs;
            return e;
        }
    if (!make) return nullptr;
    for (Named& n : r->named)
        if (!n.object) {
            Event* e = newEvent(manual, initial);
            if (!e) return nullptr;
            copyName(e->name, sizeof e->name, name);
            copyName(n.name, sizeof n.name, name);
            n.kind = 0;
            n.object = e;
            n.size = sizeof(Event);
            if (made) *made = true;
            return e;
        }
    return nullptr;
}

void releaseEvent(Event* event) {
    if (!event) return;
    {
        Locked locked;
        if (--event->refs > 0) return;
        if (event->name[0])
            for (Named& n : root()->named)
                if (n.object == event) n.object = nullptr;
    }
    std::free(event);
}

void* namedMapping(const char* name, size_t size, bool* made, size_t* have) {
    if (made) *made = false;
    if (!name || !*name || std::strlen(name) > static_cast<size_t>(kNameMost)) return nullptr;
    Locked locked;
    Root* r = root();
    for (Named& n : r->named)
        if (n.object && n.kind == kMapping && std::strcmp(n.name, name) == 0) {
            if (have) *have = n.size;
            return n.object;
        }
    if (size == 0) return nullptr;
    for (Named& n : r->named)
        if (!n.object) {
            const size_t whole = (size + 4095) & ~size_t{4095};
            void* at = mmap(nullptr, whole, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
            if (at == MAP_FAILED) return nullptr;
            copyName(n.name, sizeof n.name, name);
            n.kind = kMapping;
            n.object = at;
            n.size = size;
            if (made) *made = true;
            if (have) *have = size;
            return at;
        }
    return nullptr;
}

}  // namespace kero::kept
