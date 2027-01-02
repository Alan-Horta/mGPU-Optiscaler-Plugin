cmake_minimum_required(VERSION 3.25)
project(mgpu_xefg LANGUAGES CXX)

# Copia local de OptiScaler con sus submódulos, de donde salen los headers de FidelityFX (MIT).
set(OPTI "${CMAKE_SOURCE_DIR}/../../optiscaler" CACHE PATH "Carpeta de OptiScaler")
set(FFX "${OPTI}/external/FidelityFX-SDK/ffx-api/include/ffx_api")

# El generador de dlssg-to-xefg (FakeMichau, GPL-3.0). Fuera: su entrada NGX y su registro. Su carpeta no se toca:
# los parches de terceros/parches se aplican a una copia, al configurar. Si uno ya no entra, hay que revisar qué cambió.
set(TERCEROS "${CMAKE_SOURCE_DIR}/../terceros")
set(FAKE "${TERCEROS}/dlssg-to-xefg")
file(GLOB GENERADOR "${FAKE}/src/*.cpp")
list(FILTER GENERADOR EXCLUDE REGEX "/(Exports|Log)\\.cpp$")
find_package(Git REQUIRED)
set(PARCHADO "${CMAKE_BINARY_DIR}/generado")
# VtableHooks.h y todos los que lo incluyen: si uno se quedara con el original, habría dos versiones en la misma DLL.
set(PARCHADOS FrameGenerator.cpp XeFG.cpp NetworkPort.cpp BarrierHook.cpp WaveMatrix.cpp XmxUploads.cpp VtableHooks.h)
foreach(archivo ${PARCHADOS})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FAKE}/src/${archivo}")
    configure_file("${FAKE}/src/${archivo}" "${PARCHADO}/tmp/${archivo}" @ONLY NEWLINE_STYLE UNIX)
    list(REMOVE_ITEM GENERADOR "${FAKE}/src/${archivo}")
    list(APPEND GENERADOR "${PARCHADO}/${archivo}")
endforeach()
file(GLOB PARCHES CONFIGURE_DEPENDS "${TERCEROS}/parches/*.patch")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PARCHES})
# GIT_CEILING_DIRECTORIES: dentro de un repositorio, git apply se salta sin avisar lo que no es suyo.
execute_process(COMMAND ${CMAKE_COMMAND} -E env "GIT_CEILING_DIRECTORIES=${PARCHADO}" "${GIT_EXECUTABLE}" apply ${PARCHES}
    WORKING_DIRECTORY "${PARCHADO}/tmp" COMMAND_ERROR_IS_FATAL ANY)
foreach(archivo ${PARCHADOS})
    file(COPY_FILE "${PARCHADO}/tmp/${archivo}" "${PARCHADO}/${archivo}" ONLY_IF_DIFFERENT)
endforeach()
file(REMOVE_RECURSE "${PARCHADO}/tmp")
add_library(xefg STATIC ${GENERADOR} adapters/xefg/hudless.cpp adapters/xefg/reduced_unet.cpp adapters/xefg/registro.cpp adapters/xefg/reporte.cpp adapters/xefg/sin_vulkan.cpp)
target_include_directories(xefg SYSTEM PUBLIC "${FAKE}/src" "${FAKE}/third_party/Vulkan-Headers/include" "${FAKE}/third_party/dxil-spirv")
target_include_directories(xefg PRIVATE "${CMAKE_SOURCE_DIR}" "${TERCEROS}")
target_compile_definitions(xefg PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN BUILD_NUMBER=36 BUILD_COMMIT=c2ee449)
target_compile_options(xefg PRIVATE /MP /W0 /utf-8)
target_compile_features(xefg PRIVATE cxx_std_20)
set_target_properties(xefg PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Su pestaña para el menú de OptiScaler no se usa (plugin/xefg_menu.cpp dibuja sus ajustes): sin exportar y con otro nombre.
# Report, renombrado, pasa antes por adapters/xefg/reporte.cpp.
set_source_files_properties("${FAKE}/src/Plugin.cpp" PROPERTIES COMPILE_DEFINITIONS "dllexport=noinline;OptiPluginInit=xefgPluginInit;Report=xefgReport")

set(NUCLEO
    common/clock.cpp
    common/errors.cpp
    common/handle.cpp
    common/log.cpp
    common/paths.cpp
    application/frame_pipeline.cpp
    application/pipeline_stats.cpp)
set(CRUCE
    adapters/d3d12/game_inputs.cpp
    adapters/d3d12/game_queue.cpp
    adapters/d3d12/gpu_work.cpp
    adapters/d3d12/input_copier.cpp
    adapters/d3d12/output_frames.cpp
    adapters/d3d12/reflex_queue.cpp
    adapters/d3d12_cross_adapter/frame_transport.cpp
    adapters/d3d12_cross_adapter/copy_timer.cpp
    adapters/d3d12_cross_adapter/return_stage.cpp
    adapters/d3d12_cross_adapter/shared_buffers.cpp
    adapters/d3d12_cross_adapter/shared_heap.cpp
    adapters/d3d12_cross_adapter/shared_textures.cpp
)
set(GENERACION
    adapters/d3d12/generation_stage.cpp
    adapters/fsr3/fsr3_interpolator.cpp
    adapters/fsr3/fsr3_library.cpp
    adapters/ngx/helix_interpolator.cpp
    adapters/ngx/helix_library.cpp
    adapters/xefg/xefg_interpolator.cpp)
add_library(plugin SHARED
    ${NUCLEO}
    ${CRUCE}
    ${GENERACION}
    adapters/dxgi/frame_presenter.cpp
    adapters/dxgi/second_gpu_output.cpp
    adapters/dxgi/gpu_choice.cpp
    adapters/dxgi/discreet_queue.cpp
    adapters/dxgi/game_buffers.cpp
    adapters/dxgi/game_output.cpp
    adapters/dxgi/game_swapchain.cpp
    adapters/dxgi/latency_credits.cpp
    adapters/vulkan/shared_image.cpp
    adapters/vulkan/vulkan_device.cpp
    adapters/vulkan/vulkan_game_queue.cpp
    adapters/vulkan/vulkan_input_copier.cpp
    adapters/vulkan/vulkan_swapchain.cpp
    plugin/assembly.cpp
    plugin/exports.cpp
    plugin/generation_inputs.cpp
    plugin/generators_menu.cpp
    plugin/experimental_menu.cpp
    plugin/menu.cpp
    plugin/swapchain_request.cpp
    plugin/vulkan_request.cpp
    plugin/xefg_menu.cpp)
set_target_properties(plugin PROPERTIES OUTPUT_NAME mgpu-xefg)
# OptiScaler engancha los métodos de la swapchain por dirección: dos iguales no pueden compartirla.
target_link_options(plugin PRIVATE /OPT:NOICF)

add_executable(juego pruebas/juego.cpp)
# El mismo con otra versión de D3D12. Su D3D12Core.dll no se incluye: se copia de un juego o del Agility SDK de Microsoft.
set(AGILITY 619 CACHE STRING "Versión de ese D3D12Core.dll")
add_executable(juego_agility pruebas/juego.cpp)
target_compile_definitions(juego_agility PRIVATE AGILITY=${AGILITY})
foreach(t juego juego_agility)
    target_include_directories(${t} SYSTEM PRIVATE "${FAKE}/src" "${OPTI}/external/nvapi" "${OPTI}/OptiScaler/include" "${OPTI}/external/streamline")  # optiscaler_plugin.h, Reflex, Detours y Streamline
    target_link_directories(${t} PRIVATE "${OPTI}/OptiScaler/library/detours")
    target_link_libraries(${t} PRIVATE d3dcompiler)
endforeach()
# Un juego de DirectX 11 con DLSS, para la ruta de OptiScaler que pasa por DirectX 12.
add_executable(juego_dx11 pruebas/juego_dx11.cpp)
target_include_directories(juego_dx11 SYSTEM PRIVATE "${OPTI}/external/nvngx_dlss_sdk" "${OPTI}/external/nvapi")  # solo encabezados
target_link_libraries(juego_dx11 PRIVATE d3d11 dxgi dxguid user32)
# Un juego de Vulkan, solo o a través de OptiScaler. Carga vulkan-1.dll por su cuenta.
add_executable(juego_vulkan pruebas/juego_vulkan.cpp common/errors.cpp adapters/vulkan/vulkan_device.cpp)
target_include_directories(juego_vulkan SYSTEM PRIVATE "${FAKE}/src" "${OPTI}/external/nvngx_dlss_sdk" "${FFX}" "${FAKE}/third_party/Vulkan-Headers/include")
target_link_libraries(juego_vulkan PRIVATE d3d12 dxgi dxguid user32)
# Para buscar por qué se cierra un juego.
add_library(diagnostico_cierre MODULE pruebas/diagnostico_cierre.cpp)
set_target_properties(diagnostico_cierre PROPERTIES SUFFIX .asi CXX_STANDARD 20 MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_compile_options(diagnostico_cierre PRIVATE /utf-8)
target_include_directories(diagnostico_cierre SYSTEM PRIVATE "${OPTI}/OptiScaler/include")
target_link_directories(diagnostico_cierre PRIVATE "${OPTI}/OptiScaler/library/detours")
target_link_libraries(diagnostico_cierre PRIVATE detours dxguid d3d12)
# Cuándo llega a la pantalla cada frame de juego.exe --latencia.
add_executable(lector_pantalla pruebas/lector_pantalla.cpp)
target_link_libraries(lector_pantalla PRIVATE d3d11 dxgi user32)
add_executable(prueba_ring pruebas/prueba_ring.cpp)
add_executable(prueba_ritmo pruebas/prueba_ritmo.cpp ${NUCLEO})
# El flujo completo con piezas falsas, sin GPU.
add_executable(prueba_flujo pruebas/prueba_flujo.cpp ${NUCLEO})

# Lo que llega a la otra GPU, bit a bit. Necesita las dos.
add_executable(prueba_cruce pruebas/prueba_cruce.cpp ${NUCLEO} ${CRUCE})
# El frame generado contra el que de verdad toca, en la GPU que presenta.
add_executable(prueba_vulkan pruebas/prueba_vulkan.cpp common/errors.cpp adapters/vulkan/vulkan_device.cpp adapters/vulkan/shared_image.cpp
    adapters/vulkan/vulkan_input_copier.cpp)
target_include_directories(prueba_vulkan SYSTEM PRIVATE "${FAKE}/third_party/Vulkan-Headers/include")
target_link_libraries(prueba_vulkan PRIVATE d3d12 dxgi dxguid)
add_executable(prueba_generador pruebas/prueba_generador.cpp ${NUCLEO} ${CRUCE} ${GENERACION})

target_link_libraries(plugin PRIVATE xefg)
target_link_libraries(prueba_generador PRIVATE xefg d3dcompiler)

foreach(t plugin juego juego_agility prueba_cruce prueba_generador)
    target_link_libraries(${t} PRIVATE d3d12 dxgi dxguid user32)
    target_include_directories(${t} SYSTEM PRIVATE "${FFX}")
endforeach()
foreach(t plugin juego juego_agility juego_dx11 juego_vulkan lector_pantalla prueba_ring prueba_ritmo prueba_flujo prueba_cruce prueba_vulkan prueba_generador)
    target_include_directories(${t} PRIVATE "${CMAKE_SOURCE_DIR}")
    target_compile_features(${t} PRIVATE cxx_std_20)
    set_target_properties(${t} PROPERTIES CXX_EXTENSIONS OFF MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_definitions(${t} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${t} PRIVATE /W4 /WX /permissive- /utf-8)
endforeach()
# Aparte del DLL: comparten el nombre del registro.
set_target_properties(prueba_ring prueba_ritmo prueba_flujo prueba_cruce prueba_vulkan prueba_generador PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/pruebas")
# Los de Intel y AMD, de la copia de OptiScaler. No se suben al repositorio.
foreach(t plugin prueba_generador)
    add_custom_command(TARGET ${t} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${OPTI}/external/xess/bin/libxess_fg.dll"
        "${OPTI}/external/FidelityFX-SDK-v2/Kits/FidelityFX/signedbin/amd_fidelityfx_framegeneration_dx12.dll" "$<TARGET_FILE_DIR:${t}>")
endforeach()
enable_testing()
add_test(NAME ring COMMAND prueba_ring)
add_test(NAME ritmo COMMAND prueba_ritmo)
add_test(NAME flujo COMMAND prueba_flujo)
# Va junto a la DLL en custom/mgpu-xefg/ffx_fg_vk.
add_custom_command(TARGET plugin POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/plugin/vulkan_requirements.ini" "$<TARGET_FILE_DIR:plugin>")
