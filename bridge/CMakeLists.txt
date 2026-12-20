# z21-bridge: server HTTP/WebSocket che collega il frontend web alla libreria z21.
# Viene incluso dal CMakeLists.txt di root con add_subdirectory(bridge).

add_executable(z21-bridge
    src/main.c
    src/bridge.c
    src/ws_server.c
    src/json.c
    src/sha1.c
    src/net.c
)

target_link_libraries(z21-bridge PRIVATE z21)

if(WIN32)
    target_link_libraries(z21-bridge PRIVATE ws2_32)
endif()

if(NOT WIN32)
    # il progetto compila in C11 "puro": servono le estensioni POSIX per i socket
    target_compile_definitions(z21-bridge PRIVATE _POSIX_C_SOURCE=200809L)
endif()

if(MSVC)
    target_compile_options(z21-bridge PRIVATE /W4)
    target_compile_definitions(z21-bridge PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(z21-bridge PRIVATE -Wall -Wextra -Wpedantic)
endif()
