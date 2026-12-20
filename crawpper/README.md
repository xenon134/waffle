# crawpper — Waffle Imager crop tool

A standalone crop editor modelled on the Windows 11 Photos crop page
(`final_vision_screenshot.png`): dark chrome, draggable crop frame with
corner brackets, straighten ruler, 90° rotates, flips, a scrollable
aspect-ratio strip, and three save outcomes. It is deliberately a
separate executable from the `waffle` viewer in the parent folder —
same toolchain (CMake + Qt 6 Widgets, C++17), no shared code, so the
viewer is untouched.

## Build & run

```sh
cmake -S crawpper -B crawpper/build -DCMAKE_BUILD_TYPE=Release
cmake --build crawpper/build -j
./crawpper/build/crawpper path/to/image.jpg
```

With no argument it starts empty: drag & drop an image onto it, click
the canvas, or press `Ctrl+O`. Opening a HEIC/HEIF/AVIF/JP2 file falls
back to an ImageMagick proxy conversion (same trick as the viewer);
every failure is shown in a dialog, never swallowed.

## What's implemented

- **Crop frame** — drag corners/edges to resize. The frame is
  **always perfectly centred** in the canvas; the image is positioned
  underneath it, never the other way round. The area outside the
  frame is dimmed. Dragging anywhere else (inside or outside the
  frame) pans the image *underneath* the centred frame: the frame
  does not move on screen at all, the crop rectangle travels through
  the image in the opposite direction (so the output region changes),
  clamped at the image edges — dragging past an edge simply stops.
  The **plain mouse wheel zooms the image beneath the fixed frame**:
  the crop window's size in image terms changes inversely (so the
  output size changes) while its on-screen size/position stay put,
  likewise clamped at the image edges. **Ctrl+wheel** does the same
  under-frame zoom; the zoom buttons / `Ctrl++` / `Ctrl+-` zoom the
  whole view instead (crop rectangle and output unchanged).
  **Touchpads:** two-finger pan pans like dragging, and
  pinch zooms like the mouse wheel (under the frame, changing the
  output size) — the two gestures are independent, as on the hardware.
- **Edge snapping** — when an image loads, straight edges are detected
  over the whole photo (Sobel + Hough, bounded segments) and carried
  through flips/rotations/straightening. While dragging a crop handle,
  coming within 50 screen px of a segment snaps to it (highlighted in
  teal): vertical handle movement only snaps to near-horizontal edges,
  horizontal only to near-vertical ones (within 5° of axis in the
  *current rotated* image, so it stays correct at any straighten
  angle); diagonals never snap.
- **Aspect ratios** — Free, Original, Square, and fixed locks
  (9:16, 16:9, 4:5, 5:4, 3:4, 4:3, 2:3, 3:2, 1:2, 2:1, 5:7, 7:5,
  16:10, 10:16, 5:3, 3:5, 3:1, 1:3, 21:9, 9:21) in a horizontal strip:
  scroll with the wheel over the strip or the `>` button (which wraps
  back to the start). Picking a ratio fits the largest frame of that
  ratio, centred on the current crop; dragging afterwards keeps it.
- **Straighten ruler** — −45°…+45°, bar the same way Photos does:
  click/drag to jump, wheel or ←/→ for 1° steps, double-click resets
  to 0°. The photo is rotated on an expanded canvas, so straightened
  corners are transparent in PNG output (black when encoded as JPEG).
- **Rotate / flip** — ±90° buttons at the left of the aspect strip and
  flip-horizontal/vertical buttons at the right. Pipeline order is
  flips → quarter turns → straighten → crop.
- **Top-left pill** — zoom in, zoom out, fit-to-window, **Reset**
  (back to a full, unrotated Free crop), undo/redo (`Ctrl+Z`,
  `Ctrl+Shift+Z`). Every completed edit (crop drag, pan drag, ratio
  pick, rotate, flip, straighten drag) is one undo step; plain-wheel
  zooms coalesce into a single undo step shortly after the gesture
  settles, and Ctrl+wheel/button zooms are view-only (not undoable).
- **Save options**:
  - *Copy to Clipboard* — the cropped pixels (`Ctrl+C`).
  - *Replace* — asks `Replace <path>?` first, then overwrites the
    original file in its own format, written atomically via
    `QSaveFile` so a failed encode can't destroy the original.
    Formats Qt can't write (e.g. HEIC) are
    refused with an explanation pointing at Save As; on success the
    replaced file becomes the new editing baseline.
  - *Save As…* (`Ctrl+S`) — PNG/JPEG/BMP/WebP/TIFF/GIF as supported
    by the Qt build, defaulting to `<name>_cropped.<ext>` next to the
    original. Saving over the original path behaves like Replace.
- **Cancel** discards all edits and closes the window (like the
  Photos editor); Reset is the variant that keeps you editing.
  The bottom-right readout shows the current output size in pixels.

## Deliberately omitted

The mockup's six-icon tool strip and its **Done** button were in an
early build and were removed on review (2026-12-18): the strip stays
out until/unless those tools (brightness, markup, background
removal, ...) get their own design decisions, and **Save options**
is the single commit path — there is no Done button.

## Dev hooks (hidden CLI modes)

```sh
QT_QPA_PLATFORM=offscreen ./build/crawpper --uitest                      # synthetic-mouse interaction test
QT_QPA_PLATFORM=offscreen ./build/crawpper --selftest in.jpg out.png     # flip+rotate+straighten+crop pipeline
QT_QPA_PLATFORM=offscreen ./build/crawpper --screenshot out.png in.jpg   # grab the window (9:16 preset)
```

`--screenshot` without an image uses a built-in demo sunset.
For very large photos the on-screen preview is capped at 2400px
(dragging the ruler stays smooth); exports always use full resolution.

## Desktop entry (Linux)

`crawpper.desktop` + `crawpper.svg` are in this folder. To install
them for the current user (adjust the `Exec=` path to your build):

```sh
sed "s|^Exec=crawpper |Exec=$PWD/build/crawpper |" crawpper.desktop \
    > ~/.local/share/applications/crawpper.desktop
cp crawpper.svg ~/.local/share/icons/hicolor/scalable/apps/crawpper.svg
```

The app reports desktop-file name `crawpper`, so the launcher/taskbar
group the window under this entry and its icon. The entry registers
the common image types for "Open With" but does not become the
default viewer.

## Files

- `main.cpp` — everything (icons are hand-drawn paths, so they render
  identically everywhere instead of depending on symbol fonts).
- `CMakeLists.txt` — standalone build.
- `crawpper.desktop`, `crawpper.svg` — launcher entry and icon.
