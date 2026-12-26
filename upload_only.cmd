@echo off
chcp 866 >nul
setlocal
cd /d "%~dp0"

echo ========================================
echo   Waterius-C3 - flash all in one pass
echo ========================================
echo.

set PY=C:\Users\TerAnYu\.platformio\penv\Scripts\python.exe
set ESPTOOL=C:\Users\TerAnYu\.platformio\packages\tool-esptoolpy\esptool.py
set BOOTAPP0=C:\Users\TerAnYu\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin
set BAUD=460800
set BUILD=.pio\build\esp32-c3

rem Port: first argument, default COM9
set PORT=%1
if "%PORT%"=="" set PORT=COM9

if not exist "%BUILD%\firmware.bin" (
    echo [ERROR] %BUILD%\firmware.bin not found. Run first: pio run
    pause
    exit /b 1
)
if not exist "%BUILD%\littlefs.bin" (
    echo [ERROR] %BUILD%\littlefs.bin not found. Run first: pio run -t buildfs
    pause
    exit /b 1
)

echo [1/2] Erase coredump partition 0x3F0000 (removes boot checksum error)...
call "%PY%" "%ESPTOOL%" --chip esp32c3 --port %PORT% --baud %BAUD% --after no_reset erase_region 0x3F0000 0x10000
if %ERRORLEVEL% neq 0 (
    echo.
    echo [ERROR] Erase failed. If port is busy or no connection:
    echo         hold BOOT, press and release RESET, release BOOT - then run again.
    pause
    exit /b 1
)

echo.
echo [2/2] Flash bootloader + partitions + firmware + LittleFS (single pass, one reboot)...
echo        Offsets: app0=0x10000, spiffs=0x250000 (partitions_custom.csv)
call "%PY%" "%ESPTOOL%" --chip esp32c3 --port %PORT% --baud %BAUD% write_flash -z ^
    0x0 "%BUILD%\bootloader.bin" ^
    0x8000 "%BUILD%\partitions.bin" ^
    0xe000 "%BOOTAPP0%" ^
    0x10000 "%BUILD%\firmware.bin" ^
    0x250000 "%BUILD%\littlefs.bin"
if %ERRORLEVEL% neq 0 (
    echo.
    echo [ERROR] Flash failed. If port is busy or no connection:
    echo         hold BOOT, press and release RESET, release BOOT - then run again.
    pause
    exit /b 1
)

echo.
echo ========================================
echo   OK - flashed in one pass, device rebooted
echo ========================================
echo.
pause
