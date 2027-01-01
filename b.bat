@echo off
setlocal
set Mode=%1
if [%1]==[] (
    set Mode=debug
)
if not exist bin md bin
RC /nologo /fo bin\res.res src/res.rc || exit /b 1
cl /nologo /c /std:c11 /utf-8 /O2 /MT /DHEIC_HAVE_DAV1D /Iinclude include\heic\heic.c /Fo:bin\heic.obj || exit /b 1
pushd bin

set Libs= /LIBPATH:..\lib shell32.lib d3d11.lib d3dcompiler.lib shell32.lib Ole32.lib User32.lib Gdi32.lib Gdiplus.lib freetype.lib libwebp.lib libwebpdecoder.lib windowscodecs.lib dwmapi.lib Advapi32.lib /LIBPATH:..\src res.res
set CompileFlags=/nologo /utf-8 /I ..\include /I ..\include\ui /I ..\include\webp /I ..\include\easyexif
set LinkFlags=/OUT:CactusViewer.exe /IGNORE:4099 /debug /subsystem:Windows heic.obj dav1d.lib %Libs%

if %Mode%==release (
    set CompileFlags=/EHsc /O2 /D DEBUG_MODE=0 %CompileFlags%
    set LinkFlags=/OPT:REF /OPT:ICF /INCREMENTAL:NO %LinkFlags%
) else if %Mode%==debug (
    set CompileFlags=/EHsc /Zi /Od /D DEBUG_MODE=1 %CompileFlags%
    set LinkFlags=/debug %LinkFlags%
) else (
    echo Unknown build mode %Mode%, expecting "release" or "debug" or no param.
	popd
    exit /b 2
)

cl ..\src\main.cpp %CompileFlags% /link %LinkFlags%
set result=%errorlevel%
popd
exit /b %result%
