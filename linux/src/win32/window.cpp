// the keyboard, the mouse, the pad and the game's window
//
// there are two windows: the game's, the size ViceHook last drew on (getWindowSize) and in front when gameInView says
// so, and ViceHook's overlay over it, which kerosene looks for by its class. the screen is the game's window, so a
// point on one is the same point on the other. what windows changes about a window (its procedure, region, props,
// the clipboard, the cursor's place) is pengvin's, and fails here
#include "paths.h"
#include "text.h"

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstring>
#include <cwchar>
#include <string>

#include <windows.h>
#include <xinput.h>

extern char** environ;

using namespace kero;

namespace {

HWND const kGame = reinterpret_cast<HWND>(0x10010);
HWND const kOverlay = reinterpret_cast<HWND>(0x10020);
HMONITOR const kMonitor = reinterpret_cast<HMONITOR>(0x10030);
constexpr intptr_t kNoAssociation = 31;  // SE_ERR_NOASSOC: no program opens it
const HWND kWindows[] = {kGame, kOverlay};

bool ours(HWND w) { return w == kGame || w == kOverlay; }

const wchar_t* classOf(HWND w) { return w == kOverlay ? L"ViceHookOverlay" : L"PengVIn"; }

const wchar_t* titleOf(HWND w) { return w == kOverlay ? L"" : L"Grand Theft Auto VI"; }

/** the game's window, from its corner: 0 x 0 before the first frame */
RECT screen() {
    int w = 0, h = 0;
    getWindowSize(&w, &h);
    return {0, 0, w, h};
}

int give(const wchar_t* text, LPWSTR out, int size) {
    if (!out || size <= 0) return 0;
    const int n = static_cast<int>(wcslen(text)) < size ? static_cast<int>(wcslen(text)) : size - 1;
    std::wmemcpy(out, text, static_cast<size_t>(n));
    out[n] = L'\0';
    return n;
}

LONG_PTR styleOf(HWND w, int index) {
    if (index == GWL_STYLE) return WS_VISIBLE;
    if (index == GWL_EXSTYLE && w == kOverlay)
        return WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    return 0;
}

BOOL denied() {
    SetLastError(ERROR_ACCESS_DENIED);
    return FALSE;
}

}  // namespace

// ---- keys -----------------------------------------------------------------------------------------------------------

SHORT GetAsyncKeyState(int vk) { return keyIsDown(vk) ? static_cast<SHORT>(0x8000) : 0; }

SHORT GetKeyState(int vk) { return GetAsyncKeyState(vk); }

UINT SendInput(UINT count, LPINPUT inputs, int size) {
    SetLastError(ERROR_ACCESS_DENIED);
    return 0;
}

DWORD XInputGetState(DWORD user, XINPUT_STATE* out) {
    VhPad pad{};
    if (user != 0 || !out || !getPadState(&pad)) return ERROR_DEVICE_NOT_CONNECTED;
    static DWORD packet = 0;
    out->dwPacketNumber = ++packet;
    out->Gamepad = {pad.buttons, pad.leftTrigger, pad.rightTrigger, pad.thumbLX, pad.thumbLY, pad.thumbRX, pad.thumbRY};
    return ERROR_SUCCESS;
}

DWORD XInputSetState(DWORD user, XINPUT_VIBRATION* vibration) { return ERROR_DEVICE_NOT_CONNECTED; }

// ---- the windows ----------------------------------------------------------------------------------------------------

HWND GetForegroundWindow() { return gameInView() ? kGame : nullptr; }

HWND GetActiveWindow() { return GetForegroundWindow(); }

HWND GetFocus() { return GetForegroundWindow(); }

BOOL EnumWindows(WNDENUMPROC callback, LPARAM param) {
    for (HWND w : kWindows)
        if (!callback(w, param)) break;
    return TRUE;
}

HWND FindWindowExW(HWND parent, HWND after, LPCWSTR className, LPCWSTR title) {
    if (parent) return nullptr;  // neither has children
    bool past = !after;
    for (HWND w : kWindows) {
        if (!past) {
            past = w == after;
            continue;
        }
        if ((!className || wcscasecmp(className, classOf(w)) == 0) && (!title || wcscmp(title, titleOf(w)) == 0)) return w;
    }
    return nullptr;
}

HWND FindWindowW(LPCWSTR className, LPCWSTR title) { return FindWindowExW(nullptr, nullptr, className, title); }

DWORD GetWindowThreadProcessId(HWND window, LPDWORD process) {
    if (!ours(window)) {
        if (process) *process = 0;
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return 0;
    }
    if (process) *process = static_cast<DWORD>(getpid());
    return static_cast<DWORD>(getpid());  // the process's first thread, which made them
}

BOOL IsWindow(HWND window) { return ours(window); }

BOOL IsWindowVisible(HWND window) { return ours(window); }

BOOL IsIconic(HWND window) { return FALSE; }

HWND GetWindow(HWND window, UINT command) { return window == kOverlay && command == GW_OWNER ? kGame : nullptr; }

int GetClassNameW(HWND window, LPWSTR out, int size) { return ours(window) ? give(classOf(window), out, size) : 0; }

int GetWindowTextW(HWND window, LPWSTR out, int size) { return ours(window) ? give(titleOf(window), out, size) : 0; }

BOOL GetClientRect(HWND window, LPRECT out) {
    if (!ours(window) || !out) return FALSE;
    *out = screen();
    return TRUE;
}

BOOL GetWindowRect(HWND window, LPRECT out) { return GetClientRect(window, out); }

BOOL ClientToScreen(HWND window, LPPOINT point) { return ours(window) && point; }

BOOL ScreenToClient(HWND window, LPPOINT point) { return ours(window) && point; }

LONG GetWindowLongW(HWND window, int index) { return ours(window) ? static_cast<LONG>(styleOf(window, index)) : 0; }

LONG_PTR GetWindowLongPtrW(HWND window, int index) { return ours(window) ? styleOf(window, index) : 0; }

// a window's procedure is the layer's: nothing goes in front of it
LONG_PTR SetWindowLongPtrW(HWND window, int index, LONG_PTR value) {
    SetLastError(ERROR_ACCESS_DENIED);
    return 0;
}

ULONG_PTR GetClassLongPtrW(HWND window, int index) { return 0; }

LRESULT CallWindowProcW(WNDPROC proc, HWND window, UINT message, WPARAM wparam, LPARAM lparam) { return 0; }

LRESULT DefWindowProcW(HWND window, UINT message, WPARAM wparam, LPARAM lparam) { return 0; }

HANDLE GetPropW(HWND window, LPCWSTR name) { return nullptr; }

BOOL SetPropW(HWND window, LPCWSTR name, HANDLE data) { return denied(); }

HANDLE RemovePropW(HWND window, LPCWSTR name) { return nullptr; }

LONG GetMessageTime() { return static_cast<LONG>(GetTickCount()); }

BOOL GetGUIThreadInfo(DWORD thread, GUITHREADINFO* out) { return denied(); }

DPI_AWARENESS_CONTEXT SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT context) { return nullptr; }

UINT GetRawInputData(HRAWINPUT input, UINT command, LPVOID out, UINT* size, UINT headerSize) {
    SetLastError(ERROR_INVALID_HANDLE);
    return static_cast<UINT>(-1);
}

// ---- the monitor ----------------------------------------------------------------------------------------------------

HMONITOR MonitorFromWindow(HWND window, DWORD flags) {
    return ours(window) || flags != MONITOR_DEFAULTTONULL ? kMonitor : nullptr;
}

BOOL GetMonitorInfoW(HMONITOR monitor, LPMONITORINFO out) {
    if (monitor != kMonitor || !out) return FALSE;
    out->rcMonitor = out->rcWork = screen();
    out->dwFlags = 1;  // MONITORINFOF_PRIMARY
    return TRUE;
}

BOOL SetWindowDisplayAffinity(HWND window, DWORD affinity) { return denied(); }

BOOL GetWindowDisplayAffinity(HWND window, DWORD* affinity) { return denied(); }

// ---- the mouse ------------------------------------------------------------------------------------------------------

BOOL GetCursorPos(LPPOINT out) {
    VhMouse m{};
    m.size = sizeof m;
    if (!out || !getMouseState(&m)) return denied();  // the game isn't in front
    const RECT r = screen();
    out->x = static_cast<LONG>(m.x * static_cast<float>(r.right));
    out->y = static_cast<LONG>(m.y * static_cast<float>(r.bottom));
    return TRUE;
}

BOOL SetCursorPos(int x, int y) { return denied(); }

BOOL ClipCursor(const RECT* rect) { return denied(); }

// never pinned: the whole window
BOOL GetClipCursor(LPRECT out) {
    if (!out) return FALSE;
    *out = screen();
    return TRUE;
}

int ShowCursor(BOOL show) {
    static int count = 0;
    return show ? ++count : --count;
}

HCURSOR SetCursor(HCURSOR cursor) { return nullptr; }

// ---- regions --------------------------------------------------------------------------------------------------------

HRGN CreateRectRgn(int left, int top, int right, int bottom) { return nullptr; }

int CombineRgn(HRGN out, HRGN a, HRGN b, int mode) { return ERROR; }

BOOL EqualRgn(HRGN a, HRGN b) { return FALSE; }

int SetWindowRgn(HWND window, HRGN region, BOOL redraw) { return 0; }

int GetWindowRgn(HWND window, HRGN region) { return ERROR; }

BOOL DeleteObject(HGDIOBJ object) { return FALSE; }

BOOL EqualRect(const RECT* a, const RECT* b) {
    return a && b && a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

// ---- the clipboard ----------------------------------------------------------------------------------------------------

BOOL OpenClipboard(HWND owner) { return denied(); }

BOOL CloseClipboard() { return FALSE; }

BOOL EmptyClipboard() { return FALSE; }

HANDLE GetClipboardData(UINT format) { return nullptr; }

HANDLE SetClipboardData(UINT format, HANDLE data) { return nullptr; }

// ---- opening a file, folder or link -----------------------------------------------------------------------------------

/** the desktop's own program for it (xdg-open), in a process of its own: 33 when it started, as windows' over 32 */
HINSTANCE ShellExecuteW(HWND window, LPCWSTR operation, LPCWSTR file, LPCWSTR parameters, LPCWSTR folder, INT show) {
    if (!file || (operation && wcscmp(operation, L"open") != 0 && wcscmp(operation, L"explore") != 0))
        return reinterpret_cast<HINSTANCE>(static_cast<intptr_t>(kNoAssociation));
    const std::wstring f(file);
    const bool link = f.find(L"://") != std::wstring::npos || f.rfind(L"mailto:", 0) == 0;
    const std::string what = link ? text::utf8(f) : paths::native(file);
    // sh puts xdg-open behind it and ends at once, so it is waited for here and leaves nothing behind
    const char* argv[] = {"sh", "-c", "xdg-open \"$1\" >/dev/null 2>&1 &", "sh", what.c_str(), nullptr};
    pid_t pid = 0;
    if (posix_spawnp(&pid, "sh", nullptr, nullptr, const_cast<char* const*>(argv), environ) != 0)
        return reinterpret_cast<HINSTANCE>(static_cast<intptr_t>(ERROR_FILE_NOT_FOUND));
    int status = 0;
    waitpid(pid, &status, 0);
    return reinterpret_cast<HINSTANCE>(static_cast<intptr_t>(33));
}
