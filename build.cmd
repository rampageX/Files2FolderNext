@echo off
setlocal DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "BIN="
if defined MSYS2_ROOT if exist "%MSYS2_ROOT%\ucrt64\bin\g++.exe" set "BIN=%MSYS2_ROOT%\ucrt64\bin\"
if not defined BIN if exist "D:\msys64\ucrt64\bin\g++.exe" set "BIN=D:\msys64\ucrt64\bin\"
if not defined BIN if exist "C:\msys64\ucrt64\bin\g++.exe" set "BIN=C:\msys64\ucrt64\bin\"
if not defined BIN for /f "delims=" %%G in ('where g++.exe 2^>nul') do if not defined BIN set "BIN=%%~dpG"
if not defined BIN goto noCompiler
if not exist "%BIN%windres.exe" goto noCompiler
set "PATH=%BIN%;%PATH%"
if not exist dist mkdir dist
if not exist build mkdir build
pushd src || goto failed
"%BIN%windres.exe" -I . app.rc -O coff -o ..\build\app.res.o
if errorlevel 1 (popd & goto failed)
"%BIN%g++.exe" -std=c++17 -O2 -DNDEBUG -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 -Wall -Wextra -municode -mwindows -static -static-libgcc -static-libstdc++ main.cpp ..\build\app.res.o -o ..\dist\Files2FolderNext.exe -lole32 -luuid -lshell32 -ladvapi32 -lcomctl32 -luser32 -lgdi32 -ldwmapi -luxtheme
if errorlevel 1 (popd & goto failed)
popd
"%BIN%strip.exe" --strip-unneeded dist\Files2FolderNext.exe
if errorlevel 1 goto failed
echo Built: "%CD%\dist\Files2FolderNext.exe"
popd
exit /b 0
:noCompiler
echo ERROR: MSYS2 UCRT64 C++ compiler / windres not found.
echo Install with: pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-binutils
:failed
popd
exit /b 1
