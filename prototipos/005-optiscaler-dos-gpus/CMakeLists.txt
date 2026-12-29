cmake_minimum_required(VERSION 3.25)
project(opti005 LANGUAGES CXX)

# Copia local de OptiScaler con sus submódulos, de donde salen los headers de FidelityFX (MIT).
set(OPTI "${CMAKE_SOURCE_DIR}/../../../optiscaler" CACHE PATH "Carpeta de OptiScaler")

add_executable(juego juego.cpp)
target_link_libraries(juego PRIVATE d3d12 dxgi dxguid user32)
add_library(proveedor SHARED proveedor.cpp)
target_link_libraries(proveedor PRIVATE d3d12 dxgi dxguid)
target_include_directories(proveedor SYSTEM PRIVATE "${OPTI}/external/FidelityFX-SDK/ffx-api/include/ffx_api")
# OptiScaler engancha los métodos de la swapchain por dirección: dos iguales no pueden compartirla.
target_link_options(proveedor PRIVATE /OPT:NOICF)

foreach(t juego proveedor)
    target_compile_features(${t} PRIVATE cxx_std_20)
    set_target_properties(${t} PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_definitions(${t} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${t} PRIVATE /W4 /WX /permissive- /utf-8)
endforeach()
