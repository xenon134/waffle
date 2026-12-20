#pragma once

#include <QStringList>

// Lists the supported image files directly inside `path` (non-recursive),
// as absolute paths, in the directory's default order.
QStringList listImageFiles(const QString &path);

// Expands a picture-library pathname list (the "pictures_library" config
// key): folders contribute their image files (non-recursive), files
// contribute themselves when they have a supported suffix. Missing and
// unsupported paths are skipped; order and duplicates are preserved.
QStringList expandPictureLibraryPaths(const QStringList &paths);
