@echo off
rem Builds ForkliftPc.exe with the C# compiler that ships with Windows (.NET Framework 4.x). No install needed.
setlocal
cd /d "%~dp0"
set CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe
if not exist "%CSC%" set CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe
if not exist "%CSC%" (
  echo csc.exe not found. .NET Framework 4.x is required.
  exit /b 1
)
"%CSC%" /nologo /target:winexe /optimize+ /codepage:65001 /out:ForkliftPc.exe ^
  /r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:System.Management.dll ^
  Core\*.cs Transport\*.cs Ui\*.cs
if errorlevel 1 (
  echo BUILD FAILED
  exit /b 1
)
"%CSC%" /nologo /target:exe /optimize+ /codepage:65001 /out:Tests\ForkliftPcTest.exe ^
  /r:System.dll /r:System.Core.dll /r:System.Management.dll ^
  Core\*.cs Transport\*.cs Tests\*.cs
if errorlevel 1 (
  echo TEST BUILD FAILED
  exit /b 1
)
echo BUILD OK: ForkliftPc.exe, Tests\ForkliftPcTest.exe
