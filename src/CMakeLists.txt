cmake_minimum_required(VERSION 3.25)
project(mgpu_xefg LANGUAGES CXX)

# Copia local de OptiScaler con sus submódulos, de donde salen los headers de FidelityFX (MIT).
set(OPTI "${CMAKE_SOURCE_DIR}/../../optiscaler" CACHE PATH "Carpeta de OptiScaler")
set(FFX "${OPTI}/external/FidelityFX-SDK/ffx-api/include/ffx_api")

add_library(plugin SHARED
    adapters/support.cpp
    adapters/d3d12_cross_adapter/color_transport.cpp
    adapters/dxgi/second_gpu_output.cpp
    adapters/dxgi/game_swapchain.cpp
    application/frame_pipeline.cpp
    plugin/exports.cpp)
set_target_properties(plugin PROPERTIES OUTPUT_NAME mgpu-xefg)
# OptiScaler engancha los métodos de la swapchain por dirección: dos iguales no pueden compartirla.
target_link_options(plugin PRIVATE /OPT:NOICF)

add_executable(juego pruebas/juego.cpp)
add_executable(prueba_ring pruebas/prueba_ring.cpp)

foreach(t plugin juego)
    target_link_libraries(${t} PRIVATE d3d12 dxgi dxguid user32)
    target_include_directories(${t} SYSTEM PRIVATE "${FFX}")
endforeach()
foreach(t plugin juego prueba_ring)
    target_compile_features(${t} PRIVATE cxx_std_20)
    set_target_properties(${t} PROPERTIES CXX_EXTENSIONS OFF MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_definitions(${t} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${t} PRIVATE /W4 /WX /permissive- /utf-8)
endforeach()
enable_testing()
add_test(NAME ring COMMAND prueba_ring)
