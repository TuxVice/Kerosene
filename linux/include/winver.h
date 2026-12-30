/**
 * winver.h for kerosene on linux: no version resources in linux libraries, so the queries fail
 */
#pragma once

#include <windows.h>

typedef struct tagVS_FIXEDFILEINFO {
    DWORD dwSignature, dwStrucVersion, dwFileVersionMS, dwFileVersionLS, dwProductVersionMS, dwProductVersionLS,
        dwFileFlagsMask, dwFileFlags, dwFileOS, dwFileType, dwFileSubtype, dwFileDateMS, dwFileDateLS;
} VS_FIXEDFILEINFO;

// unsupported.cpp
DWORD GetFileVersionInfoSizeW(LPCWSTR path, LPDWORD handle);
BOOL GetFileVersionInfoW(LPCWSTR path, DWORD handle, DWORD size, LPVOID out);
BOOL VerQueryValueW(LPCVOID block, LPCWSTR sub, LPVOID* out, PUINT size);
