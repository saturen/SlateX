/*
    SlateX - 2026
*/
#pragma once
#include <sol/sol.hpp>
#include "../../Network/Shared/Signal.hpp"

// InputService — input state + events, exposed to Lua as
// "UserInputService" (matching real Roblox's actual service name,
// gen2 called dis just "InputService").
//
// NO SDL HERE ON PURPOSE — gen2's InputService.h pulled in <SDL2/SDL.h>
// directly, which meant it could only ever live somewhere dat already
// links SDL (Rendering), and dat module isnt linked by da headless
// server (SXS) at all. Dis version only deals in plain ints/bools, so
// it compiles fine into Engine (linked everywhere) — da actual SDL
// event feeding happens in Rendering/Window/SDLWindow.cpp, which
// translates SDL_Event into calls to OnKeyDown/OnMouseButton/etc below.
// On da server dose calls just never happen, InputService sits dere
// empty and harmless, same as Players sits empty if nobody's joined yet.
class InputService {
public:
    static InputService& Get();

    // --- polled state ---
    bool IsKeyDown(int Scancode) const;
    bool IsMouseButtonDown(int Button) const; // 1=LMB 2=RMB 3=MMB, matches real Roblox numbering

    int GetMouseX() const { return m_mouseX; }
    int GetMouseY() const { return m_mouseY; }
    int GetMouseDeltaX() const { return m_mouseDX; }
    int GetMouseDeltaY() const { return m_mouseDY; }
    int GetScrollDelta() const { return m_scrollDelta; }

    // capture is just a REQUEST here — actual SDL_SetRelativeMouseMode
    // call happens in SDLWindow, which polls IsMouseCaptureRequested()
    // each frame and applies it. keeps dis class SDL-free
    bool IsMouseCaptureRequested() const { return m_captureRequested; }
    void SetMouseCapture(bool Capture) { m_captureRequested = Capture; }
    bool IsMouseCaptured() const { return m_captureRequested; }

    // editor anchor-pin — same request pattern as capture: the Workshop
    // sets it, SDLWindow polls it each frame and, while RMB is held,
    // warps the cursor back to the press point so freecam deltas stay
    // continuous without ever hiding the cursor
    bool IsMouseWrapRequested() const { return m_wrapRequested; }
    void SetMouseWrap(bool Wrap) { m_wrapRequested = Wrap; }

    // call once per frame, before da platform layer polls/feeds events —
    // resets da per-frame deltas (mouse delta, scroll delta)
    void BeginFrame();

    // --- fed by da platform layer (SDLWindow, see PollEvents) ---
    // fires Signals immediately, no queue — unlike gen2, dis all runs on
    // da main thread same as everything else, no need to buffer first
    void OnKeyDown(int Scancode);
    void OnKeyUp(int Scancode);
    void OnMouseMove(int X, int Y, int Dx, int Dy);
    void OnMouseButton(int Button, bool Down); // 1=LMB 2=RMB 3=MMB
    void OnScroll(int Delta);

    // --- Lua-visible events, same shape as Players::PlayerAdded ---
    Signal KeyDown;
    Signal KeyUp;
    Signal MouseMoved;
    Signal LMBDown;
    Signal LMBUp;
    Signal LMBClick;
    Signal RMBDown;
    Signal RMBUp;
    Signal RMBClick;
    Signal MMBDown;
    Signal MMBUp;
    Signal MMBClick;
    Signal ScrollUp;
    Signal ScrollDown;

    static void RegisterLua(sol::state& Lua);

private:
    InputService() = default;

    bool m_lmbWasDown = false;
    bool m_rmbWasDown = false;
    bool m_mmbWasDown = false;

    // own source of truth for "is dis held right now" — gen2 polled SDL
    // directly for dis (SDL_GetKeyboardState/SDL_GetMouseState) WHILE
    // also keeping a separate event queue, two sources of truth for da
    // same thing. just track it ourselves, fed by da same On*** calls
    // dat fire da Signals — one source, and dis class stays SDL-free
    bool m_keys[512]        = {};
    bool m_mouseButtons[4]  = {}; // index 1=LMB 2=RMB 3=MMB, 0 unused

    int  m_mouseX           = 0;
    int  m_mouseY           = 0;
    int  m_mouseDX          = 0;
    int  m_mouseDY          = 0;
    int  m_scrollDelta      = 0;
    bool m_captureRequested = false;
    bool m_wrapRequested    = false;
};