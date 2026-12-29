@echo off
rem Uso: probar.cmd todo | parejo | irregular | vrr  [segundos]
rem Funciona desde cualquier carpeta. Deja app*.csv y pm*.csv junto a este archivo.
setlocal
set "DIR=%~dp0"
set "APP=%DIR%build\Release\salida004.exe"
set "PM=C:\Program Files (x86)\CapFrameX\PresentMon\PresentMon-2.4.1-x64.exe"
set "ARGS="
rem 60 fps base (120 en pantalla), datos al 67 %, 6.4 ms de trabajo en la 6600 y 12 ms de carga en la 3080.
if "%~1"=="todo" (
  for %%M in (parejo irregular) do call "%~f0" %%M %2 || exit /b 1
  exit /b 0
)
set "BASE=--fps 60 --escala 67 --trabajo 6.4 --carga 12"
if "%~1"=="parejo" set "ARGS=%BASE%"
if "%~1"=="irregular" set "ARGS=%BASE% --variar 10"
if "%~1"=="vrr" set "ARGS=%BASE% --vsync 0"
if not defined ARGS echo Uso: probar.cmd todo ^| parejo ^| irregular ^| vrr [segundos]& exit /b 2
if not exist "%APP%" echo ERROR: falta "%APP%"& exit /b 2
if not exist "%PM%" echo ERROR: falta "%PM%"& exit /b 2
set "SEG=%~2"
if not defined SEG set "SEG=60"
set /a TOTAL=SEG+10
del "%DIR%app%~1.csv" "%DIR%pm%~1.csv" 2>nul
echo Prueba %~1, %TOTAL% s. No cambies de ventana; Esc la cierra.
start "" /b "%APP%" %ARGS% --seconds %TOTAL% --csv "%DIR%app%~1.csv"
ping -n 4 127.0.0.1 >nul
"%PM%" --process_name salida004.exe --output_file "%DIR%pm%~1.csv" --v1_metrics --session_name prueba004 --stop_existing_session --timed %SEG% --terminate_after_timed
ping -n 13 127.0.0.1 >nul
for %%F in ("%DIR%app%~1.csv") do if %%~zF GTR 0 (echo LISTO: app%~1.csv y pm%~1.csv& exit /b 0)
echo ERROR: la app no termino bien, su CSV esta vacio.
exit /b 1
