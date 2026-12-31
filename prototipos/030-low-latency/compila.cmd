@rem compila.cmd dificil | compila.cmd repite. Antes hay que compilar el plugin (xefg.lib).
@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
set S=..\..\src
set T=..\..\terceros\dlssg-to-xefg
if not exist obj\%1 mkdir obj\%1
if not exist sale mkdir sale
cl /nologo /MP /std:c++20 /EHsc /O2 /utf-8 /W1 /MT /DNOMINMAX /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /I%S% /I..\..\..\optiscaler\external\FidelityFX-SDK\ffx-api\include\ffx_api /I%T%\src /I%T%\third_party\Vulkan-Headers\include /I%T%\third_party\dxil-spirv %1.cpp %S%\common\clock.cpp %S%\common\errors.cpp %S%\common\handle.cpp %S%\common\log.cpp %S%\application\frame_pipeline.cpp %S%\application\pipeline_stats.cpp %S%\adapters\d3d12\game_inputs.cpp %S%\adapters\d3d12\game_queue.cpp %S%\adapters\d3d12\gpu_work.cpp %S%\adapters\d3d12\input_copier.cpp %S%\adapters\d3d12\output_frames.cpp %S%\adapters\d3d12_cross_adapter\*.cpp %S%\adapters\d3d12\generation_stage.cpp %S%\adapters\xefg\xefg_interpolator.cpp /Foobj\%1\ /Fesale\%1.exe /link %S%\build\Release\xefg.lib d3d12.lib dxgi.lib dxguid.lib user32.lib d3dcompiler.lib
