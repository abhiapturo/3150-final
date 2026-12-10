# Pac-Knight: A Pac-Man Inspired Knight's Conquest

A medieval themed 2D maze game built with C++ and Allegro 5 for CSE 3150.

## Current Features

- LATEST UPDATE: Smooth movement for the knight and all four monsters
- Medieval stone walls, knight and monster drawings, and gold coins
- Wooden HUD and menu panels with gold trim
- Queued directional input, with turns executed at tile centers
- Wall collision and grid boundary checks
- Collision detection while characters move between tiles
- Collectible coins and enchanted swords
- Temporary sword power that makes monsters flee and move more slowly
- Three lives, respawning, and game-over detection
- Start screen, victory screen, and restart support
- Score, remaining-item count, and sword-power countdown
- Background music
- Timer-based gameplay updates at 60 ticks per second

## Gameplay

Collect every coin and enchanted sword to clear the labyrinth.

You begin with **three lives**. Touching an active monster without sword
power costs one life and resets character positions. Your score and
collected items are preserved.

Collecting an enchanted sword activates **six seconds of sword power**.
During this time, active monsters turn blue, flee, and move more slowly.
Touching a frightened monster defeats it and awards points.

Defeated monsters return to their starting positions and remain gray
and inactive for two seconds. Collecting another sword refreshes the
power timer.

| Action | Points |
|---|---:|
| Collect a coin | 10 |
| Collect an enchanted sword | 50 |
| Defeat a frightened monster | 200 |

Collecting the final item wins the game. Losing all three lives ends
the game. Press **R** on either end screen to start a fresh game.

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

The build links these libraries:

| Library | Purpose |
|---|---|
| `allegro_font` | HUD and menu text |
| `allegro_primitives` | Walls, characters, coins, swords, and panels |
| `allegro_acodec` | Audio file-format support |
| `allegro_audio` | Music streaming, mixers, and playback |
| `allegro` | Display, keyboard, timer, and event system |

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
| Enter | Start from the title screen |
| Up arrow | Request upward movement |
| Down arrow | Request downward movement |
| Left arrow | Request leftward movement |
| Right arrow | Request rightward movement |
| R | Restart from the victory or game-over screen |
| Escape | Exit |
| Window close button | Exit |

Press an arrow key to request a direction. Movement continues after
the key is released.

If a requested turn is blocked, the knight continues in its current
direction until the turn becomes possible or forward movement is blocked.
The most recent arrow press replaces the previous pending request.
Turns occur at tile centers.

Switching away from the window stops the knight. Press an arrow key
after returning to resume. **This does not pause monsters or the
sword-power timer.**

## Movement and Collision

Characters move in pixel-sized increments between tile centers.

- The maze grid determines legal destinations.
- Direction changes are selected at tile centers.
- Coins and swords are collected upon arrival at their tile centers.
- Contact checks use pixel positions and account for characters crossing
  paths between updates.
- Death and restart reset both grid positions and pixel positions.

Collecting the final item takes priority over a collision during that
movement update.

## Maze Representation

The maze is defined in `src/main.cpp` using a vector of strings.

| Symbol | Meaning |
|---|---|
| `#` | Stone wall |
| `.` | Gold coin |
| `O` | Enchanted sword pickup |
| Space | Empty path |
| `P` | Knight starting position |
| `G` | Monster starting position |

Every row must have the same number of characters. The current setup
requires exactly one knight spawn and at least four monster spawns.

Starting positions are recorded during initialization, and `P` and `G`
are replaced with empty paths. Both coins and swords count toward the
remaining-item total.

A saved copy of the initialized maze restores all collectibles when
a new game begins.

## Visual and Audio Assets

Characters, walls, pickups, and panels are drawn using Allegro primitives.
Text uses Allegro's built-in font, so no external image or font files
are required.

Background music is loaded from:

```text
src/music.ogg
```

Run the executable from the project root so this relative path resolves
correctly.

If the music file cannot be loaded, the game prints an error and continues
without background music. Failure to initialize the audio system prevents
startup.

## Troubleshooting

### `allegro5/allegro.h: No such file or directory`

Confirm Allegro is installed:

```powershell
Test-Path "C:\msys64\ucrt64\include\allegro5\allegro.h"
```

If this returns `False`, install the Allegro package from MSYS2 UCRT64.
Use the full compiler path shown in the build command.

### `undefined reference to al_...`

The build may be missing an Allegro library. Use the complete compile
command above, including all five linker flags:

```text
-lallegro_font -lallegro_primitives -lallegro_acodec -lallegro_audio -lallegro
```

Keep these flags after the source-file argument.

Changing `PATH` does not fix missing linker flags.

### Missing DLL When Launching

Set the terminal PATH as shown above and launch the game from that
same terminal.

### `Failed to load music.ogg!`

Confirm that the file exists at `src/music.ogg` and that the terminal
is at the project root.

### `Permission denied` When Rebuilding `pacman.exe`

Close the running game, then compile again.

### VS Code's Run Button Fails, but the Terminal Command Works

The Run button may use a different build configuration.

Use the documented terminal command, or update `.vscode/tasks.json`
to use the UCRT64 compiler and all five Allegro linker flags.

## Credits

Developed as a CSE 3150 group project using C++ and Allegro 5.
Inspired by Pac-Man.