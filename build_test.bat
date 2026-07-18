@echo off
setlocal
set PATH=C:\msys64\mingw64\bin;%PATH%
set GPP=C:\msys64\mingw64\bin\g++.exe
set ROOT=C:\Users\minse\Desktop\Linie2
"%GPP%" -std=c++20 -Wall -Wextra -I"%ROOT%\src" -I"%ROOT%\third_party" -o "%ROOT%\linie2_tests.exe" ^
  "%ROOT%\tests\test_main.cpp" ^
  "%ROOT%\src\core\tile.cpp" ^
  "%ROOT%\src\core\board.cpp" ^
  "%ROOT%\src\core\rules.cpp" ^
  "%ROOT%\src\core\pathfinding.cpp" ^
  "%ROOT%\src\core\deck.cpp" ^
  "%ROOT%\src\core\cards.cpp" ^
  "%ROOT%\src\core\player.cpp" ^
  "%ROOT%\src\core\game.cpp" ^
  "%ROOT%\src\ai\heuristic_ai.cpp" > "%ROOT%\build_log.txt" 2>&1
echo BUILD_RC=%ERRORLEVEL% >> "%ROOT%\build_log.txt"
