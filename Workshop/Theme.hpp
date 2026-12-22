/*
    SlateX - 2026
*/
#pragma once

// WorkshopTheme — editor-only ImGui look: DMSans font (from the
// bootstrapper assets, copied next to the exe at build time), dock
// layout ini, and a dark studio-ish color scheme. Runs once, after
// ImGuiLayer::Init and before the first NewFrame — font atlas and
// settings load happen lazily inside that first NewFrame.
namespace WorkshopTheme {
void Apply();
}
