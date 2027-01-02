@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if not exist ..\..\..\sale mkdir ..\..\..\sale
cl /nologo /std:c++20 /EHsc /O2 /utf-8 /W3 /MT /DNOMINMAX /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /I..\..\src regreso.cpp ..\..\src\common\clock.cpp ..\..\src\common\handle.cpp /Fe..\..\..\sale\regreso.exe /Fo..\..\..\sale\ /link d3d12.lib dxgi.lib dxguid.lib user32.lib d3dcompiler.lib
