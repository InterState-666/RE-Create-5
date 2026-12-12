#include "BuildSheet.h"
#include "Generator.h"
#include "Jacks.h"
#include "OptionStrip.h"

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
  if(e.type == ElementType::option_strip)
    return stripArt(e).size;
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
  if(!e.channel.isEmpty())
    parts << QStringLiteral("%1 channel").arg(e.channel);
  const QString mb = motherboardPath(e);
  if(!mb.isEmpty())
    parts << mb;
  if(e.type == ElementType::option_strip)
  {
    QStringList options;
    for(int i = 0; i < optionCount(e); i++)
      options << QStringLiteral("%1 = %2").arg(i).arg(optionName(e, i));
    parts << QStringLiteral("options: ") + options.join(QStringLiteral(", "));
  }
  if(e.type == ElementType::label)
    parts << QStringLiteral("\"%1\"").arg(e.text.isEmpty() ? e.name : e.text);
  if(e.type == ElementType::readout)
    parts << QStringLiteral("shows /custom_properties/%1").arg(e.target);
  return parts.join(QStringLiteral(" · "));
}

QList<QPair<QString, QString>> deviceSetup(const REInfo &info)
{
  const DeviceOptions o = effectiveOptions(info);
  const bool player = info.type == DeviceType::note_player;
  auto yes = [](bool on) { return on ? QStringLiteral("Yes") : QStringLiteral("No"); };
  QList<QPair<QString, QString>> rows;
  auto row = [&rows](const char *name, const QString &value) { rows << qMakePair(QString::fromLatin1(name), value); };
  row("MIDI notes", player ? QStringLiteral("Received and passed on (every Note Player does)") : o.acceptsNotes ? QStringLiteral("Accepted") : QStringLiteral("Not accepted"));
  if(canCreateTrack(info.type))
    row("Sequencer track made with the device", yes(o.autoCreateTrack));
  if(o.acceptsNotes)
  {
    row("Note lane made with the track", yes(o.autoCreateNoteLane));
    row("Automation in note clips", yes(o.performanceAutomation));
    QStringList controllers;
    for(const auto &c: performanceControllers())
      if(o.controllers.contains(c.key))
        controllers << c.label;
    row("Performance controllers", controllers.isEmpty() ? QStringLiteral("None") : controllers.join(QStringLiteral(", ")));
  }
  row("Patches", o.supportsPatches ? QStringLiteral("Yes: patch display and browse buttons, Resources/Public/Default.repatch") : QStringLiteral("No"));
  if(isEffect(info.type))
    row("On / Off / Bypass switch", o.bypassSwitch ? QStringLiteral("On the front and folded front panels")
                                                    : QStringLiteral("Missing: every effect must have one in the top left corner of the front"));
  if(info.type == DeviceType::instrument)
    row("Still needed for release", QStringLiteral("A \"Note On\" indicator on the front and folded front panels"));
  if(player)
    row("Still needed for release", QStringLiteral("An on/off button on the front panel"));
  return rows;
}

QString jackDescription(const Generator::Jack &j)
{
  QStringList parts;
  parts << (isAudioJack(j.type) ? QStringLiteral("Audio") : QStringLiteral("CV")) + (isInputJack(j.type) ? QStringLiteral(" input") : QStringLiteral(" output"));
  if(!j.channel.isEmpty())
    parts << QStringLiteral("%1 of a stereo pair with %2").arg(j.channel, j.stereoWith);
  else if(isAudioJack(j.type))
    parts << QStringLiteral("mono");
  if(!j.pairedWith.isEmpty())
    parts << QStringLiteral("%1 with the same name: %2").arg(isInputJack(j.type) ? QStringLiteral("output") : QStringLiteral("input"), j.pairedWith);
  return parts.join(QStringLiteral(", "));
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

  md += QStringLiteral("## Device setup\n\n| Setting | Value |\n| --- | --- |\n");
  for(const auto &[name, value]: deviceSetup(info))
    md += QStringLiteral("| %1 | %2 |\n").arg(cell(name), cell(value));
  md += u'\n';

  {
    const auto jacks = generator ? generator->jacks() : Generator(info).jacks();
    md += QStringLiteral("## Jacks\n\n");
    if(jacks.isEmpty())
      md += QStringLiteral("_No audio or CV jacks._\n\n");
    else
    {
      md += QStringLiteral("| Name in Reason | Jack | Property | C++ |\n| --- | --- | --- | --- |\n");
      for(const auto &j: jacks)
        md += QStringLiteral("| %1%2 | %3 | `%4` | %5 |\n")
                .arg(cell(j.uiName), j.fromTemplate ? QStringLiteral(" (template)") : QString(), cell(jackDescription(j)), j.path(),
                     info.wired ? QStringLiteral("`%1.f%2`").arg(isAudioJack(j.type) ? QStringLiteral("mAudio") : QStringLiteral("mCV"), j.name)
                     : j.fromTemplate ? QString() : QStringLiteral("`f%1`").arg(j.name));
      md += u'\n';
    }
  }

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
    "- What the C++ is told about (notes, controls, jacks): `realtime_controller.lua`\n"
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
  // the template's jacks, and what each added jack belongs to
  for(const auto &j: Generator(info).jacks())
  {
    if(!j.fromTemplate)
      continue;
    const QStringList fields{toString(Panel::back), j.name, displayName(j.type), QString(), QString(), QString(), QString(), j.path(), jackDescription(j)};
    QStringList quoted;
    for(const auto &f: fields)
      quoted << csvField(f);
    csv += quoted.join(u',') + QStringLiteral("\r\n");
  }
  // with a byte order mark: spreadsheet apps then read it as UTF-8
  return QByteArray("\xEF\xBB\xBF") + csv.toUtf8();
}

} // namespace recreate
