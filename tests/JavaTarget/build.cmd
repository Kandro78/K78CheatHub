@echo off
rem Builds tests\JavaTarget\out\Target.class and tests\JavaTarget.Module\out\TestModule.jar with the JDK below.
setlocal
set JDK=%USERPROFILE%\Tools\jdk-21.0.13+9
cd /d "%~dp0"
"%JDK%\bin\javac.exe" --release 21 -d out Target.java || exit /b 1
cd /d "%~dp0..\JavaTarget.Module"
"%JDK%\bin\javac.exe" --release 21 -d out\classes src\trainer\TestModule.java || exit /b 1
"%JDK%\bin\jar.exe" --create --file out\TestModule.jar -C out\classes . || exit /b 1
echo built tests\JavaTarget\out and tests\JavaTarget.Module\out\TestModule.jar
