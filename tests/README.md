# Waffle Imager tests

Qt Test + CTest suites for the behavior characterized in the project's Test Plan.
The production seams are pure moves: `waffle_core` (static library) holds
`platform.cpp`, `imageviewer.h/.cpp`, `imagelist.h/.cpp` and `startup.h/.cpp`; the
`waffle` executable keeps only `main()`.

## Layout

```
tests/
  CMakeLists.txt
  support/
    test_env.h    hermetic environment + WAFFLE_TEST_MAIN / WAFFLE_CORE_TEST_MAIN
    fake_tool.h   FakeTool (logs argv NUL-separated, call order) + TestPath
    ui_driver.h   synthetic wheel/mouse input, modal and menu drivers
    fixtures.h    images generated in code (never committed)
    viewer_access.h  ViewerTestAccess, the friend of ImageViewer
  tst_platform.cpp       T1  platform layer + tst_platform_stub (stub branch)
  tst_imagelist.cpp      T2  listImageFiles + resolveStartupImages
  tst_config.cpp         T3  config lookup, path resolution, persistence, startup geometry
  tst_casual.cpp         T4  casual browsing history and ordering
  tst_loading.cpp        T5  native/proxy loading, alpha, reload
  tst_navigation.cpp     T7  navigation, keys, toolbar, context menu
  tst_actions.cpp        T8  clipboard, download, edit/reveal, delete, reload, strings
  tst_zoom.cpp           T6  zoom math, wheel, pan, fullscreen
  tst_smoke_process.cpp  T9  the real waffle binary stays alive
  tst_platform_slow.cpp  long timeouts (5 s dbus, 30 s delete)
  tst_quirks.cpp         one quirk_Qnn_* test per catalog item Q01-Q21
```

## Running

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"

cd build
ctest -L fast            # default suite: offscreen, < 60 s
ctest -L slow            # 5 s / 30 s timeout tests (~40 s)
ctest -L integration     # tst_loading incl. real ImageMagick rows (skips without magick)
ctest --repeat until-fail:20 -L fast   # flake sweep
```

Every test runs with `QT_QPA_PLATFORM=offscreen` and
`WAFFLE_TESTFILES_DIR=<repo>/testfiles` (set by CTest).

Sanitizers and coverage:

```sh
cmake -S . -B build-asan -DWAFFLE_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan -j"$(nproc)" && (cd build-asan && ctest -L fast)

cmake -S . -B build-cov -DWAFFLE_COVERAGE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-cov -j"$(nproc)"
(cd build-cov && ctest -L fast && ctest -L slow)   # slow adds the timeout paths
python3 tests/tools/coverage.py build-cov          # --min-overall / --min-function
```

Current coverage (after the refactor): **99.15% overall** (701/707 lines),
every required function at or above 90% (all of them at 100%). The six
uncovered lines are unreachable without changing production behavior:

- `casualhistory.cpp:62` - the write-failure status needs a write that returns
  -1 (a full disk).
- `imageviewer.cpp:24` - gcov artifact: the first line of the multi-line
  BottomBar button table is reported unexecuted even though it runs.
- `platform.cpp:51,57` - the defensive `Ok` case and the final fallback of
  `deleteErrorMessage` (only called after a failure).
- `platform.cpp:96` - gcov artifact: a closing brace recorded as an unexecuted
  block in one object only.
- `platform.cpp:106` - Pictures fallback when `PicturesLocation` is empty (HOME
  always resolves).

Hermeticity check (writes outside the temp root):

```sh
cd build
strace -f -e trace=file -o /tmp/trace.log \
  env QT_QPA_PLATFORM=offscreen WAFFLE_TESTFILES_DIR=$PWD/../testfiles ./tests/tst_actions
python3 ../tests/tools/check_hermetic.py /tmp/trace.log /tmp/waffle-test-XXXXXX
```

## Hermeticity

`WaffleTestEnvironment` creates one temp root per test process and points
`HOME`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME` and `TMPDIR` inside
it, unsets `APPDATA` and `QT_QPA_PLATFORMTHEME`, and writes
`$XDG_CONFIG_HOME/user-dirs.dirs` so Desktop/Pictures/Downloads resolve under the
temp HOME (verified: Qt expands `$HOME`). Tests that shell out use `TestPath`,
which makes `PATH` contain only a fake bin directory - real `gio`, `trash-put`,
`xdg-open`, `dbus-send` and `magick` can never run. `testfiles/` is only read.
Proxy cache files are removed in `cleanup()`.

## Quirk tests

Each `quirk_Qnn_*` in `tst_quirks.cpp` pins today's behavior. To flip one after
an intentional fix: change the assertions in that single test (and, if the fix is
in production, the matching entries in the other suites), then update the
catalog in the Test Plan.

Status of the (verify) items and other discrepancies found while writing the
tests - the code won:

- **Q05 maximum zoom clamp (user change):** the plan pinned "no maximum", but
  zoom is now capped at `min(viewportWidth, viewportHeight) / 1px`. The test
  `quirk_Q05_wheelStepSignOnlyAndMaxZoom` was renamed and re-pinned;
  `unboundedZoomOnTinyImage` is now `maxZoomOnTinyImage`. `ZoomModel::maxLevel`
  computes it; `ImageWidget` viewport rendering keeps memory bounded
  independently of this *zoom* cap. Note also that in this (unlocked) zoom mode
  horizontal-only wheel is ignored; horizontal *and* vertical scrolling pans
  when **zoom lock** is on, which post-dates the plan.
- **Zoom lock + fullscreen buttons (user change):** two buttons were added to
  the toolbar row (nine total). `zoomLockButton` (checkable) toggles
  `ImageCanvas::setZoomLocked`. When locked, wheel events are routed to
  `panByWheel` instead of `zoomAt`: `QWheelEvent::pixelDelta` (trackpad) is
  preferred, `angleDelta` (120 = one notch) is converted using the scrollbar
  step, scroll up/down moves `verticalScrollBar`, scroll left/right moves
  `horizontalScrollBar`, mapping matches Qt `QScrollArea` (`value -= delta`).
  `fullscreenButton` calls `toggleFullScreen`. The toolbar inventory test was
  updated. `quirk_Q19_f11UnboundAndNoReloadButton` still holds: the *app*
  doesn't bind F11; the button calls `showFullScreen`/`showNormal`, which your
  window manager's F11 mirrors.
- **Checkerboard + pictures_library (user change):** transparent images are
  composited on a checkerboard of `#DBFFFF`/`#FFE2F3` with 1px squares in
  *source* pixels: `ImageWidget::setImage` builds a same-size pixmap once per
  load from a cached 2x2 tile (instead of the old per-paint white fill), and
  `paintEvent` draws it under the image with the same scale/transform.
  `alphaCompositedOnWhite` became `alphaCompositedOnCheckerboard` and pins the
  exact backing pixels and blend. Casual browsing now loads the
  `pictures_library` config key - a semicolon-separated list of *pathnames*
  (files and/or folders, expanded by `expandPictureLibraryPaths`); the legacy
  `casualDirectories` key still works when `pictures_library` is empty, and
  both empty fall back to the platform defaults. The `casual_browsing_mode`
  branch is retired: this code now lives on `main` only.

- **Suffix set (T1)**: the plan predicted 35 entries; `isSupportedImageSuffix`
  has **34** (`jpg jpeg jpe jfif png gif webp bmp dib ico tiff tif svg svgz heic
  heif avif tga psd dng hdr exr jp2 j2k jpx jpm mj2 pnm pbm pgm ppm xbm xpm dds`).
- **Q09**: confirmed. A proxy failure returns early, keeping `originalPixmap`,
  the window title and the left label; a decode failure nulls the pixmap but
  keeps the left label. Note the error text goes to the **image label**, not the
  status label.
- **Q16 comma value**: a comma in a raw INI file makes QSettings parse a list,
  so `toString()` is empty and the value is treated as unset. A value written
  by QSettings itself is escaped and reads back as the plain string "a,b".
  INI keys are case-sensitive on Unix.
- **Q10/Q11 history values**: `QJsonValue::toInt()` keeps only values exactly
  representable as int. `2.7` yields **0** (not 2), and strings, null, objects
  and out-of-range numbers all yield 0. Negative integers are kept and sort
  first.
- **Q18**: confirmed. `dbus-send` without `--print-reply` exits 0 even with no
  FileManager1 service, so there is no xdg-open fallback.
- **Q19**: confirmed. F11 is not bound by the app (your desktop's window manager
  may bind it to its own fullscreen action); there is no reload button.
- **Q14**: this machine's Qt has a HEIC image plugin, so the plan's "QImage is
  null without plugins" is not true here. The no-image-data path is pinned with
  a payload Qt cannot decode.
- **QUrl::toString()**: the "percent-encoded" URL is the pretty form - spaces
  and non-ASCII stay literal, only structurally significant characters (`#`,
  `%`) are encoded. The test asserts the actual URL.
- **desktopDirectory (T1)**: the final "temp path" fallback is unreachable in
  practice (HOME always resolves); the test covers Desktop, Home fallback and
  never-empty and documents this.
- **Geometry persistence (T3)**: the offscreen platform can shift the window by
  a couple of pixels on show, so the test pins the contract "closeEvent stores
  the geometry the window actually has".
- **Reload with same size, new pixels, bumped mtime (T5)**: confirmed - the new
  pixels are shown (no stale QPixmapCache hit).
- **Fullscreen under offscreen (T6)**: confirmed - `showFullScreen()` emits
  `WindowStateChange`; no manual event is needed. The bottom bar is hidden and
  the scroll-area frame becomes `NoFrame`.
- **Offscreen dialogs/menus**: `activePopupWidget()`/`activeModalWidget()` are
  not reliable there, so `UiDriver` scans visible widgets. Menu actions are
  activated by keyboard navigation, and save dialogs via their
  `fileNameEdit` (selectFile is not synchronous).
- **Q21** is a manual Windows-only check; on Linux the test pins that UTF-8
  file names round-trip (fromLocal8Bit is UTF-8 here).
