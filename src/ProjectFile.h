// Reopening and updating a generated project.
//
// A project folder written by RE Create holds RECreate.json: the form, the elements, and the hash of every file as
// it was generated. Updating the folder rewrites only the files that are unchanged since then; a file that was
// edited by hand is kept and the new version is written next to it as <file>.recreate-new.
// A project without RECreate.json (from the web form, or an older RE Create) is opened from info.lua.
#pragma once

#include "Generator.h"

#include <QMap>
#include <optional>

namespace recreate {

constexpr const char *kProjectFileName = "RECreate.json";
constexpr const char *kNewSuffix = ".recreate-new";

QString sha256(const QByteArray &content);

// Content of RECreate.json for the generated files (generator: the one that made them, for the image names)
QByteArray projectFileContent(const REInfo &info, const Generator &generator, const QList<GeneratedFile> &files);

struct OpenedProject
{
  QString folder;
  REInfo info;
  QMap<QString, QString> hashes;  // path -> sha256 of the file as generated (empty: not made by RE Create)
  bool hasProjectFile = false;
  QStringList warnings;
};

// Reads RECreate.json, or info.lua when there is none. nullopt with error set when the folder is not a project.
std::optional<OpenedProject> openProject(const QString &folder, QString *error);

struct UpdateResult
{
  QStringList written;    // new or updated files
  QStringList unchanged;  // already up to date
  QStringList kept;       // edited by hand: kept, new version written as <file>.recreate-new
  QStringList obsolete;   // generated before but not any more (left in place)
  QString error;
};

// Writes files into folder (the project root, created if needed), never overwriting a file edited since it was generated.
// previous: hashes from RECreate.json, or (for a project without one) of the files generated from the info as read.
UpdateResult updateFolder(const QString &folder, const QList<GeneratedFile> &files, const QMap<QString, QString> &previous,
                          const QByteArray &projectFile);

} // namespace recreate
