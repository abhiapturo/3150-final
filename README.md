# Pacman-Style Game

A 2D maze game built with C++ and Allegro 5 for CSE 3150.

## Current Features

- Maze rendering with walls and pellets
- Player and ghost starting positions
- Arrow-key player movement
- Wall collision and grid boundary checks
- Timer-based updates
- Exit using Escape or the window's close button

Movement currently advances one tile at a time. Ghosts are stationary,
pellets cannot yet be collected, and the player's mouth always faces right.

## Requirements

- Windows
- MSYS2 installed at `C:\msys64`
- MSYS2 UCRT64 GCC compiler
- Allegro 5, including the primitives addon
- VS Code or another editor

If MSYS2 is installed elsewhere, adjust the paths below.

## Install Dependencies

Install MSYS2 from https://www.msys2.org/.

Open **MSYS2 UCRT64** from the Start menu and update its packages:

```bash
pacman -Syu
```

If prompted to close the terminal, reopen MSYS2 UCRT64 and run the
update command again.

Install the compiler and Allegro:

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-allegro
```

## Build and Run

Open the project folder in VS Code, then open a **PowerShell terminal**
at the project root—the folder containing `src`.

### 1. Configure the terminal environment

```powershell
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
```

IMPORTANT: This makes the compiler and required runtime DLLs available.
Repeat this command whenever you open a new terminal.

### 2. Compile

```powershell
& "C:\msys64\ucrt64\bin\g++.exe" -std=c++17 -Wall -Wextra -g src/main.cpp -o pacman.exe -lallegro_font -lallegro_primitives -lallegro_acodec -lallegro_audio -lallegro
```

The executable is created as `pacman.exe` in the project root.

Both Allegro libraries are required:

- `allegro_primitives`: draws walls, pellets, and characters.
- `allegro`: provides the display, keyboard, timer, and event system.

### 3. Run

After compilation succeeds:

```powershell
.\pacman.exe
```

Click the game window to give it keyboard focus.

Recompile after changing the source code. Close the running game before
rebuilding so the compiler can replace `pacman.exe`.

## Controls

| Key | Action |
|---|---|
| Up arrow | Move up |
| Down arrow | Move down |
| Left arrow | Move left |
| Right arrow | Move right |
| Escape | Exit |
| Window close button | Exit |

Hold an arrow key to repeat movement. Release it to stop.
Walls block movement.

## Maze Representation

The maze is defined in `src/main.cpp` using a vector of strings.

| Symbol | Meaning |
|---|---|
| `#` | Wall |
| `.` | Pellet |
| Space | Empty path |
| `P` | Player starting position |
| `G` | Ghost starting position |

Starting positions are recorded during initialization, and their markers
are replaced with empty paths.

## Troubleshooting

### `allegro5/allegro.h: No such file or directory`

Confirm Allegro is installed:

```powershell
Test-Path "C:\msys64\ucrt64\include\allegro5\allegro.h"
```

If this returns `False`, install the Allegro package from MSYS2 UCRT64.
Use the full compiler path shown in the build command.

### `undefined reference to al_draw_...`

Make sure the build command ends with:

```text
-lallegro_primitives -lallegro
```

These flags must appear after the source-file argument.

### Missing DLL when launching

Set the terminal PATH as shown above and launch the game from that
same terminal.

### `Permission denied` when rebuilding `pacman.exe`

Close the running game, then compile again.

### VS Code's Run button fails, but the terminal command works

The Run button may use a different build configuration.
Use the documented terminal command, or update the build task to use
the UCRT64 compiler and both Allegro linker flags.