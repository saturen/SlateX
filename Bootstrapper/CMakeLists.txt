cmake_minimum_required(VERSION 3.16)
project(SlateXBootstrapper LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ON  = triplet x64-windows-static  -> /MT, nuffin to install on da player's PC
# OFF = triplet x64-windows-static-md -> /MD, needs VC++ Redistributable
# dis HAS to match da triplet da build script picked, or you get LNK2038
option(SLATEX_STATIC_CRT "Link da C runtime statically (Windows)" OFF)
if(MSVC)
    cmake_policy(SET CMP0091 NEW)
    if(SLATEX_STATIC_CRT)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()
endif()

find_package(SDL2 CONFIG REQUIRED)
find_package(SDL2_ttf CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
if(NOT WIN32)
    find_package(CURL REQUIRED) # Windows downloads through WinHTTP (see Downloader.hpp), no curl needed
endif()

add_executable(SlateXBootstrapper Main.cpp)

target_link_libraries(SlateXBootstrapper PRIVATE
    $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
    $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
    $<IF:$<TARGET_EXISTS:SDL2_ttf::SDL2_ttf>,SDL2_ttf::SDL2_ttf,SDL2_ttf::SDL2_ttf-static>
    ZLIB::ZLIB
)

if(WIN32)
    target_link_libraries(SlateXBootstrapper PRIVATE winhttp shell32 ole32 advapi32)
else()
    target_link_libraries(SlateXBootstrapper PRIVATE CURL::libcurl)
endif()

add_custom_command(TARGET SlateXBootstrapper POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets"
        "$<TARGET_FILE_DIR:SlateXBootstrapper>/Assets"
)