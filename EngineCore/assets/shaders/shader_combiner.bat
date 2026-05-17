@echo off
setlocal enabledelayedexpansion

:: Create or clear the output file
type nul > shaders.txt

echo Processing shader files...

:: Loop through all .frag and .vert files in the current directory
for %%f in (*.frag *.vert) do (
    if exist "%%f" (
        echo [%%f]>> shaders.txt
        type "%%f">> shaders.txt
        echo.>> shaders.txt
    )
)

echo Done! All shaders have been concatenated into shaders.txt.
pause