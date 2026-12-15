@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not defined QNX_HOST (
    call C:\QNX\workspace\qnxsdp-env.bat >nul || exit /b 1
)
if not exist build\cockpit mkdir build\cockpit
qcc -Vgcc_ntoaarch64le -std=c11 -O2 -Wall -Wextra -Werror -Iinclude ^
    src\corex_service.c src\corex_model.c src\corex_ipc.c ^
    -o build\cockpit\corex-service || exit /b 1
qcc -Vgcc_ntoaarch64le -std=c11 -O2 -Wall -Wextra -Werror -Iinclude ^
    src\cockpit_qnx.c src\cockpit_draw.c src\cockpit_suite.c src\cockpit_audio.c src\corex_ipc.c ^
    -lscreen -lsocket -lm -o build\cockpit\corex-cockpit || exit /b 1
copy /y scripts\run-cockpit.sh build\cockpit\run-cockpit.sh >nul || exit /b 1
copy /y assets\Barlow-OFL.txt build\cockpit\Barlow-OFL.txt >nul || exit /b 1
copy /y assets\studio\hanzo-hd.rgb build\cockpit\hanzo-hd.rgb >nul || exit /b 1
copy /y assets\studio\flank.rgb build\cockpit\flank.rgb >nul || exit /b 1
copy /y assets\studio\tail.rgb build\cockpit\tail.rgb >nul || exit /b 1
copy /y assets\studio\road-coupe.rgba build\cockpit\road-coupe.rgba >nul || exit /b 1
echo HANZO SDV QNX ARM64 bundle built in build\cockpit.
