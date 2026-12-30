// what linux or pengvin keeps from a plugin: each fails as windows does when what it asks for isn't there, so
// kerosene's own way round it runs
//
// the registry (none), other threads' registers and lists of threads and modules (pengvin's to stop and walk), the
// unwind tables of the game's code, other processes, the version resources of dlls, hid devices (pengvin hands every
// pad to ViceHook) and the network (no http client yet)
#include <cstring>

#include <windows.h>
#include <psapi.h>
#include <setupapi.h>
#include <tlhelp32.h>
#include <winhttp.h>
#include <winver.h>
extern "C" {
#include <hidsdi.h>
}

namespace {

constexpr LSTATUS kNoKey = ERROR_FILE_NOT_FOUND;
constexpr NTSTATUS kHidInvalid = static_cast<NTSTATUS>(0xC0110001);  // HIDP_STATUS_INVALID_PREPARSED_DATA

BOOL unsupported() {
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

}  // namespace

// ---- the registry -----------------------------------------------------------------------------------------------------

LSTATUS RegOpenKeyExA(HKEY key, LPCSTR sub, DWORD options, REGSAM access, PHKEY out) {
    if (out) *out = nullptr;
    return kNoKey;
}

LSTATUS RegCreateKeyExA(HKEY key, LPCSTR sub, DWORD reserved, LPSTR cls, DWORD options, REGSAM access,
                        LPSECURITY_ATTRIBUTES security, PHKEY out, LPDWORD disposition) {
    if (out) *out = nullptr;
    return ERROR_ACCESS_DENIED;
}

LSTATUS RegQueryValueExA(HKEY key, LPCSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size) {
    return ERROR_INVALID_HANDLE;
}

LSTATUS RegSetValueExA(HKEY key, LPCSTR name, DWORD reserved, DWORD type, const BYTE* data, DWORD size) {
    return ERROR_INVALID_HANDLE;
}

LSTATUS RegGetValueA(HKEY key, LPCSTR sub, LPCSTR name, DWORD flags, LPDWORD type, PVOID data, LPDWORD size) {
    return kNoKey;
}

LSTATUS RegCloseKey(HKEY key) { return ERROR_INVALID_HANDLE; }

// ---- other threads, unwinding and the debugger --------------------------------------------------------------------------

HANDLE OpenThread(DWORD access, BOOL inherit, DWORD id) {
    SetLastError(ERROR_ACCESS_DENIED);
    return nullptr;
}

DWORD SuspendThread(HANDLE thread) {
    SetLastError(ERROR_ACCESS_DENIED);
    return static_cast<DWORD>(-1);
}

BOOL GetThreadContext(HANDLE thread, PCONTEXT context) { return unsupported(); }

BOOL SetThreadContext(HANDLE thread, const CONTEXT* context) { return unsupported(); }

// no unwind data to walk it with (RtlLookupFunctionEntry finds none): a context of nothing
void RtlCaptureContext(PCONTEXT context) {
    if (context) std::memset(context, 0, sizeof *context);
}

PRUNTIME_FUNCTION RtlLookupFunctionEntry(DWORD64 pc, DWORD64* base, PVOID history) {
    if (base) *base = 0;
    return nullptr;
}

PVOID RtlVirtualUnwind(DWORD type, DWORD64 base, DWORD64 pc, PRUNTIME_FUNCTION entry, PCONTEXT context, PVOID* data,
                       DWORD64* frame, PVOID pointers) {
    return nullptr;
}

BOOLEAN RtlAddFunctionTable(PRUNTIME_FUNCTION table, DWORD count, DWORD64 base) { return FALSE; }

BOOLEAN RtlDeleteFunctionTable(PRUNTIME_FUNCTION table) { return FALSE; }

HANDLE OpenProcess(DWORD access, BOOL inherit, DWORD id) {
    SetLastError(ERROR_ACCESS_DENIED);
    return nullptr;
}

BOOL IsDebuggerPresent() { return FALSE; }

void OutputDebugStringA(LPCSTR text) {}

void OutputDebugStringW(LPCWSTR text) {}

// ---- lists of threads and modules ---------------------------------------------------------------------------------------

HANDLE CreateToolhelp32Snapshot(DWORD flags, DWORD process) {
    SetLastError(ERROR_ACCESS_DENIED);
    return INVALID_HANDLE_VALUE;
}

BOOL Thread32First(HANDLE snapshot, LPTHREADENTRY32 out) { return unsupported(); }

BOOL Thread32Next(HANDLE snapshot, LPTHREADENTRY32 out) { return unsupported(); }

BOOL Module32FirstW(HANDLE snapshot, LPMODULEENTRY32W out) { return unsupported(); }

BOOL Module32NextW(HANDLE snapshot, LPMODULEENTRY32W out) { return unsupported(); }

BOOL QueryWorkingSetEx(HANDLE process, PVOID out, DWORD size) { return unsupported(); }

DWORD GetMappedFileNameW(HANDLE process, LPVOID address, LPWSTR out, DWORD size) { return unsupported(); }

BOOL EnumProcessModules(HANDLE process, HMODULE* out, DWORD size, LPDWORD needed) { return unsupported(); }

BOOL GetModuleInformation(HANDLE process, HMODULE module, LPMODULEINFO out, DWORD size) { return unsupported(); }

DWORD GetModuleBaseNameW(HANDLE process, HMODULE module, LPWSTR out, DWORD size) { return unsupported(); }

// ---- version resources ------------------------------------------------------------------------------------------------

DWORD GetFileVersionInfoSizeW(LPCWSTR path, LPDWORD handle) {
    if (handle) *handle = 0;
    SetLastError(1813);  // ERROR_RESOURCE_TYPE_NOT_FOUND
    return 0;
}

BOOL GetFileVersionInfoW(LPCWSTR path, DWORD handle, DWORD size, LPVOID out) { return unsupported(); }

BOOL VerQueryValueW(LPCVOID block, LPCWSTR sub, LPVOID* out, PUINT size) { return FALSE; }

// ---- devices ------------------------------------------------------------------------------------------------------------

HDEVINFO SetupDiGetClassDevsW(const GUID* guid, LPCWSTR enumerator, HWND parent, DWORD flags) {
    SetLastError(ERROR_ACCESS_DENIED);
    return INVALID_HANDLE_VALUE;
}

BOOL SetupDiEnumDeviceInterfaces(HDEVINFO set, PSP_DEVINFO_DATA info, const GUID* guid, DWORD index,
                                 PSP_DEVICE_INTERFACE_DATA out) {
    SetLastError(ERROR_NO_MORE_ITEMS);
    return FALSE;
}

BOOL SetupDiGetDeviceInterfaceDetailW(HDEVINFO set, PSP_DEVICE_INTERFACE_DATA data,
                                      PSP_DEVICE_INTERFACE_DETAIL_DATA_W out, DWORD size, PDWORD needed,
                                      PSP_DEVINFO_DATA info) {
    return unsupported();
}

BOOL SetupDiDestroyDeviceInfoList(HDEVINFO set) { return TRUE; }

extern "C" {

void HidD_GetHidGuid(GUID* out) {
    if (out) std::memset(out, 0, sizeof *out);
}

BOOLEAN HidD_GetAttributes(HANDLE device, PHIDD_ATTRIBUTES out) { return FALSE; }

BOOLEAN HidD_GetPreparsedData(HANDLE device, PHIDP_PREPARSED_DATA* out) { return FALSE; }

BOOLEAN HidD_FreePreparsedData(PHIDP_PREPARSED_DATA data) { return FALSE; }

NTSTATUS HidP_GetCaps(PHIDP_PREPARSED_DATA data, PHIDP_CAPS out) { return kHidInvalid; }

}  // extern "C"

// ---- the network --------------------------------------------------------------------------------------------------------

HINTERNET WinHttpOpen(LPCWSTR agent, DWORD access, LPCWSTR proxy, LPCWSTR bypass, DWORD flags) {
    SetLastError(ERROR_NOT_SUPPORTED);
    return nullptr;
}

HINTERNET WinHttpConnect(HINTERNET session, LPCWSTR server, INTERNET_PORT port, DWORD reserved) {
    SetLastError(ERROR_INVALID_HANDLE);
    return nullptr;
}

HINTERNET WinHttpOpenRequest(HINTERNET connection, LPCWSTR verb, LPCWSTR object, LPCWSTR version, LPCWSTR referrer,
                             LPCWSTR* accept, DWORD flags) {
    SetLastError(ERROR_INVALID_HANDLE);
    return nullptr;
}

BOOL WinHttpSetTimeouts(HINTERNET handle, int resolve, int connect, int send, int receive) { return unsupported(); }

BOOL WinHttpSetOption(HINTERNET handle, DWORD option, LPVOID buffer, DWORD size) { return unsupported(); }

BOOL WinHttpSendRequest(HINTERNET request, LPCWSTR headers, DWORD headersSize, LPVOID optional, DWORD optionalSize,
                        DWORD totalSize, DWORD_PTR context) {
    return unsupported();
}

BOOL WinHttpReceiveResponse(HINTERNET request, LPVOID reserved) { return unsupported(); }

BOOL WinHttpQueryHeaders(HINTERNET request, DWORD level, LPCWSTR name, LPVOID out, LPDWORD size, LPDWORD index) {
    return unsupported();
}

BOOL WinHttpReadData(HINTERNET request, LPVOID out, DWORD size, LPDWORD read) { return unsupported(); }

BOOL WinHttpCloseHandle(HINTERNET handle) { return handle == nullptr ? FALSE : TRUE; }
