@echo off
rem Builds src\Games\PZ\out\TrainerPZ.jar (trainer.Bridge, trainer.pz.*) with the JDK below. The game's classes are
rem Java 25 (class version 69), which JDK 21's javac cannot read, so the module compiles against stubs\ (the few game
rem members it uses, checked against the decompiled game by JavaBridgeTests.Stubs_MatchGameClasses); the stubs are
rem never put in the jar.
setlocal
if exist "%USERPROFILE%\Tools\jdk-21.0.13+9\bin\javac.exe" (
    set "JAVAC=%USERPROFILE%\Tools\jdk-21.0.13+9\bin\javac.exe"
    set "JAR=%USERPROFILE%\Tools\jdk-21.0.13+9\bin\jar.exe"
) else if defined JAVA_HOME if exist "%JAVA_HOME%\bin\javac.exe" (
    set "JAVAC=%JAVA_HOME%\bin\javac.exe"
    set "JAR=%JAVA_HOME%\bin\jar.exe"
) else (
    set "JAVAC=javac"
    set "JAR=jar"
)
cd /d "%~dp0"
if exist out\classes rmdir /s /q out\classes
rem -implicit:none: the stubs are only read for compiling; no class file is written for them.
"%JAVAC%" --release 21 -sourcepath stubs -implicit:none -d out\classes java\trainer\Bridge.java java\trainer\pz\Module.java java\trainer\pz\PzGame.java || exit /b 1
"%JAR%" --create --file out\TrainerPZ.jar -C out\classes . || exit /b 1
echo built src\Games\PZ\out\TrainerPZ.jar
