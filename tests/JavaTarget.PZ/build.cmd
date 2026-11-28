@echo off
rem Builds tests\JavaTarget.PZ\out\PZTest.jar: the PZ module's classes (src\Games\PZ) plus trainer.FakeGame, and
rem JavaTarget's Target.class it runs in.
setlocal
set JDK=%USERPROFILE%\Tools\jdk-21.0.13+9
call "%~dp0..\..\src\Games\PZ\build.cmd" || exit /b 1
call "%~dp0..\JavaTarget\build.cmd" || exit /b 1
cd /d "%~dp0"
if exist out\classes rmdir /s /q out\classes
"%JDK%\bin\javac.exe" --release 21 -cp ..\..\src\Games\PZ\out\classes -d out\classes src\trainer\FakeGame.java || exit /b 1
rem The module's compile-time stubs as class files, for JavaBridgeTests.Stubs_MatchGameClasses only.
if exist out\stubs rmdir /s /q out\stubs
"%JDK%\bin\javac.exe" --release 21 -sourcepath ..\..\src\Games\PZ\stubs -d out\stubs ..\..\src\Games\PZ\java\trainer\pz\PzGame.java ..\..\src\Games\PZ\java\trainer\pz\Module.java ..\..\src\Games\PZ\java\trainer\Bridge.java || exit /b 1
"%JDK%\bin\jar.exe" --create --file out\PZTest.jar -C out\classes . -C ..\..\src\Games\PZ\out\classes . || exit /b 1
echo built tests\JavaTarget.PZ\out\PZTest.jar
