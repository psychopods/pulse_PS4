# Pulse

Pulse is a native PlayStation 4 music player built with C++ and SDL2.
It uses the OpenOrbis PS4 toolchain and also provides a desktop preview
for development on Linux.

## Current features

- SDL2-based application window and software renderer
- Controller and keyboard navigation
- Bebas Neue and DejaVu Sans font rendering with FreeType
- SDL2 audio playback from WAV files
- Play, pause, resume, and stop controls
- Playback position and duration tracking
- Desktop preview scaled to a 1920x1080 logical display

The current desktop preview loads `assets/audio/test.wav`. The full
library browsing and playlist experience described in `implementation.md`
is still under development.

## Requirements

### PS4 build

- OpenOrbis PS4 toolchain
- `OO_PS4_TOOLCHAIN` set to the toolchain directory
- LLVM/Clang and LLD available for the host platform

### Linux desktop preview

Install the SDL2 and FreeType development packages. For Fedora:

```bash
sudo dnf install gcc-c++ make SDL2-devel freetype-devel pkgconf-pkg-config
```

For Debian/Ubuntu:

```bash
sudo apt install build-essential pkg-config libsdl2-dev libfreetype6-dev
```

## Build and run

### Desktop preview

From the project root:

```bash
make desktop
make run-desktop
```

This builds `build/desktop/pulse` and runs it using assets from the
`assets/` directory.

### PS4 executable

Set the OpenOrbis toolchain environment variable, then run:

```bash
export OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain
make clean
make eboot.bin
```

The PS4 build produces:

- `build/pulse.elf`
- `build/pulse.oelf`
- `eboot.bin`

Other build targets include:

```bash
make        # build the default PS4 package target
make all
make clean
make desktop
make run-desktop
```

Package generation (`.pkg`) is not the primary development workflow.

## Controls

### Desktop keyboard

| Key | Action |
| --- | --- |
| Up / Down | Move between navigation entries |
| Enter / Space | Activate the selected entry |
| Escape / Backspace | Return Home |
| P | Play or pause the test WAV |
| S | Stop playback |

### PlayStation controller

| Control | Action |
| --- | --- |
| D-pad Up / D-pad Down | Move between navigation entries |
| Left analog stick Up / Down | Move between navigation entries |
| Cross | Activate the selected entry |
| Circle | Return Home |

The current SDL controller mapping assumes Cross is button 0 and Circle
is button 1.

## Project structure

```text
assets/
  audio/       Test and application audio
  fonts/       Bebas and DejaVu font files
  images/      Image assets
include/
  audio/       MusicPlayer API
  ui/          Font, text, and navigation APIs
src/
  main.cpp     Application entry point and render loop
  audio/       Audio playback implementation
  ui/          UI implementation
build/         Generated desktop and PS4 build output
Makefile       PS4 and desktop build definitions
implementation.md
               Detailed implementation specification
```

## PS4 asset paths

Desktop builds resolve assets relative to the project root. The PS4 build
uses `/app0` paths for fonts and the test WAV:

```text
/app0/assets/fonts/Bebas-Regular.ttf
/app0/assets/fonts/DejaVuSans.ttf
/app0/assets/audio/test.wav
```

## Development metadata

The existing application metadata is defined in `Makefile`:

```text
Title:       Pulse
Version:     1.00
Title ID:    BREW00083
Content ID:  IV0000-BREW00083_00-HELLOWORLD000000
```
