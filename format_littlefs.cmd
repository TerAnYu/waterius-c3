@echo off
chcp 65001 >nul
echo ============================================
echo Waterius-C3 Format LittleFS (preserve NVS)
echo ============================================
echo.
echo This will:
echo   1. Format LittleFS (erase all history files)
echo   2. Upload fresh LittleFS image (web interface)
echo   3. Upload firmware
echo.
echo NVS (settings, WiFi, counters) will be PRESERVED.
echo.
echo Connect ESP32-C3 via USB and press any key...
pause >nul

echo.
echo [1/3] Building LittleFS image...
call platformio run --target buildfs
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: Build failed!
    pause
    exit /b 1
)

echo.
echo [2/3] Uploading LittleFS (formats filesystem)...
call platformio run --target uploadfs
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: LittleFS upload failed!
    pause
    exit /b 1
)

echo.
echo [3/3] Uploading firmware...
call platformio run --target upload
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: Firmware upload failed!
    pause
    exit /b 1
)

echo.
echo ============================================
echo Done! Device will restart with clean LittleFS.
echo Settings (NVS) preserved.
echo ============================================
echo.
pause
