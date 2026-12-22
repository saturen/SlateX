/*
    SlateX - 2026
*/
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <string>
#include <algorithm>
#include <filesystem>

// minimal SDL2 install-progress window — bar + status text (DM Sans,
// see Assets/ — OFL licensed, LICENSE.txt/COPYRIGHT.txt ship alongside it)
class ProgressWindow {
public:
    bool Init(const std::string& Title, const std::filesystem::path& FontPath, int Width = 420, int Height = 120) {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) return false;
        if (TTF_Init() != 0) return false;

        m_window = SDL_CreateWindow(Title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                     Width, Height, SDL_WINDOW_SHOWN);
        if (!m_window) return false;

        m_renderer = SDL_CreateRenderer(m_window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!m_renderer) return false;

        m_font = TTF_OpenFont(FontPath.string().c_str(), 16);
        if (!m_font) return false; // no fallback bitmap font for v1 — missing font just means no text, bar still works

        m_width = Width;
        m_height = Height;
        return true;
    }

    void SetProgress(float Fraction) {
        m_progress = std::clamp(Fraction, 0.0f, 1.0f);
    }

    void SetStatusText(const std::string& Text) {
        if (Text == m_statusText) return; // dont rebuild da texture every frame for da SAME text
        m_statusText = Text;
        RebuildStatusTexture();
    }

    // false once da user closed da window — caller should stop
    bool PollEvents() {
        SDL_Event Ev;
        while (SDL_PollEvent(&Ev)) {
            if (Ev.type == SDL_QUIT) return false;
        }
        return true;
    }

    void Render() {
        SDL_SetRenderDrawColor(m_renderer, 24, 24, 30, 255);
        SDL_RenderClear(m_renderer);

        int Margin = 24;
        SDL_Rect Track{ Margin, m_height / 2 - 10, m_width - Margin * 2, 20 };
        SDL_SetRenderDrawColor(m_renderer, 50, 50, 58, 255);
        SDL_RenderFillRect(m_renderer, &Track);

        SDL_Rect Fill = Track;
        Fill.w = static_cast<int>(Track.w * m_progress);
        SDL_SetRenderDrawColor(m_renderer, 90, 160, 250, 255);
        SDL_RenderFillRect(m_renderer, &Fill);

        if (m_statusTexture) {
            SDL_Rect Dest{ Margin, Track.y - m_statusH - 10, m_statusW, m_statusH };
            SDL_RenderCopy(m_renderer, m_statusTexture, nullptr, &Dest);
        }

        SDL_RenderPresent(m_renderer);
    }

    void Shutdown() {
        if (m_statusTexture) SDL_DestroyTexture(m_statusTexture);
        if (m_font) TTF_CloseFont(m_font);
        if (m_renderer) SDL_DestroyRenderer(m_renderer);
        if (m_window) SDL_DestroyWindow(m_window);
        m_statusTexture = nullptr;
        m_font = nullptr;
        m_renderer = nullptr;
        m_window = nullptr;
        TTF_Quit();
        SDL_Quit();
    }

    ~ProgressWindow() { Shutdown(); }

private:
    void RebuildStatusTexture() {
        if (m_statusTexture) {
            SDL_DestroyTexture(m_statusTexture);
            m_statusTexture = nullptr;
        }
        if (!m_font || m_statusText.empty()) return;

        SDL_Color White{ 230, 230, 235, 255 };
        SDL_Surface* Surf = TTF_RenderUTF8_Blended(m_font, m_statusText.c_str(), White);
        if (!Surf) return;

        m_statusTexture = SDL_CreateTextureFromSurface(m_renderer, Surf);
        m_statusW = Surf->w;
        m_statusH = Surf->h;
        SDL_FreeSurface(Surf);
    }

    SDL_Window*   m_window = nullptr;
    SDL_Renderer* m_renderer = nullptr;
    TTF_Font*     m_font = nullptr;
    SDL_Texture*  m_statusTexture = nullptr;
    int   m_statusW = 0, m_statusH = 0;
    int   m_width = 0, m_height = 0;
    float m_progress = 0.f;
    std::string m_statusText;
};