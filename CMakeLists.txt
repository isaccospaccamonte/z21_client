cmake_minimum_required(VERSION 3.16)

project(z21_client
    VERSION 0.1.0
    DESCRIPTION "Client C per il protocollo Roco Z21 LAN"
    LANGUAGES C)

# Opzioni ------------------------------------------------------------------
option(Z21_BUILD_TESTS    "Compila i test del codec"     ON)
option(Z21_BUILD_EXAMPLES "Compila gli esempi (z21_cli)"  ON)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Libreria -------------------------------------------------------------------
# Target "z21": libreria statica con header pubblici in include/z21/.
# Altri sottoprogetti (es. bridge/) la usano con target_link_libraries(... z21).
add_library(z21 STATIC
    src/z21_frame.c
    src/z21_encode.c
    src/z21_decode.c
    src/z21_transport.c
    src/z21_client.c
    src/z21_commands.c
    src/z21_strings.c
)
add_library(z21::z21 ALIAS z21)

target_include_directories(z21
    PUBLIC  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:include>
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(WIN32)
    target_link_libraries(z21 PUBLIC ws2_32)
endif()

if(MSVC)
    target_compile_options(z21 PRIVATE /W4)
    target_compile_definitions(z21 PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(z21 PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
endif()

# Test ------------------------------------------------------------------------
if(Z21_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Esempi ------------------------------------------------------------------------
if(Z21_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# Sottoprogetto opzionale del ponte WebSocket (sviluppato a parte).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/bridge/CMakeLists.txt)
    add_subdirectory(bridge)
endif()

# Installazione ----------------------------------------------------------------
include(GNUInstallDirs)
install(TARGETS z21 EXPORT z21Targets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/z21 DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
