/*
    SlateX - 2026
*/
#pragma once

// phase-0 split of EditorUI.cpp — the three panel blocks DrawEditor drew
// inline now live in Toolbar.cpp / Explorer.cpp / Properties.cpp, and the
// modeless Insert Object picker lives in ClassPicker.cpp.
// DrawEditor still opens the host window (and the Explorer/Properties
// dock windows around these calls) and owns the Window-menu open flags;
// the panels reach shared state through WorkshopApp::Get().
void DrawToolbar();
void DrawExplorer();
void DrawProperties();
void DrawClassPicker();
void DrawRename();
