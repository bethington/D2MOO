#include "../provider_runtime.h"

// D2MOO_REIMPL_EXPORT: IsTargetingEnabled
//
// Plate: 4-byte targeting flag at 0x6fbc3a68; decompile uses overlapping symbol
// alias _g_pPlayerName_6fbc3a68 (drop "_" -> "g_pPlayerName_6fbc3a68").
// Assembly: mov ecx,[0x6fbc3a68] ; test ecx,ecx ; setnz al ; ret 0
extern "C" int __stdcall IsTargetingEnabled(void)
{
    void* resolved = D2MOO_Resolve("g_pPlayerName_6fbc3a68");
    if (!resolved) return 0;  // resolver not injected / name unknown
    // g_p prefix -> STEP 1 deref once to land on the flag value.
    char* base = (char*)*(void**)resolved;
    // decompile: return _g_pPlayerName_6fbc3a68 != 0;
    return base != 0;  // bool: 0 -> false; non-zero -> true
}
