//=============================================================================
// compat/windows.h
//
// Minimal Win32 compatibility layer for the Android/POSIX build of regoldsrc.
// It is picked up only on non-Windows hosts (Android via the custom toolchain).
// Everything is mapped onto SDL2 and POSIX where a sane equivalent exists;
// Windows-only facilities (registry) become stubs that fail cleanly.
//
// This header is deliberately self-contained and guard-protected so the
// project's own POSIX definitions in common/port.h keep working.
//=============================================================================
#ifndef REGOLDSRC_COMPAT_WINDOWS_H
#define REGOLDSRC_COMPAT_WINDOWS_H

#ifndef _WIN32

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <unistd.h>
#include <errno.h>
#include <dlfcn.h>
#include <pthread.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <fcntl.h>

// ---------------------------------------------------------------------------
// Basic integer / handle types
// ---------------------------------------------------------------------------
typedef uint8_t   BYTE;
typedef uint16_t  WORD;
typedef uint32_t  DWORD;
typedef int32_t   LONG;
// NOTE: the engine's own tier0/basetypes.h defines ULONG as `unsigned long`
// (which is 64-bit on aarch64). Keep in sync to avoid a conflicting typedef.
typedef unsigned long ULONG;
#ifndef _HEAPOK
#define _HEAPOK 0
#endif
typedef int       BOOL;
typedef unsigned int UINT;
typedef void*     HANDLE;
#ifndef HMODULE
typedef void*     HMODULE;
#endif
typedef void*     HINSTANCE;
typedef void*     HWND;
typedef void*     HDC;
typedef void*     HGLRC;
typedef void*     HKEY;
typedef void*     LPVOID;
typedef const void* LPCVOID;
typedef char      CHAR;
typedef char*     LPSTR;
typedef char*     PCHAR;
typedef const char* LPCSTR;
typedef unsigned char* LPBYTE;
typedef uint64_t  UINT64;
typedef int64_t   INT64;
typedef uint64_t  ULONGLONG;
typedef int64_t   LONGLONG;
typedef uint64_t  SIZE_T;
typedef intptr_t  INT_PTR;
typedef uintptr_t UINT_PTR;
typedef intptr_t  LONG_PTR;
typedef uintptr_t DWORD_PTR;
typedef void*     FARPROC;
typedef int       SOCKET;
typedef void*     PSECURITY_ATTRIBUTES;

typedef wchar_t   WCHAR;
typedef wchar_t*  LPTSTR;
typedef const wchar_t* LPCTSTR;
typedef wchar_t   TCHAR;

#ifndef TRUE
#define TRUE  1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#ifndef MAX_PATH
#define MAX_PATH 260
#endif

// MSVC runtime helpers with POSIX equivalents
#ifndef _unlink
#define _unlink unlink
#endif
#ifndef _stricmp
#define _stricmp strcasecmp
#endif
#ifndef _strnicmp
#define _strnicmp strncasecmp
#endif
#ifndef _strdup
#define _strdup strdup
#endif
#ifndef _atoi64
#define _atoi64 atoll
#endif
#ifndef _chmod
#define _chmod chmod
#endif
typedef char* HPSTR;
static inline void _splitpath(const char* path, char* drive, char* dir, char* fname, char* ext)
{
	if (drive) drive[0] = '\0';
	if (!path) { if (dir) dir[0] = 0; if (fname) fname[0] = 0; if (ext) ext[0] = 0; return; }
	const char* slash = strrchr(path, '/');
	const char* base = slash ? slash + 1 : path;
	const char* dot = strrchr(base, '.');
	if (dir) { size_t n = (size_t)(base - path); memcpy(dir, path, n); dir[n] = '\0'; }
	if (fname) { size_t n = dot ? (size_t)(dot - base) : strlen(base); memcpy(fname, base, n); fname[n] = '\0'; }
	if (ext) { if (dot) strcpy(ext, dot); else ext[0] = '\0'; }
}
#ifndef SteamAPI_UseBreakpadCrashHandler
#define SteamAPI_UseBreakpadCrashHandler(...) ((void)0)
#define SteamAPI_SetBreakpadAppID(...) ((void)0)
#define timeGetTime() ((DWORD)SDL_GetTicks())
#endif

// Windows text macro used widely in this tree
#ifndef EXTERN_C
#ifdef __cplusplus
#define EXTERN_C extern "C"
#else
#define EXTERN_C extern
#endif
#endif

#define MAXBYTE  ((BYTE)0xff)
#define MAXWORD  ((WORD)0xffff)
#define MAXDWORD ((DWORD)0xffffffff)
#define MAXDWORD32 (~(DWORD)0)

#ifndef ARRAYSIZE
#define ARRAYSIZE(a) (sizeof(a)/sizeof((a)[0]))
#endif

// MSVC integer type extensions used throughout the Valve sources.
#ifndef _MSC_VER
#ifndef __int64
#define __int64 long long
#endif
#ifndef __int32
#define __int32 int
#endif
#ifndef __int16
#define __int16 short
#endif
#ifndef __int8
#define __int8 char
#endif
#endif

// MSVC debug-break intrinsic
#ifndef __debugbreak
#define __debugbreak() __builtin_trap()
#endif

// Word/byte packing helpers
#define MAKEWORD(a, b) ((WORD)(((BYTE)((DWORD_PTR)(a) & 0xff)) | ((WORD)((BYTE)((DWORD_PTR)(b) & 0xff))) << 8))
#define MAKELONG(a, b) ((LONG)(((WORD)((DWORD_PTR)(a) & 0xffff)) | ((DWORD)((WORD)((DWORD_PTR)(b) & 0xffff))) << 16))
#define LOWORD(l) ((WORD)((DWORD_PTR)(l) & 0xffff))
#define HIWORD(l) ((WORD)(((DWORD_PTR)(l) >> 16) & 0xffff))
#define LOBYTE(w) ((BYTE)((DWORD_PTR)(w) & 0xff))
#define HIBYTE(w) ((BYTE)(((DWORD_PTR)(w) >> 8) & 0xff))

// Text/type aliases referenced by the WGL loader in qgl.cpp. Only used for
// declarations; the Android build loads GL entry points through SDL_GL.
#ifndef CONST
#define CONST const
#endif
#ifndef WINAPI
#define WINAPI
#endif
#ifndef VOID
#define VOID void
#endif
typedef void* PROC;
typedef float FLOAT;
typedef DWORD COLORREF;
typedef void* LPPIXELFORMATDESCRIPTOR;
typedef void* LPGLYPHMETRICSFLOAT;
typedef void* LPLAYERPLANEDESCRIPTOR;

typedef struct PIXELFORMATDESCRIPTOR_s
{
	WORD  nSize;
	WORD  nVersion;
	DWORD dwFlags;
	BYTE  iPixelType;
	BYTE  cColorBits;
	BYTE  cRedBits, cRedShift, cGreenBits, cGreenShift, cBlueBits, cBlueShift;
	BYTE  cAlphaBits, cAlphaShift;
	BYTE  cAccumBits;
	DWORD cDepthBits;
	DWORD cStencilBits;
	DWORD cAuxBuffers;
	BYTE  iLayerType;
	BYTE  bReserved;
	DWORD dwLayerMask;
	DWORD dwVisibleMask;
	DWORD dwDamageMask;
} PIXELFORMATDESCRIPTOR;

#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_SOCKET       (-1)
#define SOCKET_ERROR         (-1)
#define INFINITE             0xFFFFFFFF
#define WAIT_OBJECT_0        0
#define WAIT_TIMEOUT         258
#define WAIT_FAILED          ((DWORD)0xFFFFFFFF)
#define ERROR_SUCCESS        0
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_MORE_DATA      234

// ---------------------------------------------------------------------------
// Simple structs used by the engine
// ---------------------------------------------------------------------------
typedef union LARGE_INTEGER_u
{
	struct { DWORD LowPart; LONG HighPart; };
	LONGLONG QuadPart;
} LARGE_INTEGER;

typedef struct SYSTEMTIME_s
{
	WORD wYear, wMonth, wDayOfWeek, wDay;
	WORD wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME;

typedef struct FILETIME_s
{
	DWORD dwLowDateTime;
	DWORD dwHighDateTime;
} FILETIME;

typedef struct SYSTEM_INFO_s
{
	WORD  wProcessorArchitecture;
	WORD  wReserved;
	DWORD dwPageSize;
	LPVOID lpMinimumApplicationAddress;
	LPVOID lpMaximumApplicationAddress;
	DWORD_PTR dwActiveProcessorMask;
	DWORD dwNumberOfProcessors;
	DWORD dwProcessorType;
	DWORD dwAllocationGranularity;
	WORD  wProcessorLevel;
	WORD  wProcessorRevision;
} SYSTEM_INFO;

typedef struct MEMORY_BASIC_INFORMATION_s
{
	LPVOID BaseAddress;
	LPVOID AllocationBase;
	DWORD  AllocationProtect;
	SIZE_T RegionSize;
	DWORD  State;
	DWORD  Protect;
	DWORD  Type;
} MEMORY_BASIC_INFORMATION;

typedef struct GUID_s
{
	uint32_t Data1;
	uint16_t Data2;
	uint16_t Data3;
	uint8_t  Data4[8];
} GUID;

// GDI-style geometry / DIB structures. Use the same tag as the engine's
// APIProxy.h so POINT* and struct tagPOINT* are the identical type.
#ifndef REGOLDSRC_TAGPOINT_DEFINED
#define REGOLDSRC_TAGPOINT_DEFINED
typedef struct tagPOINT { int x; int y; } POINT;
#endif
typedef struct RECT_s { int left, right, top, bottom; } RECT;

typedef struct tagRGBTRIPLE
{
	BYTE rgbtBlue;
	BYTE rgbtGreen;
	BYTE rgbtRed;
} RGBTRIPLE;

// Minimal GDI rectangle helpers used by the VGUI surface code.
static inline BOOL IntersectRect(RECT* dst, const RECT* a, const RECT* b)
{
	if ( !dst || !a || !b ) return FALSE;
	int l  = a->left   > b->left   ? a->left   : b->left;
	int t  = a->top    > b->top    ? a->top    : b->top;
	int r  = a->right  < b->right  ? a->right  : b->right;
	int bo = a->bottom < b->bottom ? a->bottom : b->bottom;
	if ( l >= r || t >= bo )
	{
		dst->left = dst->top = dst->right = dst->bottom = 0;
		return FALSE;
	}
	dst->left = l; dst->top = t; dst->right = r; dst->bottom = bo;
	return TRUE;
}
static inline BOOL SetRect(RECT* r, int l, int t, int rr, int b)
{
	if ( !r ) return FALSE;
	r->left = l; r->top = t; r->right = rr; r->bottom = b;
	return TRUE;
}
static inline BOOL EqualRect(const RECT* a, const RECT* b)
{
	return a && b && a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

// DIB structures needed by the software BMP writers (gl_vidnt.cpp etc.).
// vgui_int.cpp defines its own equivalents, and that file skips them on
// Android so these are the ones actually compiled in.
// Windows packs BITMAPFILEHEADER to 2-byte alignment (14 bytes total). Without
// this, the compiler inserted padding before bfSize and bfOffBits, making
// sizeof(BITMAPFILEHEADER) == 20 and breaking every 8-bit BMP loader on
// Android (VGUI "invalid BMP" / "could not load" errors for model and logo
// remap textures).
#pragma pack( push, 2 )
typedef struct BITMAPFILEHEADER_s
{
	WORD  bfType;
	DWORD bfSize;
	WORD  bfReserved1;
	WORD  bfReserved2;
	DWORD bfOffBits;
} BITMAPFILEHEADER;

typedef struct BITMAPINFOHEADER_s
{
	DWORD biSize;
	LONG  biWidth;
	LONG  biHeight;
	WORD  biPlanes;
	WORD  biBitCount;
	DWORD biCompression;
	DWORD biSizeImage;
	LONG  biXPelsPerMeter;
	LONG  biYPelsPerMeter;
	DWORD biClrUsed;
	DWORD biClrImportant;
} BITMAPINFOHEADER;

typedef struct RGBQUAD_s
{
	BYTE rgbBlue;
	BYTE rgbGreen;
	BYTE rgbRed;
	BYTE rgbReserved;
} RGBQUAD;

typedef struct BITMAPINFO_s
{
	BITMAPINFOHEADER bmiHeader;
	RGBQUAD bmiColors[1];
} BITMAPINFO;
#pragma pack( pop )

#define BI_RGB       0
#define BI_BITFIELDS 3

// Audio format description used by the voice code.
typedef struct WAVEFORMATEX_s
{
	WORD  wFormatTag;
	WORD  nChannels;
	DWORD nSamplesPerSec;
	DWORD nAvgBytesPerSec;
	WORD  nBlockAlign;
	WORD  wBitsPerSample;
	WORD  cbSize;
} WAVEFORMATEX;
typedef WAVEFORMATEX* LPWAVEFORMATEX;
#define WAVE_FORMAT_PCM 1

// ---------------------------------------------------------------------------
// GDI font glue. The engine's VGUI surface uses the Win32 font API. On Android
// there is no GDI; these are minimal stubs so the code compiles. A real font
// backend (SDL_ttf/FreeType) still has to be wired in for text rendering.
// ---------------------------------------------------------------------------
typedef void* HFONT;
typedef void* HRGN;
typedef void* HBITMAP;
typedef void* HGDIOBJ;
typedef void* HPEN;
typedef void* HBRUSH;
typedef void* HPALETTE;

#define SYMBOL_CHARSET       2
#define ANSI_CHARSET         0
#define DEFAULT_CHARSET      1
#define OUT_DEFAULT_PRECIS   0
#define CLIP_DEFAULT_PRECIS  0
#define DEFAULT_QUALITY      0
#define DEFAULT_PITCH        0
#define FF_DONTCARE          0
#define TRANSPARENT          1
#define OPAQUE               2
#define TA_LEFT              0
#define TA_TOP               0
#define TA_UPDATECP          1
#define DIB_RGB_COLORS       0

#define RGB(r,g,b) ((DWORD)(((BYTE)(r) | ((WORD)((BYTE)(g)) << 8)) | (((DWORD)(BYTE)(b)) << 16)))

typedef struct tagTEXTMETRICA
{
	LONG tmHeight;
	LONG tmAscent;
	LONG tmDescent;
	LONG tmInternalLeading;
	LONG tmExternalLeading;
	LONG tmAveCharWidth;
	LONG tmMaxCharWidth;
	LONG tmWeight;
	LONG tmOverhang;
	LONG tmDigitizedAspectX;
	LONG tmDigitizedAspectY;
	BYTE tmFirstChar;
	BYTE tmLastChar;
	BYTE tmDefaultChar;
	BYTE tmBreakChar;
	BYTE tmItalic;
	BYTE tmUnderlined;
	BYTE tmStruckOut;
	BYTE tmPitchAndFamily;
	BYTE tmCharSet;
} TEXTMETRIC, *LPTEXTMETRIC;

typedef struct tagABC
{
	int abcA;
	int abcB;
	int abcC;
} ABC, *LPABC;

static inline HDC CreateCompatibleDC(HDC) { return NULL; }
static inline HBITMAP CreateDIBSection(HDC, const BITMAPINFO* pbmi, UINT, void** ppvBits, HANDLE, DWORD)
{
	if ( ppvBits ) *ppvBits = NULL;
	if ( pbmi && ppvBits )
	{
		SIZE_T sz = (SIZE_T)pbmi->bmiHeader.biSizeImage;
		if ( sz == 0 )
			sz = (SIZE_T)pbmi->bmiHeader.biWidth * (SIZE_T)(pbmi->bmiHeader.biHeight < 0 ? -pbmi->bmiHeader.biHeight : pbmi->bmiHeader.biHeight) * 4;
		void* p = calloc(1, sz ? sz : 1);
		if ( ppvBits ) *ppvBits = p;
		return (HBITMAP)p;
	}
	return NULL;
}
static inline HFONT CreateFontA(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCSTR) { return NULL; }
static inline HGDIOBJ SelectObject(HDC, HGDIOBJ o) { return o; }
static inline int SetBkMode(HDC, int m) { return m; }
static inline DWORD SetTextAlign(HDC, DWORD a) { return a; }
static inline DWORD SetTextColor(HDC, DWORD c) { return c; }
static inline BOOL GetTextMetricsA(HDC, TEXTMETRIC* tm) { if ( tm ) memset(tm, 0, sizeof(*tm)); return TRUE; }
static inline BOOL GetCharABCWidthsA(HDC, UINT, UINT, ABC*) { return FALSE; }
static inline HGDIOBJ DeleteObject(HGDIOBJ o)
{
	if ( o ) free(o);
	return NULL;
}
static inline BOOL DeleteDC(HDC) { return TRUE; }
static inline HDC GetDC(HWND) { return NULL; }
static inline int ReleaseDC(HWND, HDC) { return 1; }
static inline DWORD SetBkColor(HDC, DWORD c) { return c; }
static inline BOOL MoveToEx(HDC, int, int, POINT*) { return TRUE; }
static inline BOOL ExtTextOutA(HDC, int, int, UINT, const RECT*, LPCSTR, UINT, const int*) { return FALSE; }
static inline BOOL TextOutA(HDC, int, int, LPCSTR, int) { return FALSE; }

#define CreateFont  CreateFontA
#define GetTextMetrics GetTextMetricsA
// Do not remap GetCharABCWidths: VGUI font classes use that name for their own
// method, and remapping it would produce a mismatched C++ symbol.

// ---------------------------------------------------------------------------
// Critical sections -> pthread recursive mutex
// ---------------------------------------------------------------------------
typedef struct CRITICAL_SECTION_s
{
	pthread_mutex_t m;
} CRITICAL_SECTION;
typedef CRITICAL_SECTION RTL_CRITICAL_SECTION;
typedef CRITICAL_SECTION* LPCRITICAL_SECTION;

static inline void InitializeCriticalSection(CRITICAL_SECTION* cs)
{
	if ( cs )
	{
		pthread_mutexattr_t attr;
		pthread_mutexattr_init(&attr);
		pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
		pthread_mutex_init(&cs->m, &attr);
		pthread_mutexattr_destroy(&attr);
	}
}

static inline void DeleteCriticalSection(CRITICAL_SECTION* cs)
{
	if ( cs )
		pthread_mutex_destroy(&cs->m);
}

static inline void EnterCriticalSection(CRITICAL_SECTION* cs)
{
	if ( cs )
		pthread_mutex_lock(&cs->m);
}

static inline void LeaveCriticalSection(CRITICAL_SECTION* cs)
{
	if ( cs )
		pthread_mutex_unlock(&cs->m);
}

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------
static inline void Sleep(DWORD ms) { SDL_Delay(ms); }
static inline DWORD SleepEx(DWORD ms, BOOL) { SDL_Delay(ms); return 0; }
static inline DWORD GetTickCount(void) { return (DWORD)SDL_GetTicks(); }
static inline ULONGLONG GetTickCount64(void) { return SDL_GetTicks64(); }

static inline BOOL QueryPerformanceCounter(LARGE_INTEGER* c)
{
	if ( c ) c->QuadPart = (LONGLONG)SDL_GetPerformanceCounter();
	return TRUE;
}

static inline BOOL QueryPerformanceFrequency(LARGE_INTEGER* f)
{
	if ( f ) f->QuadPart = (LONGLONG)SDL_GetPerformanceFrequency();
	return TRUE;
}

static inline void GetLocalTime(SYSTEMTIME* st)
{
	time_t t = time(NULL);
	struct tm lt;
	localtime_r(&t, &lt);
	if ( st )
	{
		st->wYear         = (WORD)(lt.tm_year + 1900);
		st->wMonth        = (WORD)(lt.tm_mon + 1);
		st->wDayOfWeek    = (WORD)lt.tm_wday;
		st->wDay          = (WORD)lt.tm_mday;
		st->wHour         = (WORD)lt.tm_hour;
		st->wMinute       = (WORD)lt.tm_min;
		st->wSecond       = (WORD)lt.tm_sec;
		st->wMilliseconds = 0;
	}
}

static inline void GetSystemTime(SYSTEMTIME* st)
{
	time_t t = time(NULL);
	struct tm gt;
	gmtime_r(&t, &gt);
	if ( st )
	{
		st->wYear         = (WORD)(gt.tm_year + 1900);
		st->wMonth        = (WORD)(gt.tm_mon + 1);
		st->wDayOfWeek    = (WORD)gt.tm_wday;
		st->wDay          = (WORD)gt.tm_mday;
		st->wHour         = (WORD)gt.tm_hour;
		st->wMinute       = (WORD)gt.tm_min;
		st->wSecond       = (WORD)gt.tm_sec;
		st->wMilliseconds = 0;
	}
}

static inline BOOL SystemTimeToFileTime(const SYSTEMTIME* st, FILETIME* ft)
{
	if ( !st || !ft ) return FALSE;
	// Unix epoch is 1970; Windows FILETIME counts from 1601 — offset in 100ns.
	struct tm tmv;
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = st->wYear - 1900;
	tmv.tm_mon  = st->wMonth - 1;
	tmv.tm_mday = st->wDay;
	tmv.tm_hour = st->wHour;
	tmv.tm_min  = st->wMinute;
	tmv.tm_sec  = st->wSecond;
	time_t unixTime = timegm(&tmv);
	uint64_t v = ((uint64_t)(unixTime + 11644473600ULL)) * 10000000ULL;
	ft->dwLowDateTime  = (DWORD)(v & 0xFFFFFFFFULL);
	ft->dwHighDateTime = (DWORD)(v >> 32);
	return TRUE;
}

static inline BOOL FileTimeToSystemTime(const FILETIME* ft, SYSTEMTIME* st)
{
	if ( !ft || !st ) return FALSE;
	uint64_t v = ((uint64_t)ft->dwHighDateTime << 32) | ft->dwLowDateTime;
	time_t unixTime = (time_t)(v / 10000000ULL) - 11644473600LL;
	struct tm gt;
	gmtime_r(&unixTime, &gt);
	st->wYear         = (WORD)(gt.tm_year + 1900);
	st->wMonth        = (WORD)(gt.tm_mon + 1);
	st->wDayOfWeek    = (WORD)gt.tm_wday;
	st->wDay          = (WORD)gt.tm_mday;
	st->wHour         = (WORD)gt.tm_hour;
	st->wMinute       = (WORD)gt.tm_min;
	st->wSecond       = (WORD)gt.tm_sec;
	st->wMilliseconds = (WORD)((v % 10000000ULL) / 10000ULL);
	return TRUE;
}

// ---------------------------------------------------------------------------
// Error handling
// ---------------------------------------------------------------------------
static inline DWORD GetLastError(void) { return (DWORD)errno; }
static inline void  SetLastError(DWORD e) { errno = (int)e; }

// ---------------------------------------------------------------------------
// Process / thread identifiers
// ---------------------------------------------------------------------------
#include <sys/syscall.h>
static inline DWORD GetCurrentThreadId(void)
{
	return (DWORD)syscall(SYS_gettid);
}
static inline DWORD GetCurrentProcessId(void) { return (DWORD)getpid(); }

static inline void GetSystemInfo(SYSTEM_INFO* si)
{
	if ( !si ) return;
	memset(si, 0, sizeof(*si));
	long n = sysconf(_SC_NPROCESSORS_ONLN);
	si->dwNumberOfProcessors = (DWORD)(n > 0 ? n : 1);
	long ps = sysconf(_SC_PAGESIZE);
	si->dwPageSize = (DWORD)(ps > 0 ? ps : 4096);
	si->dwAllocationGranularity = si->dwPageSize;
	si->wProcessorArchitecture = 12; // PROCESSOR_ARCHITECTURE_ARM64
}

// ---------------------------------------------------------------------------
// Dynamic library loading -> dlfcn
// ---------------------------------------------------------------------------
static inline HMODULE LoadLibraryA(LPCSTR name)
{
	return (HMODULE)dlopen(name, RTLD_NOW | RTLD_LOCAL);
}
static inline HMODULE LoadLibraryW(const WCHAR* name)
{
	char buf[512];
	if ( !name ) return NULL;
	wcstombs(buf, name, sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = 0;
	return (HMODULE)dlopen(buf, RTLD_NOW | RTLD_LOCAL);
}
#define LoadLibrary LoadLibraryA

static inline FARPROC GetProcAddressImpl(HMODULE mod, LPCSTR name)
{
	return (FARPROC)dlsym((void*)mod, name);
}
#ifndef GetProcAddress
#define GetProcAddress GetProcAddressImpl
#endif
static inline BOOL FreeLibrary(HMODULE mod)
{
	return dlclose((void*)mod) == 0;
}
static inline HMODULE GetModuleHandleA(LPCSTR name)
{
	if ( name )
		return (HMODULE)dlopen(name, RTLD_NOW | RTLD_LOCAL);
	return (HMODULE)dlopen(NULL, RTLD_NOW | RTLD_LOCAL);
}
#define GetModuleHandle GetModuleHandleA

// ---------------------------------------------------------------------------
// Virtual memory -> mmap / mprotect
// ---------------------------------------------------------------------------
#define MEM_COMMIT  0x00001000
#define MEM_RESERVE 0x00002000
#define MEM_RELEASE 0x00008000
#define MEM_DECOMMIT 0x00004000
#define PAGE_READWRITE 0x04
#define PAGE_EXECUTE_READWRITE 0x40
#define PAGE_NOACCESS 0x01

static inline LPVOID VirtualAlloc(LPVOID addr, SIZE_T size, DWORD type, DWORD prot)
{
	int flags = MAP_PRIVATE | MAP_ANONYMOUS;
	int mprot = PROT_READ | PROT_WRITE;
	if ( prot == PAGE_EXECUTE_READWRITE ) mprot = PROT_READ | PROT_WRITE | PROT_EXEC;
	else if ( prot == PAGE_NOACCESS ) mprot = PROT_NONE;
	void* p = mmap(addr, size, mprot, flags, -1, 0);
	return (p == MAP_FAILED) ? NULL : p;
}

static inline BOOL VirtualFree(LPVOID addr, SIZE_T size, DWORD type)
{
	return munmap(addr, size) == 0;
}

static inline BOOL VirtualProtect(LPVOID addr, SIZE_T size, DWORD newProt, DWORD* oldProt)
{
	int mprot = PROT_READ | PROT_WRITE;
	if ( newProt == PAGE_EXECUTE_READWRITE ) mprot = PROT_READ | PROT_WRITE | PROT_EXEC;
	else if ( newProt == PAGE_NOACCESS ) mprot = PROT_NONE;
	(void)oldProt;
	return mprotect((void*)((uintptr_t)addr & ~(uintptr_t)4095), size, mprot) == 0;
}

// ---------------------------------------------------------------------------
// Atomic interlocked ops -> GCC builtins
// ---------------------------------------------------------------------------
static inline LONG InterlockedIncrement(LONG volatile* v) { return __atomic_add_fetch(v, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedDecrement(LONG volatile* v) { return __atomic_sub_fetch(v, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedExchange(LONG volatile* v, LONG n) { return __atomic_exchange_n(v, n, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedExchangeAdd(LONG volatile* v, LONG n) { return __atomic_fetch_add(v, n, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedCompareExchange(LONG volatile* v, LONG n, LONG c) { __atomic_compare_exchange_n(v, &c, n, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); return c; }

// ---------------------------------------------------------------------------
// Debug output
// ---------------------------------------------------------------------------
static inline void OutputDebugStringA(LPCSTR s) { if ( s ) fputs(s, stderr); }
#define OutputDebugString OutputDebugStringA

// ---------------------------------------------------------------------------
// Command line
// ---------------------------------------------------------------------------
static inline LPSTR GetCommandLineA(void) { return (LPSTR)""; }
#define GetCommandLine GetCommandLineA

// ---------------------------------------------------------------------------
// MessageBox -> SDL_ShowSimpleMessageBox
// ---------------------------------------------------------------------------
#define MB_OK              0x00000000
#define MB_OKCANCEL        0x00000001
#define MB_ABORTRETRYIGNORE 0x00000002
#define MB_YESNOCANCEL     0x00000003
#define MB_YESNO           0x00000004
#define MB_RETRYCANCEL     0x00000005
#define MB_ICONHAND        0x00000010
#define MB_ICONERROR       0x00000010
#define MB_ICONQUESTION    0x00000020
#define MB_ICONEXCLAMATION 0x00000030
#define MB_ICONWARNING     0x00000030
#define MB_ICONASTERISK    0x00000040
#define MB_ICONINFORMATION 0x00000040
#define MB_DEFBUTTON1      0x00000000
#define MB_TOPMOST         0x00040000

static inline int MessageBoxA(HWND, LPCSTR text, LPCSTR caption, UINT uType)
{
	Uint32 flags = SDL_MESSAGEBOX_INFORMATION;
	if ( uType & MB_ICONERROR )      flags = SDL_MESSAGEBOX_ERROR;
	else if ( (uType & MB_ICONWARNING) == MB_ICONWARNING ) flags = SDL_MESSAGEBOX_WARNING;

	if ( SDL_Init(SDL_INIT_VIDEO) == 0 )
	{
		SDL_ShowSimpleMessageBox(flags, caption ? caption : "", text ? text : "", NULL);
	}
	else
	{
		fprintf(stderr, "%s: %s\n", caption ? caption : "", text ? text : "");
	}
	return 1;
}
#define MessageBox MessageBoxA

// ---------------------------------------------------------------------------
// Registry: not available on Android. All lookups fail cleanly so the engine
// falls back to its defaults.
// ---------------------------------------------------------------------------
#define HKEY_CLASSES_ROOT  ((HKEY)(uintptr_t)0x80000000)
#define HKEY_CURRENT_USER  ((HKEY)(uintptr_t)0x80000001)
#define HKEY_LOCAL_MACHINE ((HKEY)(uintptr_t)0x80000002)
#define HKEY_USERS         ((HKEY)(uintptr_t)0x80000003)
#define KEY_QUERY_VALUE    0x0001
#define KEY_READ           0x20019
#define REG_SZ             1
#define REG_DWORD          4

static inline LONG RegOpenKeyExA(HKEY, LPCSTR, DWORD, DWORD, HKEY* phkResult)
{
	if ( phkResult ) *phkResult = NULL;
	return ERROR_FILE_NOT_FOUND;
}
static inline LONG RegOpenKeyA(HKEY, LPCSTR, HKEY* phkResult)
{
	if ( phkResult ) *phkResult = NULL;
	return ERROR_FILE_NOT_FOUND;
}
static inline LONG RegQueryValueExA(HKEY, LPCSTR, DWORD*, DWORD*, BYTE*, DWORD*)
{
	return ERROR_FILE_NOT_FOUND;
}
static inline LONG RegQueryValueA(HKEY, LPCSTR, LPSTR, LONG*)
{
	return ERROR_FILE_NOT_FOUND;
}
static inline LONG RegCloseKey(HKEY) { return ERROR_SUCCESS; }
static inline LONG RegCreateKeyExA(HKEY, LPCSTR, DWORD, LPSTR, DWORD, DWORD, PSECURITY_ATTRIBUTES, HKEY* phkResult, DWORD*)
{
	if ( phkResult ) *phkResult = NULL;
	return ERROR_FILE_NOT_FOUND;
}
#define RegOpenKeyEx RegOpenKeyExA
#define RegOpenKey RegOpenKeyA
#define RegQueryValueEx RegQueryValueExA
#define RegQueryValue RegQueryValueA
#define RegCreateKeyEx RegCreateKeyExA

// ---------------------------------------------------------------------------
// Winsock shims (BSD sockets are already available on Android)
// ---------------------------------------------------------------------------
typedef struct WSAData_s { unsigned short wVersion; } WSADATA;
#define WSAStartup(v, d) (0)
#define WSACleanup()     (0)
#define WSAGetLastError() (errno)

static inline int ioctlsocket(SOCKET s, long cmd, unsigned long* argp)
{
	return ioctl(s, (int)cmd, argp);
}
static inline int closesocket(SOCKET s) { return close(s); }
#define FIONBIO 0x5421

// ---------------------------------------------------------------------------
// Threads -> pthreads
// ---------------------------------------------------------------------------
typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);

#define CREATE_SUSPENDED       0x00000004
#define THREAD_PRIORITY_NORMAL 0

struct RegoldsrcThread
{
	pthread_t thread;
	LPTHREAD_START_ROUTINE fn;
	LPVOID arg;
	DWORD  result;
	bool   running;
	bool   detached;
};

static inline void* RegoldsrcThreadTrampoline(void* p)
{
	RegoldsrcThread* t = (RegoldsrcThread*)p;
	t->result = t->fn(t->arg);
	t->running = false;
	return NULL;
}

static inline HANDLE CreateThread(PSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, DWORD* threadId)
{
	RegoldsrcThread* t = (RegoldsrcThread*)calloc(1, sizeof(RegoldsrcThread));
	if ( !t ) return NULL;
	t->fn = fn;
	t->arg = arg;
	t->running = true;
	t->detached = (flags & CREATE_SUSPENDED) == 0;
	if ( pthread_create(&t->thread, NULL, RegoldsrcThreadTrampoline, t) != 0 )
	{
		free(t);
		return NULL;
	}
	if ( threadId ) *threadId = (DWORD)(uintptr_t)t->thread;
	return (HANDLE)t;
}

static inline void CloseHandle(HANDLE h)
{
	if ( !h || h == INVALID_HANDLE_VALUE ) return;
	RegoldsrcThread* t = (RegoldsrcThread*)h;
	if ( t->running )
		pthread_detach(t->thread);
	else
		pthread_join(t->thread, NULL);
	free(t);
}

static inline DWORD WaitForSingleObject(HANDLE h, DWORD ms)
{
	RegoldsrcThread* t = (RegoldsrcThread*)h;
	if ( !t ) return WAIT_FAILED;
	if ( ms == INFINITE )
	{
		pthread_join(t->thread, NULL);
		return WAIT_OBJECT_0;
	}
	// Polling fallback for a bounded wait.
	DWORD waited = 0;
	while ( t->running && waited < ms )
	{
		SDL_Delay(1);
		waited++;
	}
	return t->running ? WAIT_TIMEOUT : WAIT_OBJECT_0;
}

static inline HANDLE CreateEventA(PSECURITY_ATTRIBUTES, BOOL, BOOL, LPCSTR)
{
	int* p = (int*)calloc(1, sizeof(int));
	return (HANDLE)p;
}
static inline HANDLE CreateEvent(PSECURITY_ATTRIBUTES a, BOOL b, BOOL c, LPCSTR d) { return CreateEventA(a, b, c, d); }
static inline BOOL SetEvent(HANDLE h) { if (h) *(int*)h = 1; return TRUE; }
static inline BOOL ResetEvent(HANDLE h) { if (h) *(int*)h = 0; return TRUE; }
static inline BOOL TerminateThread(HANDLE h, DWORD)
{
	(void)h;
	return TRUE;
}

static inline HANDLE CreateMutex(PSECURITY_ATTRIBUTES, BOOL, LPCSTR)
{
	pthread_mutex_t* m = (pthread_mutex_t*)calloc(1, sizeof(pthread_mutex_t));
	if ( !m ) return NULL;
	pthread_mutexattr_t attr;
	pthread_mutexattr_init(&attr);
	pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(m, &attr);
	pthread_mutexattr_destroy(&attr);
	return (HANDLE)m;
}
static inline BOOL ReleaseMutex(HANDLE h)
{
	if ( !h ) return FALSE;
	return pthread_mutex_unlock((pthread_mutex_t*)h) == 0;
}
static inline DWORD WaitForSingleObjectMutex(HANDLE h, DWORD)
{
	if ( !h ) return WAIT_FAILED;
	return pthread_mutex_lock((pthread_mutex_t*)h) == 0 ? WAIT_OBJECT_0 : WAIT_FAILED;
}
#define GetCurrentThreadId_Self ((DWORD)0)

#else // _WIN32
#error "compat/windows.h must only be used on non-Windows builds"
#endif // _WIN32

#endif // REGOLDSRC_COMPAT_WINDOWS_H