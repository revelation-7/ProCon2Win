cmake_minimum_required(VERSION 3.16)
project(ProCon2Win VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================
# 1. Dependencies
# ============================================================

# --- libusb (vcpkg) ---
if(DEFINED ENV{VCPKG_ROOT})
    set(VCPKG_INSTALLED "$ENV{VCPKG_ROOT}/installed/x64-windows")
endif()

find_path(LIBUSB_INCLUDE_DIR
    NAMES libusb.h
    PATHS "${VCPKG_INSTALLED}/include/libusb-1.0"
)
find_library(LIBUSB_LIBRARY
    NAMES libusb-1.0 usb-1.0
    PATHS "${VCPKG_INSTALLED}/lib"
)
if(NOT LIBUSB_INCLUDE_DIR OR NOT LIBUSB_LIBRARY)
    message(FATAL_ERROR "libusb not found. Install with: vcpkg install libusb")
endif()

add_library(libusb UNKNOWN IMPORTED)
set_target_properties(libusb PROPERTIES
    IMPORTED_LOCATION "${LIBUSB_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${LIBUSB_INCLUDE_DIR}"
)

# LGPL: must ship DLL alongside the executable
find_file(LIBUSB_DLL
    NAMES libusb-1.0.dll
    PATHS "${VCPKG_INSTALLED}/bin" "${VCPKG_INSTALLED}/debug/bin"
)
message(STATUS "libusb: ${LIBUSB_LIBRARY}")
message(STATUS "libusb DLL: ${LIBUSB_DLL}")

# --- ViGEmClient (pre-built static lib) ---
set(VIGEM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../ViGEmClient")
set(VIGEM_INC  "${VIGEM_ROOT}/include")
set(VIGEM_LIB  "${VIGEM_ROOT}/build/Release/ViGEmClient.lib")

if(NOT EXISTS "${VIGEM_LIB}")
    message(FATAL_ERROR "ViGEmClient.lib not found at ${VIGEM_LIB}. "
                        "Build it: cd ../ViGEmClient && cmake -B build && cmake --build build --config Release")
endif()

add_library(vigemclient STATIC IMPORTED)
set_target_properties(vigemclient PROPERTIES
    IMPORTED_LOCATION "${VIGEM_LIB}"
    INTERFACE_INCLUDE_DIRECTORIES "${VIGEM_INC}"
)
target_link_libraries(vigemclient INTERFACE setupapi)

message(STATUS "ViGEmClient: ${VIGEM_LIB}")

# ============================================================
# 2. Cross-platform C Libraries
# ============================================================

# --- ns2input: Core protocol library (reads NS2 Pro Controller input) ---
add_library(ns2input STATIC
    libs/ns2input/ns2input.c
)
target_include_directories(ns2input
    PUBLIC  libs/ns2input
    PRIVATE libs/ns2input
)
target_link_libraries(ns2input PUBLIC libusb)
if(MSVC)
    target_compile_options(ns2input PRIVATE /utf-8)
endif()

# --- ns2map: Input mapping library ---
add_library(ns2map STATIC
    libs/ns2map/ns2_ds4.c
    libs/ns2map/ns2_x360.c
    libs/ns2map/ns2_remap.c
)
target_include_directories(ns2map
    PUBLIC  libs/ns2map
    PRIVATE libs/ns2map
)
target_link_libraries(ns2map PUBLIC ns2input)
target_include_directories(ns2map SYSTEM PRIVATE "${VIGEM_INC}")
if(MSVC)
    target_compile_options(ns2map PRIVATE /utf-8)
endif()

# --- config: Simple key=value configuration ---
add_library(config STATIC
    libs/config/config.c
)
target_include_directories(config
    PUBLIC  libs/config
    PRIVATE libs/config
)
if(MSVC)
    target_compile_options(config PRIVATE /utf-8)
endif()

# ============================================================
# 3. Proxy Layer (Windows ViGEmBus)
# ============================================================

# --- engine: NS2 polling + mapping → ViGEmBus virtual devices (Windows only) ---
add_library(engine STATIC
    src/engine/engine.c
)
target_include_directories(engine
    PUBLIC  src/engine
    PRIVATE src/engine
)
target_link_libraries(engine PUBLIC ns2input ns2map vigemclient)
target_include_directories(engine PRIVATE libs/config)
target_include_directories(engine SYSTEM PRIVATE "${VIGEM_INC}")
if(MSVC)
    target_compile_options(engine PRIVATE /utf-8)
endif()

# ============================================================
# 4. GUI — Dear ImGui Unified Application
# ============================================================

# --- procon2win: Unified GUI (Dashboard + Proxy + Config + Tray) ---
add_executable(procon2win WIN32
    src/gui/main.cpp
    src/gui/tray.cpp
    src/gui/proxy_runner.cpp
    src/gui/view_dashboard.cpp
    src/gui/view_proxy.cpp
    src/gui/view_config.cpp
    src/gui/view_settings.cpp
    src/gui/resource.rc
    # Dear ImGui core
    libs/imgui/imgui.cpp
    libs/imgui/imgui_draw.cpp
    libs/imgui/imgui_widgets.cpp
    libs/imgui/imgui_tables.cpp
    libs/imgui/backends/imgui_impl_win32.cpp
    libs/imgui/backends/imgui_impl_dx11.cpp
    libs/imgui/imgui_demo.cpp
)
target_link_libraries(procon2win PRIVATE engine config ns2input ns2map vigemclient d3d11 dxgi d3dcompiler)
target_include_directories(procon2win PRIVATE src/gui libs/imgui libs/imgui/backends libs/config)
target_include_directories(procon2win SYSTEM PRIVATE "${VIGEM_INC}")
target_compile_definitions(procon2win PRIVATE _CRT_SECURE_NO_WARNINGS)
if(MSVC)
    target_compile_options(procon2win PRIVATE /utf-8 /bigobj)
endif()
# Copy libusb DLL to output
if(LIBUSB_DLL)
    add_custom_command(TARGET procon2win POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${LIBUSB_DLL}" "$<TARGET_FILE_DIR:procon2win>"
        COMMENT "Copying libusb-1.0.dll"
    )
endif()

# ============================================================
# 5. CLI Executables (kept for headless/testing use)
# ============================================================

# --- procon2win-cli-proxy: Headless ViGEmBus engine ---
add_executable(procon2win-cli-proxy
    src/cli/procon2win-cli-proxy.c
)
target_link_libraries(procon2win-cli-proxy PRIVATE engine config)
target_compile_definitions(procon2win-cli-proxy PRIVATE _CRT_SECURE_NO_WARNINGS)
target_include_directories(procon2win-cli-proxy PRIVATE src/cli)
if(MSVC)
    target_compile_options(procon2win-cli-proxy PRIVATE /utf-8)
endif()
if(LIBUSB_DLL)
    add_custom_command(TARGET procon2win-cli-proxy POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${LIBUSB_DLL}" "$<TARGET_FILE_DIR:procon2win-cli-proxy>"
        COMMENT "Copying libusb-1.0.dll"
    )
endif()

# --- procon2win-cli-test: Console test/dashboard ---
add_executable(procon2win-cli-test
    src/cli/procon2win-cli-test.c
    src/cli/display.c
)
target_link_libraries(procon2win-cli-test PRIVATE ns2input)
target_compile_definitions(procon2win-cli-test PRIVATE _CRT_SECURE_NO_WARNINGS)
target_include_directories(procon2win-cli-test PRIVATE src/cli)
if(WIN32)
    target_link_libraries(procon2win-cli-test PRIVATE winmm)
endif()
if(MSVC)
    target_compile_options(procon2win-cli-test PRIVATE /utf-8)
endif()

# --- procon2win-cli-config: Interactive button remapping tool ---
add_executable(procon2win-cli-config
    src/cli/procon2win-cli-config.cpp
)
target_link_libraries(procon2win-cli-config PRIVATE ns2input ns2map config)
target_include_directories(procon2win-cli-config PRIVATE src/cli)
if(MSVC)
    target_compile_options(procon2win-cli-config PRIVATE /utf-8)
endif()
