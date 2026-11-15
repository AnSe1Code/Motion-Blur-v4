@echo off
REM Build opengl32.dll (x64) with LLVM: install from https://github.com/llvm/llvm-project/releases (add to PATH)
REM Needs: clang, lld-link, llvm-dlltool.  No Windows SDK / Visual Studio required.
cd /d "%~dp0"
if not exist build mkdir build
llvm-dlltool -m i386:x86-64 -d build\kernel32.def -l build\kernel32.lib || goto :err
llvm-dlltool -m i386:x86-64 -d build\user32.def -l build\user32.lib || goto :err
set CF=--target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-math-errno -mno-stack-arg-probe -Wall -Wno-unknown-attributes -Wno-ignored-attributes
clang %CF% -c main.c -o build\main.o || goto :err
clang %CF% -c mb_render.c -o build\mb_render.o || goto :err
clang %CF% -c stubs_gen.c -o build\stubs_gen.o || goto :err
lld-link /dll /nodefaultlib /entry:DllMain /subsystem:windows /machine:x64 /def:exports.def /out:build\opengl32.dll /release /opt:ref /opt:icf /filealign:512 /dynamicbase /nxcompat /highentropyva build\main.o build\mb_render.o build\stubs_gen.o build\kernel32.lib build\user32.lib || goto :err
echo.
echo OK: build\opengl32.dll
if not defined CI pause
exit /b 0
:err
echo.
echo BUILD FAILED - copy the messages above and send them to me.
if not defined CI pause
exit /b 1
