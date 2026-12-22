/*
    SlateX - 2026
*/
#include <string>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <vector>
#include <ctime>

#include "URIParser.hpp"
#include "ProgressWindow.hpp"
#include "Downloader.hpp"
#include "ZipExtractor.hpp"

#ifdef _WIN32
    #include <windows.h>
    #include <shlobj.h>   // SHGetKnownFolderPath, works since Vista — fine for our Win7 target
    #pragma comment(lib, "shell32.lib")
    #pragma comment(lib, "ole32.lib")
#else
    #include <unistd.h>
    #include <climits>
    #include <cstdlib>
    #include <sys/wait.h>
#endif

namespace fs = std::filesystem;

// where does dis process live right now
static fs::path GetCurrentExecutablePath() {
#ifdef _WIN32
    wchar_t Buf[MAX_PATH];
    DWORD Len = GetModuleFileNameW(nullptr, Buf, MAX_PATH);
    return fs::path(std::wstring(Buf, Len));
#else
    char Buf[PATH_MAX];
    ssize_t Len = readlink("/proc/self/exe", Buf, sizeof(Buf) - 1);
    if (Len == -1) return fs::path();
    Buf[Len] = '\0';
    return fs::path(Buf);
#endif
}

// where SHOULD dis bootstrapper live
static fs::path GetTargetInstallDir() {
#ifdef _WIN32
    PWSTR RawPath = nullptr;
    fs::path Result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &RawPath))) {
        Result = fs::path(RawPath) / L"SlateX" / L"Bootstrapper";
        CoTaskMemFree(RawPath);
    }
    return Result;
#else
    const char* Home = getenv("HOME");
    if (!Home) return fs::path();
    return fs::path(Home) / ".local" / "share" / "SlateX" / "Bootstrapper";
#endif
}

static fs::path GetTargetExecutablePath() {
#ifdef _WIN32
    return GetTargetInstallDir() / L"SlateXBootstrapper.exe";
#else
    return GetTargetInstallDir() / "SlateXBootstrapper";
#endif
}

// relaunch a specific executable, passing through da SAME argv we got
// called wif (minus argv[0] itself) — important so a slatex://... URI
// param we got launched wif doesnt just vanish when we relocate+relaunch
static void RelaunchAndExit(const fs::path& ExePath, int Argc, char* Argv[]) {
#ifdef _WIN32
    std::wstring CmdLine = L"\"" + ExePath.wstring() + L"\"";
    for (int i = 1; i < Argc; i++) {
        CmdLine += L" \"";
        CmdLine += fs::path(Argv[i]).wstring(); // cheap ascii->wide, fine for our own URI args
        CmdLine += L"\"";
    }

    STARTUPINFOW Si{};
    Si.cb = sizeof(Si);
    PROCESS_INFORMATION Pi{};

    // mutable buffer — CreateProcessW is allowed to write into dis
    std::vector<wchar_t> Buf(CmdLine.begin(), CmdLine.end());
    Buf.push_back(L'\0');

    if (CreateProcessW(ExePath.c_str(), Buf.data(), nullptr, nullptr, FALSE,
                        0, nullptr, nullptr, &Si, &Pi)) {
        CloseHandle(Pi.hProcess);
        CloseHandle(Pi.hThread);
    } else {
        std::cerr << "[Bootstrapper] failed to relaunch, GetLastError=" << GetLastError() << "\n";
    }
#else
    std::vector<char*> NewArgv;
    std::string ExeStr = ExePath.string();
    NewArgv.push_back(const_cast<char*>(ExeStr.c_str()));
    for (int i = 1; i < Argc; i++) NewArgv.push_back(Argv[i]);
    NewArgv.push_back(nullptr);

    pid_t Pid = fork();
    if (Pid == 0) {
        execv(ExeStr.c_str(), NewArgv.data());
        _exit(127); // execv only returns on failure
    } else if (Pid < 0) {
        std::cerr << "[Bootstrapper] fork failed\n";
    }
    // parent falls through and exits below widout waiting on da child —
    // da old process just needs to get out of da way
#endif
    std::exit(0);
}

// copies da CURRENTLY RUNNING executable's own bytes to Dest. safe on
// Windows too — a running .exe can be freely READ, it just cant be
// deleted/overwritten while running, and we're reading FROM it here
static bool CopySelfTo(const fs::path& Dest) {
    fs::path Self = GetCurrentExecutablePath();
    if (Self.empty()) return false;

    std::error_code Ec;
    fs::create_directories(Dest.parent_path(), Ec);
    fs::copy_file(Self, Dest, fs::copy_options::overwrite_existing, Ec);
    if (Ec) {
        std::cerr << "[Bootstrapper] copy failed: " << Ec.message() << "\n";
        return false;
    }

#ifndef _WIN32
    fs::permissions(Dest,
        fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
        fs::perms::others_read | fs::perms::others_exec,
        fs::perm_options::replace, Ec);
#endif

    // Assets/ (font + its OFL license/copyright) lives next to
    // wherever da bootstrapper itself currently sits — has to travel
    // along wif it on relocate, or ProgressWindow just runs widout text
    fs::path SelfAssets = Self.parent_path() / "Assets";
    fs::path DestAssets = Dest.parent_path() / "Assets";
    if (fs::exists(SelfAssets, Ec)) {
        fs::copy(SelfAssets, DestAssets,
            fs::copy_options::recursive | fs::copy_options::overwrite_existing, Ec);
    }

    return true;
}

// registers slatex://<anyting> to launch dis bootstrapper. Windows:
// per-user registry keys under HKCU (no admin rights needed). Linux:
// a .desktop file + xdg-mime, da standard freedesktop way
#ifdef _WIN32
static bool RegisterUriScheme(const fs::path& ExePath) {
    HKEY ClassKey;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\slatex", 0, nullptr,
                         0, KEY_WRITE, nullptr, &ClassKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const wchar_t* Desc = L"URL:SlateX Protocol";
    RegSetValueExW(ClassKey, nullptr, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(Desc), static_cast<DWORD>((wcslen(Desc) + 1) * sizeof(wchar_t)));
    RegSetValueExW(ClassKey, L"URL Protocol", 0, REG_SZ,
        reinterpret_cast<const BYTE*>(L""), sizeof(wchar_t));
    RegCloseKey(ClassKey);

    HKEY CmdKey;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\slatex\\shell\\open\\command", 0, nullptr,
                         0, KEY_WRITE, nullptr, &CmdKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    std::wstring Cmd = L"\"" + ExePath.wstring() + L"\" \"%1\"";
    RegSetValueExW(CmdKey, nullptr, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(Cmd.c_str()), static_cast<DWORD>((Cmd.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(CmdKey);

    return true;
}
#else
static bool RegisterUriScheme(const fs::path& ExePath) {
    const char* Home = getenv("HOME");
    if (!Home) return false;

    fs::path AppsDir = fs::path(Home) / ".local" / "share" / "applications";
    std::error_code Ec;
    fs::create_directories(AppsDir, Ec);
    if (Ec) return false;

    fs::path DesktopFile = AppsDir / "slatex-bootstrapper.desktop";
    std::ofstream Out(DesktopFile);
    if (!Out) return false;

    Out << "[Desktop Entry]\n"
        << "Type=Application\n"
        << "Name=SlateX Bootstrapper\n"
        << "Exec=\"" << ExePath.string() << "\" %u\n"
        << "NoDisplay=true\n"
        << "MimeType=x-scheme-handler/slatex;\n";
    Out.close();

    system("xdg-mime default slatex-bootstrapper.desktop x-scheme-handler/slatex");
    std::string RefreshCmd = "update-desktop-database \"" + AppsDir.string() + "\" > /dev/null 2>&1";
    system(RefreshCmd.c_str());

    return true;
}
#endif

struct ParsedArgs {
    std::string RawTicket; // plain base64url string, untouched — passed straight to Client as-is
    std::optional<JoinTicket> Ticket; // only for logging, empty if it didnt parse — handoff happens either way
};

// launches da actual game Client, handing off da ticket exactly as
// da user's example specified: -j "/GameApi/Generic/Join" -t "<base64url ticket>".
// completely separate from RelaunchAndExit above — dat one passes
// through da SAME argv we got called wif (for bootstrapper self-
// relocation), dis one builds a FRESH, fixed arg list for a
// DIFFERENT executable entirely
#ifndef _WIN32
// ZIP doesnt reliably carry Unix permissions through our own
// ZipExtractor (it never reads da external-attributes field from da
// central directory at all) — a freshly extracted ClientExe almost
// certainly comes out widout its execute bit set, no matter how it
// was packed. Checked bof right after extraction AND again right
// before every launch (belt-and-suspenders — covers da "already
// installed from an earlier, buggier build" case too)
static bool EnsureExecutable(const fs::path& Path) {
    std::error_code Ec;
    auto St = fs::status(Path, Ec);
    if (Ec) return false;

    bool HasExec = (St.permissions() & fs::perms::owner_exec) != fs::perms::none;
    if (HasExec) return true;

    std::cout << "[Bootstrapper] " << Path << " isnt executable, chmod +x-ing it\n";
    fs::permissions(Path,
        fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
        fs::perms::others_read | fs::perms::others_exec,
        fs::perm_options::add, Ec);
    return !Ec;
}
#endif

static bool LaunchClient(const fs::path& ClientExe, const std::string& JoinPath, const std::string& Base64Ticket) {
    // Client resolves its own relative paths (AppSettings.ini,
    // Content/shaders/*, etc) against ITS OWN working directory, not
    // wherever da bootstrapper happened to be launched from — has to
    // be set explicitly here, neider CreateProcessW nor fork()+exec()
    // change da child's cwd on deir own, it just inherits da PARENT's
    fs::path WorkDir = ClientExe.parent_path();

#ifdef _WIN32
    std::wstring WJoinPath(JoinPath.begin(), JoinPath.end());
    std::wstring WTicket(Base64Ticket.begin(), Base64Ticket.end());
    std::wstring CmdLine = L"\"" + ClientExe.wstring() + L"\" -j \"" + WJoinPath + L"\" -t \"" + WTicket + L"\"";

    STARTUPINFOW Si{};
    Si.cb = sizeof(Si);
    PROCESS_INFORMATION Pi{};

    std::vector<wchar_t> Buf(CmdLine.begin(), CmdLine.end());
    Buf.push_back(L'\0');

    if (!CreateProcessW(ClientExe.c_str(), Buf.data(), nullptr, nullptr, FALSE,
                         0, nullptr, WorkDir.c_str(), &Si, &Pi)) {
        std::cerr << "[Bootstrapper] failed to launch Client, GetLastError=" << GetLastError() << "\n";
        return false;
    }
    CloseHandle(Pi.hProcess);
    CloseHandle(Pi.hThread);
    return true;
#else
    pid_t Pid = fork();
    if (Pid == 0) {
        if (chdir(WorkDir.string().c_str()) != 0) {
            _exit(126); // couldnt cd — bail out da child widout even trying execl, da parent would otherwise wrongly think it succeeded
        }
        std::string ExeStr = ClientExe.string();
        execl(ExeStr.c_str(), ExeStr.c_str(), "-j", JoinPath.c_str(), "-t", Base64Ticket.c_str(), (char*)nullptr);
        _exit(127); // execl only returns on failure
    }
    if (Pid < 0) {
        std::cerr << "[Bootstrapper] fork failed\n";
        return false;
    }
    return true;
#endif
}

static std::optional<ParsedArgs> ParseTicketFromArgs(int Argc, char* Argv[]) {
    for (int i = 1; i < Argc; i++) {
        auto Param = URIParser::ExtractTicketParam(Argv[i]);
        if (!Param) continue;
        return ParsedArgs{ *Param, URIParser::Parse(*Param) };
    }
    return std::nullopt;
}

// just prints da breakdown — signature/expiry/everyting else is da
// Client's and Server's concern, da bootstrapper never refuses a
// handoff itself based on anyting in da ticket
static void ResolveTicket(const std::optional<JoinTicket>& Ticket) {
    if (!Ticket) {
        std::cout << "[Bootstrapper] ticket present but unreadable, passing it on anyway\n";
        return;
    }
    std::cout << "[Bootstrapper] ticket: UserId=" << Ticket->UserId
               << " ServerId=" << Ticket->ServerId
               << " ExpiresAt=" << Ticket->ExpiresAt << "\n";
}

int main(int argc, char* argv[]) {
    fs::path CurrentPath = GetCurrentExecutablePath();
    fs::path TargetPath  = GetTargetExecutablePath();

    if (CurrentPath.empty() || TargetPath.empty()) {
        std::cerr << "[Bootstrapper] couldnt resolve paths, bailing\n";
        return 1;
    }

    // already running from da right place — dis IS da no-op path for
    // every launch after da very first one, no separate "first run"
    // flag needed anywhere
    std::error_code Ec;
    if (fs::equivalent(CurrentPath, TargetPath, Ec)) {
        std::cout << "[Bootstrapper] running from target location, continuing\n";

        auto Parsed = ParseTicketFromArgs(argc, argv);
        if (Parsed) {
            ResolveTicket(Parsed->Ticket);
        } else {
            std::cout << "[Bootstrapper] no ticket in args\n";
        }

        fs::path ClientDir = TargetPath.parent_path().parent_path() / "Client";
#ifdef _WIN32
        fs::path ClientExe = ClientDir / "SlateXClient.exe";
#else
        fs::path ClientExe = ClientDir / "SlateXClient";
#endif

        if (!fs::exists(ClientExe, Ec)) {
            std::cout << "[Bootstrapper] Client not found, installing\n";

            if (fs::exists(ClientDir, Ec)) {
                std::error_code RmEc;
                fs::remove_all(ClientDir, RmEc);
            }

            fs::path FontPath = TargetPath.parent_path() / "Assets" / "DMSans-Regular.ttf";
            ProgressWindow Window;
            if (!Window.Init("SlateX", FontPath)) {
                std::cerr << "[Bootstrapper] failed to open progress window\n";
                return 1;
            }

            fs::path TempZip = fs::temp_directory_path() / "slatex_latest.zip";

            Window.SetStatusText("Downloading...");
            Window.Render();

            bool DlOk = Downloader::Download("https://slatex.pro/Clients/latest", TempZip,
                [&](uint64_t Now, uint64_t Total) {
                    Window.PollEvents();
                    if (Total > 0) Window.SetProgress(static_cast<float>(Now) / static_cast<float>(Total));
                    Window.SetStatusText("Downloading... " + std::to_string(Now / 1024) + " KB");
                    Window.Render();
                });

            if (!DlOk) {
                std::cerr << "[Bootstrapper] download failed\n";
                Window.SetStatusText("Download failed");
                Window.Render();
                SDL_Delay(2000);
                Window.Shutdown();
                return 1;
            }

            Window.SetProgress(1.0f);
            Window.SetStatusText("Installing...");
            Window.Render();

            bool ExtractOk = ZipExtractor::Extract(TempZip, ClientDir);

            std::error_code RmEc;
            fs::remove(TempZip, RmEc);
            Window.Shutdown();

            if (!ExtractOk) {
                std::cerr << "[Bootstrapper] extract failed\n";
                return 1;
            }

#ifndef _WIN32
            EnsureExecutable(ClientExe);
#endif

            std::cout << "[Bootstrapper] Client installed\n";
        } else {
            std::cout << "[Bootstrapper] Client already installed\n";
        }

        // registration only happens once we KNOW da Client is actually
        // dere and runnable — never register a URI dat would just
        // fail to hand off to anyting
        if (fs::exists(ClientExe, Ec)) {
            if (RegisterUriScheme(TargetPath)) {
                std::cout << "[Bootstrapper] slatex:// registered\n";
            } else {
                std::cerr << "[Bootstrapper] failed to register slatex://\n";
            }
        }

        // only hand off if we got a ticket string at all — a plain
        // "just install/update" launch has noting to join. Validity
        // (signature, expiry) is da Client's and Server's business
        if (fs::exists(ClientExe, Ec) && Parsed) {
#ifndef _WIN32
            EnsureExecutable(ClientExe);
#endif
            std::cout << "[Bootstrapper] handing off to Client\n";
            if (!LaunchClient(ClientExe, "/GameApi/Generic/Join", Parsed->RawTicket)) {
                std::cerr << "[Bootstrapper] failed to launch Client\n";
                return 1;
            }
        }
        return 0;
    }

    std::cout << "[Bootstrapper] relocating to " << TargetPath << "\n";
    if (!CopySelfTo(TargetPath)) {
        std::cerr << "[Bootstrapper] relocate failed, running in place instead\n";
        return 1;
    }

    RelaunchAndExit(TargetPath, argc, argv);
    return 0; // unreachable, RelaunchAndExit calls std::exit
}