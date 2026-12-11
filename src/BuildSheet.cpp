#include "BuildSheet.h"
#include "Generator.h"

#include <QImageReader>

namespace recreate {

namespace {

QString panelTitle(Panel p)
{
  QString name = toString(p);
  name.replace(u'_', u' ');
  name[0] = name[0].toUpper();
  return name + QStringLiteral(" panel");
}

// text in a Markdown table cell
QString cell(QString s)
{
  s.replace(u'\\', QStringLiteral("\\\\"));
  s.replace(u'|', QStringLiteral("\\|"));
  s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
  s = s.trimmed();
  s.replace(u'\n', QStringLiteral("<br>"));
  return s;
}

QString csvField(QString s)
{
  if(s.contains(u'"') || s.contains(u',') || s.contains(u'\n') || s.contains(u'\r'))
  {
    s.replace(u'"', QStringLiteral("\"\""));
    return u'"' + s + u'"';
  }
  return s;
}

} // namespace

QList<Panel> buildSheetPanels(const REInfo &info)
{
  QList<Panel> panels{Panel::front, Panel::back, Panel::folded_front, Panel::folded_back};
  QList<Panel> used;
  for(auto p: panels)
    for(const auto &e: info.elements)
      if(e.panel == p)
      {
        used << p;
        break;
      }
  return used;
}

QString motherboardPath(const Element &e)
{
  if(hasProperty(e.type))
    return QStringLiteral("/custom_properties/") + e.name;
  if(isSocket(e.type))
    return QStringLiteral("/%1s/%2").arg(toString(e.type), e.name);
  return {};
}

QString deviceMember(const Element &e)
{
  return hasProperty(e.type) || isSocket(e.type) ? QStringLiteral("f") + e.name : QString();
}

QSize elementFrameSize(const Element &e)
{
  if(isResizable(e.type) && e.width > 0 && e.height > 0)
    return {e.width, e.height};
  const QString path = e.imagePath();
  const QSize s = QImageReader(path).size();
  if(!s.isValid())
    return {};
  const int frames = qMax(1, numFramesFromFileName(path));
  return {s.width(), s.height() / frames};
}

QString elementSummary(const Element &e)
{
  QStringList parts{displayName(e.type)};
  const QSize s = elementFrameSize(e);
  if(e.type == ElementType::background)
    parts << QStringLiteral("whole panel");
  else if(s.isValid())
    parts << QStringLiteral("%1 x %2 at (%3, %4)").arg(s.width()).arg(s.height()).arg(e.x).arg(e.y);
  else
    parts << QStringLiteral("at (%1, %2)").arg(e.x).arg(e.y);
  const QString mb = motherboardPath(e);
  if(!mb.isEmpty())
    parts << mb;
  if(e.type == ElementType::label)
    parts << QStringLiteral("\"%1\"").arg(e.text.isEmpty() ? e.name : e.text);
  if(e.type == ElementType::readout)
    parts << QStringLiteral("shows /custom_properties/%1").arg(e.target);
  return parts.join(QStringLiteral(" · "));
}

QByteArray buildSheetMarkdown(const REInfo &info, const Generator *generator)
{
  QString md;
  md += QStringLiteral("# Build sheet: %1\n\n").arg(info.longName.isEmpty() ? QStringLiteral("(unnamed device)") : info.longName);
  md += QStringLiteral("| | |\n| --- | --- |\n");
  md += QStringLiteral("| Manufacturer | %1 |\n").arg(cell(info.manufacturer));
  md += QStringLiteral("| Device type | %1 |\n").arg(cell(displayName(info.type)));
  md += QStringLiteral("| Size | %1U |\n").arg(info.sizeInU);
  md += QStringLiteral("| Product identifier | `%1` |\n").arg(info.productId);
  md += QStringLiteral("| Version | %1 |\n\n").arg(info.version);

  md += QStringLiteral("## Overview\n\n%1\n\n")
          .arg(info.overview.trimmed().isEmpty() ? QStringLiteral("_No overview yet._") : info.overview.trimmed());

  const auto panels = buildSheetPanels(info);
  if(panels.isEmpty())
    md += QStringLiteral("_No elements on the panels yet._\n\n");
  for(auto p: panels)
  {
    md += QStringLiteral("## %1\n\n| Element | Instructions |\n| --- | --- |\n").arg(panelTitle(p));
    for(const auto &e: info.elements)
    {
      if(e.panel != p)
        continue;
      QStringList details{elementSummary(e)};
      const QString member = deviceMember(e);
      if(!member.isEmpty())
        details << QStringLiteral("C++ `%1`").arg(member);
      const QString key = generator ? generator->elementImageKey(e.name) : QString();
      if(!key.isEmpty())
        details << QStringLiteral("image `GUI2D/%1.png`").arg(key);
      md += QStringLiteral("| **%1**<br>%2 | %3 |\n")
              .arg(cell(e.name), cell(details.join(QStringLiteral(" · "))), e.notes.trimmed().isEmpty() ? QString() : cell(e.notes));
    }
    md += u'\n';
  }

  md += QStringLiteral(
    "## Where things are\n\n"
    "- Properties and sockets: `motherboard_def.lua` (`/custom_properties/…`, `/cv_inputs/…`, `/audio_outputs/…`)\n"
    "- Panel graphics: `GUI2D/device_2D.lua` (positions, images) and `GUI2D/hdgui_2D.lua` (widgets bound to properties)\n"
    "- Names shown in Reason: `Resources/English/texts.lua`\n"
    "- DSP and logic: `src/cpp/Device.h` / `Device.cpp` (a member per element, `TODO` where each value changes)\n"
    "- Build and test: `re.sh` (re-cmake)\n");
  return md.toUtf8();
}

QByteArray buildSheetCsv(const REInfo &info)
{
  QString csv = QStringLiteral("Panel,Element,Type,X,Y,Width,Height,Motherboard path,Instructions\r\n");
  for(auto p: buildSheetPanels(info))
    for(const auto &e: info.elements)
    {
      if(e.panel != p)
        continue;
      const QSize s = elementFrameSize(e);
      const QStringList fields{toString(p), e.name, displayName(e.type), QString::number(e.x), QString::number(e.y),
                               s.isValid() ? QString::number(s.width()) : QString(),
                               s.isValid() ? QString::number(s.height()) : QString(), motherboardPath(e), e.notes.trimmed()};
      QStringList quoted;
      for(const auto &f: fields)
        quoted << csvField(f);
      csv += quoted.join(u',');
      csv += QStringLiteral("\r\n");
    }
  // with a byte order mark: spreadsheet apps then read it as UTF-8
  return QByteArray("\xEF\xBB\xBF") + csv.toUtf8();
}

} // namespace recreate
