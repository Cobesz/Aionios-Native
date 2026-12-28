// SPDX-License-Identifier: GPL-3.0-or-later
// Linux build only: the subset of the Win32 API the runtime calls, implemented over POSIX in
// platform/linux/win32_compat.cpp. This file is included by <windows.h> when the compiler targets Linux; the
// Windows build keeps using the real Windows SDK headers and never sees it.
//
// The shim is an internal implementation detail of the Linux port (ADR 0002): the portable code keeps calling the
// Win32 names it always called, and the few Windows-only backends get Linux implementations in platform/linux/.
// Types and constants match the Windows definitions where the runtime relies on their values (PAGE_*, MEM_*,
// WAIT_*, ERROR_*, FILE_* flags and the exception codes).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <string>
#include <vector>
#include <algorithm>

// ---- calling conventions, declspec and intrinsics ---------------------------------------------------------------
#ifndef __stdcall
#define __stdcall
#endif
#ifndef __cdecl
#define __cdecl
#endif
#ifndef __fastcall
#define __fastcall
#endif
#ifndef __thiscall
#define __thiscall
#endif
#ifndef __declspec
#define __declspec(x)
#endif
#ifndef __forceinline
#define __forceinline inline __attribute__((always_inline))
#endif
#ifndef __debugbreak
#define __debugbreak() __builtin_trap()
#endif
#ifndef WINAPI
#define WINAPI
#endif
#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef CALLBACK
#define CALLBACK
#endif
#ifndef NTAPI
#define NTAPI
#endif
#ifndef PASCAL
#define PASCAL
#endif
#ifndef IN
#define IN
#endif
#ifndef OUT
#define OUT
#endif
#ifndef OPTIONAL
#define OPTIONAL
#endif
#ifndef UNREFERENCED_PARAMETER
#define UNREFERENCED_PARAMETER(P) ((void)(P))
#endif
#ifndef _countof
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#endif
#ifndef ARRAYSIZE
#define ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif
#ifndef DECLSPEC_ALIGN
#define DECLSPEC_ALIGN(n) __attribute__((aligned(n)))
#endif
#ifndef FORCEINLINE
#define FORCEINLINE inline __attribute__((always_inline))
#endif

// ---- basic types ------------------------------------------------------------------------------------------------
typedef char CHAR;
typedef wchar_t WCHAR;
typedef wchar_t OLECHAR;
typedef int16_t SHORT;
typedef uint16_t USHORT;
typedef uint16_t WORD;
typedef uint16_t ATOM;
typedef uint16_t LANGID;
typedef int32_t INT;
typedef uint32_t UINT;
typedef int32_t LONG;
typedef uint32_t ULONG;
typedef int32_t HRESULT;
typedef int32_t LSTATUS;
typedef int64_t LONGLONG;
typedef int64_t LONG64;
typedef int32_t LONG32;
typedef uint64_t ULONGLONG;
typedef unsigned long long DWORDLONG;
typedef uint64_t DWORD64;
typedef uint64_t ULONG64;
typedef uint32_t DWORD;
typedef uint32_t COLORREF;
typedef uint8_t BYTE;
typedef uint8_t UCHAR;
typedef uint8_t BOOLEAN;
typedef int16_t INT16;
typedef uint16_t UINT16;
typedef int32_t INT32;
typedef uint32_t UINT32;
typedef int64_t INT64;
typedef uint64_t UINT64;
typedef int BOOL;
typedef int32_t NTSTATUS;
typedef size_t SIZE_T;
typedef ptrdiff_t SSIZE_T;
typedef uintptr_t ULONG_PTR;
typedef intptr_t LONG_PTR;
typedef uintptr_t DWORD_PTR;
typedef intptr_t INT_PTR;
typedef uintptr_t UINT_PTR;
typedef void VOID;
typedef void* PVOID;
typedef void* LPVOID;
typedef const void* LPCVOID;
typedef const void* PCVOID;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef char* PSTR;
typedef const char* PCSTR;
typedef wchar_t* LPWSTR;
typedef const wchar_t* LPCWSTR;
typedef wchar_t* PWSTR;
typedef const wchar_t* PCWSTR;
typedef unsigned char* LPBYTE;
typedef const unsigned char* LPCBYTE;
typedef uint16_t* LPWORD;
typedef uint32_t* LPDWORD;
typedef int32_t* LPLONG;
typedef int32_t* PLONG;
typedef int* PBOOL;
typedef int* PINT;
typedef int* LPINT;
typedef uint8_t* PBYTE;
typedef uint16_t* PWORD;
typedef wchar_t* PBSTR;
typedef void** PPVOID;
typedef uint64_t* PULONGLONG;
typedef uint64_t* PULONG64;
typedef uint32_t* PUINT;
typedef uint32_t* PULONG;
typedef uint16_t* PUSHORT;
typedef uintptr_t* PULONG_PTR;
typedef uint32_t* PDWORD;
typedef int64_t* PLONG64;
typedef intptr_t* PLONG_PTR;
typedef uintptr_t* PDWORD_PTR;
typedef void* HANDLE;
typedef HANDLE* PHANDLE;
typedef HANDLE* LPHANDLE;
typedef void* HMODULE;
typedef void* HINSTANCE;
typedef void* HWND;
typedef void* HDC;
typedef void* HICON;
typedef void* HCURSOR;
typedef void* HBRUSH;
typedef void* HMENU;
typedef void* HFONT;
typedef void* HBITMAP;
typedef void* HGDIOBJ;
typedef void* HMONITOR;
typedef void* HKEY;
typedef HKEY* PHKEY;
typedef void* PSECURITY_DESCRIPTOR;
typedef intptr_t LRESULT;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef ULONG_PTR LCID;
typedef int errno_t;
typedef WORD LANGID;
typedef intptr_t (CALLBACK* FARPROC)(void);
typedef intptr_t (CALLBACK* PROC)(void);

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

// ---- constants --------------------------------------------------------------------------------------------------
#define MAX_PATH 260
#define ALL_PROCESSOR_GROUPS 0xFFFF
#define MAXIMUM_PROCESSORS 64
#define LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR 0x00000100u
#define LOAD_LIBRARY_SEARCH_APPLICATION_DIR 0x00000200u
#define LOAD_LIBRARY_SEARCH_USER_DIRS 0x00000400u
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800u
#define LOAD_LIBRARY_SEARCH_DEFAULT_DIRS 0x00001000u
#define VK_LBUTTON 0x01
#define VK_RBUTTON 0x02
#define VK_MBUTTON 0x04
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_F1 0x70
#define VK_F2 0x71
#define VK_F3 0x72
#define VK_F4 0x73
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76
#define VK_F8 0x77
#define VK_F9 0x78
#define VK_F10 0x79
#define VK_F11 0x7A
#define VK_F12 0x7B
#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define SM_CXVSCROLL 2
#define SM_CYHSCROLL 3
#define SM_CYCAPTION 4
#define SM_CXBORDER 5
#define SM_CYBORDER 6
#define SM_CXDLGFRAME 7
#define SM_CYDLGFRAME 8
#define SM_CYVTHUMB 9
#define SM_CXHTHUMB 10
#define LR_DEFAULTCOLOR 0x0000u
#define LR_MONOCHROME 0x0001u
#define LR_SHARED 0x8000u
#define WM_SETICON 0x0080u
#define WM_GETICON 0x007Fu
#define ICON_SMALL2 2
#define GCLP_HBRBACKGROUND (-10)
#define GWLP_WNDPROC (-4)
#define GWLP_USERDATA (-21)
#define MAKEINTRESOURCEW(i) ((LPCWSTR)((uintptr_t)((WORD)(i))))
#define MAKEINTRESOURCEA(i) ((LPCSTR)((uintptr_t)((WORD)(i))))
#define RGB(r, g, b) ((COLORREF)(((BYTE)(r) | ((BYTE)((WORD)(g) << 8))) | ((COLORREF)(BYTE)(b) << 16)))
#define FW_DONTCARE 0
#define FW_THIN 100
#define FW_REGULAR 400
#define FW_BOLD 700
#define FW_HEAVY 900
#define FW_BLACK 900
#define DEFAULT_CHARSET 1
#define OUT_DEFAULT_PRECIS 0
#define CLIP_DEFAULT_PRECIS 0
#define ANTIALIASED_QUALITY 4
#define DEFAULT_PITCH 0
#define BLACKNESS 0x00000042u
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define INVALID_FILE_SIZE ((DWORD)0xFFFFFFFF)
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define INFINITE 0xFFFFFFFFu
#define WAIT_OBJECT_0 0u
#define WAIT_ABANDONED_0 0x80u
#define WAIT_ABANDONED 0x80u
#define WAIT_IO_COMPLETION 0xC0u
#define WAIT_TIMEOUT 258u
#define WAIT_FAILED 0xFFFFFFFFu
#define STILL_ACTIVE 259u
#define TLS_OUT_OF_INDEXES 0xFFFFFFFFu

// error codes (the values Windows uses; the runtime logs GetLastError and tests a few by name)
#define ERROR_SUCCESS 0u
#define ERROR_FILE_NOT_FOUND 2u
#define ERROR_PATH_NOT_FOUND 3u
#define ERROR_TOO_MANY_OPEN_FILES 4u
#define ERROR_ACCESS_DENIED 5u
#define ERROR_INVALID_HANDLE 6u
#define ERROR_NOT_ENOUGH_MEMORY 8u
#define ERROR_INVALID_ACCESS 12u
#define ERROR_INVALID_DATA 13u
#define ERROR_OUTOFMEMORY 14u
#define ERROR_INVALID_DRIVE 15u
#define ERROR_NOT_SAME_DEVICE 17u
#define ERROR_NO_MORE_FILES 18u
#define ERROR_WRITE_PROTECT 19u
#define ERROR_SHARING_VIOLATION 32u
#define ERROR_LOCK_VIOLATION 33u
#define ERROR_HANDLE_EOF 38u
#define ERROR_NOT_SUPPORTED 50u
#define ERROR_MOD_NOT_FOUND 126u
#define ERROR_PROC_NOT_FOUND 127u
#define ERROR_DEV_NOT_EXIST 55u
#define ERROR_FILE_EXISTS 80u
#define ERROR_INVALID_PARAMETER 87u
#define ERROR_BROKEN_PIPE 109u
#define ERROR_BUFFER_OVERFLOW 111u
#define ERROR_DISK_FULL 112u
#define ERROR_INSUFFICIENT_BUFFER 122u
#define ERROR_INVALID_NAME 123u
#define ERROR_DIR_NOT_EMPTY 145u
#define ERROR_ALREADY_EXISTS 183u
#define ERROR_ENVVAR_NOT_FOUND 203u
#define ERROR_MORE_DATA 234u
#define ERROR_NO_MORE_ITEMS 259u
#define ERROR_DIRECTORY 267u
#define ERROR_INVALID_ADDRESS 487u
#define ERROR_OPERATION_ABORTED 995u
#define ERROR_IO_PENDING 997u
#define ERROR_NOACCESS 998u
#define ERROR_STACK_OVERFLOW 1001u
#define ERROR_NO_UNICODE_TRANSLATION 1113u
#define ERROR_NOT_FOUND 1168u
#define ERROR_CANCELLED 1223u
#define ERROR_PRIVILEGE_NOT_HELD 1314u
#define ERROR_NO_SYSTEM_RESOURCES 1450u
#define ERROR_TIMEOUT 1460u
#define ERROR_NOT_ENOUGH_QUOTA 1816u
#define ERROR_MOD_NOT_FOUND 126u
#define ERROR_PROC_NOT_FOUND 127u
#define ERROR_BAD_LENGTH 24u
#define ERROR_BAD_EXE_FORMAT 193u
#define ERROR_SEM_TIMEOUT 121u
#define ERROR_NOT_ALL_ASSIGNED 1300u
#define ERROR_NO_DATA 232u
#define ERROR_INSUFFICIENT_LOGON_INFO 608u
#define ERROR_IO_DEVICE 1117u
#define ERROR_GEN_FAILURE 31u
#define ERROR_BAD_UNIT 20u
#define WAIT_ABANDONED 0x80u
#define WAIT_IO_COMPLETION 0xC0u
#define GR_GDIOBJECTS 0u
#define GR_USEROBJECTS 1u
#define RRF_RT_REG_SZ 0x00000002u
#define RRF_RT_REG_EXPAND_SZ 0x00000004u
#define RRF_RT_REG_BINARY 0x00000008u
#define RRF_RT_REG_DWORD 0x00000010u
#define RRF_RT_REG_QWORD 0x00000020u
#define RRF_RT_ANY 0x0000ffffu
#define RRF_NOEXPAND 0x10000000u
#define WC_ERR_INVALID_CHARS 0x00000080u
#define WC_COMPOSITECHECK 0x00000200u
#define WC_DISCARDNS 0x00000010u
#define WC_SEPCHARS 0x00000020u
#define WC_DEFAULTCHAR 0x00000040u
#define GetFileExInfoStandard 0
#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define E_FAIL ((HRESULT)0x80004005u)
#define E_INVALIDARG ((HRESULT)0x80070057u)
#define E_NOINTERFACE ((HRESULT)0x80004002u)
#define E_NOTIMPL ((HRESULT)0x80004001u)
#define RPC_E_CHANGED_MODE ((HRESULT)0x80010106u)
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#define FAILED(hr) (((HRESULT)(hr)) < 0)
#define COINIT_MULTITHREADED 0x0u
#define COINIT_APARTMENTTHREADED 0x2u
#define COINIT_DISABLE_OLE1DDE 0x4u
#define CLSCTX_INPROC_SERVER 0x1u
#define CLSCTX_ALL 0x17u
#define GUID_DEFINED 1
#define GET_MODULE_HANDLE_EX_FLAG_PIN 0x00000001u
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 0x00000002u
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 0x00000004u
#define PRIMARYLANGID(l) ((WORD)((l) & 0x3ffu))
#define SUBLANGID(l) ((WORD)((l) >> 10))
#define LANG_NEUTRAL 0x00u
#define LANG_ARABIC 0x01u
#define LANG_CHINESE 0x04u
#define LANG_DUTCH 0x13u
#define LANG_ENGLISH 0x09u
#define LANG_FRENCH 0x0cu
#define LANG_GERMAN 0x07u
#define LANG_ITALIAN 0x10u
#define LANG_JAPANESE 0x11u
#define LANG_KOREAN 0x12u
#define LANG_PORTUGUESE 0x16u
#define LANG_RUSSIAN 0x19u
#define LANG_SPANISH 0x0au
#define SUBLANG_NEUTRAL 0x00u
#define SUBLANG_ENGLISH_US 0x01u
#define SUBLANG_ENGLISH_UK 0x02u
#define SUBLANG_ENGLISH_CAN 0x04u
#define SUBLANG_FRENCH 0x01u
#define SUBLANG_FRENCH_CANADIAN 0x03u
#define SUBLANG_GERMAN 0x01u
#define SUBLANG_ITALIAN 0x01u
#define SUBLANG_SPANISH 0x01u
#define SUBLANG_SPANISH_MEXICAN 0x02u
#define SUBLANG_SPANISH_MODERN 0x03u
#define SUBLANG_PORTUGUESE 0x02u
#define SUBLANG_PORTUGUESE_BRAZILIAN 0x01u
#define SUBLANG_CHINESE_TRADITIONAL 0x01u
#define SUBLANG_CHINESE_SIMPLIFIED 0x02u
#define SUBLANG_CHINESE_HONGKONG 0x03u
#define SUBLANG_CHINESE_SINGAPORE 0x04u
#define SUBLANG_CHINESE_MACAU 0x05u
#define SUBLANG_DUTCH 0x01u
#define SUBLANG_RUSSIAN 0x01u
#define SUBLANG_JAPANESE 0x01u
#define SUBLANG_KOREAN 0x01u
#define SUBLANG_ARABIC 0x01u
#define BCRYPT_USE_SYSTEM_PREFERRED_RNG 0x00000002u
#define BCRYPT_SUCCESS(s) (((NTSTATUS)(s)) >= 0)
#define AVRT_PRIORITY_LOW (-1)
#define AVRT_PRIORITY_NORMAL 0
#define AVRT_PRIORITY_HIGH 1
#define AVRT_PRIORITY_CRITICAL 2
#define THREAD_PRIORITY_ERROR_RETURN ((DWORD)0x7FFFFFFF)
#define UNDNAME_NO_ACCESS_SPECIFIERS 0x0080u
#define UNDNAME_NO_MEMBER_TYPE 0x0200u
#define UNDNAME_NO_ALLOCATION_LANGUAGE 0x0010u
#define UNDNAME_COMPLETE 0x0000u
#define STATUS_SUCCESS ((int32_t)0x00000000L)
#define STATUS_INFO_LENGTH_MISMATCH ((int32_t)0xC0000004L)
#define STATUS_BUFFER_TOO_SMALL ((int32_t)0xC0000023L)
#define STATUS_ACCESS_DENIED ((int32_t)0xC0000022L)

// memory
#define MEM_COMMIT 0x00001000u
#define MEM_RESERVE 0x00002000u
#define MEM_DECOMMIT 0x00004000u
#define MEM_RELEASE 0x00008000u
#define MEM_FREE 0x00010000u
#define MEM_PRIVATE 0x00020000u
#define MEM_MAPPED 0x00040000u
#define MEM_RESET 0x00080000u
#define MEM_TOP_DOWN 0x00100000u
#define MEM_WRITE_WATCH 0x00200000u
#define MEM_LARGE_PAGES 0x20000000u
#define PAGE_NOACCESS 0x01u
#define PAGE_READONLY 0x02u
#define PAGE_READWRITE 0x04u
#define PAGE_WRITECOPY 0x08u
#define PAGE_EXECUTE 0x10u
#define PAGE_EXECUTE_READ 0x20u
#define PAGE_EXECUTE_READWRITE 0x40u
#define PAGE_EXECUTE_WRITECOPY 0x80u
#define PAGE_GUARD 0x100u
#define PAGE_NOCACHE 0x200u
#define PAGE_WRITECOMBINE 0x400u
#define SEC_FILE 0x00800000u
#define SEC_IMAGE 0x01000000u
#define SEC_RESERVE 0x04000000u
#define SEC_COMMIT 0x08000000u
#define SEC_NOCACHE 0x10000000u
#define SEC_LARGE_PAGES 0x80000000u
#define FILE_MAP_ALL_ACCESS 0xF001Fu
#define FILE_MAP_READ 0x0004u
#define FILE_MAP_WRITE 0x0002u
#define FILE_MAP_COPY 0x0001u
#define FILE_MAP_EXECUTE 0x0020u
#define WRITE_WATCH_FLAG_RESET 0x01u

// files
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define GENERIC_EXECUTE 0x20000000u
#define GENERIC_ALL 0x10000000u
#define FILE_SHARE_READ 0x00000001u
#define FILE_SHARE_WRITE 0x00000002u
#define FILE_SHARE_DELETE 0x00000004u
#define CREATE_NEW 1u
#define CREATE_ALWAYS 2u
#define OPEN_EXISTING 3u
#define OPEN_ALWAYS 4u
#define TRUNCATE_EXISTING 5u
#define FILE_ATTRIBUTE_READONLY 0x00000001u
#define FILE_ATTRIBUTE_HIDDEN 0x00000002u
#define FILE_ATTRIBUTE_SYSTEM 0x00000004u
#define FILE_ATTRIBUTE_DIRECTORY 0x00000010u
#define FILE_ATTRIBUTE_ARCHIVE 0x00000020u
#define FILE_ATTRIBUTE_DEVICE 0x00000040u
#define FILE_ATTRIBUTE_NORMAL 0x00000080u
#define FILE_ATTRIBUTE_TEMPORARY 0x00000100u
#define FILE_ATTRIBUTE_SPARSE_FILE 0x00000200u
#define FILE_ATTRIBUTE_REPARSE_POINT 0x00000400u
#define FILE_ATTRIBUTE_COMPRESSED 0x00000800u
#define FILE_ATTRIBUTE_OFFLINE 0x00001000u
#define FILE_FLAG_WRITE_THROUGH 0x80000000u
#define FILE_FLAG_OVERLAPPED 0x40000000u
#define FILE_FLAG_NO_BUFFERING 0x20000000u
#define FILE_FLAG_RANDOM_ACCESS 0x10000000u
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000u
#define FILE_FLAG_DELETE_ON_CLOSE 0x04000000u
#define FILE_FLAG_BACKUP_SEMANTICS 0x02000000u
#define FILE_FLAG_OPEN_REPARSE_POINT 0x00200000u
#define FILE_FLAG_OPEN_NO_RECALL 0x00100000u
#define FILE_BEGIN 0u
#define FILE_CURRENT 1u
#define FILE_END 2u
#define MOVEFILE_REPLACE_EXISTING 0x1u
#define MOVEFILE_COPY_ALLOWED 0x2u
#define MOVEFILE_DELAY_UNTIL_REBOOT 0x4u
#define MOVEFILE_WRITE_THROUGH 0x8u
#define FIND_FIRST_EX_LARGE_FETCH 0x2u
#define FILE_NAME_NORMALIZED 0x0u
#define FILE_NAME_OPENED 0x8u
#define VOLUME_NAME_DOS 0x0u
#define VOLUME_NAME_GUID 0x1u
#define VOLUME_NAME_NT 0x2u
#define VOLUME_NAME_NONE 0x4u
#define TH32CS_SNAPHEAPLIST 0x00000001u
#define TH32CS_SNAPPROCESS 0x00000002u
#define TH32CS_SNAPTHREAD 0x00000004u
#define TH32CS_SNAPMODULE 0x00000008u
#define TH32CS_SNAPALL 0x0000000Fu

// threads / sync
#define THREAD_PRIORITY_IDLE -15
#define THREAD_PRIORITY_LOWEST -2
#define THREAD_PRIORITY_BELOW_NORMAL -1
#define THREAD_PRIORITY_NORMAL 0
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_HIGHEST 2
#define THREAD_PRIORITY_TIME_CRITICAL 15
#define CREATE_SUSPENDED 0x00000004u
#define STACK_SIZE_PARAM_IS_A_RESERVATION 0x00010000u
#define DETACHED_PROCESS 0x00000008u
#define CREATE_NEW_PROCESS_GROUP 0x00000200u
#define CREATE_UNICODE_ENVIRONMENT 0x00000400u
#define CREATE_NO_WINDOW 0x08000000u
#define NORMAL_PRIORITY_CLASS 0x00000020u
#define IDLE_PRIORITY_CLASS 0x00000040u
#define HIGH_PRIORITY_CLASS 0x00000080u
#define REALTIME_PRIORITY_CLASS 0x00000100u
#define BELOW_NORMAL_PRIORITY_CLASS 0x00004000u
#define ABOVE_NORMAL_PRIORITY_CLASS 0x00008000u
#define PROCESS_QUERY_INFORMATION 0x0400u
#define PROCESS_SET_INFORMATION 0x0200u
#define PROCESS_TERMINATE 0x0001u
#define PROCESS_VM_READ 0x0010u
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000u
#define THREAD_TERMINATE 0x0001u
#define THREAD_SUSPEND_RESUME 0x0002u
#define THREAD_GET_CONTEXT 0x0008u
#define THREAD_SET_CONTEXT 0x0010u
#define THREAD_SET_INFORMATION 0x0020u
#define THREAD_QUERY_INFORMATION 0x0040u
#define THREAD_SET_LIMITED_INFORMATION 0x0400u
#define THREAD_QUERY_LIMITED_INFORMATION 0x0800u
#define THREAD_ALL_ACCESS 0x1F03FFu
#define SYNCHRONIZE 0x00100000u
#define DUPLICATE_CLOSE_SOURCE 0x00000001u
#define DUPLICATE_SAME_ACCESS 0x00000002u
#define EVENT_MODIFY_STATE 0x0002u
#define MUTEX_MODIFY_STATE 0x0001u
#define SEMAPHORE_MODIFY_STATE 0x0002u
#define CREATE_EVENT_MANUAL_RESET 0x1u
#define CREATE_EVENT_INITIAL_SET 0x2u
#define CREATE_MUTEX_INITIAL_OWNER 0x1u
#define CREATE_WAITABLE_TIMER_MANUAL_RESET 0x1u
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x2u
#define TIMER_ALL_ACCESS 0x1F0003u
#define MAXIMUM_WAIT_OBJECTS 64

// exceptions
#define EXCEPTION_CONTINUE_EXECUTION (-1)
#define EXCEPTION_CONTINUE_SEARCH 0
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_NONCONTINUABLE 0x00000001u
#define EXCEPTION_MAXIMUM_PARAMETERS 15
#define EXCEPTION_ACCESS_VIOLATION 0xC0000005u
#define EXCEPTION_IN_PAGE_ERROR 0xC0000006u
#define EXCEPTION_ILLEGAL_INSTRUCTION 0xC000001Du
#define EXCEPTION_NONCONTINUABLE_EXCEPTION 0xC0000025u
#define EXCEPTION_INVALID_DISPOSITION 0xC0000026u
#define EXCEPTION_ARRAY_BOUNDS_EXCEEDED 0xC000008Cu
#define EXCEPTION_FLT_DIVIDE_BY_ZERO 0xC000008Eu
#define EXCEPTION_INT_DIVIDE_BY_ZERO 0xC0000094u
#define EXCEPTION_PRIV_INSTRUCTION 0xC0000096u
#define EXCEPTION_STACK_OVERFLOW 0xC00000FDu
#define EXCEPTION_SINGLE_STEP 0x80000004u
#define EXCEPTION_BREAKPOINT 0x80000003u
#define CONTEXT_CONTROL 0x00100001u
#define CONTEXT_INTEGER 0x00100002u
#define CONTEXT_SEGMENTS 0x00100004u
#define CONTEXT_FLOATING_POINT 0x00100008u
#define CONTEXT_DEBUG_REGISTERS 0x00100010u
#define CONTEXT_FULL (CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_FLOATING_POINT)
#define CONTEXT_ALL (CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_SEGMENTS | CONTEXT_FLOATING_POINT | CONTEXT_DEBUG_REGISTERS)

// locale / string
#define CP_ACP 0u
#define CP_OEMCP 1u
#define CP_UTF8 65001u
#define MB_PRECOMPOSED 1u
#define MB_ERR_INVALID_CHARS 8u
#define WC_NO_BEST_FIT_CHARS 0x00000400u
#define LOCALE_USER_DEFAULT 0x0400
#define LOCALE_SYSTEM_DEFAULT 0x0800
#define LOCALE_NAME_USER_DEFAULT NULL
#define LOCALE_SYSTEM_DEFAULT_NAME L"!x-sys-default-locale"

// registry
#define HKEY_CLASSES_ROOT ((HKEY)(uintptr_t)0x80000000ull)
#define HKEY_CURRENT_USER ((HKEY)(uintptr_t)0x80000001ull)
#define HKEY_LOCAL_MACHINE ((HKEY)(uintptr_t)0x80000002ull)
#define HKEY_USERS ((HKEY)(uintptr_t)0x80000003ull)
#define KEY_READ 0x20019u
#define KEY_WRITE 0x20006u
#define KEY_QUERY_VALUE 0x0001u
#define REG_SZ 1u
#define REG_EXPAND_SZ 2u
#define REG_BINARY 3u
#define REG_DWORD 4u
#define REG_QWORD 11u

// resources / GUI bits the boot code touches
#define RT_ICON 3
#define RT_GROUP_ICON 14
#define IMAGE_ICON 1
#define LR_LOADFROMFILE 0x0010u
#define LR_DEFAULTSIZE 0x0040u
#define SM_CXICON 11
#define SM_CYICON 12
#define SM_CXSMICON 49
#define SM_CYSMICON 50
#define SM_XVIRTUALSCREEN 76
#define SM_YVIRTUALSCREEN 77
#define SM_CXVIRTUALSCREEN 78
#define SM_CYVIRTUALSCREEN 79
#define SM_CMONITORS 80
#define WHITE_BRUSH 0
#define BLACK_BRUSH 4
#define NULL_BRUSH 5
#define DEFAULT_GUI_FONT 17
#define MB_OK 0x0u
#define MB_ICONERROR 0x10u
#define MB_ICONWARNING 0x30u
#define MB_ICONINFORMATION 0x40u
#define MB_SYSTEMMODAL 0x1000u
#define GWLP_HINSTANCE (-6)
#define GCLP_HICON (-14)
#define GCLP_HICONSM (-34)
#define ICON_SMALL 0
#define ICON_BIG 1
#define MONITORINFOF_PRIMARY 1
#define TIME_ONESHOT 0
#define TIME_PERIODIC 1
#define TIMERR_NOERROR 0
#define DIB_RGB_COLORS 0
#define BI_RGB 0
#define SMTO_ABORTIFHUNG 0x0002u
#define WAIT_FOR_PROCESS_EXIT 0x1000u
#define LOCALE_SISO639LANGNAME 0x00000059
#define LOCALE_SISO3166CTRYNAME 0x0000005A
#define LOCALE_IDEFAULTLANGUAGE 0x00000009
#define LOCALE_IDEFAULTANSICODEPAGE 0x00001004
#define LOCALE_RETURN_NUMBER 0x20000000
#define LCMAP_LOWERCASE 0x00000100u
#define LCMAP_UPPERCASE 0x00000200u
#define LCMAP_SORTKEY 0x00000400u
#define NORM_IGNORECASE 0x00000001u
#define NORM_IGNORENONSPACE 0x00000002u
#define NORM_IGNORESYMBOLS 0x00000004u
#define NORM_IGNOREWIDTH 0x00000008u
#define NORM_IGNOREKANATYPE 0x00010000u
#define CSTR_LESS_THAN 1
#define CSTR_EQUAL 2
#define CSTR_GREATER_THAN 3
#define SORT_EVERY_CLAUSE 0x00000001u
#define SORT_STRINGSORT 0x00001000u
#define FIND_STRINGSORT 0x00001000u
#define TYPE_E_BUFFERTOOSMALL 0x80028016u
#define DISP_E_TYPEMISMATCH 0x80020005u
#define VARIANT_TRUE ((int16_t)-1)
#define VARIANT_FALSE ((int16_t)0)
#define VARTYPE uint16_t
#define VT_EMPTY 0u
#define VT_I2 2u
#define VT_I4 3u
#define VT_BSTR 8u
#define VT_BOOL 11u
#define VT_UI1 17u
#define VT_UI2 18u
#define VT_UI4 19u
#define VT_I8 20u
#define VT_UI8 21u
#define VT_R4 4u
#define VT_R8 5u
#define VT_LPWSTR 31u
#define DATE double

// ---- structures -------------------------------------------------------------------------------------------------
typedef union _LARGE_INTEGER {
    struct {
        DWORD LowPart;
        LONG HighPart;
    };
    LONGLONG QuadPart;
} LARGE_INTEGER, *PLARGE_INTEGER;

typedef union _ULARGE_INTEGER {
    struct {
        DWORD LowPart;
        DWORD HighPart;
    };
    ULONGLONG QuadPart;
} ULARGE_INTEGER, *PULARGE_INTEGER;

typedef struct _FILETIME {
    DWORD dwLowDateTime;
    DWORD dwHighDateTime;
} FILETIME, *PFILETIME, *LPFILETIME;

typedef struct _SYSTEMTIME {
    WORD wYear;
    WORD wMonth;
    WORD wDayOfWeek;
    WORD wDay;
    WORD wHour;
    WORD wMinute;
    WORD wSecond;
    WORD wMilliseconds;
} SYSTEMTIME, *PSYSTEMTIME, *LPSYSTEMTIME;

typedef struct _MEMORY_BASIC_INFORMATION {
    PVOID BaseAddress;
    PVOID AllocationBase;
    DWORD AllocationProtect;
    WORD PartitionId;
    SIZE_T RegionSize;
    DWORD State;
    DWORD Protect;
    DWORD Type;
} MEMORY_BASIC_INFORMATION, *PMEMORY_BASIC_INFORMATION;

typedef struct _SYSTEM_INFO {
    union {
        DWORD dwOemId;
        struct {
            WORD wProcessorArchitecture;
            WORD wReserved;
        };
    };
    DWORD dwPageSize;
    LPVOID lpMinimumApplicationAddress;
    LPVOID lpMaximumApplicationAddress;
    DWORD_PTR dwActiveProcessorMask;
    DWORD dwNumberOfProcessors;
    DWORD dwProcessorType;
    DWORD dwAllocationGranularity;
    WORD wProcessorLevel;
    WORD wProcessorRevision;
} SYSTEM_INFO, *LPSYSTEM_INFO;

typedef struct _PROCESSOR_NUMBER {
    WORD Group;
    BYTE Number;
    BYTE Reserved;
} PROCESSOR_NUMBER, *PPROCESSOR_NUMBER;

typedef struct _GROUP_AFFINITY {
    uintptr_t Mask;
    WORD Group;
    WORD Reserved[3];
} GROUP_AFFINITY, *PGROUP_AFFINITY;

typedef struct _PROCESSOR_RELATIONSHIP {
    BYTE Flags;
    BYTE EfficiencyClass;
    BYTE Reserved[20];
    WORD GroupCount;
    GROUP_AFFINITY GroupMask[1];
} PROCESSOR_RELATIONSHIP, *PPROCESSOR_RELATIONSHIP;

typedef struct _PROCESSOR_GROUP_INFO {
    BYTE MaximumProcessorCount;
    BYTE ActiveProcessorCount;
    BYTE Reserved[38];
    uintptr_t ActiveProcessorMask;
} PROCESSOR_GROUP_INFO, *PPROCESSOR_GROUP_INFO;

typedef struct _GROUP_RELATIONSHIP {
    WORD MaximumGroupCount;
    WORD ActiveGroupCount;
    BYTE Reserved[20];
    PROCESSOR_GROUP_INFO GroupInfo[1];
} GROUP_RELATIONSHIP, *PGROUP_RELATIONSHIP;

typedef struct _SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX {
    int Relationship;
    DWORD Size;
    union {
        PROCESSOR_RELATIONSHIP Processor;
        GROUP_RELATIONSHIP Group;
        BYTE Reserved[8];
    };
} SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, *PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX;
#define RelationProcessorCore 0
#define RelationNumaNode 1
#define RelationCache 2
#define RelationProcessorPackage 3
#define RelationGroup 4
#define RelationProcessorDie 5
#define LTP_PC_SMT 0x1

typedef struct _MEMORYSTATUSEX {
    DWORD dwLength;
    DWORD dwMemoryLoad;
    DWORDLONG ullTotalPhys;
    DWORDLONG ullAvailPhys;
    DWORDLONG ullTotalPageFile;
    DWORDLONG ullAvailPageFile;
    DWORDLONG ullTotalVirtual;
    DWORDLONG ullAvailVirtual;
    DWORDLONG ullAvailExtendedVirtual;
} MEMORYSTATUSEX, *LPMEMORYSTATUSEX;

typedef struct _SECURITY_ATTRIBUTES {
    DWORD nLength;
    LPVOID lpSecurityDescriptor;
    BOOL bInheritHandle;
} SECURITY_ATTRIBUTES, *PSECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;

typedef struct _OVERLAPPED {
    ULONG_PTR Internal;
    ULONG_PTR InternalHigh;
    union {
        struct {
            DWORD Offset;
            DWORD OffsetHigh;
        };
        PVOID Pointer;
    };
    HANDLE hEvent;
} OVERLAPPED, *LPOVERLAPPED;

typedef struct _STARTUPINFOW {
    DWORD cb;
    LPWSTR lpReserved;
    LPWSTR lpDesktop;
    LPWSTR lpTitle;
    DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
    WORD wShowWindow, cbReserved2;
    LPBYTE lpReserved2;
    HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOW, *LPSTARTUPINFOW;
typedef STARTUPINFOW STARTUPINFO;
typedef STARTUPINFOW STARTUPINFOA;
typedef LPSTARTUPINFOW LPSTARTUPINFOA;

typedef struct _PROCESS_INFORMATION {
    HANDLE hProcess;
    HANDLE hThread;
    DWORD dwProcessId;
    DWORD dwThreadId;
} PROCESS_INFORMATION, *LPPROCESS_INFORMATION;

typedef struct _WIN32_FILE_ATTRIBUTE_DATA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA, *LPWIN32_FILE_ATTRIBUTE_DATA;

typedef struct _WIN32_FIND_DATAW {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
    DWORD dwReserved0;
    DWORD dwReserved1;
    WCHAR cFileName[MAX_PATH];
    WCHAR cAlternateFileName[14];
} WIN32_FIND_DATAW, *LPWIN32_FIND_DATAW;
typedef struct _WIN32_FIND_DATAA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
    DWORD dwReserved0;
    DWORD dwReserved1;
    CHAR cFileName[MAX_PATH];
    CHAR cAlternateFileName[14];
} WIN32_FIND_DATAA, *LPWIN32_FIND_DATAA;

typedef struct _BY_HANDLE_FILE_INFORMATION {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD dwVolumeSerialNumber;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
    DWORD nNumberOfLinks;
    DWORD nFileIndexHigh;
    DWORD nFileIndexLow;
} BY_HANDLE_FILE_INFORMATION, *LPBY_HANDLE_FILE_INFORMATION;

typedef struct _THREADENTRY32 {
    DWORD dwSize;
    DWORD cntUsage;
    DWORD th32ThreadID;
    DWORD th32OwnerProcessID;
    LONG tpBasePri;
    LONG tpDeltaPri;
    DWORD dwFlags;
} THREADENTRY32, *LPTHREADENTRY32;

typedef struct _PROCESSENTRY32W {
    DWORD dwSize;
    DWORD cntUsage;
    DWORD th32ProcessID;
    ULONG_PTR th32DefaultHeapID;
    DWORD th32ModuleID;
    DWORD cntThreads;
    DWORD th32ParentProcessID;
    LONG pcPriClassBase;
    DWORD dwFlags;
    WCHAR szExeFile[MAX_PATH];
} PROCESSENTRY32W, *LPPROCESSENTRY32W;

typedef struct _PROCESS_MEMORY_COUNTERS {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
} PROCESS_MEMORY_COUNTERS, *PPROCESS_MEMORY_COUNTERS;
typedef struct _PROCESS_MEMORY_COUNTERS_EX {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
    SIZE_T PrivateUsage;
} PROCESS_MEMORY_COUNTERS_EX, *PPROCESS_MEMORY_COUNTERS_EX;

typedef struct _RECT {
    LONG left, top, right, bottom;
} RECT, *PRECT, *LPRECT;
typedef struct _POINT {
    LONG x, y;
} POINT, *PPOINT, *LPPOINT;
typedef struct tagSIZE {
    LONG cx, cy;
} SIZE, *PSIZE, *LPSIZE;

typedef struct _BITMAPINFOHEADER {
    DWORD biSize;
    LONG biWidth;
    LONG biHeight;
    WORD biPlanes;
    WORD biBitCount;
    DWORD biCompression;
    DWORD biSizeImage;
    LONG biXPelsPerMeter;
    LONG biYPelsPerMeter;
    DWORD biClrUsed;
    DWORD biClrImportant;
} BITMAPINFOHEADER, *LPBITMAPINFOHEADER;
typedef struct _RGBQUAD {
    BYTE rgbBlue, rgbGreen, rgbRed, rgbReserved;
} RGBQUAD, *LPRGBQUAD;
typedef struct _BITMAPINFO {
    BITMAPINFOHEADER bmiHeader;
    RGBQUAD bmiColors[1];
} BITMAPINFO, *LPBITMAPINFO;

typedef intptr_t (CALLBACK* WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef uint32_t (CALLBACK* LPTHREAD_START_ROUTINE)(LPVOID);
typedef void (CALLBACK* TIMEPROC)(UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
typedef void (CALLBACK* WAITORTIMERCALLBACK)(PVOID, BOOLEAN);

typedef struct _M128A {
    ULONGLONG Low;
    LONGLONG High;
} M128A, *PM128A;

typedef struct __attribute__((aligned(16))) _CONTEXT {
    DWORD64 P1Home, P2Home, P3Home, P4Home, P5Home, P6Home;
    DWORD ContextFlags;
    DWORD MxCsr;
    WORD SegCs, SegDs, SegEs, SegFs, SegGs, SegSs;
    DWORD EFlags;
    DWORD64 Dr0, Dr1, Dr2, Dr3, Dr6, Dr7;
    DWORD64 Rax, Rcx, Rdx, Rbx, Rsp, Rbp, Rsi, Rdi, R8, R9, R10, R11, R12, R13, R14, R15;
    DWORD64 Rip;
    M128A Xmm0, Xmm1, Xmm2, Xmm3, Xmm4, Xmm5, Xmm6, Xmm7, Xmm8, Xmm9, Xmm10, Xmm11, Xmm12, Xmm13, Xmm14, Xmm15;
} CONTEXT, *PCONTEXT, *LPCONTEXT;

typedef struct _EXCEPTION_RECORD {
    DWORD ExceptionCode;
    DWORD ExceptionFlags;
    struct _EXCEPTION_RECORD* ExceptionRecord;
    PVOID ExceptionAddress;
    DWORD NumberParameters;
    ULONG_PTR ExceptionInformation[EXCEPTION_MAXIMUM_PARAMETERS];
} EXCEPTION_RECORD, *PEXCEPTION_RECORD;

typedef struct _EXCEPTION_POINTERS {
    PEXCEPTION_RECORD ExceptionRecord;
    PCONTEXT ContextRecord;
} EXCEPTION_POINTERS, *PEXCEPTION_POINTERS;

typedef LONG(CALLBACK* PVECTORED_EXCEPTION_HANDLER)(EXCEPTION_POINTERS*);
typedef LONG(CALLBACK* LPTOP_LEVEL_EXCEPTION_FILTER)(EXCEPTION_POINTERS*);

// Opaque synchronisation object layouts: zero-initialised storage, lazily allocated by the API.
typedef struct _SRWLOCK {
    void* p;
} SRWLOCK, *PSRWLOCK;
#define SRWLOCK_INIT { nullptr }
typedef SRWLOCK RTL_SRWLOCK;
#define RTL_SRWLOCK_INIT SRWLOCK_INIT
typedef struct _CONDITION_VARIABLE {
    void* p;
} CONDITION_VARIABLE, *PCONDITION_VARIABLE;
#define CONDITION_VARIABLE_INIT { nullptr }
#define CONDITION_VARIABLE_LOCKMODE_SHARED 0x1u
typedef CONDITION_VARIABLE RTL_CONDITION_VARIABLE;
#define RTL_CONDITION_VARIABLE_INIT CONDITION_VARIABLE_INIT
typedef struct _RTL_CRITICAL_SECTION {
    void* p;
} CRITICAL_SECTION, *PCRITICAL_SECTION, *LPCRITICAL_SECTION;
#define CRITICAL_SECTION_INIT { nullptr }
typedef struct _INIT_ONCE {
    void* p;
} INIT_ONCE, *PINIT_ONCE, *LPINIT_ONCE;
#define INIT_ONCE_STATIC_INIT { nullptr }

// COM/VARIANT minimal types for the few services that mention them
typedef struct _NxrtGUID {
    uint32_t Data1;
    uint16_t Data2;
    uint16_t Data3;
    uint8_t Data4[8];
} GUID, *LPGUID, *REFGUID;
typedef struct tagVARIANT {
    union {
        uint16_t vt;
        char pad[32];
        int64_t llVal;
        uint64_t ullVal;
        double dblVal;
        int16_t boolVal;
        int32_t longVal;
        wchar_t* bstrVal;
        void* p;
    };
} VARIANT, *LPVARIANT, *VARIANTARG;
typedef struct _PROPVARIANT {
    union {
        uint16_t vt;
        char pad[32];
        uint64_t ullVal;
        uint32_t ulVal;
    };
} PROPVARIANT, *LPPROPVARIANT;
typedef struct _BSTR { wchar_t* str; } *BSTR;

// ---- function declarations --------------------------------------------------------------------------------------
extern "C" {

// errors
DWORD GetLastError(void);
void SetLastError(DWORD err);

// memory
LPVOID VirtualAlloc(LPVOID addr, SIZE_T size, DWORD type, DWORD protect);
LPVOID VirtualAllocEx(HANDLE proc, LPVOID addr, SIZE_T size, DWORD type, DWORD protect);
BOOL VirtualFree(LPVOID addr, SIZE_T size, DWORD type);
BOOL VirtualProtect(LPVOID addr, SIZE_T size, DWORD protect, PDWORD old);
BOOL VirtualProtectEx(HANDLE proc, LPVOID addr, SIZE_T size, DWORD protect, PDWORD old);
SIZE_T VirtualQuery(LPCVOID addr, PMEMORY_BASIC_INFORMATION mbi, SIZE_T len);
BOOL VirtualLock(LPVOID addr, SIZE_T size);
BOOL VirtualUnlock(LPVOID addr, SIZE_T size);
BOOL FlushInstructionCache(HANDLE proc, LPCVOID addr, SIZE_T size);
DWORD GetWriteWatch(DWORD flags, PVOID base, SIZE_T size, PVOID* addrs, PULONG_PTR count, PULONG gran);
DWORD ResetWriteWatch(PVOID base, SIZE_T size);
ULONG_PTR GetLargePageMinimum(void);

// handles / files
HANDLE CreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags, HANDLE templ);
HANDLE CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags, HANDLE templ);
BOOL ReadFile(HANDLE f, LPVOID buf, DWORD n, LPDWORD got, LPOVERLAPPED ov);
BOOL WriteFile(HANDLE f, LPCVOID buf, DWORD n, LPDWORD wrote, LPOVERLAPPED ov);
BOOL FlushFileBuffers(HANDLE f);
BOOL SetFilePointerEx(HANDLE f, LARGE_INTEGER dist, PLARGE_INTEGER newpos, DWORD method);
DWORD SetFilePointer(HANDLE f, LONG dist, PLONG high, DWORD method);
BOOL GetFileSizeEx(HANDLE f, PLARGE_INTEGER size);
DWORD GetFileSize(HANDLE f, LPDWORD high);
BOOL SetEndOfFile(HANDLE f);
BOOL GetFileTime(HANDLE f, LPFILETIME creation, LPFILETIME access, LPFILETIME write);
BOOL SetFileTime(HANDLE f, const FILETIME* creation, const FILETIME* access, const FILETIME* write);
BOOL DeleteFileW(LPCWSTR path);
BOOL DeleteFileA(LPCSTR path);
BOOL MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags);
BOOL MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags);
BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL fail_if_exists);
BOOL CopyFileA(LPCSTR from, LPCSTR to, BOOL fail_if_exists);
BOOL CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES sa);
BOOL CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES sa);
BOOL RemoveDirectoryW(LPCWSTR path);
DWORD GetFileAttributesW(LPCWSTR path);
DWORD GetFileAttributesA(LPCSTR path);
BOOL GetFileAttributesExW(LPCWSTR path, int level, LPVOID info);
BOOL SetFileAttributesW(LPCWSTR path, DWORD attr);
HANDLE FindFirstFileW(LPCWSTR spec, LPWIN32_FIND_DATAW data);
HANDLE FindFirstFileA(LPCSTR spec, LPWIN32_FIND_DATAA data);
BOOL FindNextFileW(HANDLE h, LPWIN32_FIND_DATAW data);
BOOL FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA data);
BOOL FindClose(HANDLE h);
DWORD GetFinalPathNameByHandleW(HANDLE h, LPWSTR buf, DWORD cap, DWORD flags);
DWORD GetFullPathNameW(LPCWSTR path, DWORD cap, LPWSTR buf, LPWSTR* part);
DWORD GetFullPathNameA(LPCSTR path, DWORD cap, LPSTR buf, LPSTR* part);
DWORD GetCurrentDirectoryW(DWORD cap, LPWSTR buf);
DWORD GetCurrentDirectoryA(DWORD cap, LPSTR buf);
BOOL SetCurrentDirectoryW(LPCWSTR path);
BOOL SetCurrentDirectoryA(LPCSTR path);
DWORD GetTempPathW(DWORD cap, LPWSTR buf);
DWORD GetTempPathA(DWORD cap, LPSTR buf);
BOOL GetFileInformationByHandle(HANDLE f, LPBY_HANDLE_FILE_INFORMATION info);
HANDLE CreateFileMappingW(HANDLE file, LPSECURITY_ATTRIBUTES sa, DWORD protect, DWORD size_hi, DWORD size_lo, LPCWSTR name);
HANDLE OpenFileMappingW(DWORD access, BOOL inherit, LPCWSTR name);
LPVOID MapViewOfFile(HANDLE section, DWORD access, DWORD off_hi, DWORD off_lo, SIZE_T size);
LPVOID MapViewOfFileEx(HANDLE section, DWORD access, DWORD off_hi, DWORD off_lo, SIZE_T size, LPVOID base);
BOOL UnmapViewOfFile(LPCVOID addr);
BOOL FlushViewOfFile(LPCVOID addr, SIZE_T size);
BOOL CloseHandle(HANDLE h);
BOOL DuplicateHandle(HANDLE src_proc, HANDLE src, HANDLE dst_proc, PHANDLE out, DWORD access, BOOL inherit, DWORD options);

// synchronisation
HANDLE CreateEventW(LPSECURITY_ATTRIBUTES sa, BOOL manual_reset, BOOL initial_state, LPCWSTR name);
HANDLE CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual_reset, BOOL initial_state, LPCSTR name);
HANDLE CreateEventExW(LPSECURITY_ATTRIBUTES sa, LPCWSTR name, DWORD flags, DWORD access);
BOOL SetEvent(HANDLE h);
BOOL ResetEvent(HANDLE h);
BOOL PulseEvent(HANDLE h);
HANDLE CreateMutexW(LPSECURITY_ATTRIBUTES sa, BOOL initial_owner, LPCWSTR name);
HANDLE CreateMutexA(LPSECURITY_ATTRIBUTES sa, BOOL initial_owner, LPCSTR name);
HANDLE CreateMutexExW(LPSECURITY_ATTRIBUTES sa, LPCWSTR name, DWORD flags, DWORD access);
BOOL ReleaseMutex(HANDLE h);
HANDLE CreateSemaphoreW(LPSECURITY_ATTRIBUTES sa, LONG initial, LONG max, LPCWSTR name);
HANDLE CreateSemaphoreA(LPSECURITY_ATTRIBUTES sa, LONG initial, LONG max, LPCSTR name);
BOOL ReleaseSemaphore(HANDLE h, LONG count, PLONG prev);
HANDLE CreateWaitableTimerExW(LPSECURITY_ATTRIBUTES sa, LPCWSTR name, DWORD flags, DWORD access);
HANDLE CreateWaitableTimerW(LPSECURITY_ATTRIBUTES sa, BOOL manual_reset, LPCWSTR name);
BOOL SetWaitableTimer(HANDLE h, const LARGE_INTEGER* due, LONG period, void* completion, LPVOID arg, BOOL resume);
BOOL SetWaitableTimerEx(HANDLE h, const LARGE_INTEGER* due, LONG period, void* completion, LPVOID arg, void* wake, DWORD tolerance);
BOOL CancelWaitableTimer(HANDLE h);
DWORD WaitForSingleObject(HANDLE h, DWORD ms);
DWORD WaitForSingleObjectEx(HANDLE h, DWORD ms, BOOL alertable);
DWORD WaitForMultipleObjects(DWORD count, const HANDLE* handles, BOOL all, DWORD ms);
DWORD WaitForMultipleObjectsEx(DWORD count, const HANDLE* handles, BOOL all, DWORD ms, BOOL alertable);
BOOL SleepConditionVariableSRW(PCONDITION_VARIABLE cv, PSRWLOCK lock, DWORD ms, ULONG flags);
BOOL SleepConditionVariableCS(PCONDITION_VARIABLE cv, PCRITICAL_SECTION cs, DWORD ms);
void InitializeConditionVariable(PCONDITION_VARIABLE cv);
void WakeConditionVariable(PCONDITION_VARIABLE cv);
void WakeAllConditionVariable(PCONDITION_VARIABLE cv);
void InitializeSRWLock(PSRWLOCK lock);
void AcquireSRWLockExclusive(PSRWLOCK lock);
void AcquireSRWLockShared(PSRWLOCK lock);
void ReleaseSRWLockExclusive(PSRWLOCK lock);
void ReleaseSRWLockShared(PSRWLOCK lock);
BOOLEAN TryAcquireSRWLockExclusive(PSRWLOCK lock);
BOOLEAN TryAcquireSRWLockShared(PSRWLOCK lock);
void InitializeCriticalSection(PCRITICAL_SECTION cs);
void InitializeCriticalSectionAndSpinCount(PCRITICAL_SECTION cs, DWORD spin);
void InitializeCriticalSectionEx(PCRITICAL_SECTION cs, DWORD spin, DWORD flags);
void DeleteCriticalSection(PCRITICAL_SECTION cs);
void EnterCriticalSection(PCRITICAL_SECTION cs);
void LeaveCriticalSection(PCRITICAL_SECTION cs);
BOOL TryEnterCriticalSection(PCRITICAL_SECTION cs);
BOOL InitOnceExecuteOnce(PINIT_ONCE once, BOOL(CALLBACK* fn)(PINIT_ONCE, PVOID, PVOID*), PVOID param, PVOID* ctx);
BOOL WaitOnAddress(volatile void* addr, void* compare, SIZE_T size, DWORD ms);
void WakeByAddressSingle(PVOID addr);
void WakeByAddressAll(PVOID addr);

// threads / TLS / processes
HANDLE CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, uint32_t (__stdcall* start)(LPVOID), LPVOID param, DWORD flags, LPDWORD tid);
DWORD ResumeThread(HANDLE h);
DWORD SuspendThread(HANDLE h);
BOOL TerminateThread(HANDLE h, DWORD code);
void ExitThread(DWORD code) __attribute__((noreturn));
DWORD GetThreadId(HANDLE h);
DWORD GetThreadPriority(HANDLE h);
BOOL SetThreadPriority(HANDLE h, int prio);
BOOL SetThreadPriorityBoost(HANDLE h, BOOL disable);
BOOL GetThreadPriorityBoost(HANDLE h, PBOOL disable);
BOOL GetThreadContext(HANDLE h, PCONTEXT ctx);
BOOL SetThreadContext(HANDLE h, const CONTEXT* ctx);
HANDLE OpenThread(DWORD access, BOOL inherit, DWORD tid);
HANDLE GetCurrentThread(void);
HANDLE GetCurrentProcess(void);
DWORD GetCurrentThreadId(void);
DWORD GetCurrentProcessId(void);
BOOL GetExitCodeThread(HANDLE h, LPDWORD code);
BOOL GetExitCodeProcess(HANDLE h, LPDWORD code);
BOOL GetProcessTimes(HANDLE h, PFILETIME creation, PFILETIME exit, PFILETIME kernel, PFILETIME user);
BOOL GetThreadTimes(HANDLE h, PFILETIME creation, PFILETIME exit, PFILETIME kernel, PFILETIME user);
BOOL QueryThreadCycleTime(HANDLE h, PULONGLONG cycles);
BOOL QueryProcessCycleTime(HANDLE h, PULONGLONG cycles);
BOOL GetSystemTimes(PFILETIME idle, PFILETIME kernel, PFILETIME user);
HANDLE OpenProcess(DWORD access, BOOL inherit, DWORD pid);
BOOL TerminateProcess(HANDLE h, UINT code);
void ExitProcess(UINT code) __attribute__((noreturn));
BOOL ReadProcessMemory(HANDLE h, LPCVOID addr, LPVOID buf, SIZE_T size, SIZE_T* read);
BOOL WriteProcessMemory(HANDLE h, LPVOID addr, LPCVOID buf, SIZE_T size, SIZE_T* wrote);
BOOL IsBadReadPtr(LPCVOID addr, UINT_PTR size);
BOOL IsBadWritePtr(LPVOID addr, UINT_PTR size);
BOOL IsBadCodePtr(FARPROC addr);
BOOL GetProcessAffinityMask(HANDLE h, PDWORD_PTR proc, PDWORD_PTR sys);
DWORD_PTR SetThreadAffinityMask(HANDLE h, DWORD_PTR mask);
BOOL SetProcessAffinityMask(HANDLE h, DWORD_PTR mask);
BOOL GetThreadIdealProcessorEx(HANDLE h, PPROCESSOR_NUMBER pn);
BOOL SetThreadIdealProcessorEx(HANDLE h, PPROCESSOR_NUMBER pn, PPROCESSOR_NUMBER prev);
DWORD SetThreadIdealProcessor(HANDLE h, DWORD ideal);
DWORD GetCurrentProcessorNumber(void);
void GetCurrentProcessorNumberEx(PPROCESSOR_NUMBER pn);
BOOL GetLogicalProcessorInformationEx(int relationship, PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX buf, PDWORD len);
BOOL SetPriorityClass(HANDLE h, DWORD cls);
DWORD GetPriorityClass(HANDLE h);
BOOL SetThreadDescription(HANDLE h, LPCWSTR desc);
HRESULT GetThreadDescription(HANDLE h, LPWSTR* desc);
BOOL IsDebuggerPresent(void);
void DebugBreak(void);
BOOL SetThreadStackGuarantee(PULONG size);
void Sleep(DWORD ms);
BOOL SwitchToThread(void);
HANDLE CreateFiber(SIZE_T stack, void (__stdcall* start)(LPVOID), LPVOID param);
LPVOID ConvertThreadToFiber(LPVOID param);
BOOL DeleteFiber(LPVOID fiber);
void SwitchToFiber(LPVOID fiber);
LPVOID GetCurrentFiber(void);
LPVOID GetFiberData(void);
DWORD TlsAlloc(void);
BOOL TlsFree(DWORD index);
LPVOID TlsGetValue(DWORD index);
BOOL TlsSetValue(DWORD index, LPVOID value);
DWORD FlsAlloc(PVOID(CALLBACK* cb)(PVOID));
BOOL FlsFree(DWORD index);
LPVOID FlsGetValue(DWORD index);
BOOL FlsSetValue(DWORD index, LPVOID value);

// time
BOOL QueryPerformanceCounter(PLARGE_INTEGER c);
BOOL QueryPerformanceFrequency(PLARGE_INTEGER f);
ULONGLONG GetTickCount64(void);
DWORD GetTickCount(void);
void GetSystemTimeAsFileTime(PFILETIME ft);
void GetSystemTimePreciseAsFileTime(PFILETIME ft);
void GetSystemTime(LPSYSTEMTIME st);
void GetLocalTime(LPSYSTEMTIME st);
BOOL SystemTimeToFileTime(const SYSTEMTIME* st, PFILETIME ft);
BOOL FileTimeToSystemTime(const FILETIME* ft, LPSYSTEMTIME st);
BOOL FileTimeToLocalFileTime(const FILETIME* ft, PFILETIME local);
BOOL LocalFileTimeToFileTime(const FILETIME* local, PFILETIME ft);
BOOL SystemTimeToTzSpecificLocalTime(const void* tz, const SYSTEMTIME* utc, LPSYSTEMTIME local);
LONG CompareFileTime(const FILETIME* a, const FILETIME* b);
BOOL GetTimeZoneInformation(void* tz);
BOOL GetDynamicTimeZoneInformation(void* tz);
BOOL GetTimeZoneInformationForYear(WORD year, void* dynamic, void* tz);
UINT timeBeginPeriod(UINT ms);
UINT timeEndPeriod(UINT ms);

// strings / locale
int MultiByteToWideChar(UINT cp, DWORD flags, LPCSTR src, int srclen, LPWSTR dst, int dstlen);
int WideCharToMultiByte(UINT cp, DWORD flags, LPCWSTR src, int srclen, LPSTR dst, int dstlen, LPCSTR defchar, BOOL* used);
int lstrlenA(LPCSTR s);
int lstrlenW(LPCWSTR s);
LPSTR lstrcpyA(LPSTR d, LPCSTR s);
LPWSTR lstrcpyW(LPWSTR d, LPCWSTR s);
LPSTR lstrcpynA(LPSTR d, LPCSTR s, int n);
LPWSTR lstrcpynW(LPWSTR d, LPCWSTR s, int n);
LPSTR lstrcatA(LPSTR d, LPCSTR s);
LPWSTR lstrcatW(LPWSTR d, LPCWSTR s);
int lstrcmpA(LPCSTR a, LPCSTR b);
int lstrcmpW(LPCWSTR a, LPCWSTR b);
int lstrcmpiA(LPCSTR a, LPCSTR b);
int lstrcmpiW(LPCWSTR a, LPCWSTR b);
int _stricmp(const char* a, const char* b);
int _strnicmp(const char* a, const char* b, size_t n);
int _wcsicmp(const wchar_t* a, const wchar_t* b);
int _wcsnicmp(const wchar_t* a, const wchar_t* b, size_t n);
wchar_t* _wcsdup(const wchar_t* s);
wchar_t* _wcslwr(wchar_t* s);
long _wcslwr_s(wchar_t* s, size_t cap);
FILE* _wfopen(const wchar_t* path, const wchar_t* mode);
FILE* _wfreopen(const wchar_t* path, const wchar_t* mode, FILE* f);
int _waccess(const wchar_t* path, int mode);
int _wmkdir(const wchar_t* path);
int _wremove(const wchar_t* path);
int _wrename(const wchar_t* from, const wchar_t* to);
int _setmode(int fd, int mode);
WORD LANGIDFROMLCID(LCID lcid);
LANGID GetUserDefaultUILanguage(void);
LANGID GetSystemDefaultUILanguage(void);
LANGID GetUserDefaultLangID(void);
BOOL GetLocaleInfoW(LCID locale, DWORD type, LPWSTR buf, int cap);
BOOL GetLocaleInfoEx(LPCWSTR locale, DWORD type, LPWSTR buf, int cap);
int GetLocaleInfoA(LCID locale, DWORD type, LPSTR buf, int cap);
int GetUserDefaultLocaleName(LPWSTR buf, int cap);
int GetSystemDefaultLocaleName(LPWSTR buf, int cap);
BOOL IsValidLocaleName(LPCWSTR name);
int LCIDToLocaleName(LCID lcid, LPWSTR name, int cap, DWORD flags);
LCID LocaleNameToLCID(LPCWSTR name, DWORD flags);
int GetDateFormatEx(LPCWSTR locale, DWORD flags, const SYSTEMTIME* date, LPCWSTR fmt, LPWSTR out, int cap, LPCWSTR cal);
int GetTimeFormatEx(LPCWSTR locale, DWORD flags, const SYSTEMTIME* t, LPCWSTR fmt, LPWSTR out, int cap);
int CompareStringEx(LPCWSTR locale, DWORD flags, LPCWSTR a, int ca, LPCWSTR b, int cb, void* version, void* reserved, LPARAM param);
int CompareStringW(LCID locale, DWORD flags, LPCWSTR a, int ca, LPCWSTR b, int cb);
int CompareStringOrdinal(LPCWSTR a, int ca, LPCWSTR b, int cb, BOOL ignore_case);
int LCMapStringEx(LPCWSTR locale, DWORD flags, LPCWSTR src, int csrc, LPWSTR dst, int cdst, void* version, void* reserved, LPARAM param);
int LCMapStringW(LCID locale, DWORD flags, LPCWSTR src, int csrc, LPWSTR dst, int cdst);
int GetStringTypeW(DWORD type, LPCWSTR src, int csrc, uint16_t* out);
int FoldStringW(DWORD flags, LPCWSTR src, int csrc, LPWSTR dst, int cdst);

// module / process / environment
HMODULE GetModuleHandleW(LPCWSTR name);
HMODULE GetModuleHandleA(LPCSTR name);
HMODULE GetModuleHandleExW(DWORD flags, LPCWSTR name, HMODULE* out);
HMODULE GetModuleHandleExA(DWORD flags, LPCSTR name, HMODULE* out);
DWORD GetModuleFileNameW(HMODULE mod, LPWSTR buf, DWORD cap);
DWORD GetModuleFileNameA(HMODULE mod, LPSTR buf, DWORD cap);
HMODULE LoadLibraryW(LPCWSTR name);
HMODULE LoadLibraryA(LPCSTR name);
HMODULE LoadLibraryExW(LPCWSTR name, HANDLE file, DWORD flags);
HMODULE LoadLibraryExA(LPCSTR name, HANDLE file, DWORD flags);
BOOL FreeLibrary(HMODULE mod);
FARPROC GetProcAddress(HMODULE mod, LPCSTR name);
LPSTR GetCommandLineA(void);
LPWSTR GetCommandLineW(void);
DWORD GetEnvironmentVariableA(LPCSTR name, LPSTR buf, DWORD cap);
DWORD GetEnvironmentVariableW(LPCWSTR name, LPWSTR buf, DWORD cap);
BOOL SetEnvironmentVariableA(LPCSTR name, LPCSTR val);
BOOL SetEnvironmentVariableW(LPCWSTR name, LPCWSTR val);
DWORD ExpandEnvironmentStringsW(LPCWSTR src, LPWSTR dst, DWORD cap);
DWORD ExpandEnvironmentStringsA(LPCSTR src, LPSTR dst, DWORD cap);
BOOL CreateProcessW(LPCWSTR app, LPWSTR cmdline, LPSECURITY_ATTRIBUTES psa, LPSECURITY_ATTRIBUTES tsa, BOOL inherit,
                    DWORD flags, LPVOID env, LPCWSTR cwd, LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi);
BOOL CreateProcessA(LPCSTR app, LPSTR cmdline, LPSECURITY_ATTRIBUTES psa, LPSECURITY_ATTRIBUTES tsa, BOOL inherit,
                    DWORD flags, LPVOID env, LPCSTR cwd, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi);
DWORD WaitForInputIdle(HANDLE proc, DWORD ms);
void GetStartupInfoW(LPSTARTUPINFOW si);
HANDLE GetStdHandle(DWORD which);
BOOL SetStdHandle(DWORD which, HANDLE h);
BOOL AllocConsole(void);
BOOL FreeConsole(void);
BOOL AttachConsole(DWORD pid);
BOOL SetConsoleCtrlHandler(void* handler, BOOL add);
BOOL SetConsoleMode(HANDLE h, DWORD mode);
BOOL GetConsoleMode(HANDLE h, PDWORD mode);
DWORD GetConsoleOutputCP(void);
BOOL SetConsoleOutputCP(UINT cp);
BOOL WriteConsoleW(HANDLE h, LPCVOID buf, DWORD n, LPDWORD wrote, LPVOID res);
BOOL WriteConsoleA(HANDLE h, LPCVOID buf, DWORD n, LPDWORD wrote, LPVOID res);
BOOL SetConsoleTitleW(LPCWSTR t);
void OutputDebugStringA(LPCSTR s);
void OutputDebugStringW(LPCWSTR s);
int MessageBoxA(HWND h, LPCSTR text, LPCSTR caption, UINT type);
int MessageBoxW(HWND h, LPCWSTR text, LPCWSTR caption, UINT type);
HWND GetForegroundWindow(void);
HWND GetDesktopWindow(void);
BOOL SendMessageW(HWND h, UINT msg, WPARAM wp, LPARAM lp);
LRESULT SendMessageA(HWND h, UINT msg, WPARAM wp, LPARAM lp);
BOOL GetClientRect(HWND h, LPRECT rc);
BOOL GetWindowRect(HWND h, LPRECT rc);
BOOL TextOutW(HDC dc, int x, int y, LPCWSTR text, int count);
BOOL PatBlt(HDC dc, int x, int y, int w, int h, DWORD rop);
BOOL GdiFlush(void);
HICON LoadImageA(HINSTANCE inst, LPCSTR name, UINT type, int cx, int cy, UINT flags);
int _putenv_s(const char* name, const char* value);
const wchar_t* _wgetenv(const wchar_t* name);
void* _aligned_malloc(size_t size, size_t alignment);
void _aligned_free(void* p);
BOOL ScreenToClient(HWND h, LPPOINT p);
BOOL ClientToScreen(HWND h, LPPOINT p);
DWORD GetTempFileNameA(LPCSTR path, LPCSTR prefix, UINT unique, LPSTR out);
BOOL GetThreadGroupAffinity(HANDLE h, PGROUP_AFFINITY ga);
BOOL SetThreadGroupAffinity(HANDLE h, const GROUP_AFFINITY* ga, GROUP_AFFINITY* prev);
DWORD GetActiveProcessorCount(WORD group);
WORD GetActiveProcessorGroupCount(void);
int nxrt_fault_catch(void (*fn)(void*), void* arg);
// 0: failed with the old mapping intact; 1: bound; 2: failed with a dma-buf mapping/state still installed
// (caller must fail the import, keep the BO alive and not fall back to a host-pointer import).
int nxrt_host_dmabuf_bind(uint64_t base, uint64_t size, int fd);
BOOL nxrt_host_dmabuf_unbind(uint64_t base, uint64_t size);
BOOL nxrt_host_dmabuf_overlaps(uint64_t base, uint64_t size);
BOOL nxrt_host_dmabuf_covers(uint64_t base, uint64_t size);
BOOL DeviceIoControl(HANDLE h, DWORD code, LPVOID in, DWORD in_size, LPVOID out, DWORD out_size, LPDWORD returned, LPOVERLAPPED ov);
#define FSCTL_SET_SPARSE 0x000900C4u
extern "C" void nxrt_linux_display_size(int* w, int* h) __attribute__((weak));
HWND GetShellWindow(void);
HWND GetActiveWindow(void);
HWND GetConsoleWindow(void);
BOOL GetCursorPos(LPPOINT p);
BOOL SetCursorPos(int x, int y);
short GetAsyncKeyState(int vk);
short GetKeyState(int vk);
UINT MapVirtualKeyW(UINT code, UINT type);
int GetSystemMetrics(int index);
int GetSystemMetricsForDpi(int index, UINT dpi);
BOOL GetComputerNameW(LPWSTR buf, LPDWORD size);
BOOL GetUserNameW(LPWSTR buf, LPDWORD size);
BOOL GetVolumeInformationW(LPCWSTR root, LPWSTR volume, DWORD vcap, PDWORD serial, PDWORD maxcomp, PDWORD flags, LPWSTR fs, DWORD fcap);
BOOL GetDiskFreeSpaceExW(LPCWSTR path, void* avail, void* total, void* free);
UINT GetDriveTypeW(LPCWSTR root);
UINT GetACP(void);
UINT GetOEMCP(void);
BOOL IsValidCodePage(UINT cp);
void GlobalMemoryStatus(LPVOID lp);
BOOL GlobalMemoryStatusEx(LPMEMORYSTATUSEX ms);
DWORD GetVersion(void);
BOOL GetVersionExW(void* v);
BOOL VerifyVersionInfoW(void* v, DWORD typeMask, ULONGLONG cond);
DWORD GetProcessId(HANDLE h);
DWORD GetProcessIdOfThread(HANDLE h);
BOOL GetProcessHandleCount(HANDLE h, PDWORD count);
BOOL GetGuiResources(HANDLE h, DWORD flags);
BOOL SetProcessWorkingSetSize(HANDLE h, SIZE_T min, SIZE_T max);
DWORD GetTempPathW(DWORD cap, LPWSTR buf);

// system info / topology / process statistics
void GetSystemInfo(LPSYSTEM_INFO info);
void GetNativeSystemInfo(LPSYSTEM_INFO info);
BOOL GetProcessMemoryInfo(HANDLE proc, PPROCESS_MEMORY_COUNTERS c, DWORD cb);
HANDLE CreateToolhelp32Snapshot(DWORD flags, DWORD pid);
BOOL Thread32First(HANDLE snap, LPTHREADENTRY32 e);
BOOL Thread32Next(HANDLE snap, LPTHREADENTRY32 e);
BOOL Process32First(HANDLE snap, LPPROCESSENTRY32W e);
BOOL Process32Next(HANDLE snap, LPPROCESSENTRY32W e);

// exception / crash / diagnostics
PVOID AddVectoredExceptionHandler(ULONG first, PVECTORED_EXCEPTION_HANDLER handler);
ULONG RemoveVectoredExceptionHandler(PVOID handle);
LPTOP_LEVEL_EXCEPTION_FILTER SetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER filter);
void RaiseException(DWORD code, DWORD flags, DWORD nargs, const ULONG_PTR* args);
void RtlCaptureContext(PCONTEXT ctx);
void RaiseFailFastException(PEXCEPTION_RECORD rec, PCONTEXT ctx, DWORD flags);
LONG UnhandledExceptionFilter(PEXCEPTION_POINTERS ep);
BOOL SetThreadErrorMode(DWORD mode, PDWORD old);
DWORD SetErrorMode(DWORD mode);
DWORD GetThreadErrorMode(void);

// extra Win32 names the runtime calls
NTSTATUS BCryptGenRandom(void* alg, uint8_t* buf, uint32_t len, uint32_t flags);
HANDLE AvSetMmThreadCharacteristicsW(LPCWSTR task, PDWORD index);
BOOL AvSetMmThreadPriority(HANDLE h, int prio);
BOOL AvRevertMmThreadCharacteristics(HANDLE h);
HANDLE CreateToolhelp32Snapshot(DWORD flags, DWORD pid);
void CoUninitialize(void);
HRESULT CoInitializeEx(void* reserved, DWORD coinit);
HRESULT CoCreateInstance(const GUID* clsid, void* outer, DWORD ctx, const GUID* iid, void** out);
HRESULT CLSIDFromString(const wchar_t* s, GUID* out);
void CoTaskMemFree(void* p);

// registry / INI
LSTATUS RegOpenKeyExW(HKEY key, LPCWSTR sub, DWORD opts, DWORD access, PHKEY out);
LSTATUS RegQueryValueExW(HKEY key, LPCWSTR name, PDWORD reserved, PDWORD type, LPBYTE data, PDWORD size);
LSTATUS RegGetValueA(HKEY key, LPCSTR sub, LPCSTR name, DWORD flags, PDWORD type, PVOID data, PDWORD size);
LSTATUS RegCloseKey(HKEY key);
DWORD GetPrivateProfileStringA(LPCSTR app, LPCSTR key, LPCSTR def, LPSTR out, DWORD cap, LPCSTR file);
UINT GetPrivateProfileIntA(LPCSTR app, LPCSTR key, INT def, LPCSTR file);
BOOL WritePrivateProfileStringA(LPCSTR app, LPCSTR key, LPCSTR val, LPCSTR file);

// CPU info / intrinsics: the inline implementations live in win32_compat_inline.h (included at the end).
unsigned long long _strtoui64(const char* s, char** end, int base);
long long _strtoi64(const char* s, char** end, int base);
long long _wtoi64(const wchar_t* s);
int _wtoi(const wchar_t* s);
long _wtol(const wchar_t* s);
long long _atoi64(const char* s);

// GDI / icons: the boot code's title/icon calls compile; on Linux they are no-ops or SDL side effects.
HDC GetDC(HWND h);
int ReleaseDC(HWND h, HDC dc);
HDC CreateCompatibleDC(HDC dc);
BOOL DeleteDC(HDC dc);
HBITMAP CreateDIBSection(HDC dc, const BITMAPINFO* info, UINT usage, void** bits, HANDLE section, DWORD offset);
HGDIOBJ SelectObject(HDC dc, HGDIOBJ obj);
BOOL DeleteObject(HGDIOBJ obj);
HGDIOBJ GetStockObject(int obj);
HFONT CreateFontW(int h, int w, int esc, int orient, int weight, DWORD italic, DWORD underline, DWORD strike, DWORD charset,
                  DWORD outprec, DWORD clipprec, DWORD quality, DWORD pitch, LPCWSTR face);
COLORREF SetBkColor(HDC dc, COLORREF c);
COLORREF SetTextColor(HDC dc, COLORREF c);
int SetBkMode(HDC dc, int mode);
HICON LoadImageW(HINSTANCE inst, LPCWSTR name, UINT type, int cx, int cy, UINT flags);
HICON LoadIconW(HINSTANCE inst, LPCWSTR name);
ULONG_PTR SetClassLongPtrW(HWND hwnd, int index, LONG_PTR val);
ULONG_PTR GetClassLongPtrW(HWND hwnd, int index);
BOOL DestroyIcon(HICON icon);
BOOL DrawTextW(HDC dc, LPCWSTR text, int count, LPRECT rect, UINT format);
int FillRect(HDC dc, const RECT* rect, HBRUSH brush);
BOOL EnumDisplayMonitors(HDC dc, const RECT* clip, void* cb, LPARAM data);
BOOL GetMonitorInfoW(HMONITOR mon, void* info);

}  // extern "C"

// C++ convenience overloads: on Linux std::filesystem::path::c_str() is `const char*`, while on Windows the same
// code passes a wide path to the W APIs. These forward the narrow helpers to the wide implementation.
inline std::string nxrt_narrow_w(const std::wstring& w);
inline std::wstring nxrt_widen_s(const std::string& s);

// Interlocked helpers: implemented as inline builtins in win32_compat_inline.h so hot paths inline them.
#include "win32_compat_inline.h"
