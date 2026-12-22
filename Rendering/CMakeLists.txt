file(GLOB_RECURSE RENDERING_SOURCES "*.cpp")

add_library(Rendering STATIC ${RENDERING_SOURCES})

target_sources(Rendering PRIVATE
    ${CMAKE_SOURCE_DIR}/third_party/imgui_impl_opengl3.cpp)
target_include_directories(Rendering PRIVATE
    ${CMAKE_SOURCE_DIR}/third_party)

target_include_directories(Rendering PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(Rendering PUBLIC IMGUI_IMPL_OPENGL_ES3)

target_link_libraries(Rendering PUBLIC
    Engine
    Network
    imgui::imgui
    SDL2::SDL2
    SDL2::SDL2main
)

if(WIN32)
    target_link_libraries(Rendering PUBLIC
        unofficial::angle::libGLESv2
        unofficial::angle::libEGL
    )
else()
    target_link_libraries(Rendering PUBLIC
        GLESv2
        EGL
    )
endif()
target_precompile_headers(Rendering PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/stdafx.h")
