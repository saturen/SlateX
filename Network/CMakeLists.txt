file(GLOB_RECURSE NETWORK_SOURCES "*.cpp")

add_library(Network STATIC ${NETWORK_SOURCES})

target_include_directories(Network PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(Network PUBLIC
    Engine
    GameNetworkingSockets::GameNetworkingSockets
)
target_precompile_headers(Network PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/stdafx.h")
