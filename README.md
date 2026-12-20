# Block Puzzle Torture

Fit colorful blocks together to fill the board without gaps. Cut pieces to make them fit and unlock a separate set of puzzles in the trash can at level 20.

![PS Vita title menu](docs/screenshots/vita-menu.png)

## Playing

Place blocks from the rack and discard any leftovers once the board is full. Hint highlights a block and where it goes.

- **Touch** Drag a block onto the board, or tap the block and then its destination.
- **Buttons** Move the selection with the D-pad or left stick. Press Cross to pick up and place a block. Touch the screen to return to touch controls.
- **Shortcuts** START pauses or resumes. SELECT restarts the current puzzle.

![Main puzzle in Vita3K](docs/screenshots/level3.png)

In the Bin, fill the mould to make a tile. You can return to the main levels whenever you like.

![Bin puzzle with a placement hint in Vita3K](docs/screenshots/bin-hint.png)

Completed levels save automatically. Settings includes language, audio, display options and Delete Save Data. To back up progress, copy the entire `ux0:data/BlockPuzzle/save/` folder.

## Install on PS Vita

1. Download `block-puzzle-torture-vita-v1.0.0.vpk` from [Releases](https://github.com/pacmanics/Block-Puzzle-Torture-PSVita/releases/tag/v1.0.0).
2. Copy the file to `ux0:download/` on a homebrew-enabled Vita and install it with VitaShell.

## Build from source

Use Bash, VitaSDK with libvita2d, libpng, zlib and libjpeg-turbo, CMake, Ninja, a host C++17 compiler, Node.js, Python with Playwright and Chromium, Noto core and CJK fonts, FFmpeg and ImageMagick. Set `VITASDK` to the SDK root and run `./build.sh Release`. The script runs the host tests and writes the VPK and checksum to `dist/`.

## Credits and rights

PS Vita port by [PacmanicS](https://pacmanics.com). Original [browser game](https://aaffffffffff123-lang.github.io/block-puzzle/) by [Hyeomgyu (혐규)](https://github.com/aaffffffffff123-lang).

See the [credits](CREDITS.md) and [third-party notices](THIRD-PARTY-NOTICES.md).
