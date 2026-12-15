// D2MOO_REIMPL_EXPORT: CLIENT_GetLastError
#include "../provider_runtime.h"

// D2MOO_REIMPL_EXPORT: CLIENT_GetLastError
// Returns the last Storm error code (g_dwLastError_6fba16b8).
// Read-only; no parameters.
extern "C" uint32_t __stdcall CLIENT_GetLastError()
{
    // g_dwLastError_6fba16b8 is a data global (starts with g_dw, not g_p),
    // so use the resolver's address directly without an extra dereference.
    uint32_t* base = (uint32_t*)D2MOO_Resolve("g_dwLastError_6fba16b8");
    if (!base)
        return 0xDEADBEEFu; // resolver missing / name unknown -> obvious mismatch
    return *base;
}
