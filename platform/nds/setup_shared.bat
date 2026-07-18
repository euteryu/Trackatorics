@echo off
rem (Re)creates the shared\core and shared\ai directory junctions that the
rem NDS Makefile builds from. Junctions store absolute paths, so rerun this
rem after moving or renaming the repository folder. Safe to rerun anytime.
cd /d "%~dp0"
if not exist shared mkdir shared
if exist shared\core rmdir shared\core
if exist shared\ai rmdir shared\ai
mklink /J shared\core "%~dp0..\..\src\core"
mklink /J shared\ai "%~dp0..\..\src\ai"
echo Done.
