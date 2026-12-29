// Stand-in used only when D2DEBUGGER_WITH_PATCH_CORE is OFF.
// Declares just what D2Debugger.cpp uses; see D2Debugger.nocore.cpp.
#pragma once

enum { D2GAMEWINDOW_HIDDEN = 0 };

struct D2GameWindowHost
{
	void* (*PushUnaware)();
	void  (*PopUnaware)(void* token);
	void  (*SetTopmost)(int on);
	void  (*SetPanelFullscreen)(int on);
	int   (*LetterboxRect)(int* x, int* y, int* w, int* h, int* clientW, int* clientH);
	int   (*SourceSize)(int* w, int* h);
	int   restingMode;
};

extern "C" void D2GameWindow_SetHost(const D2GameWindowHost* host);
