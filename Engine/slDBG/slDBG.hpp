/*
    SlateX - 2026
*/
// меня бросиллииии
// этой осеньююю
#pragma once
#include <string>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <mutex>
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <iostream>
#ifdef _WIN32
    #include <direct.h>    // ← ADD (provides _mkdir on Windows)
    #include <sys/stat.h>
#else
    #include <sys/stat.h>
#endif

// log levels, pretty self explanatory
enum class slLevel {
    Info,
    Warn,
    Err
};

// one log file per category, prefixed with session id
// e.g. Q78R_PhysicsService.log
class LogFile {
public:
    LogFile(const std::string& FilePath, const std::string& Category);
    ~LogFile();

    void WriteLine(slLevel Level, const std::string& Message, const std::string& Detail = "");
    void Info(const std::string& Message, const std::string& Detail = "");
    void Warn(const std::string& Message, const std::string& Detail = "");
    void Err(const std::string& Message, const std::string& Detail = "");

private:
    std::string   m_category;
    std::ofstream m_file;
    std::mutex    m_lock;

    // returns current time as HH:MM:SS.mmm string
    static std::string Timestamp();
};

// static logger factory, session id generated once per process
class slDBG {
private:
    static std::string GenerateSessionId() {
        const char Chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
        srand(static_cast<unsigned>(time(nullptr)));
        std::string Id;
        for (int i = 0; i < 4; i++)
            Id += Chars[rand() % (sizeof(Chars) - 1)];
        return Id;
    }

public:
    // 4-char session id, same for all logs in this process. inline
    // static (C++17) so dis header can be included in as many
    // translation units as you want widout an ODR violation or
    // needing a separate slDBG.cpp compiled into every target — same
    // public access pattern as before (slDBG::SessionId), just header-
    // only now. GenerateSessionId declared ABOVE dis on purpose — some
    // parsers (IntelliSense in particular) dont like a static member
    // initializer forward-referencing a function declared later in da
    // SAME class, even doh real compilers (complete-class context)
    // are fine wif it
    inline static const std::string SessionId = GenerateSessionId();

    // create a new log file for given category
    // path is prefixed with session id automatically
    static LogFile* NewLog(const std::string& FilePath, const std::string& Category) {
        return new LogFile(FilePath, Category);
    }
};

// --- LogFile ---

inline LogFile::LogFile(const std::string& FilePath, const std::string& Category)
    : m_category(Category) {
    // inject session id before filename
    // e.g. "Logs/PhysicsService.log" -> "Logs/Q78R_PhysicsService.log"
    size_t Slash = FilePath.find_last_of("/\\");
    std::string Dir      = (Slash != std::string::npos) ? FilePath.substr(0, Slash + 1) : "";
    std::string FileName = (Slash != std::string::npos) ? FilePath.substr(Slash + 1) : FilePath;
    std::string FullPath = Dir + slDBG::SessionId + "_" + FileName;

    // create dir if it sucks and doesnt exist
    if (!Dir.empty()) {
#ifdef _WIN32
        _mkdir(Dir.c_str());
#else
        mkdir(Dir.c_str(), 0755);
#endif
    }

    m_file.open(FullPath, std::ios::out | std::ios::trunc);

    std::string Header = "[Starting " + Category + " logging] " + Timestamp();
    m_file << Header << "\n";
    m_file.flush();
    std::cout << Header << "\n";
}

inline LogFile::~LogFile() {
    if (m_file.is_open()) {
        std::string Footer = "[" + m_category + " logging stopped] " + Timestamp();
        m_file << Footer << "\n";
        m_file.close();
    }
}

inline void LogFile::WriteLine(slLevel Level, const std::string& Message, const std::string& Detail) {
    std::string LevelStr;
    switch (Level) {
        case slLevel::Info: LevelStr = "Info"; break;
        case slLevel::Warn: LevelStr = "Warn"; break;
        case slLevel::Err:  LevelStr = "Error"; break;
    }

    std::string Line = LevelStr + ": " + Timestamp() + ": " + Message;
    if (!Detail.empty())
        Line += ": " + Detail;

    std::lock_guard<std::mutex> Lock(m_lock);
    m_file << Line << "\n";
    m_file.flush();
}

inline void LogFile::Info(const std::string& Message, const std::string& Detail) {
    WriteLine(slLevel::Info, Message, Detail);
}

inline void LogFile::Warn(const std::string& Message, const std::string& Detail) {
    WriteLine(slLevel::Warn, Message, Detail);
}

inline void LogFile::Err(const std::string& Message, const std::string& Detail) {
    WriteLine(slLevel::Err, Message, Detail);
}

inline std::string LogFile::Timestamp() {
    auto Now = std::chrono::system_clock::now();
    auto T   = std::chrono::system_clock::to_time_t(Now);
    auto Ms  = std::chrono::duration_cast<std::chrono::milliseconds>(
        Now.time_since_epoch()) % 1000;

    std::tm Tm{};
#ifdef _WIN32
    localtime_s(&Tm, &T);
#else
    localtime_r(&T, &Tm);
#endif

    std::ostringstream Ss;
    Ss << std::put_time(&Tm, "%H:%M:%S")
       << "." << std::setfill('0') << std::setw(3) << Ms.count();
    return Ss.str();
}