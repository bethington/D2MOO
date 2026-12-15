#include "../provider_runtime.h"

// D2MOO_REIMPL_EXPORT: EnableVideoInitialization
extern "C" void __stdcall EnableVideoInitialization()
{
	int* base = (int*)D2MOO_Resolve("g_dwVideoInitEnabled_6fbcc2ec");
	if (!base)
		return;
	*(int*)base = 1;
}
