@echo off
setlocal
set PATH=C:\msys64\mingw64\bin;%PATH%
set ROOT=C:\Users\minse\Desktop\Linie2
cd /d "%ROOT%"
if not exist build mkdir build
cd build
cmake -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DLINIE2_BUILD_TESTS=ON .. > "%ROOT%\cmake_log.txt" 2>&1
if errorlevel 1 (
    echo CMAKE_FAILED >> "%ROOT%\cmake_log.txt"
    exit /b 1
)
cmake --build . -j 4 >> "%ROOT%\cmake_log.txt" 2>&1
echo BUILD_RC=%ERRORLEVEL% >> "%ROOT%\cmake_log.txt"
