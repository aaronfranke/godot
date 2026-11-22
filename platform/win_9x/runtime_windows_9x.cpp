#include <windows.h>

#if defined(__MINGW32__) && !defined(_WIN64)

#include <cerrno>
#include <cstdint>

class Windows9xThreadRuntime {
public:
	typedef unsigned(__stdcall *ThreadStart)(void *);
	typedef uintptr_t(__cdecl *BeginThreadEx)(void *, unsigned, ThreadStart, void *, unsigned, unsigned *);
	typedef BOOL(WINAPI *SetProcessAffinity)(HANDLE, DWORD_PTR);
	typedef BOOL(WINAPI *HandleInformation)(HANDLE, LPDWORD);

	static uintptr_t __cdecl begin_thread(void *const p_security, const unsigned p_stack_size, const ThreadStart p_start,
			void *const p_argument, const unsigned p_flags, unsigned *const p_thread_id) {
		const HMODULE crt = GetModuleHandleA("msvcrt.dll");
		const auto original = crt ? reinterpret_cast<BeginThreadEx>(reinterpret_cast<void *>(GetProcAddress(crt, "_beginthreadex"))) : nullptr;
		if (original == nullptr) {
			errno = ENOSYS;
			SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
			return 0;
		}
		// Win9x requires this output pointer. The static winpthreads runtime can pass null.
		unsigned thread_id = 0;
		return original(p_security, p_stack_size, p_start, p_argument, p_flags, p_thread_id ? p_thread_id : &thread_id);
	}

	static BOOL WINAPI set_process_affinity(const HANDLE p_process, const DWORD_PTR p_mask) {
		const HMODULE kernel = GetModuleHandleA("kernel32.dll");
		const auto original = reinterpret_cast<SetProcessAffinity>(reinterpret_cast<void *>(GetProcAddress(kernel, "SetProcessAffinityMask")));
		if (original != nullptr) {
			return original(p_process, p_mask);
		}
		// Winpthreads references this from its thread unit even when affinity is
		// unused. Windows 95 has no affinity API; report that without blocking startup.
		SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
		return FALSE;
	}

	static BOOL WINAPI get_handle_information(const HANDLE p_handle, const LPDWORD p_flags) {
		const HMODULE kernel = GetModuleHandleA("kernel32.dll");
		const auto original = reinterpret_cast<HandleInformation>(reinterpret_cast<void *>(GetProcAddress(kernel, "GetHandleInformation")));
		if (original != nullptr) {
			const BOOL result = original(p_handle, p_flags);
			if (result || GetLastError() != ERROR_CALL_NOT_IMPLEMENTED) {
				return result;
			}
		}
		// Winpthreads 13 checks thread handles with this NT API before joining or
		// detaching; winpthreads 14 no longer does. Windows 9x lacks the API. A
		// zero-timeout wait has no effect on thread handles and fails on invalid ones.
		if (p_flags == nullptr) {
			SetLastError(ERROR_INVALID_PARAMETER);
			return FALSE;
		}
		if (WaitForSingleObject(p_handle, 0) == WAIT_FAILED) {
			return FALSE;
		}
		*p_flags = 0;
		return TRUE;
	}

	typedef BOOL(WINAPI *DebuggerPresent)();

	static BOOL WINAPI is_debugger_present() {
		// Winpthreads 13 imports this API, which Windows 95 lacks. Preserve native
		// debugger detection on later Windows without making it a loader requirement.
		const DWORD previous_error = GetLastError();
		const HMODULE kernel = GetModuleHandleA("kernel32.dll");
		const auto original = kernel != nullptr ? reinterpret_cast<DebuggerPresent>(reinterpret_cast<void *>(GetProcAddress(kernel, "IsDebuggerPresent"))) : nullptr;
		SetLastError(previous_error);
		return original != nullptr ? original() : FALSE;
	}
};

// Resolve only this executable's static compiler-runtime imports. Each wrapper
// forwards to the original DLL export when it is available.
extern "C" {
Windows9xThreadRuntime::BeginThreadEx windows9x_beginthreadex_import asm("__imp___beginthreadex") = Windows9xThreadRuntime::begin_thread;
Windows9xThreadRuntime::SetProcessAffinity windows9x_set_process_affinity_import asm("__imp__SetProcessAffinityMask@8") = Windows9xThreadRuntime::set_process_affinity;
Windows9xThreadRuntime::HandleInformation windows9x_get_handle_information_import asm("__imp__GetHandleInformation@8") = Windows9xThreadRuntime::get_handle_information;
Windows9xThreadRuntime::DebuggerPresent windows9x_is_debugger_present_import asm("__imp__IsDebuggerPresent@0") = Windows9xThreadRuntime::is_debugger_present;
}

#endif // defined(__MINGW32__) && !defined(_WIN64)
