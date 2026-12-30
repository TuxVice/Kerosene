// the last error and the environment
//
// the variables kerosene sets are kept for the process (kept.cpp), so the next copy finds them as on windows, and the
// real environment is never written: setenv isn't safe with other threads reading it. a variable kerosene hasn't set
// is read from the real environment
#include "kept.h"
#include "text.h"

#include <cstdlib>
#include <cstring>
#include <string>

#include <windows.h>

using namespace kero;

namespace {

thread_local DWORD t_error = 0;

/**
 * a variable's value, set here or in the real environment
 *
 * @param name its name
 * @param out its value
 *
 * @returns {bool} false when it's set nowhere (ERROR_ENVVAR_NOT_FOUND)
 */
bool value(const char* name, std::string* out) {
    char* kept = nullptr;
    size_t size = 0;
    if (kept::getVar(name, &kept, &size)) {
        if (!kept) {
            SetLastError(ERROR_ENVVAR_NOT_FOUND);  // cleared
            return false;
        }
        out->assign(kept, size);
        free(kept);
        return true;
    }
    if (const char* real = name ? getenv(name) : nullptr) {
        out->assign(real);
        return true;
    }
    SetLastError(ERROR_ENVVAR_NOT_FOUND);
    return false;
}

/**
 * a value into a caller's buffer, as GetEnvironmentVariable gives it
 *
 * @returns {DWORD} its length when it fits, else the size it needs with its 0
 */
template <typename C>
DWORD give(const std::basic_string<C>& v, C* out, DWORD size) {
    if (!out || v.size() >= size) return static_cast<DWORD>(v.size() + 1);
    std::memcpy(out, v.data(), v.size() * sizeof(C));
    out[v.size()] = 0;
    return static_cast<DWORD>(v.size());
}

BOOL set(const char* name, const char* value) {
    if (!name || !*name || std::strchr(name, '=')) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (kept::setVar(name, value)) return TRUE;
    SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    return FALSE;
}

}  // namespace

DWORD GetLastError() { return t_error; }

void SetLastError(DWORD error) { t_error = error; }

DWORD GetEnvironmentVariableA(LPCSTR name, LPSTR out, DWORD size) {
    std::string v;
    return value(name, &v) ? give(v, out, size) : 0;
}

DWORD GetEnvironmentVariableW(LPCWSTR name, LPWSTR out, DWORD size) {
    std::string v;
    return name && value(text::utf8(name).c_str(), &v) ? give(text::wide(v), out, size) : 0;
}

BOOL SetEnvironmentVariableA(LPCSTR name, LPCSTR value) { return set(name, value); }

BOOL SetEnvironmentVariableW(LPCWSTR name, LPCWSTR value) {
    if (!name) return set(nullptr, nullptr);
    return set(text::utf8(name).c_str(), value ? text::utf8(value).c_str() : nullptr);
}
