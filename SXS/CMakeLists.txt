file(GLOB_RECURSE SXS_SOURCES "*.cpp")

add_executable(SXS ${SXS_SOURCES})

target_link_libraries(SXS PRIVATE
    Runtime
)

add_custom_command(TARGET SXS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/Content"
        "$<TARGET_FILE_DIR:SXS>/Content"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/AppSettings.ini"
        "$<TARGET_FILE_DIR:SXS>"
)
