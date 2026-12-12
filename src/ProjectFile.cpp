#include "ProjectFile.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace recreate {

namespace {
constexpr int kFormatVersion = 1;

QJsonObject toJson(const REInfo &info)
{
  QJsonObject o{{QStringLiteral("long_name"), info.longName},
                     {QStringLiteral("manufacturer"), info.manufacturer},
                     {QStringLiteral("medium_name"), info.mediumName},
                     {QStringLiteral("short_name"), info.shortName},
                     {QStringLiteral("product_id"), info.productId},
                     {QStringLiteral("version_number"), info.version},
                     {QStringLiteral("device_type"), toString(info.type)},
                     {QStringLiteral("device_height_ru"), info.sizeInU}};
  if(info.wired)
  {
    const DeviceOptions d = effectiveOptions(info);
    o.insert(QStringLiteral("options"),
             QJsonObject{{QStringLiteral("accepts_notes"), d.acceptsNotes},
                         {QStringLiteral("auto_create_track"), d.autoCreateTrack},
                         {QStringLiteral("auto_create_note_lane"), d.autoCreateNoteLane},
                         {QStringLiteral("supports_performance_automation"), d.performanceAutomation},
                         {QStringLiteral("performance_controllers"), QJsonArray::fromStringList(d.controllers)},
                         {QStringLiteral("supports_patches"), d.supportsPatches},
                         {QStringLiteral("bypass_switch"), d.bypassSwitch}});
  }
  if(info.labelJacks)
    o.insert(QStringLiteral("label_jacks"), true);
  if(!info.templatePositions.isEmpty())
  {
    QJsonObject positions;
    for(auto it = info.templatePositions.begin(); it != info.templatePositions.end(); ++it)
      positions.insert(it.key(), QJsonArray{it.value().x(), it.value().y()});
    o.insert(QStringLiteral("template_positions"), positions);
  }
  return o;
}

bool writeFile(const QString &path, const QByteArray &content, bool executable)
{
  if(!QDir().mkpath(QFileInfo(path).absolutePath()))
    return false;
  QFile out(path);
  if(!out.open(QIODevice::WriteOnly) || out.write(content) != content.size())
    return false;
  out.close();
  if(executable)
    out.setPermissions(out.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther);
  return true;
}

// value of `key = "..."` or `key = 123` in info.lua
QString luaValue(const QString &text, const QString &key)
{
  const QRegularExpression re(QStringLiteral("^\\s*%1\\s*=\\s*(?:\"([^\"]*)\"|([0-9]+))").arg(key), QRegularExpression::MultilineOption);
  const auto m = re.match(text);
  if(!m.hasMatch())
    return {};
  return m.capturedLength(2) > 0 ? m.captured(2) : m.captured(1);
}
} // namespace

QString sha256(const QByteArray &content)
{
  return QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());
}

QByteArray projectFileContent(const REInfo &info, const Generator &generator, const QList<GeneratedFile> &files)
{
  QJsonArray elements;
  for(const auto &e: info.elements)
  {
    QJsonObject o{{QStringLiteral("type"), toString(e.type)},
                  {QStringLiteral("name"), e.name},
                  {QStringLiteral("panel"), toString(e.panel)},
                  {QStringLiteral("x"), e.x},
                  {QStringLiteral("y"), e.y}};
    if(e.width > 0 && e.height > 0)
    {
      o.insert(QStringLiteral("width"), e.width);
      o.insert(QStringLiteral("height"), e.height);
    }
    if(!e.image.isEmpty() && !hasGeneratedImage(e.type))
    {
      // the copy in the project (portable), and where it came from
      const QString key = generator.elementImageKey(e.name);
      if(!key.isEmpty())
        o.insert(QStringLiteral("image"), QStringLiteral("GUI2D/%1.png").arg(key));
      o.insert(QStringLiteral("source"), e.image);
    }
    if(!e.notes.isEmpty())
      o.insert(QStringLiteral("notes"), e.notes);
    for(const auto &[k, v]: {std::pair{"text", e.text}, std::pair{"color", e.color}, std::pair{"font", e.font},
                             std::pair{"target", e.target}})
      if(!v.isEmpty())
        o.insert(QLatin1String(k), v);
    if(e.textSize > 0)
      o.insert(QStringLiteral("text_size"), e.textSize);
    // property and widget settings, only when they differ from the defaults
    for(const auto &[k, v]: {std::pair{"ui_name", e.uiName}, std::pair{"ui_type", e.uiType}, std::pair{"unit", e.unit},
                             std::pair{"persistence", e.persistence}, std::pair{"tooltip_position", e.tooltipPosition},
                             std::pair{"tooltip_template", e.tooltipTemplate}, std::pair{"blend_mode", e.blendMode},
                             std::pair{"orientation", e.orientation}, std::pair{"frame_layout", e.frameLayout},
                             std::pair{"option_split", e.optionSplit}, std::pair{"jack_group", e.jackGroup},
                             std::pair{"channel", e.channel}})
      if(!v.isEmpty())
        o.insert(QLatin1String(k), v);
    if(e.defaultValue)
      o.insert(QStringLiteral("default"), *e.defaultValue);
    if(e.uiType == QStringLiteral("linear"))
    {
      o.insert(QStringLiteral("min"), e.minValue);
      o.insert(QStringLiteral("max"), e.maxValue);
    }
    for(const auto &[k, v]: {std::pair{"steps", e.steps}, std::pair{"decimals", e.decimals}, std::pair{"inset1", e.inset1},
                             std::pair{"inset2", e.inset2}, std::pair{"handle_size", e.handleSize}})
      if(v != 0)
        o.insert(QLatin1String(k), v);
    if(!e.stepNames.isEmpty())
      o.insert(QStringLiteral("step_names"), QJsonArray::fromStringList(e.stepNames));
    if(!e.showRemoteBox)
      o.insert(QStringLiteral("show_remote_box"), false);
    if(!e.showAutomationRect)
      o.insert(QStringLiteral("show_automation_rect"), false);
    if(e.inverted)
      o.insert(QStringLiteral("inverted"), true);
    if(e.noneFrame)
      o.insert(QStringLiteral("none_frame"), true);
    elements << o;
  }
  QJsonObject hashes;
  for(const auto &f: files)
    hashes.insert(f.path, sha256(f.content));
  QJsonObject root{{QStringLiteral("format_version"), kFormatVersion},
                   {QStringLiteral("generator"), QStringLiteral("RE Create (re-quickstart %1, RE SDK %2)")
                                                   .arg(QLatin1String(kQuickstartVersion), QLatin1String(kSdkVersion))},
                   {QStringLiteral("info"), toJson(info)},
                   {QStringLiteral("elements"), elements},
                   {QStringLiteral("files"), hashes}};
  if(!info.overview.isEmpty())
    root.insert(QStringLiteral("build_sheet"), QJsonObject{{QStringLiteral("overview"), info.overview}});
  return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

std::optional<OpenedProject> openProject(const QString &folder, QString *error)
{
  OpenedProject p;
  p.folder = folder;
  QDir dir(folder);

  QFile pf(dir.filePath(QString::fromLatin1(kProjectFileName)));
  if(pf.open(QIODevice::ReadOnly))
  {
    QJsonParseError perr;
    const auto root = QJsonDocument::fromJson(pf.readAll(), &perr).object();
    if(perr.error != QJsonParseError::NoError)
    {
      if(error)
        *error = QStringLiteral("%1 cannot be read: %2").arg(QString::fromLatin1(kProjectFileName), perr.errorString());
      return std::nullopt;
    }
    const auto info = root.value(QStringLiteral("info")).toObject();
    p.info.longName = info.value(QStringLiteral("long_name")).toString();
    p.info.manufacturer = info.value(QStringLiteral("manufacturer")).toString();
    p.info.mediumName = info.value(QStringLiteral("medium_name")).toString();
    p.info.shortName = info.value(QStringLiteral("short_name")).toString();
    p.info.productId = info.value(QStringLiteral("product_id")).toString();
    p.info.version = info.value(QStringLiteral("version_number")).toString(p.info.version);
    deviceTypeFromString(info.value(QStringLiteral("device_type")).toString(), p.info.type);
    p.info.sizeInU = info.value(QStringLiteral("device_height_ru")).toInt(1);
    p.info.labelJacks = info.value(QStringLiteral("label_jacks")).toBool(false);
    p.info.options = defaultOptions(p.info.type);
    if(info.contains(QStringLiteral("options")))
    {
      const auto d = info.value(QStringLiteral("options")).toObject();
      p.info.wired = true;
      DeviceOptions &to = p.info.options;
      to.acceptsNotes = d.value(QStringLiteral("accepts_notes")).toBool();
      to.autoCreateTrack = d.value(QStringLiteral("auto_create_track")).toBool();
      to.autoCreateNoteLane = d.value(QStringLiteral("auto_create_note_lane")).toBool();
      to.performanceAutomation = d.value(QStringLiteral("supports_performance_automation")).toBool();
      to.controllers.clear();
      for(const auto &c: d.value(QStringLiteral("performance_controllers")).toArray())
        to.controllers << c.toString();
      to.supportsPatches = d.value(QStringLiteral("supports_patches")).toBool();
      to.bypassSwitch = d.value(QStringLiteral("bypass_switch")).toBool();
    }
    else
    {
      // made by an older version: nothing new appears on its panels until it is asked for
      p.info.options.bypassSwitch = false;
      p.info.options.controllers.clear();
    }
    {
      const auto positions = info.value(QStringLiteral("template_positions")).toObject();
      for(auto it = positions.begin(); it != positions.end(); ++it)
      {
        const auto xy = it.value().toArray();
        if(xy.size() == 2)
          p.info.templatePositions.insert(it.key(), QPoint(xy[0].toInt(), xy[1].toInt()));
      }
    }

    p.info.overview = root.value(QStringLiteral("build_sheet")).toObject().value(QStringLiteral("overview")).toString();
    for(const auto &v: root.value(QStringLiteral("elements")).toArray())
    {
      const auto o = v.toObject();
      Element e;
      if(!elementTypeFromString(o.value(QStringLiteral("type")).toString(), e.type) ||
         !panelFromString(o.value(QStringLiteral("panel")).toString(), e.panel))
      {
        p.warnings << QStringLiteral("Skipped an element of unknown type or panel.");
        continue;
      }
      e.name = o.value(QStringLiteral("name")).toString();
      e.x = o.value(QStringLiteral("x")).toInt();
      e.y = o.value(QStringLiteral("y")).toInt();
      e.width = o.value(QStringLiteral("width")).toInt();
      e.height = o.value(QStringLiteral("height")).toInt();
      e.notes = o.value(QStringLiteral("notes")).toString();
      e.text = o.value(QStringLiteral("text")).toString();
      e.color = o.value(QStringLiteral("color")).toString();
      e.font = o.value(QStringLiteral("font")).toString();
      e.target = o.value(QStringLiteral("target")).toString();
      e.textSize = o.value(QStringLiteral("text_size")).toInt();
      e.uiName = o.value(QStringLiteral("ui_name")).toString();
      e.uiType = o.value(QStringLiteral("ui_type")).toString();
      e.unit = o.value(QStringLiteral("unit")).toString();
      e.persistence = o.value(QStringLiteral("persistence")).toString();
      e.tooltipPosition = o.value(QStringLiteral("tooltip_position")).toString();
      e.tooltipTemplate = o.value(QStringLiteral("tooltip_template")).toString();
      e.blendMode = o.value(QStringLiteral("blend_mode")).toString();
      e.orientation = o.value(QStringLiteral("orientation")).toString();
      if(o.contains(QStringLiteral("default")))
        e.defaultValue = o.value(QStringLiteral("default")).toDouble();
      e.minValue = o.value(QStringLiteral("min")).toDouble(0);
      e.maxValue = o.value(QStringLiteral("max")).toDouble(100);
      e.steps = o.value(QStringLiteral("steps")).toInt();
      e.decimals = o.value(QStringLiteral("decimals")).toInt();
      e.inset1 = o.value(QStringLiteral("inset1")).toInt();
      e.inset2 = o.value(QStringLiteral("inset2")).toInt();
      e.handleSize = o.value(QStringLiteral("handle_size")).toInt();
      for(const auto &n: o.value(QStringLiteral("step_names")).toArray())
        e.stepNames << n.toString();
      e.showRemoteBox = o.value(QStringLiteral("show_remote_box")).toBool(true);
      e.showAutomationRect = o.value(QStringLiteral("show_automation_rect")).toBool(true);
      e.inverted = o.value(QStringLiteral("inverted")).toBool(false);
      e.noneFrame = o.value(QStringLiteral("none_frame")).toBool(false);
      e.frameLayout = o.value(QStringLiteral("frame_layout")).toString();
      e.optionSplit = o.value(QStringLiteral("option_split")).toString();
      e.jackGroup = o.value(QStringLiteral("jack_group")).toString();
      e.channel = o.value(QStringLiteral("channel")).toString();
      if(hasGeneratedImage(e.type))
      {
        // made again from the text / size
        p.info.elements << e;
        continue;
      }
      // the copy in the project first, then the original
      const QString copy = o.value(QStringLiteral("image")).toString();
      const QString source = o.value(QStringLiteral("source")).toString();
      // a resized element is resized again from its original (better quality), when it is still there
      if(e.width > 0 && !source.isEmpty() && (source.startsWith(u':') || QFile::exists(source)))
        e.image = source;
      else if(!copy.isEmpty() && QFile::exists(dir.filePath(copy)))
        e.image = QDir::cleanPath(dir.filePath(copy));
      else if(!source.isEmpty())
      {
        e.image = source;
        if(!source.startsWith(u':') && !QFile::exists(source))
          p.warnings << QStringLiteral("%1: image %2 not found.").arg(e.name, source);
      }
      p.info.elements << e;
    }
    const auto files = root.value(QStringLiteral("files")).toObject();
    for(auto it = files.begin(); it != files.end(); ++it)
      p.hashes.insert(it.key(), it.value().toString());
    p.hasProjectFile = true;
    return p;
  }

  // no RECreate.json: read info.lua
  QFile f(dir.filePath(QStringLiteral("info.lua")));
  if(!f.open(QIODevice::ReadOnly))
  {
    if(error)
      *error = QStringLiteral("%1 is not a Rack Extension project (no info.lua).").arg(folder);
    return std::nullopt;
  }
  const QString text = QString::fromUtf8(f.readAll());
  p.info.longName = luaValue(text, QStringLiteral("long_name"));
  p.info.mediumName = luaValue(text, QStringLiteral("medium_name"));
  p.info.shortName = luaValue(text, QStringLiteral("short_name"));
  p.info.productId = luaValue(text, QStringLiteral("product_id"));
  p.info.manufacturer = luaValue(text, QStringLiteral("manufacturer"));
  const QString version = luaValue(text, QStringLiteral("version_number"));
  if(!version.isEmpty())
    p.info.version = version;
  if(!deviceTypeFromString(luaValue(text, QStringLiteral("device_type")), p.info.type))
    p.warnings << QStringLiteral("Unknown device type in info.lua; using Studio FX.");
  {
    auto flag = [&text](const char *key) {
      static const QString pattern = QStringLiteral("^\\s*%1\\s*=\\s*true\\b");
      return QRegularExpression(pattern.arg(QLatin1String(key)), QRegularExpression::MultilineOption).match(text).hasMatch();
    };
    p.info.options.acceptsNotes = flag("accepts_notes");
    p.info.options.autoCreateTrack = flag("auto_create_track");
    p.info.options.autoCreateNoteLane = flag("auto_create_note_lane");
    p.info.options.performanceAutomation = flag("supports_performance_automation");
  }
  const int ru = luaValue(text, QStringLiteral("device_height_ru")).toInt();
  if(ru > 0)
    p.info.sizeInU = ru;
  p.warnings << QStringLiteral("This project was not made by RE Create (or by an older version): only the files that are "
                               "still exactly as generated will be updated, the others get a %1 copy.")
                  .arg(QString::fromLatin1(kNewSuffix));
  return p;
}

UpdateResult updateFolder(const QString &folder, const QList<GeneratedFile> &files, const QMap<QString, QString> &previous,
                          const QByteArray &projectFile)
{
  UpdateResult r;
  QDir dir(folder);
  if(!dir.exists() && !QDir().mkpath(folder))
  {
    r.error = QStringLiteral("Cannot create folder %1").arg(folder);
    return r;
  }

  QStringList generated;
  for(const auto &f: files)
  {
    generated << f.path;
    const QString full = dir.filePath(f.path);
    QFile current(full);
    if(!current.exists())
    {
      if(!writeFile(full, f.content, f.executable))
        return r.error = QStringLiteral("Cannot write %1").arg(full), r;
      r.written << f.path;
      continue;
    }
    if(!current.open(QIODevice::ReadOnly))
      return r.error = QStringLiteral("Cannot read %1").arg(full), r;
    const QByteArray existing = current.readAll();
    current.close();
    if(existing == f.content)
    {
      r.unchanged << f.path;
      QFile::remove(full + QString::fromLatin1(kNewSuffix));  // an older proposal is obsolete
      continue;
    }
    if(previous.value(f.path) == sha256(existing))
    {
      // as generated last time: safe to replace
      if(!writeFile(full, f.content, f.executable))
        return r.error = QStringLiteral("Cannot write %1").arg(full), r;
      QFile::remove(full + QString::fromLatin1(kNewSuffix));
      r.written << f.path;
    }
    else
    {
      // edited by hand: keep it, propose the new version next to it
      if(!writeFile(full + QString::fromLatin1(kNewSuffix), f.content, false))
        return r.error = QStringLiteral("Cannot write %1%2").arg(full, QString::fromLatin1(kNewSuffix)), r;
      r.kept << f.path;
    }
  }

  for(auto it = previous.begin(); it != previous.end(); ++it)
    if(!generated.contains(it.key()) && QFile::exists(dir.filePath(it.key())))
      r.obsolete << it.key();

  // record what was generated; a kept file stays "edited" (its hash is the one of the new version, not of the file)
  if(!writeFile(dir.filePath(QString::fromLatin1(kProjectFileName)), projectFile, false))
    r.error = QStringLiteral("Cannot write %1").arg(QString::fromLatin1(kProjectFileName));
  return r;
}

} // namespace recreate
