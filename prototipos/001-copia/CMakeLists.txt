cmake_minimum_required(VERSION 3.25)
project(copia001 LANGUAGES CXX)

add_executable(copia001 main.cpp)
target_compile_features(copia001 PRIVATE cxx_std_20)
set_target_properties(copia001 PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(copia001 PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(copia001 PRIVATE /W4 /WX /permissive- /utf-8)
target_link_libraries(copia001 PRIVATE d3d12 dxgi dxguid user32)
