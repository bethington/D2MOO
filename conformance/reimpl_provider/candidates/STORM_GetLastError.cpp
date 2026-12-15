// D2MOO_REIMPL_EXPORT: STORM_GetLastError
#include "../provider_runtime.h"

// StormLib wrapper: returns the last Storm error code stored in the global DWORD.
// Single-instruction leaf: MOV EAX,[g_dwStormLastError]; RET 0x0.
extern "C" uint32_t __stdcall STORM_GetLastError(void)
{
    // &g_dwStormLastError is the DWORD itself (data, not a pointer variable).
    char* base = (char*)D2MOO_Resolve("g_dwStormLastError");
    if (!base)
        return 0xDEADBEEFu; // resolver missing / name unknown -> obvious mismatch

    return *(uint32_t*)base;
}
