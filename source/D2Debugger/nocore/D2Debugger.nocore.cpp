// D2Debugger.nocore.cpp -- what D2Debugger links when the shared patch core is absent.
//
// The patch system, virtual input and game-window control live in a separate
// repository (see D2DEBUGGER_WITH_PATCH_CORE in ../CMakeLists.txt). Without it
// these features are unavailable, and every entry point here says so: input is
// reported off, posting input and changing the window mode report failure, and
// no /patch route is claimed. Nothing pretends to have worked.
//
// Everything else (function browser, oracle, capture, crash records, audio, the
// control server) is compiled as usual.
#include "d2patch.h"
#include "gamewindow.h"
#include "vinput.h"

#include <Windows.h>
#include <imgui.h>
#include <string>

// -- instance: always the first and only copy ------------------------------
extern "C" int         D2Instance_ControlPort(void) { return 8790; }
extern "C" int         D2Instance_AudioPort(void) { return 8791; }
extern "C" const char* D2Instance_IniPath(void) { return "imgui.ini"; }
extern "C" const char* D2Instance_CrashDir(void) { return "D2Debugger.crashes"; }

// -- patches: none ---------------------------------------------------------
extern "C" void D2Patch_InstallEarly(void) {}
extern "C" void D2Patch_InstallDeferred() {}

bool D2PatchRoutes_Handle(const std::string&, const std::string&, const std::string&, std::string&)
{
	return false;
}

// Replaces D2Debugger.patchpanel.cpp, which needs the patch registry.
extern "C" void D2DebugPatchPanel(void)
{
	if (ImGui::Begin("Patches"))
		ImGui::TextWrapped("Built without the shared patch core: live patches, "
		                   "virtual input and game-window control are unavailable.");
	ImGui::End();
}

// -- virtual input: permanently off ----------------------------------------
extern "C" void D2VInput_Install() {}
extern "C" void D2VInput_SetMode(int) {}
extern "C" int  D2VInput_Mode() { return 0; }
extern "C" void D2VInput_SetEnabled(int) {}
extern "C" int  D2VInput_IsEnabled() { return 0; }
extern "C" void D2VInput_MarkRenderThread() {}
extern "C" void D2VInput_SetScreenPos(int, int) {}
extern "C" void D2VInput_SetKey(int, int) {}
extern "C" int  D2VInput_GetKey(int) { return 0; }
extern "C" void D2VInput_KeyHistReset() {}
extern "C" int  D2VInput_PostMouseMove(int, int) { return 0; }
extern "C" int  D2VInput_PostMouseButton(int, int, int, int) { return 0; }
extern "C" int  D2VInput_PostKey(int, int) { return 0; }
extern "C" int  D2VInput_PostAltHold(int) { return 0; }
extern "C" int  D2VInput_ClipCursorReal(const void*) { return 0; }

// No hooks are installed, so the plain API already gives the physical state.
extern "C" int D2VInput_RealKeyDown(int vk)
{
	return (GetAsyncKeyState(vk) & 0x8000) ? 1 : 0;
}

extern "C" void D2VInput_GetScreenPos(int* x, int* y)
{
	*x = *y = 0;
}

extern "C" void D2VInput_GetCounters(unsigned long* cursor, unsigned long* asyncKey, unsigned long* key)
{
	*cursor = *asyncKey = *key = 0;
}

extern "C" void D2VInput_KeyHist(unsigned long* async256, unsigned long* state256)
{
	for (int i = 0; i < 256; ++i)
		async256[i] = state256[i] = 0;
}

extern "C" void D2VInput_LastClipRequest(long* l, long* t, long* r, long* b)
{
	*l = *t = *r = *b = 0;
}

// -- game window: left exactly as the game made it -------------------------
extern "C" void D2GameWindow_SetHost(const D2GameWindowHost*) {}
extern "C" int  D2GameWindow_SetMode(int mode) { return mode == 0 ? 1 : 0; }  // 0 == as the game made it
extern "C" int  D2GameWindow_Mode() { return 0; }
extern "C" int  D2GameWindow_IsFullscreen() { return 0; }
extern "C" int  D2GameWindow_ApplyFullscreenClip() { return 0; }
extern "C" void D2GameWindow_Restore() {}
