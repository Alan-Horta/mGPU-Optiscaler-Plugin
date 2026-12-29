cmake_minimum_required(VERSION 3.25)
project(datos003 LANGUAGES CXX)

add_executable(datos003 main.cpp)
target_compile_features(datos003 PRIVATE cxx_std_20)
set_target_properties(datos003 PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(datos003 PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(datos003 PRIVATE /W4 /WX /permissive- /utf-8)
target_link_libraries(datos003 PRIVATE d3d12 dxgi dxguid d3dcompiler user32)
