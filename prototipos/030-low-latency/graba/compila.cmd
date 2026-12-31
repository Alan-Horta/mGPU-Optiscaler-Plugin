@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
set S=..\..\..\src
set O=..\..\..\..\optiscaler
set T=..\..\..\terceros\dlssg-to-xefg
if not exist obj mkdir obj
if not exist sale mkdir sale
cl /nologo /LD /MP /std:c++20 /EHsc /O2 /utf-8 /W1 /MT /permissive- /DNOMINMAX /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /I%S% /I%O%\external\FidelityFX-SDK\ffx-api\include\ffx_api /I%T%\src /I%T%\third_party\Vulkan-Headers\include /I%T%\third_party\dxil-spirv graba.cpp assembly_graba.cpp exports_graba.cpp %S%\common\clock.cpp %S%\common\errors.cpp %S%\common\handle.cpp %S%\common\log.cpp %S%\application\*.cpp %S%\adapters\d3d12\*.cpp %S%\adapters\d3d12_cross_adapter\*.cpp %S%\adapters\dxgi\*.cpp %S%\adapters\vulkan\*.cpp %S%\adapters\xefg\xefg_interpolator.cpp %S%\plugin\generation_inputs.cpp %S%\plugin\menu.cpp %S%\plugin\swapchain_request.cpp %S%\plugin\vulkan_request.cpp %S%\plugin\xefg_menu.cpp /Foobj\ /Fesale\mgpu-xefg.dll /link /OPT:NOICF %S%\build\Release\xefg.lib d3d12.lib dxgi.lib dxguid.lib user32.lib
