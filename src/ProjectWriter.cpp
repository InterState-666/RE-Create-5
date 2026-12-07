#include "ProjectWriter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <miniz_unix_mode.h>

namespace recreate {

QString writeZip(const QString &zipPath, const QString &rootName, const QList<GeneratedFile> &files)
{
  mz_zip_archive zip{};
  const QByteArray path = QFile::encodeName(zipPath);
  if(!mz_zip_writer_init_file(&zip, path.constData(), 0))
    return QStringLiteral("Cannot create %1").arg(zipPath);

  QString error;
  for(const auto &f: files)
  {
    const QByteArray name = (rootName + u'/' + f.path).toUtf8();
    // unix permissions in the high 16 bits of the external attributes (like the web form)
    const mz_uint32 mode = f.executable ? 0100755 : 0100644;
    if(!mz_zip_writer_add_mem_ex_v2(&zip, name.constData(), f.content.constData(), size_t(f.content.size()), nullptr, 0,
                                    MZ_DEFAULT_COMPRESSION, 0, 0, nullptr, nullptr, 0, nullptr, 0))
    {
      error = QStringLiteral("Cannot add %1 to the zip").arg(f.path);
      break;
    }
    // set the unix mode on the entry just added
    recreate_mz_zip_set_last_entry_unix_mode(&zip, mode);
  }

  if(error.isEmpty() && !mz_zip_writer_finalize_archive(&zip))
    error = QStringLiteral("Cannot finalize %1").arg(zipPath);
  mz_zip_writer_end(&zip);
  if(!error.isEmpty())
    QFile::remove(zipPath);
  return error;
}

QString writeFolder(const QString &parentDir, const QString &rootName, const QList<GeneratedFile> &files)
{
  QDir parent(parentDir);
  if(!parent.exists())
    return QStringLiteral("Folder %1 does not exist").arg(parentDir);
  if(parent.exists(rootName))
    return QStringLiteral("%1 already exists in %2").arg(rootName, parentDir);

  const QString root = parent.filePath(rootName);
  for(const auto &f: files)
  {
    const QString full = root + u'/' + f.path;
    if(!QDir().mkpath(QFileInfo(full).absolutePath()))
      return QStringLiteral("Cannot create folder for %1").arg(f.path);
    QFile out(full);
    if(!out.open(QIODevice::WriteOnly) || out.write(f.content) != f.content.size())
      return QStringLiteral("Cannot write %1").arg(full);
    out.close();
    if(f.executable)
      out.setPermissions(out.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther);
  }
  return {};
}

} // namespace recreate
