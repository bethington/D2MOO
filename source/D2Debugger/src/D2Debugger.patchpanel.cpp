// D2Debugger.patchpanel.cpp -- the "Patches" panel.
//
// A window over the same registry the HTTP surface reads, so the operator sees
// the SAME truth a script does: which patches are active, which were refused and
// why, and -- for the profile -- which alternate binaries actually loaded and
// whether their content hash matches what the config registered. The colour
// vocabulary is the shared theme's (green=active, yellow=pending, red=refused/
// drift), so a refusal reads the same here as everywhere else in the debugger.

#include "d2patch.h"
#include "D2Debugger.theme.h"

#include <imgui.h>
#include <cstdio>
#include <cstring>
#include <cstddef>

extern "C" void     D2Clock_SetFrozen(int frozen);
extern "C" int      D2Clock_IsFrozen(void);
extern "C" void     D2Clock_Step(int ms);
extern "C" unsigned D2Clock_Now(void);
extern "C" unsigned D2ExPassthru_Count(void);

namespace
{
	ImVec4 ColorForState(D2PatchState s)
	{
		switch (s)
		{
		case D2PATCH_STATE_ACTIVE:   return D2Theme(D2Theme_Ok);
		case D2PATCH_STATE_PENDING:  return D2Theme(D2Theme_Warn);
		case D2PATCH_STATE_REFUSED:  return D2Theme(D2Theme_Alert);
		case D2PATCH_STATE_FAILED:   return D2Theme(D2Theme_Bad);
		case D2PATCH_STATE_REVERTED: return D2Theme(D2Theme_Dim);
		default:                     return D2Theme(D2Theme_Dim);
		}
	}

	void ShortSha(const char* full, char* out, size_t cap)
	{
		if (!full || !full[0]) { _snprintf_s(out, cap, _TRUNCATE, "--"); return; }
		char tmp[13] = { 0 };
		strncpy_s(tmp, sizeof(tmp), full, 12);   // 12 hex chars + NUL
		_snprintf_s(out, cap, _TRUNCATE, "%s...", tmp);
	}
}

extern "C" void D2DebugPatchPanel(void)
{
	if (!ImGui::Begin("Patches"))
	{
		ImGui::End();
		return;
	}

	// -- instance banner: which copy am I, on which port ---------------------
	ImGui::TextColored(D2Theme(D2Theme_Accent),
	                   "instance slot %d   |   control :%d   |   profile: %s",
	                   D2Instance_Slot(), D2Instance_ControlPort(),
	                   D2Instance_ProfileName()[0] ? D2Instance_ProfileName() : "(none)");
	ImGui::Separator();

	// -- the patch table ------------------------------------------------------
	if (ImGui::BeginTable("patches", 4,
	        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
	{
		ImGui::TableSetupColumn("on",      ImGuiTableColumnFlags_WidthFixed, 34.0f);
		ImGui::TableSetupColumn("patch",   ImGuiTableColumnFlags_WidthFixed, 170.0f);
		ImGui::TableSetupColumn("state",   ImGuiTableColumnFlags_WidthFixed, 80.0f);
		ImGui::TableSetupColumn("what / why");
		ImGui::TableHeadersRow();

		const int count = D2Patch_Count();
		for (int i = 0; i < count; ++i)
		{
			const D2Patch* p = D2Patch_At(i);
			if (!p) continue;
			const D2PatchState st = D2Patch_StateAt(i);

			ImGui::TableNextRow();
			ImGui::PushID(i);

			// column 0: the toggle. A checkbox whose live value is the ACTUAL
			// state, so it reflects a refusal rather than the operator's wish.
			ImGui::TableSetColumnIndex(0);
			bool on = (st == D2PATCH_STATE_ACTIVE || st == D2PATCH_STATE_PENDING);
			if (ImGui::Checkbox("##on", &on))
			{
				char why[512] = { 0 };
				D2Patch_SetEnabled(p->id, on ? 1 : 0, why, sizeof(why));
				// The note (e.g. "recorded for the next launch") is worth seeing;
				// stash it into the tooltip-able reason by re-reading below.
			}

			// column 1: id + category
			ImGui::TableSetColumnIndex(1);
			ImGui::TextUnformatted(p->id);
			ImGui::TextColored(D2Theme(D2Theme_Dim), "%s / %s",
			                   p->category ? p->category : "",
			                   D2Patch_StageName(p->stage));

			// column 2: state chip
			ImGui::TableSetColumnIndex(2);
			ImGui::TextColored(ColorForState(st), "%s", D2Patch_StateName(st));

			// column 3: summary, and the refusal reason underneath when there is one
			ImGui::TableSetColumnIndex(3);
			ImGui::TextWrapped("%s", p->summary ? p->summary : "");
			const char* reason = D2Patch_ReasonAt(i);
			if (reason && reason[0])
				ImGui::TextColored(D2Theme(D2Theme_Alert), "%s", reason);
			if (!p->Revert && st == D2PATCH_STATE_ACTIVE)
				ImGui::TextColored(D2Theme(D2Theme_Dim),
				                   "(applies at launch; toggle takes effect next start)");

			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	// -- clock control (only meaningful when virtual_clock is active) ---------
	if (D2Patch_GetState("virtual_clock") == D2PATCH_STATE_ACTIVE)
	{
		ImGui::Separator();
		ImGui::TextColored(D2Theme(D2Theme_Accent), "virtual clock");
		ImGui::SameLine();
		ImGui::Text("now = %u ms  [%s]", D2Clock_Now(),
		            D2Clock_IsFrozen() ? "FROZEN" : "running");
		if (D2Clock_IsFrozen())
		{
			if (ImGui::Button("Resume")) D2Clock_SetFrozen(0);
			ImGui::SameLine();
			if (ImGui::Button("Step 1 frame")) D2Clock_Step(16);
			ImGui::SameLine();
			if (ImGui::Button("Step 100ms"))   D2Clock_Step(100);
		}
		else
		{
			if (ImGui::Button("Freeze")) D2Clock_SetFrozen(1);
		}
	}

	// -- exception passthru counter, when armed -------------------------------
	if (D2Patch_GetState("exception_passthru") == D2PATCH_STATE_ACTIVE)
	{
		ImGui::Separator();
		const unsigned seen = D2ExPassthru_Count();
		ImGui::TextColored(seen ? D2Theme(D2Theme_Bad) : D2Theme(D2Theme_Dim),
		                   "exception_passthru: %u fatal first-chance exception(s) seen", seen);
	}

	// -- profile / alternate binaries -----------------------------------------
	const int comps = D2Profile_ComponentCount();
	if (comps > 0)
	{
		ImGui::Separator();
		ImGui::TextColored(D2Theme(D2Theme_Accent), "alternate binaries (profile: %s)",
		                   D2Instance_ProfileName());
		if (ImGui::BeginTable("components", 4,
		        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg))
		{
			ImGui::TableSetupColumn("component");
			ImGui::TableSetupColumn("variant");
			ImGui::TableSetupColumn("loaded sha");
			ImGui::TableSetupColumn("match");
			ImGui::TableHeadersRow();
			for (int i = 0; i < comps; ++i)
			{
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				ImGui::TextUnformatted(D2Profile_ComponentName(i));
				ImGui::TableSetColumnIndex(1);
				ImGui::TextUnformatted(D2Profile_VariantLabel(i));
				ImGui::TableSetColumnIndex(2);
				char sh[24]; ShortSha(D2Profile_LoadedSha256(i), sh, sizeof(sh));
				ImGui::TextUnformatted(sh);
				ImGui::TableSetColumnIndex(3);
				const int m = D2Profile_HashMatches(i);
				if (m == 1)      ImGui::TextColored(D2Theme(D2Theme_Ok),    "ok");
				else if (m == 0) ImGui::TextColored(D2Theme(D2Theme_Bad),   "DRIFTED");
				else             ImGui::TextColored(D2Theme(D2Theme_Dim),   "n/a");
			}
			ImGui::EndTable();
		}
	}

	ImGui::End();
}
