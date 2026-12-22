/*
    SlateX - 2026
*/
#include "ImGuiLayer.hpp"
#include <imgui.h>
#include <imgui_impl_sdl2.h>
//#include <imgui_impl_opengl3.h>
#include "../../third_party/imgui_impl_opengl3.h"
#include <SDL2/SDL.h>
#include <iostream>

ImGuiLayer& ImGuiLayer::Get() {
    static ImGuiLayer Instance;
    return Instance;
}

bool ImGuiLayer::Init(SDL_Window* Window, SDL_GLContext GLContext) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& IO = ImGui::GetIO();

    // no ini file — GuiRenderer owns all layout state via da Instance
    // tree itself (GuiObject.Position/Size), nothing for ImGui to
    // persist/restore between runs since we never use its windows
    IO.IniFilename = nullptr;

    if (!ImGui_ImplSDL2_InitForOpenGL(Window, GLContext)) {
        std::cerr << "[ImGuiLayer] ImGui_ImplSDL2_InitForOpenGL failed\n";
        return false;
    }

    // "#version 300 es" — GLES3's GLSL version string, NOT desktop
    // GL's "#version 330 core" dat ImGui defaults to. Matches da exact
    // same context SDLWindow::Init requested (SDL_GL_CONTEXT_PROFILE_ES,
    // major 3 minor 0) — using da wrong string here compiles ImGui's
    // own internal shaders against da wrong GLSL dialect and just
    // silently fails to render anything, no helpful error either
    if (!ImGui_ImplOpenGL3_Init("#version 300 es")) {
        std::cerr << "[ImGuiLayer] ImGui_ImplOpenGL3_Init failed\n";
        return false;
    }

    m_initialized = true;
    std::cout << "[ImGuiLayer] Initialized (GLES3 backend)\n";
    return true;
}

void ImGuiLayer::ProcessEvent(const SDL_Event& Event) {
    if (!m_initialized) return;
    ImGui_ImplSDL2_ProcessEvent(&Event);
}

void ImGuiLayer::NewFrame() {
    if (!m_initialized) return;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::Render() {
    if (!m_initialized) return;
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void ImGuiLayer::Shutdown() {
    if (!m_initialized) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    m_initialized = false;
    std::cout << "[ImGuiLayer] Shutdown\n";
}