// Writes generated files as a zip (same layout as the web form) or as a folder.
#pragma once

#include "Generator.h"

namespace recreate {

// Writes <zipPath> containing <rootName>/<file> entries. Returns an empty string on success, else the error.
QString writeZip(const QString &zipPath, const QString &rootName, const QList<GeneratedFile> &files);

// Creates <parentDir>/<rootName>/... Refuses to overwrite an existing folder.
QString writeFolder(const QString &parentDir, const QString &rootName, const QList<GeneratedFile> &files);

} // namespace recreate
