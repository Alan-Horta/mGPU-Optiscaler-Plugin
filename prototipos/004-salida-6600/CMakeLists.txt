cmake_minimum_required(VERSION 3.25)
project(salida004 LANGUAGES CXX)

add_executable(salida004 main.cpp)
target_link_libraries(salida004 PRIVATE d3d12 dxgi dxguid d3dcompiler user32)
add_executable(prueba_pacing prueba_pacing.cpp)

foreach(t salida004 prueba_pacing)
    target_compile_features(${t} PRIVATE cxx_std_20)
    set_target_properties(${t} PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_definitions(${t} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${t} PRIVATE /W4 /WX /permissive- /utf-8)
endforeach()
