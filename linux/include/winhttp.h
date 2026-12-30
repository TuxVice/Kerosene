/**
 * winhttp.h for kerosene on linux: no http client yet, so WinHttpOpen fails and kerosene's update and workshop checks
 * report they're offline
 */
#pragma once

#include <windows.h>

typedef void* HINTERNET;
typedef WORD INTERNET_PORT;

#define INTERNET_DEFAULT_HTTPS_PORT 443
#define WINHTTP_ACCESS_TYPE_DEFAULT_PROXY 0
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#define WINHTTP_NO_PROXY_NAME nullptr
#define WINHTTP_NO_PROXY_BYPASS nullptr
#define WINHTTP_NO_REFERER nullptr
#define WINHTTP_DEFAULT_ACCEPT_TYPES nullptr
#define WINHTTP_NO_REQUEST_DATA nullptr
#define WINHTTP_HEADER_NAME_BY_INDEX nullptr
#define WINHTTP_NO_HEADER_INDEX nullptr
#define WINHTTP_FLAG_SECURE 0x00800000
#define WINHTTP_OPTION_DISABLE_FEATURE 63
#define WINHTTP_DISABLE_REDIRECTS 0x00000002
#define WINHTTP_QUERY_CONTENT_LENGTH 5
#define WINHTTP_QUERY_STATUS_CODE 19
#define WINHTTP_QUERY_LOCATION 33
#define WINHTTP_QUERY_ETAG 54
#define WINHTTP_QUERY_FLAG_NUMBER 0x20000000

// unsupported.cpp
HINTERNET WinHttpOpen(LPCWSTR agent, DWORD access, LPCWSTR proxy, LPCWSTR bypass, DWORD flags);
HINTERNET WinHttpConnect(HINTERNET session, LPCWSTR server, INTERNET_PORT port, DWORD reserved);
HINTERNET WinHttpOpenRequest(HINTERNET connection, LPCWSTR verb, LPCWSTR object, LPCWSTR version, LPCWSTR referrer,
                             LPCWSTR* accept, DWORD flags);
BOOL WinHttpSetTimeouts(HINTERNET handle, int resolve, int connect, int send, int receive);
BOOL WinHttpSetOption(HINTERNET handle, DWORD option, LPVOID buffer, DWORD size);
BOOL WinHttpSendRequest(HINTERNET request, LPCWSTR headers, DWORD headersSize, LPVOID optional, DWORD optionalSize,
                        DWORD totalSize, DWORD_PTR context);
BOOL WinHttpReceiveResponse(HINTERNET request, LPVOID reserved);
BOOL WinHttpQueryHeaders(HINTERNET request, DWORD level, LPCWSTR name, LPVOID out, LPDWORD size, LPDWORD index);
BOOL WinHttpReadData(HINTERNET request, LPVOID out, DWORD size, LPDWORD read);
BOOL WinHttpCloseHandle(HINTERNET handle);
