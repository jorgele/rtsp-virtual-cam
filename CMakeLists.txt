cmake_minimum_required(VERSION 3.21)
# La versión llega desde CI (-DRVC_VERSION=x.y.z, tomada del tag); el mismo número va en los
# recursos de versión de cada programa y en el instalador.
set(RVC_VERSION "0.0.0" CACHE STRING "Versión del producto (x.y.z)")
if(NOT RVC_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "RVC_VERSION debe ser x.y.z (se recibió '${RVC_VERSION}')")
endif()
project(RtspVirtualCam VERSION ${RVC_VERSION} LANGUAGES CXX)
configure_file(cmake/version.h.in ${CMAKE_BINARY_DIR}/generated/version.h)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    # Runtime estático: la DLL se carga dentro de servicios de Windows y no debe depender del redistribuible.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8 /W4 /permissive- /EHsc /wd4100)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

# ---------------------------------------------------------------- común (portable)
set(COMMON_SOURCES
    common/CameraSettings.cpp
    common/ColorConvert.cpp
    common/GstApi.cpp
    common/ImageProcessor.cpp
    common/Lang.cpp
    common/Log.cpp
    common/RtspReceiver.cpp
)
if(WIN32)
    list(APPEND COMMON_SOURCES common/WinUtil.cpp)
endif()
add_library(rvc_common STATIC ${COMMON_SOURCES})
target_include_directories(rvc_common PUBLIC common)
find_package(Threads REQUIRED)
target_link_libraries(rvc_common PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

# ---------------------------------------------------------------- pruebas
enable_testing()
add_executable(settings_tests tests/settings_tests.cpp)
target_link_libraries(settings_tests PRIVATE rvc_common)
add_test(NAME settings_tests COMMAND settings_tests)

add_executable(color_tests tests/color_tests.cpp)
target_link_libraries(color_tests PRIVATE rvc_common)
add_test(NAME color_tests COMMAND color_tests)

add_executable(image_tests tests/image_tests.cpp)
target_link_libraries(image_tests PRIVATE rvc_common)
add_test(NAME image_tests COMMAND image_tests)

add_executable(lang_tests tests/lang_tests.cpp)
target_link_libraries(lang_tests PRIVATE rvc_common)
add_test(NAME lang_tests COMMAND lang_tests)

if(NOT WIN32)
    # Prueba de integración contra un servidor RTSP real (tests/fake_camera.py)
    add_executable(receiver_test tests/receiver_test.cpp)
    target_link_libraries(receiver_test PRIVATE rvc_common)
endif()

if(WIN32)
    # ------------------------------------------------------------ cámara virtual (servidor COM)
    add_library(RtspVCam SHARED
        vcam/Activator.cpp
        vcam/dllmain.cpp
        vcam/FrameProvider.cpp
        vcam/MediaSource.cpp
        vcam/MediaStream.cpp
        vcam/RtspVCam.def
        vcam/vcam.rc
    )
    target_include_directories(RtspVCam PRIVATE ${CMAKE_BINARY_DIR}/generated)
    target_precompile_headers(RtspVCam PRIVATE vcam/pch.h)
    target_link_libraries(RtspVCam PRIVATE rvc_common mfplat mfuuid mf mfsensorgroup propsys ole32 gdi32 crypt32 advapi32 shell32 delayimp)
    # mfsensorgroup.dll solo tiene todas las funciones en Windows 11: carga diferida.
    target_link_options(RtspVCam PRIVATE /DELAYLOAD:mfsensorgroup.dll)

    # ------------------------------------------------------------ app de configuración
    add_executable(RtspCamConfig WIN32
        config/main.cpp
        config/PreviewWindow.cpp
        config/Registration.cpp
        config/UiText.cpp
        config/DevSnapshot.cpp
        config/app.rc
    )
    target_include_directories(RtspCamConfig PRIVATE ${CMAKE_BINARY_DIR}/generated)
    target_link_libraries(RtspCamConfig PRIVATE rvc_common comctl32 mfplat mfuuid shell32 ole32 gdi32 user32)
    # el manifiesto (administrador, DPI, controles comunes v6) va en app.rc
    target_link_options(RtspCamConfig PRIVATE /MANIFEST:NO)

    install(TARGETS RtspVCam RtspCamConfig RUNTIME DESTINATION .)
endif()
