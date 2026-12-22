/*
    SlateX - 2026
*/
#pragma once

struct SDL_Window;
typedef void* SDL_GLContext;
union SDL_Event;

// ImGuiLayer — thin wrapper around ImGui's context + SDL2/OpenGL3
// backends. We dont actually use ImGui's widget API (no ImGui::Button
// etc) — GuiRenderer draws da Frame/TextLabel/TextButton tree directly
// onto ImGui's foreground draw list instead, since Roblox-style GUI is
// absolute-positioned rectangles, not auto-layout windows. ImGui here
// is purely da rendering backend (batched textured-quad/text drawing +
// font atlas) — its own window/widget system never gets touched.
class ImGuiLayer {
public:
    static ImGuiLayer& Get();

    bool Init(SDL_Window* Window, SDL_GLContext GLContext);
    void Shutdown();

    // forwards an SDL event into ImGui's own input handling (mouse/
    // keyboard capture for IO.WantCaptureMouse etc) — called from
    // SDLWindow::PollEvents for every event it sees, BEFORE InputService
    // gets it, so ImGui can mark events as "consumed" via its IO flags.
    // We dont actually gate InputService on dose flags yet (v1 has no
    // ImGui-only widgets dat would need da game to ignore clicks
    // underneath dem), but da plumbing's dere for when dat matters.
    void ProcessEvent(const SDL_Event& Event);

    // call once per frame, before any GuiRenderer/ImGui draw-list calls
    void NewFrame();

    // call once per frame, AFTER da 3D scene has already issued its GL
    // draw calls — dis submits ImGui's recorded draw lists to GL,
    // landing dem on top of whatever da 3D scene just drew
    void Render();

    bool IsReady() const { return m_initialized; }

private:
    ImGuiLayer() = default;
    bool m_initialized = false;
};