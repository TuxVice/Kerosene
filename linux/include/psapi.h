/**
 * psapi.h for kerosene on linux: the process's modules and pages, which pengvin keeps to itself (they fail)
 */
#pragma once

#include <windows.h>

typedef union _PSAPI_WORKING_SET_EX_BLOCK {
    ULONG_PTR Flags;
    struct {
        ULONG_PTR Valid : 1;
        ULONG_PTR ShareCount : 3;
        ULONG_PTR Win32Protection : 11;
        ULONG_PTR Shared : 1;
        ULONG_PTR Node : 6;
        ULONG_PTR Locked : 1;
        ULONG_PTR LargePage : 1;
        ULONG_PTR Reserved : 7;
        ULONG_PTR Bad : 1;
        ULONG_PTR ReservedUlong : 32;
    };
} PSAPI_WORKING_SET_EX_BLOCK;

typedef struct _PSAPI_WORKING_SET_EX_INFORMATION {
    PVOID VirtualAddress;
    PSAPI_WORKING_SET_EX_BLOCK VirtualAttributes;
} PSAPI_WORKING_SET_EX_INFORMATION, *PPSAPI_WORKING_SET_EX_INFORMATION;

typedef struct _MODULEINFO {
    LPVOID lpBaseOfDll;
    DWORD SizeOfImage;
    LPVOID EntryPoint;
} MODULEINFO, *LPMODULEINFO;

// unsupported.cpp
BOOL QueryWorkingSetEx(HANDLE process, PVOID out, DWORD size);
DWORD GetMappedFileNameW(HANDLE process, LPVOID address, LPWSTR out, DWORD size);
BOOL EnumProcessModules(HANDLE process, HMODULE* out, DWORD size, LPDWORD needed);
BOOL GetModuleInformation(HANDLE process, HMODULE module, LPMODULEINFO out, DWORD size);
DWORD GetModuleBaseNameW(HANDLE process, HMODULE module, LPWSTR out, DWORD size);
