file(GLOB_RECURSE WORKSHOP_SOURCES "*.cpp")

add_executable(SlateXWorkshop ${WORKSHOP_SOURCES})

# same as the Client: Runtime brings LuaVM + Engine (FemkaDM, Reflection,
# Serialization), Rendering brings the GL pipeline + ImGui backends
target_link_libraries(SlateXWorkshop PRIVATE
    Runtime
    Rendering
)
target_precompile_headers(SlateXWorkshop PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/stdafx.h")

if(WIN32)
    # open/save file dialogs (GetOpenFileNameA/GetSaveFileNameA)
    target_link_libraries(SlateXWorkshop PRIVATE comdlg32)
endif()

add_custom_command(TARGET SlateXWorkshop POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/Content"
        "$<TARGET_FILE_DIR:SlateXWorkshop>/Content"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/WorkshopIcons"
        "$<TARGET_FILE_DIR:SlateXWorkshop>/Content/Icons"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/AppSettings.ini"
        "$<TARGET_FILE_DIR:SlateXWorkshop>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/Bootstrapper/Assets/DMSans-Regular.ttf"
        "$<TARGET_FILE_DIR:SlateXWorkshop>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SXServer>
        "$<TARGET_FILE_DIR:SlateXWorkshop>"
)

# da Workshop ships standalone — da trimmed solo server rides with it
add_dependencies(SlateXWorkshop SXServer)

if(WIN32)
    # vcpkg's applocal copied libGLESv2 but skipped libEGL (it's not in the
    # exe's import table - SDL loads it by name at runtime, so the scan
    # never sees it). Copy the ANGLE pair explicitly so a fresh build dir
    # is always runnable.
    add_custom_command(TARGET SlateXWorkshop POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:unofficial::angle::libEGL>
            $<TARGET_FILE_DIR:SlateXWorkshop>
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:unofficial::angle::libGLESv2>
            $<TARGET_FILE_DIR:SlateXWorkshop>
    )
endif()