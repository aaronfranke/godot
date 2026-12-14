#pragma once

// MinGW-w64 header declarations missing for the classic Windows NT CPUs.
#if defined(_M_PPC)
#define _PPC_ 1
#elif defined(_M_MRX000)
#define _MIPS_ 1
#elif defined(_M_ALPHA)
#define _ALPHA_ 1
#elif defined(_M_IA64)
#define _IA64_ 1
#else
#error This header is only for the experimental classic NT targets.
#endif

#ifndef RC_INVOKED
// MinGW's C-mode macro adds extern to __forceinline. Restore clang-cl's
// keyword so "static __forceinline" in dependencies remains valid C.
#include <_mingw.h>
#undef __forceinline

typedef struct _CONTEXT CONTEXT, *PCONTEXT;
typedef struct _RUNTIME_FUNCTION RUNTIME_FUNCTION, *PRUNTIME_FUNCTION;

#ifdef __cplusplus
extern "C" {
#endif
__declspec(dllimport) long __stdcall InterlockedIncrement(volatile long *);
__declspec(dllimport) long __stdcall InterlockedDecrement(volatile long *);
__declspec(dllimport) long __stdcall InterlockedExchange(volatile long *, long);
__declspec(dllimport) long __stdcall InterlockedExchangeAdd(volatile long *, long);
__declspec(dllimport) long __stdcall InterlockedCompareExchange(volatile long *, long, long);
#ifdef __cplusplus
}
#endif
#endif
