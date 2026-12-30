cmake_minimum_required(VERSION 3.25)
project(vulkan026 LANGUAGES CXX)

# El cruce es el del plugin, tal cual.
set(SRC "${CMAKE_SOURCE_DIR}/../../src")
find_package(Vulkan REQUIRED COMPONENTS glslc)
set(SHADERS)
foreach(s pantalla.vert carga.frag profundidad.frag)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/${s}.inc
        COMMAND Vulkan::glslc -O -mfmt=c "${CMAKE_SOURCE_DIR}/${s}" -o "${CMAKE_BINARY_DIR}/${s}.inc"
        DEPENDS ${s})
    list(APPEND SHADERS ${CMAKE_BINARY_DIR}/${s}.inc)
endforeach()
file(GLOB CRUCE ${SRC}/adapters/d3d12_cross_adapter/*.cpp)
add_executable(vulkan026 main.cpp ${SHADERS} ${CRUCE}
    ${SRC}/adapters/d3d12/game_inputs.cpp ${SRC}/adapters/d3d12/game_queue.cpp ${SRC}/adapters/d3d12/gpu_work.cpp ${SRC}/adapters/d3d12/output_frames.cpp
    ${SRC}/common/clock.cpp ${SRC}/common/errors.cpp ${SRC}/common/handle.cpp ${SRC}/common/log.cpp)
target_include_directories(vulkan026 PRIVATE ${SRC} ${CMAKE_BINARY_DIR})
target_compile_features(vulkan026 PRIVATE cxx_std_20)
target_compile_definitions(vulkan026 PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN VK_USE_PLATFORM_WIN32_KHR)
target_compile_options(vulkan026 PRIVATE /W4 /WX /permissive- /utf-8)
target_link_libraries(vulkan026 PRIVATE Vulkan::Vulkan d3d12 dxgi dxguid user32)
