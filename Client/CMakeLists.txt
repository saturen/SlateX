file(GLOB_RECURSE CLIENT_SOURCES "*.cpp")

add_executable(SlateXClient ${CLIENT_SOURCES})

target_link_libraries(SlateXClient PRIVATE
    Runtime
    Rendering
)

add_custom_command(TARGET SlateXClient POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/Content"
        "$<TARGET_FILE_DIR:SlateXClient>/Content"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/AppSettings.ini"
        "$<TARGET_FILE_DIR:SlateXClient>"
)
