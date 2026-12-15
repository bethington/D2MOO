#include "../provider_runtime.h"

// D2MOO_REIMPL_EXPORT: GetLastError
extern "C" uint32_t __stdcall GetLastError()
{
	// g_dwLastError at 0x6fbcbf88 -- a DWORD scalar (g_dw prefix => data, not pointer),
	// so D2MOO_Resolve returns the address of the symbol directly.
	uint32_t* base = (uint32_t*)D2MOO_Resolve("g_dwLastError_6fbcbf88");
	if (!base)
		return 0xDEADBEEFu; // resolver missing / unknown name -> obvious mismatch sentinel

	return *base;
}
