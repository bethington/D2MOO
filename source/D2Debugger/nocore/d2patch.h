// Stand-in used only when D2DEBUGGER_WITH_PATCH_CORE is OFF.
// Declares just what D2Debugger's own sources use; see D2Debugger.nocore.cpp.
#pragma once

extern "C" const char* D2Instance_IniPath(void);
extern "C" const char* D2Instance_CrashDir(void);
