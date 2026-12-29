cmake_minimum_required(VERSION 3.25)
project(vuelta002 LANGUAGES CXX)

add_executable(vuelta002 main.cpp)
target_compile_features(vuelta002 PRIVATE cxx_std_20)
set_target_properties(vuelta002 PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(vuelta002 PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(vuelta002 PRIVATE /W4 /WX /permissive- /utf-8)
target_link_libraries(vuelta002 PRIVATE d3d12 dxgi dxguid d3dcompiler user32)
