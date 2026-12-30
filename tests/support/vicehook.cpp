// the ViceHook exports the linux layer calls, as tests/support/vicehook.h sets them: no game image, no memory of it,
// no scripts and no pad or mouse
#include "support/vicehook.h"

#include <vicehook/main.h>

#include <cstring>

namespace vh = kero::test::vicehook;

// ---- memory and code: there is no game ------------------------------------------------------------------------------

void* codeAlloc(size_t size, BOOL executable) { return nullptr; }

BOOL codeFree(void* address) { return FALSE; }

BOOL codeProtect(void* address, size_t size, DWORD access) { return FALSE; }

BOOL codeWrite(void* address, const void* bytes, size_t size, const void* expected) { return FALSE; }

void* getGameImage(size_t* size) {
    if (size) *size = 0;
    return nullptr;
}

void* getGameBase() { return nullptr; }

BOOL memRead(const void* address, void* out, size_t size) { return FALSE; }

BOOL memWrite(void* address, const void* in, size_t size) { return FALSE; }

BOOL memRegion(const void* address, VhRegion* out) { return FALSE; }

// ---- the log and scripts --------------------------------------------------------------------------------------------

int getLogPath(char* out, int cap) {
    const std::string path = vh::folder + "/ViceHook.log";
    if (out && cap > 0) {
        const size_t n = path.size() < static_cast<size_t>(cap) ? path.size() : static_cast<size_t>(cap) - 1;
        std::memcpy(out, path.data(), n);
        out[n] = '\0';
    }
    return static_cast<int>(path.size());
}

void logLine(const char* utf8) { vh::logged.emplace_back(utf8 ? utf8 : ""); }

void scriptRegister(HMODULE module, void (*main)()) {}

void scriptWait(DWORD ms) {}

// ---- input and the window -------------------------------------------------------------------------------------------

BOOL gameInView() { return vh::inView; }

BOOL keyIsDown(int vk) { return vh::inView && vk > 0 && vk < 256 && vh::keys[vk]; }

BOOL getMouseState(VhMouse* out) { return FALSE; }

BOOL getPadState(VhPad* out) { return FALSE; }

BOOL getWindowSize(int* width, int* height) {
    if (width) *width = vh::width;
    if (height) *height = vh::height;
    return vh::width > 0 && vh::height > 0;
}
