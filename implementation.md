# Pulse --- Complete Implementation Specification

**Document:** `implementation.md`\
**Project:** Pulse --- native PlayStation 4 homebrew music player\
**Target:** PS4 (x86-64, Orbis/FreeBSD-based runtime)\
**Development host:** Fedora Linux\
**Toolchain:** OpenOrbis PS4 Toolchain\
**Status:** Active implementation. The SDL2 interface, initial
navigation, WAV/MP3/M4A playback, Fedora desktop music discovery/selection,
and local cover-art matching/caching are implemented. Desktop builds and
the OpenOrbis build have compiled; actual PS4 audio and controller
behavior still require hardware testing.

------------------------------------------------------------------------

## 1. Mission and product definition

Build **Pulse**, a polished, controller-first, native PS4 music player.
It must feel like a purpose-built PlayStation application---not a
website, browser page, or desktop app squeezed onto a television.

Pulse should eventually let a user:

-   Browse music stored locally and on supported USB storage.
-   Browse a music library by tracks, albums, artists, and playlists.
-   Play, pause, resume, stop, seek, skip, shuffle, and repeat.
-   See current track, artist, album artwork, elapsed time, duration,
    and playback progress.
-   Create, rename, edit, and delete playlists.
-   Search the music library.
-   Navigate every primary interaction using a DualShock 4 controller.
-   Use keyboard input during development where practical.
-   Configure playback and application preferences.
-   Recover gracefully from missing files, unsupported formats,
    disconnected USB storage, and audio errors.

The implementation should be incremental. Preserve working functionality
and compile after each meaningful milestone. Do not attempt to implement
the entire product in one unreviewable change.

### Product principles

1.  **Native TV experience:** design for a 1920×1080 television viewing
    distance.
2.  **Controller first:** every important action must be reachable
    without a mouse or keyboard.
3.  **Clear hierarchy:** current track and playback controls are always
    easy to identify.
4.  **Fast and responsive:** avoid blocking the render loop with file
    I/O, decoding, or expensive artwork work.
5.  **Modular C++:** keep rendering, navigation, audio, library
    scanning, metadata, and persistence separate.
6.  **Graceful failure:** unsupported media must not crash the
    application.
7.  **No fabricated functionality:** controls must not appear
    operational unless they are connected to working behavior.
8.  **Incremental delivery:** each milestone should compile and have a
    clear acceptance test.

------------------------------------------------------------------------

## 2. Existing development environment

### Host and project

-   Host OS: Fedora Linux.
-   Shell user in existing terminal sessions: `paschal`.
-   Project root:

``` bash
~/projects/pulse/pulse
```

-   OpenOrbis toolchain:

``` bash
~/.local/opt/OpenOrbis/OpenOrbis/PS4Toolchain
```

-   The environment variable `OO_PS4_TOOLCHAIN` is already configured in
    the development shell.
-   Build from the project root.

### Build commands

``` bash
make clean
make eboot.bin
```

The project currently generates:

``` text
build/pulse.elf
build/pulse.oelf
eboot.bin
```

A previous successful build produced approximately:

``` text
build/pulse.elf   2.8 MB
build/pulse.oelf  2.9 MB
eboot.bin         2.5 MB
```

These sizes are historical reference points, not strict requirements.

### Fedora desktop preview

The desktop preview is a separate SDL2 build for visual development on
the Fedora host. It does not replace or validate the OpenOrbis PS4 build.
Install the host dependencies with:

``` bash
sudo dnf install gcc-c++ make SDL2-devel freetype-devel pkgconf-pkg-config
```

Then build or launch the 1280×720 scaled preview from the project root:

``` bash
make desktop
make run-desktop
```

The preview loads its fonts and test WAV from the project `assets/`
directory. The PS4 target continues to use its `/app0` asset paths.

### Existing Makefile characteristics

-   Uses `clang++` targeting `x86_64-pc-freebsd12-elf`.
-   Uses the OpenOrbis sysroot and linker script.
-   Discovers C and C++ sources recursively.
-   Compiles `.c` and `.cpp` files into `build/obj`.
-   Links SDL2, SDL2_image, FreeType and OpenOrbis libraries.
-   The existing link libraries include:

``` make
-lc
-lkernel
-lc++
-lSceUserService
-lSceVideoOut
-lSceAudioOut
-lScePad
-lSceSysmodule
-lSceFreeType
-lSDL2
-lSDL2_image
```

-   Existing include paths include the project `include` directory and
    the SDK FreeType include directory.

**Important:** inspect the actual Makefile before changing it. Do not
replace it wholesale. Preserve its existing toolchain configuration,
source discovery, linker script, compiler target, and working libraries
unless a specific, demonstrated requirement justifies a change.

### Existing application metadata --- preserve

``` make
TITLE       := Pulse
VERSION     := 1.00
TITLE_ID    := BREW00083
CONTENT_ID  := IV0000-BREW00083_00-HELLOWORLD000000
```

Do not change title ID or content ID as part of ordinary feature
implementation.

### Packaging

PKG generation is deliberately deferred. The current work is application
development and producing `eboot.bin`. Do not spend time on PKG
generation, package metadata, or PkgTool troubleshooting unless
explicitly requested.

------------------------------------------------------------------------

## 3. Existing repository structure and modules

The repository already contains the following files or equivalent
modules. Inspect the actual source before editing; do not overwrite
working implementations based only on this document.

``` text
pulse/
├── Makefile
├── Makefile.backup
├── Makefile.before-ui
├── assets/
│   └── fonts/
│       ├── Bebas-Regular.ttf
│       └── DejaVuSans.ttf
├── include/
│   ├── audio/
│   │   └── MusicPlayer.h              # newly introduced audio interface; verify presence
│   └── ui/
│       ├── FontManager.h
│       ├── TextRenderer.h
│       └── Navigation.h
├── src/
│   ├── main.cpp
│   ├── audio/
│   │   └── MusicPlayer.cpp             # newly introduced audio implementation; verify presence
│   └── ui/
│       ├── FontManager.cpp
│       ├── TextRenderer.cpp
│       └── Navigation.cpp
├── build/
└── eboot.bin
```

The recursive Makefile source discovery should automatically include new
`.cpp` files under `src/`. Verify this behavior before adding redundant
Makefile source lists.

### Existing module responsibilities

  -----------------------------------------------------------------------
  Module                              Responsibility
  ----------------------------------- -----------------------------------
  `main.cpp`                          SDL startup, application lifecycle,
                                      main loop, screen composition

  `FontManager`                       FreeType system module, library,
                                      and font-face lifecycle

  `TextRenderer`                      Glyph rasterization, SDL texture
                                      cache, text drawing

  `Navigation`                        Controller/keyboard events, focused
                                      sidebar item, active screen

  `MusicPlayer`                       Audio device and decoded PCM
                                      playback; currently the next
                                      feature to validate
  -----------------------------------------------------------------------

Keep these responsibilities separate. Do not move the entire application
into `main.cpp`.

------------------------------------------------------------------------

## 4. Technical constraints and PS4-specific rules

### Runtime and APIs

-   Target the OpenOrbis PS4 environment, not Linux desktop.
-   Use the SDK headers and libraries available in the configured
    OpenOrbis toolchain.
-   SDL2 is already part of the application and is the current
    graphics/input/audio abstraction.
-   SDL2_image is linked.
-   FreeType is loaded through the OpenOrbis SDK integration.
-   Do not assume Linux APIs, libraries, filesystem paths, or audio
    devices behave identically on PS4.
-   Do not introduce dependencies that are not present in the SDK or
    bundled with the project.
-   Do not silently substitute a desktop-only implementation and claim
    it is PS4-compatible.

### FreeType integration detail

The SDK's FreeType declarations are exposed through:

``` cpp
#include <proto-include.h>
```

The existing `FontManager.h` includes this header. The SDK setup already
resolved the initial FreeType include/declaration issue. Do not regress
this by changing to an unrelated desktop FreeType include arrangement.

### SDL application lifecycle

The current application uses SDL2 for:

-   Video initialization.
-   Joystick initialization.
-   A 1920×1080 window/surface.
-   A software renderer.
-   Rendering and presentation.
-   A frame loop with an approximately 16 ms delay.

Preserve the existing working rendering path unless there is a measured
reason to change it. Ensure SDL is initialized before any module that
uses SDL. Shut down modules before quitting the SDL subsystems they
depend on.

### Thread safety and audio callback rules

For audio playback:

-   The audio callback must do minimal work.
-   Do not allocate memory, perform filesystem I/O, decode compressed
    files, log heavily, or wait on a mutex in the callback.
-   Use SDL's audio-device locking APIs carefully when sharing playback
    state.
-   Never free or replace the PCM buffer while the callback can access
    it.
-   Pause/lock/close the device in a safe order before releasing its
    buffer.
-   Use a clear ownership model for all buffers and devices.
-   Handle end-of-track state without accessing beyond the buffer.
-   Ensure the callback outputs silence when no track is playing.
-   Avoid data races between the render/main thread and audio callback.
    Prefer a small, explicit synchronization strategy or atomic state
    where appropriate.

------------------------------------------------------------------------

## 5. Visual design system

The UI must look premium, restrained, modern, and native to a
PlayStation living-room experience. It should not imitate a web
dashboard.

### Canvas and layout

-   Design reference resolution: **1920×1080**.
-   Use a consistent coordinate system and scale strategy if other
    resolutions are supported.
-   Keep important content inside television-safe margins.
-   Use generous spacing and large, readable text.
-   Keep the Now Playing region persistent across the main screens.
-   Do not cram too many rows or controls onto one screen.

### Color palette

The current source uses these colors. Preserve them as the initial
design tokens unless the application is deliberately redesigned as a
coherent whole.

  Token                           RGB Intended use
  --------------- ------------------- -------------------------------------
  `BACKGROUND`         `(12, 13, 20)` Main background
  `SIDEBAR`            `(17, 18, 27)` Left navigation background
  `PANEL`              `(25, 26, 38)` Cards and panels
  `PANEL_LIGHT`        `(34, 35, 50)` Focused/raised panel
  `PURPLE`           `(145, 92, 255)` Accent, active indicator, progress
  `PURPLE_DARK`       `(91, 54, 170)` Secondary accent
  `WHITE`           `(245, 245, 250)` Primary text
  `MUTED`           `(135, 137, 155)` Secondary text
  `TRACK`              `(52, 53, 69)` Progress track and subdued surfaces

Use a consistent token definition rather than scattering arbitrary RGB
values throughout modules.

### Typography

The user has explicitly delegated typography decisions to the
implementation designer. The project already contains two font assets:

``` text
assets/fonts/Bebas-Regular.ttf
assets/fonts/DejaVuSans.ttf
```

Use them with a deliberate hierarchy:

  -----------------------------------------------------------------------
  Role                    Typeface                Use
  ----------------------- ----------------------- -----------------------
  Brand/display           Bebas Regular           PULSE wordmark, major
                                                  page headings, featured
                                                  headings

  Body/UI                 DejaVu Sans             Navigation, track
                                                  titles, artist names,
                                                  metadata, buttons,
                                                  helper text

  Numeric/UI              DejaVu Sans             Time, duration, counts,
                                                  progress labels
  -----------------------------------------------------------------------

#### Typography rules

-   Use Bebas for short display text, not long paragraphs.
-   Use DejaVu Sans for all functional UI text.
-   Use consistent size tokens; avoid arbitrary sizes at each call site.
-   Suggested 1920×1080 sizes:
    -   Brand wordmark: 48--64 px.
    -   Main page title: 38--46 px.
    -   Section heading: 25--30 px.
    -   Featured title: 34--42 px.
    -   Track title: 19--23 px.
    -   Artist/album metadata: 15--18 px.
    -   Sidebar labels: 18--21 px.
    -   Small helper labels: 13--15 px, used sparingly.
    -   Playback time: 14--16 px.
-   Maintain strong contrast.
-   Do not use tiny text intended for a desktop monitor viewed from
    close range.
-   Avoid all-caps for long functional labels. Bebas display headings
    may use uppercase.
-   Account for text clipping and long artist/track names. Truncate
    gracefully with ellipsis where necessary.
-   Keep baseline and vertical alignment consistent.
-   Avoid rendering every text label with a new texture every frame;
    preserve the existing glyph cache.

### UI surfaces and visual behavior

-   Use rounded or subtly softened cards only where appropriate; avoid
    excessive pill-shaped everything.
-   Use subtle surface separation rather than heavy borders.
-   Use purple as a deliberate accent, not as a background for every
    control.
-   Focus states must be unmistakable from a couch viewing distance.
-   Provide a selected state, hover/focus state where applicable,
    disabled state, and pressed/activated feedback.
-   Animations should be short, subtle, and never block input or
    rendering.
-   If animation is added, ensure the application remains responsive and
    does not depend on high frame rates.

------------------------------------------------------------------------

## 6. Screen architecture and intended UX

### Global application shell

The main shell should contain:

1.  Left sidebar navigation.
2.  Main content region.
3.  Persistent Now Playing footer/bar.
4.  Optional contextual overlay/dialog layer.

The sidebar currently has three primary items:

-   Home
-   Library
-   Playlists

The current sidebar selected item is based on
`Navigation::GetSelectedIndex()`. The active content screen is based on
`Navigation::GetActiveScreen()`.

Keep sidebar selection and active screen synchronized in a predictable
way. Avoid having one selection state in `main.cpp` and a second
unrelated state in `Navigation`.

### Home screen

The Home screen should provide:

-   Pulse branding.
-   A featured/recommended mix or recently played highlight.
-   Recently Played section with album/playlist cards.
-   Clear entry points to Library and Playlists.
-   Persistent Now Playing bar.

The existing dashboard is a visual prototype with placeholder content.
Clearly distinguish placeholder content from real library data as
features are connected.

### Library screen

The Library should eventually support:

-   All tracks.
-   Albums.
-   Artists.
-   Optional genres/folders.
-   Sorting by title, artist, album, recently added, and duration.
-   Track rows with title, artist, album, duration, and optional
    artwork.
-   Empty state when no music is indexed.
-   Loading/scanning state.
-   Unsupported-file and unreadable-file feedback.

Use realistic content density for a TV UI. Do not display a cramped
desktop-style table.

### Playlists screen

The Playlists screen should eventually support:

-   User playlists.
-   Create playlist.
-   Rename playlist.
-   Add/remove tracks.
-   Reorder tracks.
-   Delete playlist with confirmation.
-   Empty state.
-   Playlist detail view with track list.

### Now Playing

The persistent player area should include:

-   Current track title.
-   Artist.
-   Album art or a graceful fallback.
-   Play/pause.
-   Previous/next.
-   Seek/progress bar.
-   Elapsed time and total duration.
-   Optional shuffle and repeat state.

The Now Playing bar must be visible across Home, Library, and Playlists.
Its displayed state must come from the actual playback engine, not
hard-coded labels.

### Overlays and dialogs

Use overlays for:

-   Track actions/context menu.
-   Playlist creation and editing.
-   Delete confirmation.
-   Settings.
-   Error messages.

Dialogs must be controller navigable, have a clear default focus, and
support a back/cancel action.

------------------------------------------------------------------------

## 7. Navigation and controller behavior

### Existing navigation module

Current public interface:

``` cpp
namespace Pulse
{
    enum class Screen
    {
        Home = 0,
        Library,
        Playlists
    };

    class Navigation
    {
    public:
        Navigation();
        ~Navigation();

        Navigation(const Navigation&) = delete;
        Navigation& operator=(const Navigation&) = delete;

        bool Initialize();
        void Shutdown();

        int GetSelectedIndex() const;
        Screen GetActiveScreen() const;
    };
}
```

Current implementation handles:

-   SDL joystick hat/D-pad movement.
-   Left-stick vertical axis movement.
-   Controller button activation/back.
-   Keyboard Up/Down.
-   Enter/Space activation.
-   Escape/Backspace back behavior.
-   Sidebar selection wrapping across three items.

### Navigation requirements

The current implementation is an initial foundation, not a finished
navigation framework. Extend it without breaking its current interface
unnecessarily.

Required behavior:

-   D-pad and left stick navigate focus.
-   Stick input must be edge-triggered or repeat-controlled; holding a
    direction must not cause uncontrolled rapid scrolling.
-   Cross activates.
-   Circle backs out of a sub-screen or overlay.
-   Options opens a context menu where appropriate.
-   L1/R1 may switch tabs or library categories if that mapping is
    consistent.
-   Focus must be visible.
-   Focus order must be logical and predictable.
-   Dialogs must trap focus while open.
-   Back should close the topmost overlay before navigating away from
    the screen.
-   Do not assume controller button indices are universal. Verify SDL's
    PS4 controller mapping on target hardware and use SDL controller
    mapping APIs where supported.
-   Support keyboard input for development convenience.
-   Handle controller disconnect/reconnect without crashing.

A future `FocusManager` or equivalent may be introduced when multiple
screens and controls require it. Do not overbuild it before there is a
concrete need.

------------------------------------------------------------------------

## 8. Audio engine implementation

### WAV, MP3, and M4A playback

The WAV playback path has been implemented using SDL2 audio and verified
in the Fedora desktop preview. MP3 decoding uses the bundled minimp3
decoder. Desktop M4A decoding uses the `ffmpeg` executable; the PS4 path
uses the native AvPlayer module to demux and decode AAC-LC. Decoded PCM is
played through SDL2 on desktop and a bounded SDL audio queue on PS4. Desktop
playback has been tested; all PS4 audio formats still need hardware
verification.

The proposed module paths are:

``` text
include/audio/MusicPlayer.h
src/audio/MusicPlayer.cpp
```

The initial public API proposal is:

``` cpp
namespace Pulse
{
    class MusicPlayer
    {
    public:
        MusicPlayer();
        ~MusicPlayer();

        MusicPlayer(const MusicPlayer&) = delete;
        MusicPlayer& operator=(const MusicPlayer&) = delete;

        bool Initialize();
        bool LoadWav(const char* path);
        bool LoadMp3(const char* path);
        bool LoadM4a(const char* path);
        bool LoadAudio(const char* path);

        void Play();
        void Pause();
        void Stop();
        void Shutdown();

        bool IsPlaying() const;

        double GetPositionSeconds() const;
        double GetDurationSeconds() const;
    };
}
```

The current implementation builds for desktop and OpenOrbis. Desktop WAV,
MP3, and M4A decoding and playback-position updates have been smoke-tested.
PS4 audio output and native AvPlayer behavior still require hardware testing.

### Audio engine requirements

1.  Initialize SDL audio safely.
2.  Open an SDL audio device using a well-defined desired/obtained audio
    specification.
3.  Load WAV files using SDL's WAV loader, MP3 files with the bundled
    minimp3 decoder, and M4A files through FFmpeg on desktop or AvPlayer
    on PS4.
4.  Convert source PCM to the device's obtained format when required.
5.  Maintain clear ownership of the PCM buffer.
6.  Play, pause, stop, resume, and restart a completed track.
7.  Report elapsed time and duration accurately.
8.  Stop cleanly at end of track.
9.  Close devices and free buffers safely.
10. Report failures through a consistent error mechanism.
11. Avoid callback allocation, file access, decoding, and logging.
12. Ensure no use-after-free or race between the callback and main
    thread.
13. Support seeking only after a safe implementation is designed.
14. Keep audio logic independent from UI drawing.

### Important implementation review points

If an existing `MusicPlayer.cpp` is present, inspect it carefully. In
particular:

-   `SDL_AudioCVT` conversion buffer sizing and ownership must be
    correct.
-   Ensure `len_mult` and `len_cvt` are handled safely.
-   Ensure audio buffer length is aligned to the obtained audio frame
    size where necessary.
-   The callback must never read past the PCM buffer.
-   `playing_` and `audioPosition_` are shared with the callback;
    synchronization must be correct.
-   Avoid calling `SDL_LockAudioDevice` from inside the callback.
-   Do not free the PCM buffer before the device is paused and closed.
-   Do not leave a previous audio device open when loading a new track.
-   Check return values from every SDL audio operation.
-   Use `SDL_GetError()` for useful error messages.
-   Verify that SDL audio is actually supported by the OpenOrbis SDL
    build and works on the target PS4. A successful link alone does not
    prove runtime audio output.

### Audio format roadmap

Implement formats in stages:

1.  WAV/PCM --- implemented; device/runtime behavior still needs PS4
    hardware testing.
2.  MP3 --- implemented with minimp3; PS4 runtime decoding remains
    unverified.
3.  FLAC --- optional future format.
4.  Other formats --- only when there is a clear user need and
    compatible decoder.

Do not assume SDL2 itself decodes MP3 or FLAC. SDL2 audio is an output
layer, not a general compressed-music decoder. SDL_mixer must not be
assumed available merely because SDL2 is linked.

### Audio playback state

The engine should eventually expose a clear state model, for example:

``` cpp
enum class PlaybackState
{
    Empty,
    Stopped,
    Playing,
    Paused,
    Finished,
    Error
};
```

Use one authoritative playback state. The UI must not maintain a
conflicting independent play/pause boolean.

### Playback queue

A later `PlaybackQueue` should manage:

-   Current track index.
-   Next and previous.
-   Shuffle.
-   Repeat off / repeat one / repeat all.
-   Queue insertion and removal.
-   Automatic advance when a track finishes.

Keep queue policy separate from low-level PCM output.

------------------------------------------------------------------------

## 9. Music library and file discovery

Desktop WAV/MP3/M4A discovery and track selection are implemented in
`MusicLibrary`. Discovery runs on a worker thread and scans the bundled
audio directory, the user's `~/Music` directory, and optional directories
provided at launch. The PS4 library scans packaged audio under
`/app0/assets/audio` and user audio under `/data/music`; USB storage discovery
is not implemented.

### Requirements

-   Discover supported audio files in approved music directories.
-   Support USB storage when the PS4 environment exposes it through a
    usable filesystem path.
-   Never assume Linux paths such as `/media/...` exist on PS4.
-   Make storage roots configurable or discover them through
    platform-supported mechanisms.
-   Handle a USB drive being removed during scanning or playback.
-   Do not block the render loop while scanning.
-   Avoid following directory symlinks indefinitely.
-   Handle unreadable directories and files.
-   Deduplicate tracks where appropriate.
-   Preserve track identity across rescans where possible.

### Suggested module boundaries

``` text
include/library/MusicLibrary.h
src/library/MusicLibrary.cpp

include/library/DirectoryScanner.h
src/library/DirectoryScanner.cpp

include/library/Track.h
```

Possible track model:

``` cpp
struct Track
{
    std::string id;
    std::string path;
    std::string title;
    std::string artist;
    std::string album;
    std::string genre;
    std::uint32_t durationSeconds;
    std::string artworkPath;
};
```

This is a starting model. Adjust it based on the metadata parser and
actual format support. Do not store derived metadata redundantly unless
needed.

### Scanning behavior

-   Run scanning away from the render thread.
-   Send results to the UI thread through a safe queue or controlled
    state update.
-   Show scanning progress.
-   Allow cancellation if practical.
-   Do not mutate UI-owned collections from a worker thread without
    synchronization.
-   Keep the app usable while scanning.

------------------------------------------------------------------------

## 10. Metadata and artwork

Metadata is a later milestone, after basic playback and file discovery.

### Metadata

Extract, when available:

-   Track title.
-   Artist.
-   Album.
-   Album artist.
-   Genre.
-   Track number.
-   Disc number.
-   Duration.
-   Embedded artwork.

Do not make metadata parsing a prerequisite for WAV, MP3, or M4A playback. For
files without metadata, use a sensible filename-derived title and an
"Unknown Artist" fallback.

### Artwork

-   The desktop library matches same-name images, common folder covers,
    and exact track-name images in `assets/images/`.
-   Matched desktop artwork is copied into `assets/images/cache/` and
    displayed for the selected/playing track.
-   This currently uses filename and folder-name matching, not embedded
    metadata or an online artwork service.
-   PS4 artwork caching remains pending a confirmed writable app-data
    location; `/app0/assets/images/` is part of the read-only app bundle.
-   Use SDL2_image if its codecs are present in the target build.
-   Verify support for the actual image formats before relying on them.
-   Cache decoded artwork textures.
-   Release textures when no longer needed.
-   Provide a branded Pulse fallback artwork tile.
-   Preserve aspect ratio and crop intentionally.
-   Avoid loading full-size artwork repeatedly during each frame.
-   Consider a bounded cache to avoid excessive memory use.

------------------------------------------------------------------------

## 11. Playlist and persistence system

Playlists should eventually survive application restarts.

### Suggested model

``` cpp
struct Playlist
{
    std::string id;
    std::string name;
    std::vector<std::string> trackIds;
};
```

### Requirements

-   Create, rename, delete, and list playlists.
-   Add/remove tracks.
-   Reorder tracks.
-   Handle missing tracks in saved playlists.
-   Save changes atomically where possible.
-   Validate persisted data when loading.
-   Handle corrupted or partially written data gracefully.
-   Keep persistence separate from screen rendering.

### Storage

Use a platform-appropriate writable application data location. Do not
assume a Linux home directory or desktop path. Confirm the OpenOrbis/PS4
application storage conventions before choosing a path.

A small versioned JSON format may be suitable if a compatible JSON
library is available; otherwise use a simple, documented format. Avoid
introducing a large dependency without need.

------------------------------------------------------------------------

## 12. Search and settings

### Search

Search should eventually match:

-   Track title.
-   Artist.
-   Album.
-   Playlist name.

Requirements:

-   Controller-friendly on-screen keyboard or supported text-entry path.
-   Case-insensitive matching where practical.
-   Clear query action.
-   Empty state.
-   Search results should be playable.

### Settings

Potential settings:

-   Audio output level, if supported.
-   Shuffle default.
-   Repeat default.
-   Library scan locations.
-   Artwork display.
-   UI motion/reduced animation.
-   About/version information.

Do not expose settings that do not actually work.

------------------------------------------------------------------------

## 13. Suggested code architecture

Keep modules focused and dependencies one-directional.

``` text
Application / main loop
    ├── UI
    │   ├── Screens
    │   ├── Components
    │   ├── Navigation / Focus
    │   └── TextRenderer
    │       └── FontManager
    │
    ├── Playback
    │   ├── MusicPlayer (audio output)
    │   ├── Decoder (format-specific)
    │   └── PlaybackQueue
    │
    ├── Library
    │   ├── DirectoryScanner
    │   ├── MusicLibrary
    │   ├── Track metadata
    │   └── Artwork cache
    │
    └── Persistence
        ├── Playlists
        └── Settings
```

### Dependency rules

-   UI may read application/library/playback state and issue commands.
-   Audio engine must not call UI drawing functions.
-   Library scanning must not depend on UI implementation.
-   Persistence must not depend on SDL.
-   FontManager should own FreeType resources.
-   TextRenderer should own glyph textures, not FreeType faces.
-   Main loop coordinates lifecycle and state updates; it should not
    become a dumping ground for feature logic.

------------------------------------------------------------------------

## 14. Coding standards

Use modern C++ supported by the configured toolchain, but do not assume
the newest standard library facilities are available in the SDK.

### General rules

-   Use clear names and consistent formatting.
-   Prefer RAII for resources.
-   Make ownership explicit.
-   Avoid raw owning pointers where a suitable RAII wrapper is
    practical.
-   Avoid global mutable state.
-   Use `const` where appropriate.
-   Validate external input and file paths.
-   Check all API return values.
-   Avoid exceptions crossing C callbacks or SDK boundaries.
-   Avoid unnecessary heap allocations in the frame loop.
-   Keep functions small and responsibilities clear.
-   Do not add large third-party libraries without checking PS4
    compatibility, licensing, build requirements, and memory cost.
-   Avoid Linux-only calls in target code.
-   Use a centralized logging/error approach, but do not flood logs
    every frame.
-   Keep the application responsive during file I/O and media decoding.

### Error handling

Failures should produce useful logs and safe user-facing states.
Examples:

-   SDL video initialization failed.
-   FreeType initialization failed.
-   Font asset could not be loaded.
-   Audio device could not be opened.
-   Audio file is invalid or unsupported.
-   Library directory cannot be read.
-   USB storage disappeared.
-   Playlist data is invalid.

Never continue using a null renderer, invalid font face, missing audio
device, or freed media buffer.

### Resource lifecycle

Every initialized subsystem must have a matching shutdown path. Shutdown
order must respect dependencies.

A likely high-level lifecycle is:

1.  Initialize SDL video/input/audio as needed.
2.  Initialize renderer/window.
3.  Initialize fonts.
4.  Initialize text renderer.
5.  Initialize navigation.
6.  Initialize audio engine.
7.  Initialize library/persistence.
8.  Run application loop.
9.  Stop playback and close audio resources.
10. Shut down library/persistence workers.
11. Shut down navigation.
12. Shut down text renderer and its textures.
13. Shut down font faces/library.
14. Destroy renderer/window.
15. Quit SDL subsystems.

Adapt this sequence to the actual initialization order in the current
`main.cpp`. Never shut down a dependency before its consumers.

------------------------------------------------------------------------

## 15. Performance and memory expectations

The target is a PS4, but the app should still be economical.

-   Avoid decoding large files on the render thread.
-   Avoid repeatedly loading the same artwork.
-   Avoid recreating glyph textures each frame.
-   Avoid unbounded caches.
-   Keep the audio callback lightweight.
-   Avoid excessive copies of large PCM buffers.
-   Use a sensible audio buffer size and test latency versus stability.
-   Avoid unnecessary background threads.
-   Ensure workers can stop cleanly during application shutdown.
-   Do not busy-wait.
-   Keep the render loop responsive and controller input immediate.

Do not optimize blindly. First keep ownership and threading correct,
then profile actual behavior.

------------------------------------------------------------------------

## 16. Implementation roadmap and acceptance criteria

Complete milestones in order. A milestone is not complete merely because
it compiles; use the acceptance criteria.

### Milestone 0 --- Preserve and understand the existing foundation

-   Inspect current files.
-   Preserve the working build and UI.
-   Confirm Makefile recursive source discovery.
-   Do not rewrite working modules.

**Acceptance:** existing project still builds without regression.

### Milestone 1 --- Finish and verify navigation

-   Build current Navigation integration.
-   Verify sidebar focus changes.
-   Verify Home, Library, and Playlists screen switching.
-   Verify keyboard fallback.
-   Verify controller mappings on actual hardware when available.

**Acceptance:** clean build; no broken rendering; navigation state is
coherent.

### Milestone 2 --- Audio engine with WAV

-   Review or implement `MusicPlayer`.
-   Load one known-good PCM WAV test file.
-   Play, pause, resume, stop, and restart.
-   Track elapsed time and duration.
-   Handle end of track.
-   Verify no callback/buffer lifetime bugs.

**Acceptance:** build succeeds and WAV audio plays reliably on the
target runtime. If hardware is not available, report that runtime audio
remains unverified; do not claim it works.

### Milestone 3 --- Connect audio to the UI

-   Add actual playback state to Now Playing.
-   Connect play/pause.
-   Connect previous/next when queue exists.
-   Show elapsed time and duration.
-   Update progress without blocking.
-   Show a fallback when nothing is playing.

**Acceptance:** controls change real playback state and UI reflects the
engine.

### Milestone 4 --- Library discovery

-   Scan supported music locations.
-   Identify supported WAV, MP3, and M4A files.
-   Populate real track list.
-   Show scan status and empty state.
-   Handle unreadable files and removable storage.

**Acceptance:** library lists actual files and can load a selected
track.

### Milestone 5 --- Playback queue and library browsing

-   Add tracks to queue.
-   Next/previous.
-   Track completion advances queue.
-   Add sorting and basic filtering.
-   Maintain consistent focus behavior.

**Acceptance:** users can browse and play multiple real tracks.

### Milestone 6 --- Metadata and artwork

-   Add metadata parser compatible with target.
-   Add artwork loading and cache.
-   Add fallbacks for missing metadata/artwork.

**Acceptance:** supported files show correct metadata and artwork
without UI stalls.

### Milestone 7 --- Playlists and persistence

-   Create/edit/delete playlists.
-   Persist them.
-   Recover safely from invalid data.

**Acceptance:** playlists survive app restart and missing files do not
crash the app.

### Milestone 8 --- Additional audio formats

-   MP3 decoding is integrated through minimp3; PS4 runtime playback still
    needs testing.
-   M4A/AAC-LC uses FFmpeg on desktop and AvPlayer on PS4; PS4 runtime
    playback still needs testing.
-   FLAC support needs a separately verified compatible decoder.
-   Test malformed and unsupported files.

**Acceptance:** verified format playback on PS4. Do not claim support
based on desktop-only tests.

### Milestone 9 --- Search, settings, polish

-   Search tracks/artists/albums/playlists.
-   Implement only real settings.
-   Improve empty/loading/error states.
-   Polish transitions, focus, and controller interaction.

**Acceptance:** coherent, usable application experience across all
implemented screens.

### Milestone 10 --- Final stability and packaging preparation

Only when requested, prepare the final package workflow. Before that,
focus on runtime stability, media behavior, and UI quality.

------------------------------------------------------------------------

## 17. Build and verification workflow

After each meaningful change:

``` bash
make clean
make eboot.bin
```

If the project has a faster incremental build that is reliable, it may
be used during iteration, but perform a clean build before marking a
milestone complete.

Check the expected artifacts:

``` bash
ls -lh build/pulse.elf build/pulse.oelf eboot.bin
```

If a build fails:

1.  Read the first meaningful compiler/linker error.
2.  Fix the actual source/API mismatch.
3.  Do not randomly change SDK flags or libraries.
4.  Do not remove existing modules to make the build pass.
5.  Rebuild.
6.  Report exactly what changed and whether the failure is resolved.

For runtime testing:

-   Distinguish build success from runtime success.
-   Distinguish desktop SDL testing from PS4 testing.
-   Record which device and controller were tested.
-   Do not claim audio output, controller mapping, USB access, or codec
    support is verified until it has been tested in the target
    environment.

------------------------------------------------------------------------

## 18. Instructions to the coding AI agent

The agent should follow these rules throughout the project:

1.  **Start by inspecting the repository.** Read the actual Makefile and
    relevant source files before editing.
2.  **Treat the existing source as authoritative.** This document
    describes intended architecture and behavior; the repository
    contains the actual current implementation.
3.  **Do not replace working files wholesale.** Make focused changes and
    preserve working code.
4.  **Do not regress the visual design.** Preserve the palette,
    typography roles, 1920×1080 layout, and native PlayStation feel.
5.  **Do not change project identity metadata.** Keep `TITLE`,
    `VERSION`, `TITLE_ID`, and `CONTENT_ID` unchanged unless explicitly
    instructed.
6.  **Do not work on PKG generation yet.** The immediate goal is
    application functionality and `eboot.bin`.
7.  **Do not introduce unverified dependencies.** Check SDK availability
    and target compatibility before integrating a library.
8.  **Do not assume Linux behavior equals PS4 behavior.** Verify
    platform-specific filesystem, audio, controller, and module
    behavior.
9.  **Do not claim a feature is finished because it compiles.** State
    whether it was built, tested in an emulator/desktop environment, or
    tested on PS4 hardware.
10. **Keep the app modular.** Do not put the audio engine, library
    scanner, playlist persistence, and UI implementation into
    `main.cpp`.
11. **Keep the audio callback real-time safe.** No allocation, file I/O,
    decoder work, or logging in the callback.
12. **Keep the UI controller-first.** Focus must be visible,
    predictable, and usable from a couch.
13. **Use the provided fonts intentionally.** Bebas for
    display/branding; DejaVu Sans for functional UI.
14. **Use actual application state.** Do not leave fake track titles or
    fake playback indicators once real library/playback data is
    available.
15. **Build incrementally.** After each milestone, provide the exact
    build result and a concise summary of files changed.
16. **Do not perform broad diagnostic detours when a direct
    implementation step is available.** Investigate only what is
    necessary to implement or verify the current milestone.
17. **Do not delete backups.** Preserve `Makefile.backup` and
    `Makefile.before-ui`.
18. **Do not silently change public APIs.** If an API change is
    necessary, update every caller and explain why.
19. **Do not leave TODO-only stubs presented as completed features.**
    Clearly mark unimplemented behavior.
20. **Prefer a complete, small, working increment over a large
    unfinished rewrite.**

### Required response after each task

The agent should report:

-   What was implemented.
-   Files created or modified.
-   Any SDK or library assumptions.
-   Build command executed and its result.
-   What was actually runtime-tested and on which environment.
-   Remaining limitations.
-   The next concrete milestone.

------------------------------------------------------------------------

## 19. Current immediate task for the agent

Continue from the existing Pulse repository. Do not restart the project.

1.  Inspect the current `main.cpp`, Navigation, FontManager,
    TextRenderer, Makefile, and any existing `MusicPlayer` files.
2.  Confirm the Navigation integration still builds.
3.  Review the new audio engine files if they exist. They are
    proposed/just introduced and not yet confirmed as successfully built
    or tested.
4.  Correct the audio engine for safe SDL callback behavior, correct
    buffer conversion/ownership, and PS4 compatibility.
5.  Build with:

``` bash
make clean
make eboot.bin
```

6.  Do not move to PKG generation.
7.  Once the audio module builds, connect it to the Now Playing UI in a
    small, testable increment.
8.  Keep the established Pulse typography, colors, and visual design.

**The immediate priority is a working application---not more project
diagnosis, not package generation, and not a speculative rewrite.**

------------------------------------------------------------------------

## 20. Definition of done

Pulse is ready for a release candidate only when:

-   The application starts reliably on the target PS4 environment.
-   The UI is polished and readable at TV distance.
-   Navigation works reliably with the intended controller.
-   The library discovers real music files.
-   Supported formats play correctly.
-   Playback controls and progress reflect actual audio state.
-   Playlists and settings persist correctly.
-   Missing/corrupt media is handled safely.
-   Resource ownership and shutdown are reliable.
-   The application does not freeze during scanning, decoding, or
    artwork loading.
-   The build is reproducible from the documented environment.
-   Every claimed feature has been tested at the appropriate level.

Until then, report the project as an active implementation and describe
exactly which milestones are verified.
