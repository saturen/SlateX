/*
    SlateX - 2026
*/
#pragma once
#include <cstdint>

struct SDL_Window;
typedef void* SDL_GLContext;

// SDLWindow — window + GLES3 context.
//
// on linux/android SDL finds EGL/libGLESv2 on its own (Mesa on
// CachyOS, or da native driver on a phone), on windows you need
// ANGLE's libEGL.dll/libGLESv2.dll sitting next to da exe — SDL2 picks
// dem up by itself once we ask for SDL_GL_CONTEXT_PROFILE_ES, ANGLE
// translates da calls into D3D11 under da hood.
class SDLWindow {
public:
    static SDLWindow& Get();

    bool Init(const char* Title, int Width, int Height, uint32_t Flags = 0);
    void PollEvents();
    void SwapBuffers();
    void Shutdown();

    void RequestQuit() { m_running = false; }
    bool IsRunning() const { return m_running; }

    int GetWidth()  const { return m_width;  }
    int GetHeight() const { return m_height; }

    SDL_GLContext GetGLContext() const { return m_glContext; }

private:
    SDLWindow() = default;

    SDL_Window*   m_window   = nullptr;
    SDL_GLContext m_glContext = nullptr;
    bool          m_running  = false;
    int           m_width    = 1280;
    int           m_height   = 720;

    // tracks what we actually told SDL last, so we only call
    // SDL_SetRelativeMouseMode when InputService's request changes
    bool          m_mouseCaptured = false;

    // pending warp correction — the delta of the warp WE initiated,
    // cancelled once from the next motion event (see PollEvents)
    int           m_pendingWarpDX = 0;
    int           m_pendingWarpDY = 0;

    // freecam anchor-pin: cursor position at RMB press, held there
    // every frame while the button is down (editor only, see PollEvents)
    int           m_rmbAnchorX   = 0;
    int           m_rmbAnchorY   = 0;
    bool          m_rmbAnchored  = false;
};