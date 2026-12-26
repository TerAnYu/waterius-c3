@echo off
chcp 866 >nul
echo.
echo ========================================
echo   Waterius-C3 - Только сборка
echo ========================================
echo.
cd /d "%~dp0"

echo [1/2] Сборка прошивки...
call pio run
if %ERRORLEVEL% neq 0 (
    echo.
    echo ОШИБКА: сборка прошивки не удалась!
    pause
    exit /b 1
)

echo.
echo [2/2] Сборка файловой системы (LittleFS)...
call pio run -t buildfs
if %ERRORLEVEL% neq 0 (
    echo.
    echo ОШИБКА: сборка FS не удалась!
    pause
    exit /b 1
)

echo.
echo ========================================
echo   Сборка завершена успешно.
echo   firmware.bin  - .pio\build\esp32-c3\firmware.bin
echo   littlefs.bin  - .pio\build\esp32-c3\littlefs.bin
echo ========================================
echo.
pause
