cmake_minimum_required(VERSION 3.25)
project(mgpu_xefg LANGUAGES CXX)

# Copia local de OptiScaler con sus submódulos, de donde salen los headers de FidelityFX (MIT).
set(OPTI "${CMAKE_SOURCE_DIR}/../../optiscaler" CACHE PATH "Carpeta de OptiScaler")
set(FFX "${OPTI}/external/FidelityFX-SDK/ffx-api/include/ffx_api")

set(NUCLEO
    common/errors.cpp
    common/handle.cpp
    common/log.cpp
    application/frame_pipeline.cpp
    application/pipeline_stats.cpp)
add_library(plugin SHARED
    ${NUCLEO}
    adapters/d3d12/game_queue.cpp
    adapters/d3d12/gpu_work.cpp
    adapters/d3d12_cross_adapter/color_transport.cpp
    adapters/dxgi/game_buffers.cpp
    adapters/dxgi/game_swapchain.cpp
    adapters/dxgi/latency_credits.cpp
    adapters/dxgi/second_gpu_output.cpp
    plugin/assembly.cpp
    plugin/exports.cpp
    plugin/generation_inputs.cpp
    plugin/swapchain_request.cpp)
set_target_properties(plugin PROPERTIES OUTPUT_NAME mgpu-xefg)
# OptiScaler engancha los métodos de la swapchain por dirección: dos iguales no pueden compartirla.
target_link_options(plugin PRIVATE /OPT:NOICF)

add_executable(juego pruebas/juego.cpp)
add_executable(prueba_ring pruebas/prueba_ring.cpp)
# El flujo completo con piezas falsas, sin GPU.
add_executable(prueba_flujo pruebas/prueba_flujo.cpp ${NUCLEO})

foreach(t plugin juego)
    target_link_libraries(${t} PRIVATE d3d12 dxgi dxguid user32)
    target_include_directories(${t} SYSTEM PRIVATE "${FFX}")
endforeach()
foreach(t plugin juego prueba_ring prueba_flujo)
    target_include_directories(${t} PRIVATE "${CMAKE_SOURCE_DIR}")
    target_compile_features(${t} PRIVATE cxx_std_20)
    set_target_properties(${t} PROPERTIES CXX_EXTENSIONS OFF MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_definitions(${t} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${t} PRIVATE /W4 /WX /permissive- /utf-8)
endforeach()
# Aparte del DLL: comparten el nombre del registro.
set_target_properties(prueba_ring prueba_flujo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/pruebas")
enable_testing()
add_test(NAME ring COMMAND prueba_ring)
add_test(NAME flujo COMMAND prueba_flujo)
