# CactusViewer on Omarchy

From the repository root, run:

```sh
./build.sh
./bin/CactusViewer ~/Pictures
```

Pass a single file to start on it and browse its siblings. With no argument, drop a local file or directory onto the window. The viewer uses X11 via XWayland in a Hyprland session, not the native Wayland protocol.

## Build

Use Bash, GCC or Clang, X11, pkg-config and dav1d. On Omarchy, missing packages can be installed with `sudo pacman -S --needed base-devel libx11 pkgconf dav1d`. No package installation happens during the build.

The script compiles the existing stb, WebP and HEIC sources. For AVIF, the same HEIF container decoder as Windows is built with `HEIC_HAVE_DAV1D`. It uses the Linux dav1d headers and library together via pkg-config, not the Windows copy under include/dav1d and lib.

## Shared application

Both unity builds run `viewer_run` in `src/viewer/viewer.c`. The Linux entry is `src/linux_main.c`; the Windows entry is `src/main.cpp`. Each host owns one ViewerState. The core handles commands, navigation, playback deadlines and fit calculations. It borrows frame delays from the active image; the loader must detach them when releasing the image. The HEIF preview and animation decoder in `src/viewer/heif.c` is also shared.

`src/os/platform.h` defines the host services and loop callbacks. Linux delivers worker results and events through pthreads, eventfd and X11; Windows continues to use Win32 workers and fibers. The X11 software renderer and Windows D3D11 renderer remain separate. Add portable behavior to the core and use `tests/viewer.c` to exercise it without a display. The file can also be compiled as C++14 for the Windows unity-build language check.

- `CC=clang ./build.sh` selects Clang.
- `./build.sh debug` builds the viewer with address and undefined behavior sanitizers.
- `./build.sh test` runs the regression tests. Set DISPLAY to include the X11 drawing checks.
- `./build.sh test debug` runs the same tests with sanitizers.
- `./bin/CactusViewer --check tests/fixtures/*` checks decoding without opening a display.

## Controls

| Input | Action |
| --- | --- |
| Left / Right, Page Up / Page Down, mouse back / forward | Browse in natural filename order, wrapping at the ends |
| Home / End, R | First / last, rescan and reload |
| Wheel, + / -, left or middle drag | Zoom at pointer, zoom at center, pan |
| 0 / 1 / 2 / 3 | Fit window / actual pixels / fit width / fit height |
| [ / ] | Rotate left / right |
| F, G, C | Toggle nearest filtering, grid at 8x or higher, transparency checker |
| I, 4 / 5 / 6 | Inspect pixel under pointer, toggle red / green / blue |
| T | Show or hide the thumbnail strip. Click a thumbnail to open it. |
| M | Show metadata, frame timing and the RGB histogram |
| Space, comma / period | Pause or play, step backward / forward |
| Drag bottom timeline | Seek while paused or while metadata is visible |
| H, F11, Q or Escape | Help, fullscreen, quit |

## Scope

Read-only Linux viewer: JPEG (including EXIF rotations 3, 6 and 8), PNG, BMP, GIF, WebP, HEVC-based HEIC/HEIF, AV1-based AVIF, TGA and binary 8-bit PGM/PPM. GIF, WebP, HEIF and AVIF support animation. The browser recognizes .heic, .heif, .hif, .heics, .heifs, .avif and .avifs case-insensitively. The HEIF family uses 8-bit RGBA output, including transparency, without HDR tone mapping. The metadata overlay reads camera make, model and date when present in the primary EXIF directory.

Input is capped at 512 MiB. HEIF/AVIF animation playback uses at most 10,000 frames and 256 MiB of frame storage. The viewer tries the primary still if sequence decoding fails or exceeds those limits. Thumbnails try an embedded thumbnail, the primary image, then the first sequence frame. The UI draws into a software framebuffer and waits for input, loader notifications or animation deadlines.

The complete Windows UI, editing/export, full metadata panels, persistent preferences and Windows shell integration are not ported. TIFF, ICO, DDS, JPEG XR and other WIC-only paths are not available. No default application associations are changed.
