@echo off
setlocal
cd /d "%~dp0"

if /I "%~1"=="uninstall" goto :uninstall

echo [LAVFilters-AV3A] Registering DirectShow filters (Admin required)...
for %%F in (LAVSplitter.ax LAVAudio.ax LAVVideo.ax) do (
    if exist "%%F" (
        regsvr32 /s "%%~fF"
        if errorlevel 1 (
            echo [ERR] Failed to register %%F
        ) else (
            echo [OK]  Registered %%F
        )
    ) else (
        echo [WARN] Missing %%F
    )
)
echo Done. Now open PotPlayer -^> F5 -^> Filter Control -^> Global Filter Priority.
pause
exit /b 0

:uninstall
echo [LAVFilters-AV3A] Unregistering DirectShow filters...
for %%F in (LAVSplitter.ax LAVAudio.ax LAVVideo.ax) do (
    if exist "%%F" regsvr32 /u /s "%%~fF"
)
echo Done.
pause
exit /b 0
