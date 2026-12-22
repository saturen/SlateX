/*
    SlateX - 2026
*/
#include "Recents.hpp"
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <fstream>

std::string Recents::FilePath() {
    char* Base = SDL_GetBasePath();
    std::string Dir = Base ? Base : "./";
    SDL_free(Base);
    return Dir + "WorkshopRecents.txt";
}

// windows paths differ in case all over; compare insensitively so the
// same place opened twice doesn't grow two entries
static bool SamePath(const std::string& A, const std::string& B) {
    if (A.size() != B.size()) return false;
    for (size_t i = 0; i < A.size(); i++)
        if (std::tolower((unsigned char)A[i]) != std::tolower((unsigned char)B[i]))
            return false;
    return true;
}

void Recents::Load() {
    auto& R = Get();
    R.clear();
    std::ifstream F(FilePath());
    std::string Line;
    while (std::getline(F, Line)) {
        while (!Line.empty() && (Line.back() == '\r' || Line.back() == ' '))
            Line.pop_back();
        if (!Line.empty()) R.push_back(Line);
    }
}

void Recents::Add(const std::string& Path) {
    auto& R = Get();
    R.erase(std::remove_if(R.begin(), R.end(),
                [&](const std::string& P) { return SamePath(P, Path); }),
            R.end());
    R.insert(R.begin(), Path);
    if (R.size() > 8) R.resize(8);

    std::ofstream F(FilePath());
    for (auto& P : R) F << P << "\n";
}
