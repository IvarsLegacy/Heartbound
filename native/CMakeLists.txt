cmake_minimum_required(VERSION 3.21)
project(HerzensbandCore VERSION 1.4.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
# prebuilt CommonLibSSE-NG (the same one BooksmithCore and the other SkyrimDiagnosis plugins use)
set(DIAG "$ENV{SKYRIM_DIAG}" CACHE PATH "")
set(SDK "${DIAG}/DynamicWind-Audit/SDK-Source")
set(PREBUILT "${DIAG}/DynamicWind-Audit/Native-Build")
add_library(HerzensbandCore SHARED src/Main.cpp src/Model.cpp src/UI.cpp src/AI.cpp src/Test.cpp src/Special.cpp src/Bond.cpp src/Scenes.cpp src/Presence.cpp src/Life.cpp src/Legende.cpp src/Friend.cpp src/Lang.cpp src/Overlay.cpp src/Awww.cpp src/Compat.cpp src/Banter.cpp)
target_include_directories(HerzensbandCore PRIVATE "${SDK}/include" "${SDK}/extern/openvr/headers" "${PREBUILT}/vcpkg_installed/x64-windows-static/include" "${PREBUILT}/vcpkg_installed/x64-windows-static/include/directxtk")
target_compile_definitions(HerzensbandCore PRIVATE ENABLE_SKYRIM_SE=1 ENABLE_SKYRIM_AE=1 ENABLE_SKYRIM_VR=1 HAS_SKYRIM_MULTI_TARGETING=1 SKSE_SUPPORT_PATCH_SAFETY=1 SPDLOG_COMPILED_LIB SPDLOG_FMT_EXTERNAL WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(HerzensbandCore PRIVATE
 "${PREBUILT}/_deps/clib-build/CommonLibSSE.lib"
 "${PREBUILT}/vcpkg_installed/x64-windows-static/lib/spdlog.lib"
 "${PREBUILT}/vcpkg_installed/x64-windows-static/lib/fmt.lib"
 "${PREBUILT}/vcpkg_installed/x64-windows-static/lib/DirectXTK.lib"
 "${SDK}/extern/openvr/lib/win64/openvr_api.lib" advapi32 bcrypt d3d11 d3dcompiler dbghelp dxgi ole32 version)
target_compile_options(HerzensbandCore PRIVATE /EHsc /utf-8 /W4 /permissive- /Zc:preprocessor /wd4100 /wd4189)
target_link_options(HerzensbandCore PRIVATE /OPT:REF /OPT:ICF)
