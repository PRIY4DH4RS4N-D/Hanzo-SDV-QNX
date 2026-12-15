@echo off
setlocal
cd /d "%~dp0.."
if not defined QNX_HOST call C:\QNX\workspace\qnxsdp-env.bat >nul
if not exist build\visiondrive mkdir build\visiondrive
q++ -Vgcc_ntoaarch64le -std=c++17 -O2 -Wall -Wextra -Werror ^
    -Ivisiondrive\include -Iinclude ^
    visiondrive\src\main.cpp ^
    visiondrive\src\detector.cpp ^
    visiondrive\src\tracker.cpp ^
    visiondrive\src\lane_detector.cpp ^
    visiondrive\src\adas_analyzer.cpp ^
    visiondrive\src\video_io.cpp ^
    visiondrive\src\renderer.cpp ^
    visiondrive\src\metrics.cpp ^
    -o build\visiondrive\visiondrive
if errorlevel 1 exit /b %errorlevel%
q++ -Vgcc_ntoaarch64le -std=c++17 -O2 -Wall -Wextra -Werror visiondrive\src\classify.cpp -o build\visiondrive\classify
exit /b %errorlevel%
