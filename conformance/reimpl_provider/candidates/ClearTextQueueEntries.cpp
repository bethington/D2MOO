#include "../provider_runtime.h"

// D2MOO_REIMPL_EXPORT: ClearTextQueueEntries
extern "C" void __stdcall ClearTextQueueEntries(void)
{
    // g_pTextQueueHead (0x6fbc3aa4) is the head pointer of the text queue linked list.
    // The decompile labels it _g_pSubtitleListHead; plate comment confirms it is g_pTextQueueHead.
    // Symbol is a pointer variable (g_p...), so STEP 1: deref resolved address once to get the
    // pointer's VALUE (address of the first entry, or NULL if the queue is empty).
    char* base = (char*)*(void**)D2MOO_Resolve("g_pTextQueueHead");
    if (!base)
        return; // resolver missing or queue already empty -- void fn, nothing to return

    // STEP 2: translate decompile literally -- iVar1 = head; loop clears dwExpireTime (+0x1e),
    // advances via pNext (+0x22); stop when pNext is NULL.
    int iVar1 = (int)(intptr_t)base;
    for (; iVar1 != 0; iVar1 = *(int*)(iVar1 + 0x22)) {
        *(int*)(iVar1 + 0x1e) = 0;
    }
}
