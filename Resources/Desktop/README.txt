Attercop -- a 2D and 3D game engine, scripted in Lua

Docs:      https://thomasjowett.github.io/AttercopEngine/
Lua API:   https://thomasjowett.github.io/AttercopEngine/LuaAPI/
Examples:  https://github.com/ThomasJowett/ExampleGameProjects

Starting the Editor

  Windows:  run Attercop.exe
  macOS:    open Attercop.app
  Linux:    run ./Attercop

The builds aren't code signed, so Windows and macOS warn about them the first time:

  Windows:  on "Windows protected your PC", choose More info, then Run anyway.
  macOS:    open the app once, then choose Open Anyway in
            System Settings > Privacy & Security.

Projects

A project is a folder with a .proj file, its scenes and its assets. Projects, scenes and
other assets are XML files that can be written by hand; the format is described at
https://thomasjowett.github.io/AttercopEngine/scene-files/

The example projects are the quickest way to see how a game is put together.

Command line

  Attercop --help                                  lists every option
  Attercop MyGame.proj                             opens a project
  Attercop MyGame.proj --export-game <folder>      exports it as a standalone game

On macOS the executable is Attercop.app/Contents/MacOS/Attercop.
