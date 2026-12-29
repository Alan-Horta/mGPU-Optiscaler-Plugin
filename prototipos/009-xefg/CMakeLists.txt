cmake_minimum_required(VERSION 3.20)
project(xefg_6600 CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
set(FAKE "${CMAKE_CURRENT_SOURCE_DIR}/../../terceros/dlssg-to-xefg")
set(XESS "${CMAKE_CURRENT_SOURCE_DIR}/../../../optiscaler/external/xess")

# El generador de dlssg-to-xefg, sin su entrada NGX (Exports.cpp).
file(GLOB GENERADOR "${FAKE}/src/*.cpp")
list(FILTER GENERADOR EXCLUDE REGEX "Exports\\.cpp$")
add_library(generador STATIC ${GENERADOR} ../../src/adapters/xefg/sin_vulkan.cpp)
target_include_directories(generador PUBLIC "${FAKE}/src" "${FAKE}/third_party/Vulkan-Headers/include" "${FAKE}/third_party/dxil-spirv")
target_compile_definitions(generador PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE PRIVATE BUILD_NUMBER=33 BUILD_COMMIT=b69320e)
target_compile_options(generador PRIVATE /MP /W0)

add_executable(prueba main.cpp)
target_compile_options(prueba PRIVATE /W4 /utf-8)
target_link_libraries(prueba generador d3d12 dxgi dxguid d3dcompiler)
add_custom_command(TARGET prueba POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${XESS}/bin/libxess_fg.dll" "$<TARGET_FILE_DIR:prueba>")
