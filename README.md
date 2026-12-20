# Waffle Imager
A high-performance, lightweight Qt 6 image viewer designed for speed and smooth interaction with large images.

## Features
- **Dynamic Zooming**: Supports "Fit to Window", "1:1 Pixel-Perfect", and "Custom" zoom modes.
- **Smooth Navigation**: Pan by dragging the image with the left mouse button.
- **Zoom to Cursor**: Zoom in and out using the mouse wheel, anchored to your pointer's position.
- **Multi-format Support**: Native support for common formats (JPG, PNG, BMP, etc.) and extended support for HEIC, AVIF, JP2, and more via ImageMagick.
- **Quick Actions**: Integrated buttons for copying to clipboard, opening the image in the system editor, and deleting to the recycle bin/trash.
- **Smart Proxying**: Automatically converts heavier formats to temporary PNGs and caches them by content hash for instant re-loading.
- **RGBA Support**: Automatically composites transparent images onto a checkerboard (`#DBFFFF` / `#FFE2F3`, one square per original pixel, built once per load).
- **Casual Browsing**: Launch without arguments to browse your `pictures_library` (files and/or folders from the config), shuffled and weighted toward your least-viewed pictures.

## Usage

### Command Line
Launch the application by passing files or a directory:
```sh
# Open a single image
waffle image.png

# Open multiple images
waffle img1.jpg img2.png img3.webp

# Open a directory (scans the supported images directly inside it)
waffle ~/Pictures/Summer

# No arguments: casual browsing mode
waffle
```
On Windows the executable is `waffle.exe`; paths like `C:\Photos\Summer` work there.

An empty startup list (no arguments, a folder with no images, or a file whose folder has no
supported images) starts casual browsing mode.

### Toolbar
The bottom bar has these buttons, left to right: `←` previous, `⛶` fit, `1:1` original size,
`🔒` zoom lock, `⎘` copy, `✎` edit, `X` delete, `→` next, `⤢` fullscreen. There is no reload button;
reload is the `R` key or the right-click menu.

- **Zoom lock** toggles wheel scrolling between zooming and panning. Normally (unlocked) scrolling
  up/down zooms. When locked, scrolling up/down pans vertically, scrolling left/right pans
  horizontally, and two-dimensional trackpad scrolling pans both axes. The image can still be panned
  by dragging with the left mouse button in either mode.
- **Fullscreen** toggles full screen, the same as pressing `F11` (on your desktop).

### Keyboard and mouse
| Input | Action |
| --- | --- |
| `←` / `→` | Previous / next image (wraps around) |
| `1` | 1:1 pixel-perfect zoom |
| `-` / `+` | Zoom in / zoom out (as implemented: minus zooms in, plus zooms out) |
| Mouse wheel | Zoom at the cursor (or pan, when zoom lock is on) |
| Left drag | Pan the image |
| Right click | Context menu: Open file location, Reload |
| `S` | Save a copy to the Desktop (`_1`, `_2`, … on repeats) |
| `Ctrl+S` | Save as… |
| `C` | Copy the image to the clipboard |
| `R` | Reload the current image |
| `E` | Open the image in the editor |
| `Delete` | Delete the current image |
| `F11` / window menu | Fullscreen (hides the bottom bar and the frame); handled by the window manager |

### Configuration
The application reads `config.ini` from the executable's directory, or from the path in the
`WaffleImager_config` environment variable (even when that variable is set to an empty value).

**Example `config.ini`:**
```ini
; leave a value empty to use the platform default
magickPath=
deleteCommand=
editorCommand=
pictures_library=
```

| Key | Purpose | Windows default | Linux default |
| --- | --- | --- | --- |
| `magickPath` | ImageMagick executable used for HEIC/HEIF/AVIF/JP2 → PNG proxy conversion | `C:\Program Files\ImageMagick-7.1.1-Q16-HDRI\magick.exe` | `magick`, else `convert` from `PATH` |
| `deleteCommand` | Program run by the `X` button / `Delete` key | `delet.exe` | `gio trash`, else `trash-put` |
| `editorCommand` | Program run by the `✎` button / `E` key | `mspaint.exe` | `xdg-open` |
| `pictures_library` | Semicolon-separated pathnames (image files and/or folders) loaded in casual mode; folders are scanned non-recursively, missing/unsupported entries skipped. The legacy `casualDirectories` key is honored when this is empty | `D:/deep/Pictures;D:/deep/Pictures/memes` | the XDG Pictures folder and its `memes` subfolder |
| `WindowPosX`, `WindowPosY`, `Width`, `Height` | Saved window geometry; written automatically on close (`-1` × 4 means "start maximized") | | |

The config file is rewritten by Qt's `QSettings` when the window closes, so **comments in it are
lost**. Values are trimmed and an empty value means "use the default". A value containing a comma
is parsed as a list and therefore treated as unset.

If no trash is available for the current filesystem (common on NTFS/FUSE mounts), Waffle asks before
deleting permanently. Set `deleteCommand` (e.g. `deleteCommand=rm`) to pick your own tool instead.

### Casual browsing
Images are ordered by ascending view count and shuffled within each count, so pictures you have
seen least appear first. View counts are stored in `casual_browsing_mode_images.json`
(`%APPDATA%\imager\` on Windows, `~/.local/share/waffle/imager/` on Linux). Folder scans are not
recursive; list individual files or several folders with `pictures_library` if needed (example:
`pictures_library=C:/Photos;D:/deep/Pictures/memes/funny.png`).

## Architecture
The application logic is the `waffle_core` static library; the `waffle` executable is only
`main()`.

| File | Responsibility |
| --- | --- |
| `main.cpp` | QApplication, config, window, startup arguments, exec |
| `appconfig.h/.cpp` | The single `QSettings` owner: typed getters, geometry, key constants |
| `startup.h/.cpp` | `resolveStartupImages`, `computeStartupGeometry` |
| `imagelist.h/.cpp` | `listImageFiles`, `expandPictureLibraryPaths` |
| `imageformats.h/.cpp` | supported suffixes and the ImageMagick proxy set |
| `imageloader.h/.cpp` | MD5 proxy cache + ImageMagick conversion + `QPixmap::load` |
| `casualhistory.h/.cpp` | History load/increment and the pure browsing order |
| `zoommodel.h/.cpp` | Pure zoom state and math |
| `imagecanvas.h/.cpp` | Scroll area + image widget: sizing, pan, wheel, context menu |
| `imagewidget.h/.cpp` | Paints only the exposed rectangle scaled on demand; memory stays viewport-sized at any zoom; alpha composited on a once-per-load source-size checkerboard |
| `bottombar.h/.cpp` | Info labels and the data-driven button row |
| `fileactions.h/.cpp` | Clipboard, download, delete orchestration, `DialogProvider` |
| `messages.h` | Every user-visible message, once |
| `imageviewer.h/.cpp` | Thin coordinator: list, index, mode, keys, window persistence, fullscreen |
| `platform.h/.cpp` | Platform integration: shell-outs, defaults, folders, history path |

Tests live in `tests/` (see `tests/README.md`); seam extraction and the rest of the structure are
covered by the project's Refactor and Test Plans.

<details>
<summary>Installation & Build Details</summary>

#### Requirements

- CMake 3.16+
- Qt 6 (Widgets module)
- C++17-capable compiler

#### Installing Qt (Windows)

Option A — vcpkg (recommended if already installed)

```sh
vcpkg install qtbase:x64-windows
```

Then pass the toolchain file to CMake (see Build section below).

Option B — Qt Online Installer

Download and install from <https://www.qt.io/download>. During installation select
the **MSVC 2019 64-bit** (or later) pre-built component.

#### Build (Windows)

With vcpkg toolchain

```sh
cmake -B build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build
```

With a manual Qt installation (Qt Online Installer)

```sh
cmake -B build -DCMAKE_PREFIX_PATH="C:\Qt\6.10.2\msvc2022_64"
cmake --build build
```

### Linux / Unix

#### Requirements

- CMake 3.16+ and a C++17 compiler (`build-essential`)
- Qt 6 Widgets development package
- Optional: ImageMagick for HEIC/HEIF/AVIF/JP2 support
- Optional: `glib2` (`gio trash`) or `trash-cli` (`trash-put`) for the delete button
- Optional: `xdg-utils` (`xdg-open`) for the edit button

```sh
# Debian / Ubuntu
sudo apt install build-essential cmake qt6-base-dev libqt6svg6-dev imagemagick xdg-utils

# Fedora
sudo dnf install gcc-c++ cmake qt6-qtbase-devel qt6-qtsvg-devel ImageMagick xdg-utils
```

#### Build

```sh
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux -j"$(nproc)"
```

Running

```sh
cp config.ini.example config.ini   # optional, then edit it
./build-linux/waffle path/to/image.jpg
```

</details>
