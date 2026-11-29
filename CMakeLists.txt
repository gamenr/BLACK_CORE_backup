# NOTE: reconstructed — the original CMakeLists.txt was corrupted inside BLACK_CORE.rar (0 bytes after extraction).
# Rebuilt from BLACK_CORE.vcxproj and the CMake-generated build/BLACK_CORE.vcxproj (same sources, libs, flags).
cmake_minimum_required(VERSION 3.24)
project(BLACK_CORE LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(WV2 "${CMAKE_SOURCE_DIR}/packages/Microsoft.Web.WebView2/build/native")

add_executable(BLACK_CORE WIN32
    src/main.cpp
    src/telemetry.cpp
    src/tweaks.cpp
    resources/app.rc)

target_compile_definitions(BLACK_CORE PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
target_include_directories(BLACK_CORE PRIVATE "${WV2}/include")
target_link_directories(BLACK_CORE PRIVATE "${WV2}/x64")
target_link_libraries(BLACK_CORE PRIVATE
    WebView2LoaderStatic.lib iphlpapi ws2_32 version ole32 oleaut32 shlwapi comctl32
    pdh dxgi powrprof advapi32 shell32 dwmapi user32)

if(MSVC)
    target_compile_options(BLACK_CORE PRIVATE /utf-8 /W4 /guard:cf)
    target_link_options(BLACK_CORE PRIVATE /HIGHENTROPYVA /guard:cf)
endif()

# Keep web/ next to the exe, and stamp the version the launcher compares against
add_custom_command(TARGET BLACK_CORE POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/web" "$<TARGET_FILE_DIR:BLACK_CORE>/web"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/VERSION" "$<TARGET_FILE_DIR:BLACK_CORE>/version.txt")

# ---- Launcher / update engine --------------------------------------------------------------
add_executable(BLACK_CORE_Launcher WIN32
    launcher/main.cpp
    launcher/updater.cpp
    launcher/download.cpp
    launcher/verifier.cpp
    launcher/installer.cpp
    resources/launcher.rc)

target_compile_definitions(BLACK_CORE_Launcher PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
target_include_directories(BLACK_CORE_Launcher PRIVATE "${WV2}/include")
target_link_directories(BLACK_CORE_Launcher PRIVATE "${WV2}/x64")
target_link_libraries(BLACK_CORE_Launcher PRIVATE
    WebView2LoaderStatic.lib winhttp bcrypt ole32 oleaut32 shlwapi advapi32 shell32 dwmapi user32)

if(MSVC)
    target_compile_options(BLACK_CORE_Launcher PRIVATE /utf-8 /W4 /guard:cf)
    target_link_options(BLACK_CORE_Launcher PRIVATE /HIGHENTROPYVA /guard:cf)
endif()

add_custom_command(TARGET BLACK_CORE_Launcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/launcher/web" "$<TARGET_FILE_DIR:BLACK_CORE_Launcher>/launcher-web")
