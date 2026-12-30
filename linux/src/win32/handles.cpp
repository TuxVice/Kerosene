// handles: this copy's table of them
#include "handles.h"

#include <cstdint>
#include <mutex>
#include <vector>

namespace kero::handles {

namespace {

std::mutex g_lock;
std::vector<Object*> g_table;  // handle (i + 1) * 4 is g_table[i]

constexpr uintptr_t kStep = 4;

/** the table's index of a handle, or -1 */
intptr_t indexOf(HANDLE handle) {
    const auto v = reinterpret_cast<uintptr_t>(handle);
    if (v == 0 || v % kStep || v / kStep > g_table.size()) return -1;
    return static_cast<intptr_t>(v / kStep - 1);
}

}  // namespace

HANDLE add(Object* object) {
    std::lock_guard<std::mutex> lock(g_lock);
    size_t i = 0;
    while (i < g_table.size() && g_table[i]) ++i;
    if (i == g_table.size()) g_table.push_back(nullptr);
    g_table[i] = object;
    return reinterpret_cast<HANDLE>((i + 1) * kStep);
}

Object* take(HANDLE handle, Kind kind) {
    std::lock_guard<std::mutex> lock(g_lock);
    const intptr_t i = indexOf(handle);
    Object* o = i < 0 ? nullptr : g_table[i];
    if (!o || o->kind != kind) {
        SetLastError(ERROR_INVALID_HANDLE);
        return nullptr;
    }
    o->refs.fetch_add(1);
    return o;
}

void retain(Object* object) { object->refs.fetch_add(1); }

void release(Object* object) {
    if (object && object->refs.fetch_sub(1) == 1) delete object;
}

bool close(HANDLE handle) {
    Object* o = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        const intptr_t i = indexOf(handle);
        if (i < 0 || !g_table[i]) return false;
        o = g_table[i];
        g_table[i] = nullptr;
    }
    release(o);
    return true;
}

}  // namespace kero::handles
