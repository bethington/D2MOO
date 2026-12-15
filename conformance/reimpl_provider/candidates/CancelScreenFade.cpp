#include "../provider_runtime.h"

// D2MOO_REIMPL_EXPORT: CancelScreenFade
extern "C" void __stdcall CancelScreenFade(void)
{
    void* p = D2MOO_Resolve("g_bFadeState");
    if (!p) return;
    *(uint8_t*)p = 0;
}
