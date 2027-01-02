# CactusViewer on Omarchy

From the repository root, run:

```sh
./build.sh
./bin/CactusViewer ~/Pictures
```

Pass a single file to start on it and browse its siblings. With no argument, move the pointer to the bottom of the window and click open, press O or drop a local file or directory onto the window. The viewer uses X11 and GLX via XWayland in a Hyprland session, not the native Wayland protocol.

## Build

Use Bash, GCC or Clang with C and C++ support, X11, OpenGL 3.3 or newer, pkg-config and dav1d. On Omarchy, missing build dependencies and a fallback font can be installed with `sudo pacman -S --needed base-devel libx11 libglvnd pkgconf dav1d ttf-dejavu`. The display needs a working OpenGL driver. No package installation happens during the build.

The script compiles the existing stb, WebP and HEIC sources. For AVIF, the same HEIF container decoder as Windows is built with `HEIC_HAVE_DAV1D`. It uses the Linux dav1d headers and library together via pkg-config, not the Windows copy under include/dav1d and lib.

## Shared application

Both unity builds run `viewer_run` in `src/viewer/viewer.c`. The Linux entry is `src/linux_main.c`; the Windows entry is `src/main.cpp`. Each host owns one ViewerState. The core handles commands, navigation, playback deadlines and fit calculations. It borrows frame delays from the active image; the loader must detach them when releasing the image. The HEIF preview and animation decoder in `src/viewer/heif.c` is also shared.

`src/os/platform.h` defines the host services and loop callbacks. Linux delivers worker results and events through pthreads, eventfd and X11; Windows uses Win32 workers and fibers.

## Shared immediate-mode UI

Windows and Linux compile the same original update_gui function in src/viewer/ui_layout.cpp and the same widgets in src/gui.cpp. Move the pointer near the bottom to reveal the three groups of controls. The thumbnail row centers on the current file. The status strip sits along the bottom edge. Neither reserves space in the image viewport. Choose config to change the theme, status strip or Always show GUI. On small Linux windows the wheel scrolls the config panel.

- Windows retains Direct3D 11, FreeType, Win32 input and native dialogs. The UI renderer interface in include/ui/ui_core.h handles textures, drawing and shutdown.
- Linux builds the host as C11. The OpenGL backend and original widgets compile together as C++14. src/viewer/gl_controls.cpp adapts the host to ViewerUI without duplicating the layout. Bundled stb_truetype rasterizes a system font; overlay characters outside the Latin atlas use a fallback glyph. The CPU samples the image and OpenGL composites it with the controls. Hover updates reuse the image texture.
- src/os/glx.c owns the X11 context. src/render/opengl.cpp has no GLX or X11 dependency. A future macOS host must supply an OpenGL context, fonts, input in framebuffer pixels, native services and buffer presentation. There is no macOS host yet.

## Tests

- `CC=clang ./build.sh` selects Clang.
- `./build.sh debug` builds the viewer with address and undefined behavior sanitizers.
- `./build.sh test` runs the regression tests. Set DISPLAY to include the unmapped X11 window, GLX framebuffer readback, input and restart checks. With Mesa, `LIBGL_ALWAYS_SOFTWARE=1 ./build.sh test` selects software rendering.
- `./build.sh test debug` runs the same tests with sanitizers.
- `./bin/CactusViewer --check tests/fixtures/*` checks decoding without opening a display.

## Controls

| Input | Action |
| --- | --- |
| O | Enter a file or folder path, including ~/ paths. Enter opens it; Escape cancels. |
| Ctrl+, | Show or hide config |
| Left / Right, Page Up / Page Down, mouse back / forward | Browse in natural filename order |
| Home / End, R | First / last, rescan and reload |
| Wheel, + / -, Q / E | Zoom at pointer or center |
| Left drag, WASD | Pan |
| 0 / 1 / 2 / 3 | Fit window / actual pixels / fit width / fit height |
| [ / ] | Rotate left / right |
| F, G, K | Toggle nearest filtering, grid at 8x or higher, transparency checker |
| Hold Ctrl or middle button, I | Inspect pixel, right-click to copy its color |
| 4 / 5 / 6 | Toggle red / green / blue |
| T, M | Toggle thumbnails, EXIF panel |
| Tab, C | Toggle edit panel, crop mode |
| B or hold Shift | Paint with left drag, erase with right drag, wheel adjusts brush size |
| Ctrl+C, Ctrl+S | Copy current frame, save as a new file |
| Delete | Request Trash via gio; Enter confirms and Escape cancels |
| P | Toggle autoplay for the current animation and future images |
| Space, Up / Down, comma / period | Pause or play, step backward / forward |
| H, F11, Ctrl+Q | Help, fullscreen, quit |
| Escape | Dismiss the active panel or leave fullscreen first, otherwise quit if enabled |

## Preferences

Both builds use the bundled cJSON and the same version 1 schema in `src/viewer/preferences.c`. The existing unversioned Windows format is also accepted. Run the viewer and quit normally to create the file:

- Linux: $XDG_CONFIG_HOME/cactusviewer/config.json or ~/.config/cactusviewer/config.json when XDG_CONFIG_HOME is unset, empty or relative.
- Windows: %APPDATA%\CactusViewer\config.json.

Use config to change the theme, filtering, grid, transparency, thumbnails, histogram, zoom, position, autoplay, orientation, startup behavior and background colors. On Linux, F, G, K, T, M, P and 0 through 3 also persist across restarts. Space only pauses or resumes playback. Current file, frame, rotation, pan and wheel zoom are not written to disk. Windows-only UI and shell options are retained but do not enable those features on Linux.

The viewer replaces the file atomically on normal exit and skips unchanged files. It ignores invalid individual values, keeps unknown keys, and leaves unreadable, malformed, oversized (over 1 MiB) or unsupported-version files alone. The headless --check command does not read or write preferences.

## Scope

Linux input formats: JPEG (including EXIF rotations 3, 6 and 8), PNG, BMP, GIF, WebP, HEVC-based HEIC/HEIF, AV1-based AVIF, TGA and binary 8-bit PGM/PPM. GIF, WebP, HEIF and AVIF support animation. The browser recognizes .heic, .heif, .hif, .heics, .heifs, .avif and .avifs case-insensitively. The HEIF family uses 8-bit RGBA output, including transparency, without HDR tone mapping. The shared EXIF panel uses bundled easyexif for JPEG. HEIF metadata is limited to the fields extracted by the HEIF reader.

Input is capped at 512 MiB. HEIF/AVIF animation playback uses at most 10,000 frames and 256 MiB of frame storage. The viewer tries the primary still if sequence decoding fails or exceeds those limits. Thumbnails try an embedded thumbnail, the primary image, then the first sequence frame. The event loop waits for input, loader notifications or animation deadlines.

Linux edits and paint are non-destructive in memory. Save as writes the selected frame to a new PNG, JPEG, BMP or TGA with rotation, crop, channel choices and edits applied. Large edits and export are limited to 64 Mi pixels. CPU filters can differ from the Windows shaders. Open and save use typed paths rather than Windows dialogs. X11 clipboard transfers must fit in one server request. Trash needs gio. Explorer and FilePilot integration remain Windows-only. TIFF, ICO, DDS, JPEG XR and other WIC-only paths are not available on Linux. No default application associations are changed.
