@echo off
rem Uso: probar.cmd 60 | 60w | 80w | 60c | satc  [segundos]
rem Funciona desde cualquier carpeta. Deja app*.csv y pm*.csv junto a este archivo.
setlocal
set "DIR=%~dp0"
set "APP=%DIR%build\Release\vuelta002.exe"
set "PM=C:\Program Files (x86)\CapFrameX\PresentMon\PresentMon-2.4.1-x64.exe"
set "ARGS="
if "%~1"=="60"  set "ARGS=--fps 60"
if "%~1"=="60w" set "ARGS=--fps 60 --trabajo 6.4"
if "%~1"=="80w" set "ARGS=--fps 80 --trabajo 6.4"
rem Con la 3080 ocupada: 60c deja algo de margen; satc la satura.
if "%~1"=="60c" set "ARGS=--fps 60 --trabajo 6.4 --carga 14"
if "%~1"=="satc" set "ARGS=--fps 120 --trabajo 6.4 --carga 14"
if not defined ARGS echo Uso: probar.cmd 60 ^| 60w ^| 80w ^| 60c ^| satc [segundos]& exit /b 2
if not exist "%APP%" echo ERROR: falta "%APP%"& exit /b 2
if not exist "%PM%" echo ERROR: falta "%PM%"& exit /b 2
set "SEG=%~2"
if not defined SEG set "SEG=600"
set /a TOTAL=SEG+10
del "%DIR%app%~1.csv" "%DIR%pm%~1.csv" 2>nul
echo Prueba %~1, %TOTAL% s. No cambies de ventana; Esc la cierra.
start "" /b "%APP%" %ARGS% --seconds %TOTAL% --csv "%DIR%app%~1.csv"
ping -n 4 127.0.0.1 >nul
"%PM%" --process_name vuelta002.exe --output_file "%DIR%pm%~1.csv" --v1_metrics --session_name prueba002 --stop_existing_session --timed %SEG% --terminate_after_timed
ping -n 13 127.0.0.1 >nul
for %%F in ("%DIR%app%~1.csv") do if %%~zF GTR 0 (echo LISTO: app%~1.csv y pm%~1.csv& exit /b 0)
echo ERROR: la app no termino bien, su CSV esta vacio.
exit /b 1
