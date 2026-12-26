@echo off
chcp 65001 >nul
echo ============================================
echo Waterius-C3 Full Flash (erase + firmware + LittleFS)
echo ============================================
echo.
echo This will:
echo   1. Erase ALL flash (NVS + firmware + LittleFS)
echo   2. Upload firmware.bin
echo   3. Upload littlefs.bin
echo.
echo Connect ESP32-C3 via USB and press any key...
pause >nul

echo.
echo [1/3] Erasing flash...
call platformio run --target erase
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: Flash erase failed!
    pause
    exit /b 1
)

echo.
echo [2/3] Uploading firmware...
call platformio run --target upload
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: Firmware upload failed!
    pause
    exit /b 1
)

echo.
echo [3/3] Uploading LittleFS...
call platformio run --target uploadfs
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: LittleFS upload failed!
    pause
    exit /b 1
)

echo.
echo ============================================
echo Flash complete! Device will restart.
echo ============================================
echo.
echo First boot:
echo   - AP mode for 60 seconds (Waterius-C3-XXXX)
echo   - Then STA mode (connects to saved WiFi)
echo.
pause
