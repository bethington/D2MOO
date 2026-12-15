#include "../provider_runtime.h"

// D2MOO_REIMPL_EXPORT: ClearUnitSelectionState
extern "C" void __stdcall ClearUnitSelectionState(void)
{
    int* pTimer = (int*)D2MOO_Resolve("g_dwGroundHoverTimer");
    int* pState = (int*)D2MOO_Resolve("g_dwGroundHoverState");
    if (!pTimer || !pState)
        return;
    *pTimer = 0;
    *pState = 0;
}
