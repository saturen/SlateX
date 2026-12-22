enable_language(C)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

file(GLOB_RECURSE ENGINE_SOURCES "*.cpp")
file(GLOB_RECURSE ENGINE_C_SOURCES "*.c")

add_library(Engine STATIC ${ENGINE_SOURCES} ${ENGINE_C_SOURCES})

target_include_directories(Engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(Engine PUBLIC
    magic_enum::magic_enum
    GameNetworkingSockets::GameNetworkingSockets
    OpenSSL::SSL
    OpenSSL::Crypto
    protobuf::libprotobuf
    ${LUA_LIBRARIES}
    sol2::sol2
    ${BULLET_LIBRARIES}
    CURL::libcurl
)
target_precompile_headers(Engine PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/stdafx.h")
if(MSVC)
    add_compile_options(/bigobj)
endif()

if(WIN32)
    target_link_libraries(Engine PUBLIC ws2_32 crypt32)
else()
    add_compile_options(-Wno-pedantic)
endif()

