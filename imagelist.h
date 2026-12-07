#pragma once

#include <QStringList>

// Lists the supported image files directly inside `path` (non-recursive),
// as absolute paths, in the directory's default order.
QStringList listImageFiles(const QString &path);
