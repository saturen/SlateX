/*
    SlateX - 2026
*/
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN //  пизда ему, пизда всему, пизда всему миру
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "../../Engine/AppSettings.h"
#include "../Gui/ImGuiLayer.hpp"
#include "../../Engine/Input/InputService.hpp"
#include "../Renderer.hpp"
#include "SDLWindow.hpp"
#include <GLES3/gl3.h>
#include <iostream>
#include <SDL.h>

// picks which backend ANGLE runs on top of (d3d11 / gl / vulkan / gles).
// has to happen BEFORE SDL creates the EGL display, ANGLE reads
// ANGLE_DEFAULT_PLATFORM only at display init.
static void ApplyAngleBackend() {
#ifdef _WIN32
    const std::string& B = AppSettings::Get().AngleBackend;

    const char* Plat = nullptr;
    if      (B == "d3d11")  Plat = "d3d11";
    else if (B == "gl")     Plat = "gl";
    else if (B == "vulkan") Plat = "vulkan";
    else if (B == "gles")   Plat = "gles"; // driver's own GLES, no translation
    else if (B == "warp") {
        // WARP is picked via EGL_PLATFORM_ANGLE_DEVICE_TYPE_ANGLE attrib,
        // the env var cant express it. needs own eglGetPlatformDisplayEXT
        std::cerr << "[SDLWindow] AngleBackend=warp is not wired up yet, using d3d11\n";
        Plat = "d3d11";
    } else {
        std::cerr << "[SDLWindow] unknown AngleBackend '" << B << "', using d3d11\n";
        Plat = "d3d11";
    }

    SetEnvironmentVariableA("ANGLE_DEFAULT_PLATFORM", Plat);
    std::cout << "[SDLWindow] ANGLE backend requested: " << Plat << "\n";
#endif
}

SDLWindow& SDLWindow::Get() {
    static SDLWindow Instance;
    return Instance;
}

bool SDLWindow::Init(const char* Title, int Width, int Height, uint32_t Flags) {
    m_width = Width;
    m_height = Height;

    ApplyAngleBackend();

    // hint must be set BEFORE SDL_Init(VIDEO), otherwise SDL already picked the driver
    SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1"); // use libEGL/libGLESv2 dlls next to the exe (ANGLE)

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        std::cerr << "[SDLWindow] SDL_Init failed: " << SDL_GetError() << "\n";
        return false;
    }

    // no manual SDL_GL_LoadLibrary: SDL loads the right backend on window
    // creation once we ask for EGL + ES profile
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_EGL, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    m_window = SDL_CreateWindow(
        Title,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        Width, Height,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | Flags);
    if (!m_window) {
        std::cerr << "[SDLWindow] SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        return false;
    }

    m_glContext = SDL_GL_CreateContext(m_window);
    if (!m_glContext) {
        std::cerr << "[SDLWindow] SDL_GL_CreateContext failed: " << SDL_GetError()
            << " (AngleBackend=" << AppSettings::Get().AngleBackend << ")\n";
        return false;
    }

    if (SDL_GL_MakeCurrent(m_window, m_glContext) != 0) {
        std::cerr << "[SDLWindow] SDL_GL_MakeCurrent failed: " << SDL_GetError() << "\n";
        return false;
    }

    SDL_GL_SetSwapInterval(1); // vsync

    const char* Driver = SDL_GetCurrentVideoDriver();
    const GLubyte* Ver = glGetString(GL_VERSION);
    const GLubyte* Ren = glGetString(GL_RENDERER);
    std::cout << "[SDLWindow] video driver: " << (Driver ? Driver : "?") << "\n";
    std::cout << "[SDLWindow] GL_VERSION:  " << (Ver ? (const char*)Ver : "NULL") << "\n";
    std::cout << "[SDLWindow] GL_RENDERER: " << (Ren ? (const char*)Ren : "NULL") << "\n";

    if (!Ver) {
        std::cerr << "[SDLWindow] GL functions are not bound to this context. "
            "Check that libEGL.dll, libGLESv2.dll and d3dcompiler_47.dll "
            "are next to the exe.\n";
        return false;
    }

    SDL_GetWindowSize(m_window, &m_width, &m_height);

    if (!ImGuiLayer::Get().Init(m_window, m_glContext)) {
        std::cerr << "[SDLWindow] ImGuiLayer init failed\n";
        return false;
    }

    m_running = true;
    std::cout << "[SDLWindow] Window + GLES3 context created ("
        << m_width << "x" << m_height << ")\n";
    return true;
}

void SDLWindow::PollEvents() {
    auto& Input = InputService::Get();

    SDL_Event E;
    while (SDL_PollEvent(&E)) {
        ImGuiLayer::Get().ProcessEvent(E);

        switch (E.type) {
        case SDL_QUIT:
            m_running = false;
            break;

        case SDL_WINDOWEVENT:
            if (E.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                SDL_GetWindowSize(m_window, &m_width, &m_height);
                Renderer::Get().Resize(m_width, m_height);
            } else if (E.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                // release held buttons so a drag can't get stuck when the
                // window loses focus (anchor-pin would keep warping)
                for (int B = 1; B <= 3; ++B)
                    if (Input.IsMouseButtonDown(B)) Input.OnMouseButton(B, false);
                m_rmbAnchored = false;
            }
            break;

        case SDL_KEYDOWN:
            if (!E.key.repeat) Input.OnKeyDown((int)E.key.keysym.scancode);
            break;
        case SDL_KEYUP:
            Input.OnKeyUp((int)E.key.keysym.scancode);
            break;

        case SDL_MOUSEMOTION: {
            // cancel the anchor-pin warp's own delta once, on the event
            // that carries it — the freecam must feel only the user's
            // real movement (see the anchor-pin block at the end of PollEvents)
            int Dx = E.motion.xrel, Dy = E.motion.yrel;
            if (m_pendingWarpDX != 0 || m_pendingWarpDY != 0) {
                Dx -= m_pendingWarpDX;
                Dy -= m_pendingWarpDY;
                m_pendingWarpDX = 0;
                m_pendingWarpDY = 0;
            }
            Input.OnMouseMove(E.motion.x, E.motion.y, Dx, Dy);
            break;
        }

        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            // SDL: 1=left 2=middle 3=right. InputService (Roblox numbering): 1=LMB 2=RMB 3=MMB
            int B = 0;
            switch (E.button.button) {
                case SDL_BUTTON_LEFT:   B = 1; break;
                case SDL_BUTTON_RIGHT:  B = 2; break;
                case SDL_BUTTON_MIDDLE: B = 3; break;
            }
            if (B) {
                // editor anchor-pin: remember where the RMB press started so
                // PollEvents can hold the cursor there while the button is down
                if (B == 2 && Input.IsMouseWrapRequested()) {
                    m_rmbAnchored = (E.type == SDL_MOUSEBUTTONDOWN);
                    if (m_rmbAnchored) {
                        m_rmbAnchorX = E.button.x;
                        m_rmbAnchorY = E.button.y;
                    }
                }
                Input.OnMouseButton(B, E.type == SDL_MOUSEBUTTONDOWN);
            }
            break;
        }

        case SDL_MOUSEWHEEL:
            Input.OnScroll(E.wheel.y);
            break;

        default:
            break;
        }
    }

    // editor anchor-pin: while requested and RMB is held, hold the cursor
    // at the press point. Deltas still come from absolute motion; the
    // warp's own delta is cancelled from the next motion event above, so
    // freecam deltas stay continuous and the cursor stays visible. The
    // Client never requests this, so the path is inert there.
    if (Input.IsMouseWrapRequested() && Input.IsMouseButtonDown(2) && m_rmbAnchored && m_window) {
        int CurX = Input.GetMouseX();
        int CurY = Input.GetMouseY();
        if (CurX != m_rmbAnchorX || CurY != m_rmbAnchorY) {
            m_pendingWarpDX = m_rmbAnchorX - CurX;
            m_pendingWarpDY = m_rmbAnchorY - CurY;
            SDL_WarpMouseInWindow(m_window, m_rmbAnchorX, m_rmbAnchorY);
        }
    }

    // apply capture request only on change
    bool Want = Input.IsMouseCaptureRequested();
    if (Want != m_mouseCaptured) {
        SDL_SetRelativeMouseMode(Want ? SDL_TRUE : SDL_FALSE);
        m_mouseCaptured = Want;
    }
}

void SDLWindow::SwapBuffers() {
    if (m_window) SDL_GL_SwapWindow(m_window);
}

void SDLWindow::Shutdown() {
    ImGuiLayer::Get().Shutdown(); // must go before the GL context is deleted

    if (m_mouseCaptured) {
        SDL_SetRelativeMouseMode(SDL_FALSE);
        m_mouseCaptured = false;
    }
    if (m_glContext) {
        SDL_GL_DeleteContext(m_glContext);
        m_glContext = nullptr;
    }
    if (m_window) {
        SDL_DestroyWindow(m_window);
        m_window = nullptr;
    }
    SDL_Quit();
    m_running = false;
    std::cout << "[SDLWindow] Shutdown\n";
}