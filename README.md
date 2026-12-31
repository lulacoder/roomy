<img src="icon/roomy.png" width="112" alt="">

# Roomy

See what uses your computer's disk and memory, and clean up what your tools can build again.
A native app for macOS, Windows and Linux, written in [Blood](https://github.com/anomalyco/blood), drawn with its `ui` library.

![Roomy filling up with what can be rebuilt, then moving three folders to the Trash](media/demo.gif)

**[Download for Windows](https://github.com/lulacoder/roomy/releases/latest/download/Roomy.exe)** · [Build it on a Mac](#build-and-run)

[Watch it in full quality](media/demo.mp4). The projects in it are made up.

![The blocks growing into a 3D city that can be turned](media/3d.gif)

## What it does

- **Four views of the same thing.** Rings, blocks, bubbles and 3D, and every shape turns into the next.
- **3D.** The blocks grow into a city: bigger files are taller. Drag to turn it, scroll to zoom.
- **Liquid.** Orange liquid shows how much of each folder can be rebuilt, to scale.
- **Clean up.** Tick folders such as `node_modules` or `target`, review the full paths, then move them to the Trash or the Recycle Bin.
- **Move anything.** Tick any file or folder in the list, check the paths, and confirm to move it to the Trash or the Recycle Bin.
- **Memory.** Every running app, refreshed every three seconds. On a Mac, what macOS itself runs is refreshed every minute.
- **Quit apps.** On a Mac, tick open apps in Memory, review them, then quit them together. They can still ask you to save, and none is forced.

## Build and run

**Windows:** [`Roomy.exe`](https://github.com/lulacoder/roomy/releases/latest) is one file with nothing to
install. It needs 64-bit Windows 10 or 11 on an Intel or AMD processor from about 2015 or later. It is not
signed, so Windows may warn you the first time: choose *More info*, then *Run anyway*. Folders you have no
access to are left out. To build it yourself, see [build-windows.ps1](build-windows.ps1).

**Mac:** you need Apple silicon, macOS 15 or later, the Xcode Command Line Tools and Blood 0.0.28. The app it builds opens on macOS 14.4 or later.

```sh
./build.sh
open Roomy.app
```

Or open one folder right away: `Roomy.app/Contents/MacOS/roomy ~/code`

**Linux (experimental):** you need Blood 0.0.28, Clang 19 or newer and the system libraries required by Blood's `ui` package, including wgpu-native v29. You can look at your disk and memory; cleanup and Trash are turned off on Linux for now.

A plain build stops with "GNU-style inline assembly is disabled". That is [a bug in Blood](https://github.com/anomalyco/blood/issues/229). Until it is fixed, set `BLOOD_CC` to the small compiler wrapper described there, using your Clang 19. The wrapper turns off one of Blood's safety checks on packages, so use it only for this build. The buttons at the top right work but have no pictures yet.

```sh
blood pkg fetch
blood build roomy.main --release -o roomy
./roomy
```

Or open one folder right away: `./roomy ~/code`

| Key | |
| --- | --- |
| `1` `2` `3` `4` | Rings, blocks, bubbles, 3D |
| `c` | Start or stop cleaning up, or picking apps to quit |
| `Esc` | Back |

## What counts as rebuildable

A name is never enough. `node_modules` needs a `package.json` next to it, and `target` needs a
`Cargo.toml` or `pom.xml`. Folders with their own Git repository, installed apps, and the system's
own folders are never offered. The rules are in [cleanup.blood](cleanup.blood).

Roomy checks each folder again right before it moves, and never empties the Trash or the Recycle Bin. Still, read the
paths in the review: rebuilding can take time and a connection, and a rule can be wrong about a folder.

## Moving anything else

Files and folders you tick yourself in the list don't have to be rebuildable. Roomy asks first and shows
every path. The system's own folders, other people's folders, and the ones an account needs, such as
Library or Documents itself, can't be ticked. The rules are in [toss.blood](toss.blood).

## Development

```sh
blood check
blood test
```

`roomy --script FOLDER [STEP...]` runs off screen and saves pictures. The steps are listed at the top
of [main.blood](main.blood).

## Thanks

The idea of showing rebuildable folders as liquid and cleaning them up from there comes from
[Leech](https://github.com/cyriltovena/leech) by Cyril Tovena. Its folder rules were a helpful reference
too. The code here was written separately.
