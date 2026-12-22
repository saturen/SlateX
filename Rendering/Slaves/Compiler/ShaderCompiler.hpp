/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <GLES3/gl3.h>

// ShaderCompiler — один .glsl файл, несколько секций через "#type <tag>",
// что позволяет держать vertex+fragment (и кучу вариантов, типа sky) в
// одном Content/shaders/default.glsl вместо кучи мелких файлов.
//
// формат секции:
//   #type vertex
//   ...код...
//   #type fragment
//   ...код...
class ShaderCompiler {
public:
    // legacy-шорткат, ищет секции "vertex"/"fragment"
    static GLuint Compile(const std::string& Path);

    // ищет секции по конкретным тегам — нужно для sky_cubemap/sky_sphere
    // и для пользовательских шейдеров, где тегов может быть произвольно много
    static GLuint CompileNamed(const std::string& Path,
                                const std::string& VertTag,
                                const std::string& FragTag);

    static GLuint CompileStage(const std::string& Src, GLenum Type);
    static GLuint Link(GLuint Vert, GLuint Frag, const std::string& Label);
};