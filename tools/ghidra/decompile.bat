@echo off
rem Headless Ghidra: imports decomp\<name>\<exe>, analyses it and exports all.c, functions.tsv, strings.tsv there.
rem Usage: tools\ghidra\decompile.bat cncs cncs232.dll
rem Ghidra's settings, cache and temp files stay in scratch\ghidra (never AppData).
setlocal
set "MEM=%~3"
if "%MEM%"=="" set "MEM=4G"
rem Short (8.3) path: the JVM options below cannot hold spaces.
for %%I in ("%~dp0..\..") do set "ROOT=%%~sfI"
if "%GHIDRA%"=="" set "GHIDRA=D:\Programmi\ghidra"
if "%JAVA_HOME%"=="" set "JAVA_HOME=D:\Programmi\jdk"
set "GH=%ROOT%\scratch\ghidra"
if not exist "%GH%\tmp" mkdir "%GH%\tmp"
if not exist "%ROOT%\decomp\ghidra" mkdir "%ROOT%\decomp\ghidra"
set "VMARGS=-XX:ParallelGCThreads=2 -XX:CICompilerCount=2 -Dapplication.settingsdir=%GH%\settings -Dapplication.cachedir=%GH%\cache -Dapplication.tempdir=%GH%\tmp -Djava.io.tmpdir=%GH%\tmp"
call "%GHIDRA%\support\launch.bat" fg jdk Ghidra-Headless %MEM% "%VMARGS%" ghidra.app.util.headless.AnalyzeHeadless ^
  "%ROOT%\decomp\ghidra" %1 -import "%ROOT%\decomp\%1\%2" -overwrite -analysisTimeoutPerFile 14400 ^
  -scriptPath "%ROOT%\tools\ghidra" -postScript ExportDecomp.java "%ROOT%\decomp\%1" -max-cpu 4 <nul > "%ROOT%\decomp\%1\ghidra.log" 2>&1
