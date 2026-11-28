// Stand-in for a .NET 9 (CoreCLR) game such as Slay the Spire 2: prints its pid, then answers "value" on stdin with
// Target.Value(), which the injected module patches. As Godot does, the game code (CoreClrGame.dll) runs
// in its own ALC "Game", not in Default, although the exe's deps.json lists it. 0Harmony comes from Default: Harmony's
// MonoMod loads generated code with Assembly.Load(byte[]) (its own ALC, references bound through Default), so a second
// 0Harmony copy in "Game" fails to patch with a TypeLoadException (tried 2026-11-18); STS2's mod patches work in game.
using System;
using System.IO;
using System.Reflection;
using System.Runtime.Loader;

var game = new GameContext();
game.LoadFromAssemblyName(new AssemblyName("0Harmony")); // loaded at start as the game does (resolved by Default)
var value = game.LoadFromAssemblyName(new AssemblyName("CoreClrGame")).GetType("Target", true)!
    .GetMethod("Value")!.CreateDelegate<Func<int>>();
Console.WriteLine(Environment.ProcessId);
string? line;
while ((line = Console.ReadLine()) != null)
    if (line == "value") Console.WriteLine(value());

class GameContext : AssemblyLoadContext
{
    public GameContext() : base("Game") { }

    protected override Assembly? Load(AssemblyName name) =>
        name.Name == "CoreClrGame" ? LoadFromAssemblyPath(Path.Combine(AppContext.BaseDirectory, name.Name + ".dll")) : null;
}


