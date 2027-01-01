@echo off
setlocal
pushd "%~dp0.."
if not exist bin\review mkdir bin\review
cl /nologo /TP /std:c++14 /utf-8 /EHsc %* tests\viewer.c /Fo:bin\review\viewer.obj /Fe:bin\review\viewer.exe || exit /b 1
bin\review\viewer.exe || exit /b 1
cl /nologo /TP /std:c++14 /utf-8 /EHsc %* tests\ui.c /Fo:bin\review\ui.obj /Fe:bin\review\ui.exe || exit /b 1
bin\review\ui.exe || exit /b 1
cl /nologo /TP /std:c++14 /utf-8 /EHsc %* tests\preferences.c /Fo:bin\review\preferences.obj /Fe:bin\review\preferences.exe || exit /b 1
bin\review\preferences.exe || exit /b 1
cl /nologo /c /std:c11 /utf-8 /O2 /Z7 /MT %* /DHEIC_HAVE_DAV1D /Iinclude include\heic\heic.c /Fo:bin\review\heic.obj || exit /b 1
cl /nologo /utf-8 /EHsc /Od /Zi /D DEBUG_MODE=0 %* /I include /I include\ui /I include\webp /I include\easyexif tests\loader_tests.cpp /Fo:bin\review\tests.obj /Fd:bin\review\tests.pdb /Fe:bin\review\loader_tests.exe /link /LIBPATH:lib /subsystem:console bin\review\heic.obj dav1d.lib shell32.lib d3d11.lib d3dcompiler.lib Ole32.lib User32.lib Gdi32.lib Gdiplus.lib freetype.lib libwebp.lib libwebpdecoder.lib windowscodecs.lib dwmapi.lib Advapi32.lib /IGNORE:4099
if errorlevel 1 exit /b 1
bin\review\loader_tests.exe
set result=%errorlevel%
popd
exit /b %result%
