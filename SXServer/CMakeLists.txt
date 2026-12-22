file(GLOB_RECURSE SXSERVER_SOURCES "*.cpp")

add_executable(SXServer ${SXSERVER_SOURCES})

target_link_libraries(SXServer PRIVATE
    Runtime
)

# no Content copy — da server gets handed paths by da Workshop and owns
# nothing; only da settings file, same as SXS does
add_custom_command(TARGET SXServer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/AppSettings.ini"
        "$<TARGET_FILE_DIR:SXServer>"
)
