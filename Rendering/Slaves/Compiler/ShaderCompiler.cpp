/*
    SlateX - 2026
*/
#include "ShaderCompiler.hpp"
#include <fstream>
#include <unordered_map>
#include <iostream>

// режет файл на { tag -> source } по строкам "#type <tag>"
static bool ParseSections(const std::string& Path,
                           std::unordered_map<std::string, std::string>& Out) {
    std::ifstream File(Path);
    if (!File.is_open()) {
        std::cerr << "[ShaderCompiler] Cannot open: " << Path << "\n";
        return false;
    }

    std::string Line;
    std::string* Cur = nullptr;

    while (std::getline(File, Line)) {
        // fuck windows line endings
        if (!Line.empty() && Line.back() == '\r')
            Line.pop_back();

        if (Line.rfind("#type ", 0) == 0) {
            std::string Tag = Line.substr(6);
            while (!Tag.empty() && Tag.back() == ' ') Tag.pop_back();
            Out[Tag] = "";
            Cur = &Out[Tag];
            continue;
        }
        if (Cur) *Cur += Line + "\n";
    }
    return !Out.empty();
}

GLuint ShaderCompiler::CompileStage(const std::string& Src, GLenum Type) {
    GLuint Shader = glCreateShader(Type);
    const char* C = Src.c_str();
    glShaderSource(Shader, 1, &C, nullptr);
    glCompileShader(Shader);

    GLint Ok;
    glGetShaderiv(Shader, GL_COMPILE_STATUS, &Ok);
    if (!Ok) {
        char Log[512];
        glGetShaderInfoLog(Shader, 512, nullptr, Log);
        std::cerr << "[ShaderCompiler] "
                  << (Type == GL_VERTEX_SHADER ? "Vertex" : "Fragment")
                  << " error: " << Log << "\n";
        glDeleteShader(Shader);
        return 0;
    }
    return Shader;
}

GLuint ShaderCompiler::Link(GLuint Vert, GLuint Frag, const std::string& Label) {
    GLuint Program = glCreateProgram();
    glAttachShader(Program, Vert);
    glAttachShader(Program, Frag);
    glLinkProgram(Program);
    glDeleteShader(Vert);
    glDeleteShader(Frag);

    GLint Ok;
    glGetProgramiv(Program, GL_LINK_STATUS, &Ok);
    if (!Ok) {
        char Log[512];
        glGetProgramInfoLog(Program, 512, nullptr, Log);
        std::cerr << "[ShaderCompiler] Link error (" << Label << "): " << Log << "\n";
        glDeleteProgram(Program);
        return 0;
    }
    std::cout << "[ShaderCompiler] Compiled: " << Label << "\n";
    return Program;
}

GLuint ShaderCompiler::Compile(const std::string& Path) {
    return CompileNamed(Path, "vertex", "fragment");
}

GLuint ShaderCompiler::CompileNamed(const std::string& Path,
                                     const std::string& VertTag,
                                     const std::string& FragTag) {
    std::unordered_map<std::string, std::string> Sections;
    if (!ParseSections(Path, Sections)) return 0;

    auto VIt = Sections.find(VertTag);
    auto FIt = Sections.find(FragTag);

    if (VIt == Sections.end()) {
        std::cerr << "[ShaderCompiler] Section '#type " << VertTag
                  << "' not found in: " << Path << "\n";
        return 0;
    }
    if (FIt == Sections.end()) {
        std::cerr << "[ShaderCompiler] Section '#type " << FragTag
                  << "' not found in: " << Path << "\n";
        return 0;
    }

    GLuint Vert = CompileStage(VIt->second, GL_VERTEX_SHADER);
    GLuint Frag = CompileStage(FIt->second, GL_FRAGMENT_SHADER);
    if (!Vert || !Frag) {
        if (Vert) glDeleteShader(Vert);
        if (Frag) glDeleteShader(Frag);
        return 0;
    }

    return Link(Vert, Frag, Path + "[" + VertTag + "/" + FragTag + "]");
}