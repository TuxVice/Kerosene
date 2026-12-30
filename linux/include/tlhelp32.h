/**
 * tlhelp32.h for kerosene on linux: no snapshots of the game's threads or modules (pengvin keeps them to itself), so
 * CreateToolhelp32Snapshot fails as windows does when it can't make one
 */
#pragma once

#include <windows.h>

#define TH32CS_SNAPHEAPLIST 0x00000001
#define TH32CS_SNAPPROCESS 0x00000002
#define TH32CS_SNAPTHREAD 0x00000004
#define TH32CS_SNAPMODULE 0x00000008
#define TH32CS_SNAPMODULE32 0x00000010
#define MAX_MODULE_NAME32 255

typedef struct tagTHREADENTRY32 {
    DWORD dwSize, cntUsage, th32ThreadID, th32OwnerProcessID;
    LONG tpBasePri, tpDeltaPri;
    DWORD dwFlags;
} THREADENTRY32, *LPTHREADENTRY32;

typedef struct tagMODULEENTRY32W {
    DWORD dwSize, th32ModuleID, th32ProcessID, GlblcntUsage, ProccntUsage;
    BYTE* modBaseAddr;
    DWORD modBaseSize;
    HMODULE hModule;
    WCHAR szModule[MAX_MODULE_NAME32 + 1];
    WCHAR szExePath[MAX_PATH];
} MODULEENTRY32W, *LPMODULEENTRY32W;

// unsupported.cpp
HANDLE CreateToolhelp32Snapshot(DWORD flags, DWORD process);
BOOL Thread32First(HANDLE snapshot, LPTHREADENTRY32 out);
BOOL Thread32Next(HANDLE snapshot, LPTHREADENTRY32 out);
BOOL Module32FirstW(HANDLE snapshot, LPMODULEENTRY32W out);
BOOL Module32NextW(HANDLE snapshot, LPMODULEENTRY32W out);
