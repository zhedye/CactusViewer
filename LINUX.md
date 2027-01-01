# CactusViewer on Omarchy

From the repository root, run:

```sh
./build.sh
./bin/CactusViewer ~/Pictures
```

Pass a single file to start on it and browse its siblings. With no argument, choose File > Open, press O or drop a local file or directory onto the window. The viewer uses X11 and GLX via XWayland in a Hyprland session, not the native Wayland protocol.

## Build

Use Bash, GCC or Clang with C and C++ support, X11, OpenGL 3.3 or newer, pkg-config and dav1d. On Omarchy, missing build dependencies and a fallback font can be installed with `sudo pacman -S --needed base-devel libx11 libglvnd pkgconf dav1d ttf-dejavu`. The display needs a working OpenGL driver. No package installation happens during the build.

The script compiles the existing stb, WebP and HEIC sources. For AVIF, the same HEIF container decoder as Windows is built with `HEIC_HAVE_DAV1D`. It uses the Linux dav1d headers and library together via pkg-config, not the Windows copy under include/dav1d and lib.

## Shared application

Both unity builds run `viewer_run` in `src/viewer/viewer.c`. The Linux entry is `src/linux_main.c`; the Windows entry is `src/main.cpp`. Each host owns one ViewerState. The core handles commands, navigation, playback deadlines and fit calculations. It borrows frame delays from the active image; the loader must detach them when releasing the image. The HEIF preview and animation decoder in `src/viewer/heif.c` is also shared.

`src/os/platform.h` defines the host services and loop callbacks. Linux delivers worker results and events through pthreads, eventfd and X11; Windows uses Win32 workers and fibers. Add portable behavior to the core and new common controls to `src/viewer/ui.c`. Both `tests/viewer.c` and `tests/ui.c` can run without a display as C11 or C++14.

## Shared immediate-mode UI

The toolbar, File, View and Playback menus and the Display, Behavior and Colors tabs use the same C code on both hosts. The controls consume pointer events and emit actions. They paint through `src/viewer/canvas.h`; `include/ui/ui_canvas.cpp` submits rectangles and text to the existing UI core. Its renderer interface handles texture creation, partial uploads, drawing and shutdown. No GUI toolkit is required.

- Linux builds the viewer as C11 and the existing UI core and OpenGL backend as one C++14 translation unit. The bundled stb_truetype rasterizes a Latin atlas from a system font. Characters outside that atlas display as a question mark in overlays. The image and thumbnails are still sampled on the CPU. OpenGL composites them with the UI, reusing the image texture on hover.
- Windows uses the D3D11 backend, the existing FreeType glyph cache and native file dialogs. Settings > Behavior > Advanced settings opens the Windows-specific options.
- `src/os/glx.c` owns Linux context creation. `src/render/opengl.cpp` does not include X11 or GLX. A future macOS host must provide a current compatible OpenGL context, font paths, input in framebuffer pixels, file and window services, and buffer presentation. Call `cv_gl_shutdown` before releasing the context. There is no macOS host yet.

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
| S | Open or close Settings. Scroll with the wheel in short windows. |
| F10 | Hide or show the toolbar unless Always show controls is enabled |
| Left / Right, Page Up / Page Down, mouse back / forward | Browse in natural filename order, wrapping at the ends |
| Home / End, R | First / last, rescan and reload |
| Wheel, + / -, left or middle drag | Zoom at pointer, zoom at center, pan |
| 0 / 1 / 2 / 3 | Fit window / actual pixels / fit width / fit height |
| [ / ] | Rotate left / right |
| F, G, C | Toggle nearest filtering, grid at 8x or higher, transparency checker |
| I, 4 / 5 / 6 | Inspect pixel under pointer, toggle red / green / blue |
| T | Show or hide the thumbnail strip. Click a thumbnail to open it. |
| M | Show metadata, frame timing and the RGB histogram |
| A | Toggle autoplay for the current animation and future images |
| Space, comma / period | Pause or play, step backward / forward |
| Drag bottom timeline | Seek while paused or while metadata is visible |
| H, F11, Q | Help, fullscreen, quit |
| Escape | Dismiss the active menu or panel first, otherwise quit if enabled |

## Preferences

Both builds use the bundled cJSON and the same version 1 schema in `src/viewer/preferences.c`. The existing unversioned Windows format is also accepted. Run the viewer and quit normally to create the file:

- Linux: $XDG_CONFIG_HOME/cactusviewer/config.json or ~/.config/cactusviewer/config.json when XDG_CONFIG_HOME is unset, empty or relative.
- Windows: %APPDATA%\CactusViewer\config.json.

Use Settings to change the theme, filtering, grid, transparency, thumbnails, histogram, zoom, position, autoplay, orientation, startup behavior and background colors. On Linux, F, G, C, T, M, A and 0 through 3 also persist across restarts. Space only pauses or resumes playback. Current file, frame, rotation, pan and wheel zoom are not written to disk. Windows-only UI and shell options are retained but do not enable those features on Linux.

The viewer replaces the file atomically on normal exit and skips unchanged files. It ignores invalid individual values, keeps unknown keys, and leaves unreadable, malformed, oversized (over 1 MiB) or unsupported-version files alone. The headless --check command does not read or write preferences.

## Scope

Read-only Linux viewer: JPEG (including EXIF rotations 3, 6 and 8), PNG, BMP, GIF, WebP, HEVC-based HEIC/HEIF, AV1-based AVIF, TGA and binary 8-bit PGM/PPM. GIF, WebP, HEIF and AVIF support animation. The browser recognizes .heic, .heif, .hif, .heics, .heifs, .avif and .avifs case-insensitively. The HEIF family uses 8-bit RGBA output, including transparency, without HDR tone mapping. The metadata overlay reads camera make, model and date when present in the primary EXIF directory.

Input is capped at 512 MiB. HEIF/AVIF animation playback uses at most 10,000 frames and 256 MiB of frame storage. The viewer tries the primary still if sequence decoding fails or exceeds those limits. Thumbnails try an embedded thumbnail, the primary image, then the first sequence frame. The event loop waits for input, loader notifications or animation deadlines.

Editing, export, the full EXIF panel and shell integration remain Windows-only. TIFF, ICO, DDS, JPEG XR and other WIC-only paths are not available on Linux. No default application associations are changed.
