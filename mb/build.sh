#!/bin/bash
set -e
cd "$(dirname "$0")"
mkdir -p build
cat > build/kernel32.def <<'D'
LIBRARY kernel32.dll
EXPORTS
LoadLibraryA
GetProcAddress
GetModuleHandleA
GetModuleFileNameA
GetSystemDirectoryA
CreateThread
Sleep
VirtualProtect
K32EnumProcessModules
GetCurrentProcess
GetPrivateProfileStringA
WritePrivateProfileStringA
QueryPerformanceCounter
QueryPerformanceFrequency
CreateFileA
WriteFile
CloseHandle
DisableThreadLibraryCalls
GetTickCount
GetCurrentThreadId
TlsAlloc
TlsGetValue
TlsSetValue
D
cat > build/user32.def <<'D'
LIBRARY user32.dll
EXPORTS
GetAsyncKeyState
GetCursorPos
ScreenToClient
GetClientRect
WindowFromDC
GetForegroundWindow
GetAncestor
CreateWindowExA
DefWindowProcA
RegisterClassA
GetMessageA
TranslateMessage
DispatchMessageA
RegisterRawInputDevices
GetRegisteredRawInputDevices
GetRawInputData
GetRawInputBuffer
wsprintfA
D
llvm-dlltool -m i386:x86-64 -d build/kernel32.def -l build/kernel32.lib
llvm-dlltool -m i386:x86-64 -d build/user32.def -l build/user32.lib
CF="--target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-math-errno -mno-stack-arg-probe -Wall -Wno-unknown-attributes -Wno-ignored-attributes"
clang $CF -c main.c -o build/main.o
clang $CF -c mb_render.c -o build/mb_render.o
clang $CF -c stubs_gen.c -o build/stubs_gen.o
lld-link /dll /nodefaultlib /entry:DllMain /subsystem:windows /machine:x64 /def:exports.def /out:build/opengl32.dll \
  /release /opt:ref /opt:icf /filealign:512 /dynamicbase /nxcompat /highentropyva \
  build/main.o build/mb_render.o build/stubs_gen.o build/kernel32.lib build/user32.lib
ls -l build/opengl32.dll
