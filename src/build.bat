@echo off
rem Build GiftBox mod.dll - pinned toolchain identical to ChineseInput/build.bat
rem (MSVC 14.29.30133 + Windows SDK 10.0.26100.0, x86, /MT - MODDING.ai.md sec.6)
setlocal
cd /d "%~dp0"
set "VCT=D:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.29.30133"
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "VER=10.0.26100.0"
set "INCLUDE=%VCT%\include;%SDK%\Include\%VER%\um;%SDK%\Include\%VER%\shared;%SDK%\Include\%VER%\ucrt"
set "LIB=%VCT%\lib\x86;%SDK%\Lib\%VER%\um\x86;%SDK%\Lib\%VER%\ucrt\x86"
set "PATH=%VCT%\bin\Hostx86\x86;%PATH%"

if not exist "%VCT%\bin\Hostx86\x86\cl.exe" goto :nocompiler

if exist mod.dll del /q mod.dll
rem v2.5: /GS- removes cookie checks (crash = c0000409 fastfail: GS cookie mismatch or
rem CRT invalid parameter - neither catchable by SEH). Plus in-code crashguard handlers.
rem /GUARD:NO - CFG off; see giftbox.cpp header comment
"%VCT%\bin\Hostx86\x86\cl.exe" /nologo /LD /MT /O2 /EHsc /utf-8 /I "..\include" /Brepro /GS- /guard:cf- giftbox.cpp ^
   /link /Brepro /GUARD:NO /LIBPATH:"%VCT%\lib\x86" /LIBPATH:"%SDK%\Lib\%VER%\um\x86" /LIBPATH:"%SDK%\Lib\%VER%\ucrt\x86" ^
   user32.lib kernel32.lib gdi32.lib /OUT:mod.dll

if exist mod.dll goto :ok
echo BUILD FAILED
endlocal
exit /b 1

:ok
echo BUILD OK: mod.dll
endlocal
exit /b 0

:nocompiler
echo [ERROR] MSVC 14.29.30133 not found at:
echo         %VCT%
endlocal
exit /b 1
