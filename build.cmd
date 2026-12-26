@echo off
chcp 866 >nul
setlocal

echo.
echo ========================================
echo   Waterius-C3 - Сборка и прошивка
echo ========================================
echo.

cd /d "%~dp0"

echo [1/4] Сборка прошивки...
call pio run
if %ERRORLEVEL% neq 0 (
    echo.
    echo ОШИБКА: сборка прошивки не удалась!
    pause
    exit /b 1
)

echo.
echo [2/4] Сборка файловой системы (LittleFS)...
call pio run -t buildfs
if %ERRORLEVEL% neq 0 (
    echo.
    echo ОШИБКА: сборка FS не удалась!
    pause
    exit /b 1
)

echo.
echo [3/4] Прошивка ESP32-C3...
echo.
echo !!! ВАЖНО: переведите плату в режим загрузки !!!
echo     1. Зажмите BOOT
echo     2. Нажмите и отпустите RESET
echo     3. Отпустите BOOT
echo.
pause

call pio run -t upload
if %ERRORLEVEL% neq 0 (
    echo.
    echo ОШИБКА: прошивка не удалась!
    pause
    exit /b 1
)

echo.
echo [4/4] Загрузка веб-интерфейса (LittleFS)...
call pio run -t uploadfs
if %ERRORLEVEL% neq 0 (
    echo.
    echo ОШИБКА: загрузка FS не удалась!
    pause
    exit /b 1
)

echo.
echo ========================================
echo   ГОТОВО! Прошивка загружена успешно.
echo ========================================
echo.
pause
