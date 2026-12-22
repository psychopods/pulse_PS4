# Pulse

Pulse is a native PlayStation 4 music player built with C++ and SDL2.
It uses the OpenOrbis PS4 toolchain and also provides a desktop preview
for development on Linux.

## Current features

- SDL2-based application window and software renderer
- Controller and keyboard navigation
- Bebas Neue and DejaVu Sans font rendering with FreeType
- SDL2 audio playback from WAV, MP3, and M4A files
- Local music discovery and selectable library tracks
- Matching local cover art cached under `assets/images/cache/`
- Play, pause, resume, stop, previous, and next controls
- Playback position and duration tracking
- Desktop preview scaled to a 1920x1080 logical display

The desktop preview scans `assets/audio/`, `~/Music/`, and any additional
directories passed on the command line. WAV, MP3, and AAC-LC audio in M4A
containers are supported; FLAC, standalone AAC streams, playlists, and
online artwork lookup are not implemented yet. MP3 decoding uses the
bundled minimp3 decoder. Desktop M4A decoding requires the `ffmpeg`
executable in `PATH`; PS4 M4A decoding uses the native AvPlayer module.
Cover art is matched by track filename or common folder names such as
`cover.png`,
cached locally, and displayed for the playing track. Online artwork lookup
and PS4 library/artwork caching are not implemented yet. The PS4 library
scans packaged audio files and `/data/music/`; create that directory on the
console and copy supported tracks there. PS4 audio playback still needs
hardware testing.
For local matching, place `Song.png` (or `.jpg`, `.jpeg`, `.webp`, or
`.bmp`) beside `Song.wav`, or use a folder image named `cover`, `folder`,
`front`, or `album`. Exact track-name images in `assets/images/` are also
matched. The desktop scan copies matches into the ignored
`assets/images/cache/` directory.

## Requirements

### PS4 build

- OpenOrbis PS4 toolchain
- `OO_PS4_TOOLCHAIN` set to the toolchain directory
- LLVM/Clang and LLD available for the host platform
- For Linux package creation, OpenOrbis PkgTool may require OpenSSL 1.1
  (`libssl.so.1.1` and `libcrypto.so.1.1`). OpenSSL 3 or 4 libraries are
  not ABI-compatible replacements.
- To build a private OpenSSL 1.1 copy when the host does not provide one:
  `gcc`, `make`, `perl`, `perl-FindBin`, `perl-File-Compare`, `curl`, and
  `tar`. This copy is used only by PkgTool and does not replace system
  OpenSSL.

### Linux desktop preview

Install the SDL2 and FreeType development packages, and make sure `ffmpeg`
is available in `PATH` for M4A playback. For Fedora:

```bash
sudo dnf install gcc-c++ make SDL2-devel SDL2_image-devel freetype-devel pkgconf-pkg-config
```

For Debian/Ubuntu:

```bash
sudo apt install build-essential pkg-config libsdl2-dev libsdl2-image-dev libfreetype6-dev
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

### PS4 package

From the project root, set the OpenOrbis toolchain path and build:

```bash
export OO_PS4_TOOLCHAIN="$HOME/.local/opt/OpenOrbis/OpenOrbis/PS4Toolchain"
make pkg PKGTOOL_ENV='DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1'
```

This produces `IV0000-BREW00083_00-HELLOWORLD000000.pkg`, an unsigned
homebrew package for a jailbroken PS4 with a compatible package installer.
The package includes the audio and visual assets currently present under
`assets/`, including audio filenames containing spaces. Add music to
`assets/audio/` before building to bundle it. The running app also scans
`/data/music/` on the PS4, so tracks can be added there without rebuilding.

On Linux, if PkgTool reports `No usable version of libssl was found`, it
needs OpenSSL 1.1 shared libraries. If you already have them, point
`PKGTOOL_ENV` at the directory containing `libssl.so.1.1` and
`libcrypto.so.1.1`:

```bash
make pkg PKGTOOL_ENV='LD_LIBRARY_PATH=/path/to/openssl-1.1/lib64 DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1'
```

Fedora releases that only provide newer OpenSSL versions can build a
private OpenSSL 1.1 runtime for PkgTool. Install the build prerequisites:

```bash
sudo dnf install gcc make perl perl-FindBin perl-File-Compare curl tar
```

Download and verify the official OpenSSL 1.1.1w source archive:

```bash
mkdir -p "$HOME/.cache/pulse-build"
curl -fL --retry 2 \
  https://github.com/openssl/openssl/releases/download/OpenSSL_1_1_1w/openssl-1.1.1w.tar.gz \
  -o "$HOME/.cache/pulse-build/openssl-1.1.1w.tar.gz"
printf '%s  %s\n' \
  'cf3098950cb4d853ad95c0841f1f9c6d3dc102dccfcacd521d93925208b76ac8' \
  "$HOME/.cache/pulse-build/openssl-1.1.1w.tar.gz" | sha256sum --check
tar -xzf "$HOME/.cache/pulse-build/openssl-1.1.1w.tar.gz" \
  -C "$HOME/.cache/pulse-build"
```

OpenSSL 1.1.1w is end-of-life; build it under your home directory (not
system-wide) and keep it only for local PkgTool use, then package Pulse:

```bash
(
  cd "$HOME/.cache/pulse-build/openssl-1.1.1w"
  ./config --prefix="$HOME/.local/opt/pulse-openssl-1.1.1w" shared no-tests
  make -j2
  make install_sw
)

export OO_PS4_TOOLCHAIN="$HOME/.local/opt/OpenOrbis/OpenOrbis/PS4Toolchain"
make pkg PKGTOOL_ENV="LD_LIBRARY_PATH=$HOME/.local/opt/pulse-openssl-1.1.1w/lib DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1"
```

Use `make -B pkg` instead of `make pkg` to force a complete rebuild. Do not
symlink OpenSSL 3 or 4 libraries to the `.so.1.1` names; their ABI is
incompatible.

The PS4 build also produces:

- `build/pulse.elf`
- `build/pulse.oelf`
- `eboot.bin`
- `pkg.gp4`

Other build targets include:

```bash
make        # build the default PS4 package target
make all
make eboot.bin
make clean
make desktop
make run-desktop
```

## Controls

### Desktop keyboard

| Key | Action |
| --- | --- |
| Up / Down | Move through tracks in Your Library; otherwise navigate |
| Enter | Play selected track in Your Library |
| 1 / 2 / 3 | Open Home / Your Library / Playlists |
| Escape / Backspace | Return Home |
| Space / P | Play or pause selected/current track |
| S | Stop playback |
| N / B | Play next / previous track |

Use the mouse to open a screen, choose a track, or operate the player bar.
Pass one or more additional music directories to `build/desktop/pulse` to
scan them as well.

### PlayStation controller

| Control | Action |
| --- | --- |
| D-pad Up / D-pad Down | Move through library tracks or navigation |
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
  icons/       Transparent PNG navigation and playback icons
  images/      Cover art and runtime artwork cache
include/
  audio/       MusicPlayer API
  library/     MusicLibrary API
  ui/          Font, text, and navigation APIs
src/
  main.cpp     Application entry point and render loop
  audio/       Audio playback implementation
  library/     WAV/MP3/M4A discovery implementation
  ui/          UI implementation
third_party/
  minimp3/     Bundled CC0 MP3 decoder
build/         Generated desktop and PS4 build output
Makefile       PS4 and desktop build definitions
implementation.md
               Detailed implementation specification
```

## PS4 asset paths

Desktop builds resolve assets relative to the project root. The PS4 build
uses `/app0` paths for fonts, icons, and the test WAV:

```text
/app0/assets/fonts/Bebas-Regular.ttf
/app0/assets/fonts/DejaVuSans.ttf
/app0/assets/icons/
/app0/assets/audio/test.wav
/data/music/       User music scanned at runtime
```

## Development metadata

The existing application metadata is defined in `Makefile`:

```text
Title:       Pulse
Version:     1.00
Title ID:    BREW00083
Content ID:  IV0000-BREW00083_00-HELLOWORLD000000
```
