#include "Generator.h"
#include "Jacks.h"
#include "OptionStrip.h"

#include <MediaLibrary.h>

#include <QBuffer>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFont>
#include <QFileInfo>
#include <QFontMetrics>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <algorithm>

namespace recreate {

namespace {
// constants from the RE SDK (hi-res pixels)
constexpr int kEmptyMargin = 25;
constexpr int kWidth = 3770;
constexpr int kHeight1U = 345;
constexpr int kBackRail = 155;
constexpr int kNotePlayerBackRail = 295;
constexpr int kNotePlayerFrontRail = 90;
constexpr int kFoldedHeight = 150;
constexpr int kMargin = 10;
constexpr int kBypassWidth = 220;  // the On / Off / Bypass switch, its text and the space after them

const QString kTape = QStringLiteral("Tape_Horizontal_1frames");
const QString kPlaceholder = QStringLiteral("Placeholder");
const QString kSocket = QStringLiteral("Cable_Attachment_Audio_01_1frames");
const QString kPairSpacing = QStringLiteral("            "); // 12 trailing spaces, as in the original
} // namespace

Generator::Generator(REInfo info, QString templateRoot) : fInfo(std::move(info)), fRoot(std::move(templateRoot))
{
  build();
}

QList<Panel> Generator::availablePanels() const
{
  if(fInfo.type == DeviceType::note_player)
    return {Panel::front, Panel::back};
  return {Panel::front, Panel::back, Panel::folded_front, Panel::folded_back};
}

int Generator::width() const { return kWidth; }

int Generator::height(Panel p) const
{
  return (p == Panel::front || p == Panel::back) ? kHeight1U * fInfo.sizeInU : kFoldedHeight;
}

int Generator::railSize(Panel p) const
{
  bool np = fInfo.type == DeviceType::note_player;
  switch(p)
  {
    case Panel::front: return np ? kNotePlayerFrontRail : 0;
    case Panel::back: return np ? kNotePlayerBackRail : kBackRail;
    case Panel::folded_back: return kBackRail;
    case Panel::folded_front: return 0;
  }
  return 0;
}

QString Generator::rootName() const { return fInfo.productId + QStringLiteral("-plugin"); }

QString Generator::imagePath(const QString &key) const
{
  return fImageSources.value(key, fRoot + QStringLiteral("/images/BuiltIn/") + key + QStringLiteral(".png"));
}

QImage Generator::loadImage(const QString &key) const
{
  if(fResized.contains(key) || fDrawn.contains(key))
    return QImage::fromData(imageBytes(key), "PNG");
  return QImage(imagePath(key));
}

QByteArray Generator::imageBytes(const QString &key) const
{
  if(fDrawn.contains(key))
    return fDrawn.value(key);
  if(fResized.contains(key))
  {
    // resized copy, made once
    auto it = fResizedPng.find(key);
    if(it == fResizedPng.end())
    {
      const QString path = imagePath(key);
      const QSize size = fResized.value(key);
      const QImage strip = resizeFilmstrip(QImage(path), numFramesFromFileName(path), size.width(), size.height());
      QByteArray png;
      QBuffer buf(&png);
      buf.open(QIODevice::WriteOnly);
      strip.save(&buf, "PNG");
      it = fResizedPng.insert(key, png);
    }
    return *it;
  }
  QFile f(imagePath(key));
  if(!f.open(QIODevice::ReadOnly))
    return {};
  return f.readAll();
}

// "MainInLeft" -> "Main In Left": the name Reason shows for a template jack
QString Generator::jackUiName(const QString &node)
{
  QString out;
  for(int i = 0; i < node.size(); i++)
  {
    if(i > 0 && node[i].isUpper())
      out += u' ';
    out += node[i];
  }
  return out;
}

void Generator::build()
{
  fOptions = effectiveOptions(fInfo);

  // device name (tape) on every panel
  {
    Property tape;
    for(auto p: availablePanels())
    {
      const QString ps = toString(p);
      // an effect's On / Off / Bypass switch is in the top left corner
      const int bypass = fOptions.bypassSwitch && (p == Panel::front || p == Panel::folded_front) ? kBypassWidth : 0;
      tape.widgets << Widget{p, QStringLiteral("DeviceName"), kTape, kEmptyMargin + railSize(p) + kMargin + bypass,
                             kEmptyMargin + kMargin,
                             QStringLiteral("-- device name / tape\n%1_widgets[#%1_widgets + 1] = jbox.device_name {\n"
                                            "  graphics = {\n    node = \"DeviceName\",\n  }\n}").arg(ps)};
    }
    tape.images << kTape;
    fProps << tape;
  }

  if(fInfo.wired)
    buildOptions();

  // placeholder on the back panel
  {
    QImage img = loadImage(kPlaceholder);
    Property ph;
    ph.widgets << Widget{Panel::back, kPlaceholder, kPlaceholder, kWidth - img.width() - kEmptyMargin,
                         height(Panel::back) - img.height() - kEmptyMargin,
                         QStringLiteral("-- placeholder\nback_widgets[#back_widgets + 1] = jbox.placeholder {\n"
                                        "  graphics = {\n    node = \"Placeholder\",\n  }\n}")};
    ph.images << kPlaceholder;
    fProps << ph;
  }

  const QImage socket = loadImage(kSocket);
  const int sw = socket.width();
  const int sh = socket.height();
  const int cx = kWidth / 2;
  const int cy = height(Panel::back) / 2;

  struct Socket { QString name; QString type; int x; int y; QString path() const { return QStringLiteral("/audio_%1s/%2").arg(type, name); } };

  auto pathPair = [](const Socket &l, const Socket &r) { return std::make_pair(l.path(), r.path()); };

  auto addPair = [&](const Socket &l, const Socket &r) {
    Property prop;
    prop.pair = true;
    auto mb = [](const Socket &s) {
      return QStringLiteral("audio_%1s[\"%2\"] = jbox.audio_%1 {\n  ui_name = jbox.ui_text(\"%2 ui_name\")\n}").arg(s.type, s.name);
    };
    prop.motherboard =
      QStringLiteral("--------------------------------------------------------------------------\n"
                     "-- stereo pair %1 / %2%3\n"
                     "--------------------------------------------------------------------------\n%4\n%5")
        .arg(l.name, r.name, kPairSpacing, mb(l), mb(r));
    for(const auto &s: {l, r})
    {
      prop.widgets << Widget{Panel::back, s.name, kSocket, s.x, s.y,
                             QStringLiteral("--- %1 | audio %2 socket\nback_widgets[#back_widgets + 1] = jbox.audio_%2_socket {\n"
                                            "  graphics = {\n    node = \"%1\",\n  },\n  socket = \"%3\"\n}")
                               .arg(s.name, s.type, s.path())};
      prop.rtInputs << s.path() + QStringLiteral("/connected");
      prop.texts << qMakePair(s.name + QStringLiteral(" ui_name"),
                              fInfo.labelJacks ? jackUiName(s.name) : QStringLiteral("TBD [%1 ui_name]").arg(s.name));
      prop.images << kSocket;
      const bool left = s.name == l.name;
      fJacks << Jack{s.name, fInfo.labelJacks ? jackUiName(s.name) : prop.texts.last().second,
                     s.type == QStringLiteral("input") ? ElementType::audio_input : ElementType::audio_output,
                     left ? QStringLiteral("left") : QStringLiteral("right"), left ? r.name : l.name, QString(), true};
    }
    fProps << prop;
    fRouting << QStringLiteral("jbox.add_stereo_audio_routing_pair {\n  left = \"%1\",\n  right = \"%2\",\n}").arg(l.path(), r.path());

    // labels: L and R over the jacks, the pair's name on their left
    if(fInfo.labelJacks)
    {
      Property labels;
      auto add = [&](const QString &node, const QString &text, int size, bool bold, auto place) {
        Element e;
        e.type = ElementType::label;
        e.name = node;
        e.text = text;
        e.textSize = size;
        e.font = bold ? QStringLiteral("bold") : QString();
        const QString path = e.imagePath();
        const QSize ls = QImageReader(path).size();
        const QPoint at = place(ls);
        fImageSources.insert(node, path);
        labels.widgets << Widget{Panel::back, node, node, at.x(), at.y(), QString(), 1};
        labels.images << node;
      };
      const bool input = l.type == QStringLiteral("input");
      // L / R once, over the top row (the columns are the same for inputs and outputs; under the bottom row is the
      // device name)
      if(input || fInfo.type == DeviceType::instrument)
        for(const auto &[s, text]: {std::pair{l, QStringLiteral("L")}, std::pair{r, QStringLiteral("R")}})
          add(s.name + QStringLiteral("Label"), text, 40, true, [&, s = s](QSize ls) {
            return QPoint(s.x + (sw - ls.width()) / 2, s.y - ls.height() - 5);
          });
      const QString group = l.name.startsWith(QStringLiteral("Main")) ? (input ? QStringLiteral("AUDIO IN") : QStringLiteral("AUDIO OUT"))
                                                                        : jackUiName(l.name).toUpper();
      add(l.name.left(l.name.size() - 4) + QStringLiteral("Label"), group, 40, true, [&](QSize ls) {
        return QPoint(l.x - ls.width() - 20, l.y + (sh - ls.height()) / 2);
      });
      fProps << labels;
    }
  };

  auto target = [](const std::pair<QString, QString> &p) {
    return QStringLiteral("jbox.add_stereo_audio_routing_target {\n  signal_type = \"normal\",\n  left = \"%1\",\n"
                          "  right = \"%2\",\n  auto_route_enable = true\n}").arg(p.first, p.second);
  };

  const QString in = QStringLiteral("input"), out = QStringLiteral("output");

  switch(fInfo.type)
  {
    case DeviceType::studio_fx:
    case DeviceType::creative_fx:
    {
      Socket il{QStringLiteral("MainInLeft"), in, cx - kMargin - sw, cy - kMargin - sh};
      Socket ir{QStringLiteral("MainInRight"), in, cx + kMargin, cy - kMargin - sh};
      Socket ol{QStringLiteral("MainOutLeft"), out, cx - kMargin - sw, cy + kMargin};
      Socket orr{QStringLiteral("MainOutRight"), out, cx + kMargin, cy + kMargin};
      addPair(il, ir);
      addPair(ol, orr);
      for(int i = 0; i < 4; i++)
        fJacks[i].pairedWith = fJacks[(i + 2) % 4].name;
      fRouting << QStringLiteral("jbox.add_stereo_effect_routing_hint {\n  type = \"true_stereo\",\n  left_input = \"%1\",\n"
                                 "  right_input = \"%2\",\n  left_output = \"%3\",\n  right_output = \"%4\"\n}")
                    .arg(il.path(), ir.path(), ol.path(), orr.path());
      fRouting << target(pathPair(ol, orr));
      fRouting << target(pathPair(il, ir));
      fRouting << QStringLiteral("jbox.set_effect_auto_bypass_routing {\n  {\n    \"%1\",\n    \"%2\"\n  },\n"
                                 "  {\n    \"%3\",\n    \"%4\"\n  }\n}")
                    .arg(il.path(), ol.path(), ir.path(), orr.path());
      break;
    }
    case DeviceType::instrument:
    {
      Socket ol{QStringLiteral("MainOutLeft"), out, cx - kMargin - sw, cy + kMargin - sh / 2};
      Socket orr{QStringLiteral("MainOutRight"), out, cx + kMargin, cy + kMargin - sh / 2};
      addPair(ol, orr);
      fRouting << QStringLiteral("jbox.add_stereo_instrument_routing_hint {\n  left_output = \"%1\",\n  right_output = \"%2\"\n}")
                    .arg(ol.path(), orr.path());
      fRouting << target(pathPair(ol, orr));
      break;
    }
    case DeviceType::helper:
    case DeviceType::note_player:
      break;
  }

  // template widgets moved by the user
  for(auto &prop: fProps)
    for(auto &w: prop.widgets)
    {
      if(!fReserved.contains(w.node))
        fReserved << w.node;
      const QString id = templateId(w.panel, w.node);
      fTemplateHome.insert(id, QPoint(w.x, w.y));
      if(fInfo.templatePositions.contains(id))
      {
        const QPoint p = fInfo.templatePositions.value(id);
        const QImage img = loadImage(w.image);
        const QSize s(img.width(), img.height() / qMax(1, w.frames));
        if(p.x() < 0 || p.y() < 0 || p.x() + s.width() > width() || p.y() + s.height() > height(w.panel))
          fElementErrors << QStringLiteral("%1: does not fit on the %2 panel at %3, %4.")
                              .arg(w.node, toString(w.panel)).arg(p.x()).arg(p.y());
        else
        {
          w.x = p.x();
          w.y = p.y();
        }
      }
    }

  buildElements();
  if(fInfo.wired)
    buildWiredDevice();
}

// Notes, performance controllers, the effect's On / Off / Bypass state and patches: everything the device options declare
void Generator::buildOptions()
{
  auto notify = [this](const QString &path) {
    Property p;
    p.rtInputs << path;
    fProps << p;
  };
  fReserved << QStringLiteral("SampleRate") << QStringLiteral("NoteStates") << QStringLiteral("OnOffBypass")
            << QStringLiteral("PlayerBypassed") << QStringLiteral("builtin_onoffbypass");
  if(receivesNotes(fInfo))
    notify(QStringLiteral("/note_states/*"));
  if(fInfo.type == DeviceType::note_player)
    notify(QStringLiteral("/environment/player_bypassed"));

  for(const auto &c: performanceControllers())
  {
    if(!fOptions.controllers.contains(c.key))
      continue;
    Property p;
    p.motherboard = QStringLiteral("-- %1 (performance controller)\ndocumentOwnerProperties[\"%2\"] = jbox.%3 { }").arg(c.label, c.property, c.constructor);
    p.rtInputs << QStringLiteral("/custom_properties/") + c.property;
    fProps << p;
    fReserved << c.property;
    fDeviceMembers << QStringLiteral("  TJBox_PropertyRef f%1{}; // /custom_properties/%1 (%2)").arg(c.property, c.label);
    fDeviceInit << QStringLiteral("  f%1 = JBox_MakePropertyRef(customProperties, \"%1\");").arg(c.property);
    fParams << QStringLiteral("    TJBox_Float64 f%1{}; // 0 to 1%2").arg(c.property, c.key == QStringLiteral("pitch_bend") ? QStringLiteral(" (0.5: center)") : QString());
    if(c.key == QStringLiteral("pitch_bend"))
      fParams.last().replace(QStringLiteral("{};"), QStringLiteral("{0.5};"));
    fDeviceRender << QStringLiteral("    if(JBox_IsReferencingSameProperty(diff.fPropertyRef, f%1))\n"
                                    "      mParams.f%1 = JBox_GetNumber(diff.fCurrentValue);").arg(c.property);
  }

  auto image = [this](const char *key) {
    const QString k = QString::fromLatin1(key);
    fImageSources.insert(k, QStringLiteral(":/wired/images/%1.png").arg(k));
    return k;
  };

  if(isEffect(fInfo.type))
  {
    // Reason makes the property itself: the device is told about its changes, and shows it on the front panels
    Property p;
    p.rtInputs << QStringLiteral("/custom_properties/builtin_onoffbypass");
    if(fOptions.bypassSwitch)
    {
      const QString fader = image("Fader_Bypass_3frames"), text = image("OnOffBypassText_dark_1frames");
      p.images << fader << text;
      const int x = kEmptyMargin + kMargin;
      for(auto panel: {Panel::front, Panel::folded_front})
      {
        const int y = panel == Panel::front ? kEmptyMargin + kMargin : (kFoldedHeight - 120) / 2;
        p.widgets << Widget{panel, QStringLiteral("OnOffBypass"), fader, x, y,
                            QStringLiteral("-- On / Off / Bypass (every effect must have it, in the top left corner)\n"
                                           "%1_widgets[#%1_widgets + 1] = jbox.sequence_fader {\n"
                                           "  graphics = {\n    node = \"OnOffBypass\",\n  },\n"
                                           "  value = \"/custom_properties/builtin_onoffbypass\",\n  handle_size = 0\n}").arg(toString(panel)),
                            3, 1};
        p.widgets << Widget{panel, QStringLiteral("OnOffBypassText"), text, x + 65 + 5, y + 2, QString(), 1};
      }
    }
    fProps << p;
  }

  if(fOptions.supportsPatches)
  {
    Property p;
    const QString frame = image("PatchNameFrame"), name = image("PatchNameSurface"), browse = image("PatchBrowseGroup");
    p.images << frame << name << browse;
    const int x = railSize(Panel::front) + kEmptyMargin + kMargin + (fOptions.bypassSwitch ? kBypassWidth : 0) + 400 + 40;
    const int y = kEmptyMargin;
    p.widgets << Widget{Panel::front, QStringLiteral("PatchNameFrame"), frame, x, y, QString(), 1};
    p.widgets << Widget{Panel::front, QStringLiteral("PatchName"), name, x + 27, y + 29,
                        QStringLiteral("-- patch display (devices with patches must have it, next to the browse buttons)\n"
                                       "front_widgets[#front_widgets + 1] = jbox.patch_name {\n"
                                       "  graphics = {\n    node = \"PatchName\",\n  },\n  center = true,\n"
                                       "  fg_color = { 38, 152, 162 },\n  loader_alt_color = { 0, 0, 0 },\n"
                                       "  text_style = \"LCD font\"\n}")};
    p.widgets << Widget{Panel::front, QStringLiteral("PatchBrowseGroup"), browse, x + 885, y + 20,
                        QStringLiteral("-- patch browse buttons\nfront_widgets[#front_widgets + 1] = jbox.patch_browse_group {\n"
                                       "  graphics = {\n    node = \"PatchBrowseGroup\",\n  }%1\n}")
                          .arg(isEffect(fInfo.type) ? QStringLiteral(",\n  fx_patch = true") : QString())};
    fProps << p;
  }
}

// The patch a new device starts with: every value that is saved in patches, at its default
QByteArray Generator::defaultPatch() const
{
  QString xml = QStringLiteral("<?xml version=\"1.0\"?>\n<JukeboxPatch version=\"2.0\"  deviceProductID=\"%1\"  deviceVersion=\"%2\" >\n"
                               "    <DeviceNameInEnglish>\n        %3\n    </DeviceNameInEnglish>\n    <Properties>\n"
                               "        <Object name=\"custom_properties\" >\n")
                  .arg(fInfo.productId, fInfo.version, fInfo.longName.toHtmlEscaped());
  for(const auto &v: fPatchValues)
    xml += QStringLiteral("            <Value property=\"%1\"  type=\"%2\" >\n                %3\n            </Value>\n").arg(v.property, v.type, v.value);
  xml += QStringLiteral("        </Object>\n    </Properties>\n</JukeboxPatch>\n");
  return xml.toUtf8();
}

// Device.h / Device.cpp with every property, note and jack: the inputs are read, process() is for the DSP, the outputs
// are written
void Generator::buildWiredDevice()
{
  const bool notes = receivesNotes(fInfo), player = fInfo.type == DeviceType::note_player, effect = isEffect(fInfo.type);
  QStringList state;

  // properties (added by buildOptions and buildElements)
  if(effect)
  {
    fDeviceMembers.prepend(QStringLiteral("  TJBox_PropertyRef fOnOffBypass{}; // /custom_properties/builtin_onoffbypass"));
    fDeviceInit.prepend(QStringLiteral("  fOnOffBypass = JBox_MakePropertyRef(customProperties, \"builtin_onoffbypass\");"));
    fParams.prepend(QStringLiteral("    int fOnOffBypass{kJBox_EnabledOn}; // TJBox_OnOffBypassStates"));
    fDeviceRender.prepend(QStringLiteral("    if(JBox_IsReferencingSameProperty(diff.fPropertyRef, fOnOffBypass))\n"
                                         "      mParams.fOnOffBypass = static_cast<int>(JBox_GetNumber(diff.fCurrentValue));"));
  }
  if(!fDeviceInit.isEmpty())
    fDeviceInit.prepend(QStringLiteral("  auto customProperties = JBox_GetMotherboardObjectRef(\"/custom_properties\");"));
  if(player)
  {
    fDeviceMembers.prepend(QStringLiteral("  TJBox_PropertyRef fPlayerBypassed{}; // /environment/player_bypassed"));
    fDeviceInit.prepend(QStringLiteral("  fPlayerBypassed = JBox_MakePropertyRef(JBox_GetMotherboardObjectRef(\"/environment\"), \"player_bypassed\");"));
    fParams.prepend(QStringLiteral("    bool fPlayerBypassed{};"));
    fDeviceRender.prepend(QStringLiteral("    if(JBox_IsReferencingSameProperty(diff.fPropertyRef, fPlayerBypassed))\n"
                                         "      mParams.fPlayerBypassed = JBox_GetBoolean(diff.fCurrentValue);"));
  }
  if(notes)
  {
    fDeviceMembers.prepend(QStringLiteral("  TJBox_ObjectRef fNoteStates{}; // /note_states"));
    fDeviceInit.prepend(QStringLiteral("  fNoteStates = JBox_GetMotherboardObjectRef(\"/note_states\");"));
    if(player)
    {
      fDeviceRender.prepend(QStringLiteral("    if(diff.fObjectRef == fNoteStates)\n    {\n      onNoteEvent(JBox_AsNoteEvent(&diff));\n      continue;\n    }"));
      fDeviceMethods = QStringLiteral("  //! A note on (fVelocity > 0) or a note off, at frame fAtFrameIndex of the batch\n"
                                      "  void onNoteEvent(TJBox_NoteEvent const &iEvent);\n");
      fDeviceDefinitions = QStringLiteral(
        "\n//------------------------------------------------------------------------\n// Device::onNoteEvent\n"
        "//------------------------------------------------------------------------\n"
        "void Device::onNoteEvent(TJBox_NoteEvent const &iEvent)\n{\n"
        "  // TODO: make your own notes. Until then each note goes on to the next device unchanged.\n"
        "  if(!mParams.fPlayerBypassed)\n    JBox_OutputNoteEvent(iEvent);\n}\n");
    }
    else
    {
      fDeviceRender.prepend(QStringLiteral("    if(diff.fObjectRef == fNoteStates)\n    {\n      auto const note = JBox_AsNoteEvent(&diff);\n"
                                           "      if(note.fVelocity > 0)\n        onNoteOn(note);\n      else\n        onNoteOff(note);\n"
                                           "      continue;\n    }"));
      fDeviceMethods = QStringLiteral("  //! Notes: fNoteNumber 0-127, fVelocity 1-127, at frame fAtFrameIndex of the batch\n"
                                      "  void onNoteOn(TJBox_NoteEvent const &iNote);\n  void onNoteOff(TJBox_NoteEvent const &iNote);\n");
      for(const auto &[fn, what]: {std::pair{"onNoteOn", "start the note"}, std::pair{"onNoteOff", "end the note (also sent for every note when the device is made)"}})
        fDeviceDefinitions += QStringLiteral(
          "\n//------------------------------------------------------------------------\n// Device::%1\n"
          "//------------------------------------------------------------------------\n"
          "void Device::%1(TJBox_NoteEvent const &iNote)\n{\n  (void) iNote; // TODO: %2\n}\n").arg(QLatin1String(fn), QLatin1String(what));
    }
  }

  // jacks
  QStringList audio, cv, read, write, clear;
  for(const auto &j: fJacks)
  {
    const QString m = u'f' + j.name;
    fDeviceMembers << QStringLiteral("  TJBox_ObjectRef %1{}; // %2 (%3)").arg(m, j.path(), j.uiName);
    fDeviceInit << QStringLiteral("  %1 = JBox_GetMotherboardObjectRef(\"%2\");").arg(m, j.path());
    if(isAudioJack(j.type))
      audio << QStringLiteral("    alignas(16) TJBox_AudioSample %1[kBatchSize]{};").arg(m);
    else
      cv << QStringLiteral("    TJBox_Float64 %1{};").arg(m);
    switch(j.type)
    {
      case ElementType::audio_input: read << QStringLiteral("  readAudio(%1, mAudio.%1);").arg(m); break;
      case ElementType::cv_input: read << QStringLiteral("  mCV.%1 = readCV(%1);").arg(m); break;
      case ElementType::audio_output:
        write << QStringLiteral("  writeAudio(%1, mAudio.%1);").arg(m);
        clear << QStringLiteral("    mAudio.%1[i] = 0;").arg(m);
        break;
      default: write << QStringLiteral("  writeCV(%1, mCV.%1);").arg(m); break;
    }
  }
  if(!fParams.isEmpty())
    state << QStringLiteral("  //! The value of each property\n  struct Params\n  {\n%1\n  } mParams;").arg(fParams.join(u'\n'));
  if(!audio.isEmpty())
    state << QStringLiteral("  //! The samples of each audio jack (one batch)\n  struct Audio\n  {\n%1\n  } mAudio;").arg(audio.join(u'\n'));
  if(!cv.isEmpty())
    state << QStringLiteral("  //! The value of each CV jack\n  struct CV\n  {\n%1\n  } mCV;").arg(cv.join(u'\n'));
  if(!state.isEmpty())
    fDeviceState = u'\n' + state.join(QStringLiteral("\n\n")) + u'\n';

  const QString diffs = fDeviceRender.join(QStringLiteral("\n\n"));
  fDeviceRender = QStringList{diffs.isEmpty() ? QStringLiteral("  // nothing in rt_input_setup needs an action")
                                              : QStringLiteral("  for(TJBox_UInt32 i = 0; i < iDiffCount; i++)\n  {\n    auto const &diff = iPropertyDiffs[i];\n\n") +
                                                  diffs + QStringLiteral("\n  }")};
  fDeviceRead = read.isEmpty() ? QStringLiteral("  // no input jacks") : read.join(u'\n');
  fDeviceWrite = write.isEmpty() ? QStringLiteral("  // no output jacks") : write.join(u'\n');

  QStringList process;
  if(!clear.isEmpty())
    process << QStringLiteral("  // silent, unless something is written below\n  for(int i = 0; i < kBatchSize; i++)\n  {\n%1\n  }").arg(clear.join(u'\n'));
  if(effect)
    process << QStringLiteral("  if(mParams.fOnOffBypass == kJBox_EnabledOff)\n    return;\n\n"
                              "  // the audio goes through unchanged: this is what Bypass does\n"
                              "  for(int i = 0; i < kBatchSize; i++)\n  {\n"
                              "    mAudio.fMainOutLeft[i] = mAudio.fMainInLeft[i];\n    mAudio.fMainOutRight[i] = mAudio.fMainInRight[i];\n  }\n\n"
                              "  if(mParams.fOnOffBypass == kJBox_EnabledBypass)\n    return;\n\n"
                              "  // TODO: the effect");
  else if(player)
    process << QStringLiteral("  // TODO: what the player does in each batch (notes arrive in onNoteEvent)");
  else
    process << QStringLiteral("  // TODO: fill the output jacks");
  fDeviceProcess = process.join(QStringLiteral("\n\n"));

  // only the helpers that are used: no warnings
  QString helpers;
  auto uses = [this](ElementType t) { return std::any_of(fJacks.begin(), fJacks.end(), [t](const Jack &j) { return j.type == t; }); };
  if(uses(ElementType::audio_input))
    helpers += QStringLiteral("//! Samples of an audio input jack (silence when nothing is connected)\n"
                              "void readAudio(TJBox_ObjectRef iJack, TJBox_AudioSample *oSamples)\n{\n"
                              "  if(JBox_GetBoolean(JBox_LoadMOMPropertyByTag(iJack, kJBox_AudioInputConnected)))\n"
                              "    JBox_GetDSPBufferData(JBox_LoadMOMPropertyByTag(iJack, kJBox_AudioInputBuffer), 0, Device::kBatchSize, oSamples);\n"
                              "  else\n    for(int i = 0; i < Device::kBatchSize; i++)\n      oSamples[i] = 0;\n}\n\n");
  if(uses(ElementType::audio_output))
    helpers += QStringLiteral("//! Sends samples to an audio output jack\n"
                              "void writeAudio(TJBox_ObjectRef iJack, TJBox_AudioSample const *iSamples)\n{\n"
                              "  if(JBox_GetBoolean(JBox_LoadMOMPropertyByTag(iJack, kJBox_AudioOutputConnected)))\n"
                              "    JBox_SetDSPBufferData(JBox_LoadMOMPropertyByTag(iJack, kJBox_AudioOutputBuffer), 0, Device::kBatchSize, iSamples);\n}\n\n");
  if(uses(ElementType::cv_input))
    helpers += QStringLiteral("//! Value of a CV input jack (0 when nothing is connected)\nTJBox_Float64 readCV(TJBox_ObjectRef iJack)\n{\n"
                              "  if(!JBox_GetBoolean(JBox_LoadMOMPropertyByTag(iJack, kJBox_CVInputConnected)))\n    return 0;\n"
                              "  return JBox_GetNumber(JBox_LoadMOMPropertyByTag(iJack, kJBox_CVInputValue));\n}\n\n");
  if(uses(ElementType::cv_output))
    helpers += QStringLiteral("//! Sends a value to a CV output jack\nvoid writeCV(TJBox_ObjectRef iJack, TJBox_Float64 iValue)\n{\n"
                              "  if(JBox_GetBoolean(JBox_LoadMOMPropertyByTag(iJack, kJBox_CVOutputConnected)))\n"
                              "    JBox_StoreMOMPropertyByTag(iJack, kJBox_CVOutputValue, JBox_MakeNumber(iValue));\n}\n\n");
  fDeviceHelpers = helpers.isEmpty() ? QString() : QStringLiteral("namespace {\n") + helpers.chopped(1) + QStringLiteral("}\n\n");
}

QString Generator::templateId(Panel p, const QString &node) { return toString(p) + u'/' + node; }

QList<Generator::TemplateWidget> Generator::templateWidgets(Panel p) const
{
  QList<TemplateWidget> list;
  for(const auto &prop: fProps)
  {
    if(prop.element)
      continue;
    for(const auto &w: prop.widgets)
    {
      if(w.panel != p)
        continue;
      const QImage strip = loadImage(w.image);
      const QString id = templateId(p, w.node);
      list << TemplateWidget{id, p, w.node, strip.copy(0, 0, strip.width(), strip.height() / qMax(1, w.frames)),
                             QPoint(w.x, w.y), fTemplateHome.value(id, QPoint(w.x, w.y))};
    }
  }
  return list;
}

void Generator::buildElements()
{
  if(fInfo.elements.isEmpty())
    return;

  static const QRegularExpression kName(QStringLiteral("^[A-Za-z][A-Za-z0-9_]{0,63}$"));

  // names and image keys already used by the project
  QStringList nodes, keys;
  for(auto p: availablePanels())
  {
    nodes << QStringLiteral("Panel_%1_bg").arg(toString(p));
    keys << QStringLiteral("Panel_") + toString(p);
  }
  nodes << QStringLiteral("CableOrigin") << QStringLiteral("instance") << fReserved;
  for(const auto &prop: fProps)
  {
    for(const auto &w: prop.widgets)
      nodes << w.node;
    keys << prop.images;
  }

  bool hasProperties = false;
  QList<Element> sockets;  // sockets with a C++ stub
  for(const auto &e: fInfo.elements)
  {
    const QString label = e.name.isEmpty() ? displayName(e.type) : e.name;
    auto error = [&](const QString &msg) { fElementErrors << QStringLiteral("%1: %2").arg(label, msg); };

    if(!kName.match(e.name).hasMatch())
    {
      error(QStringLiteral("names must start with a letter and use only letters, digits and underscores."));
      continue;
    }
    if(nodes.contains(e.name))
    {
      error(QStringLiteral("this name is already used."));
      continue;
    }
    nodes << e.name;
    if(!availablePanels().contains(e.panel))
    {
      error(QStringLiteral("this device has no %1 panel.").arg(toString(e.panel)));
      continue;
    }
    if(isSocket(e.type) && e.panel != Panel::back)
    {
      error(QStringLiteral("sockets go on the back panel."));
      continue;
    }
    {
      const auto problems = settingsProblems(e);
      if(!problems.isEmpty())
      {
        for(const auto &pr: problems)
          error(pr.second);
        continue;
      }
    }
    if(e.type == ElementType::audio_output && !canHaveAudioOutputs(fInfo.type))
    {
      error(QStringLiteral("a %1 cannot have audio outputs.").arg(displayName(fInfo.type)));
      continue;
    }
    if(e.type == ElementType::readout)
    {
      const auto it = std::find_if(fInfo.elements.begin(), fInfo.elements.end(),
                                   [&](const Element &o) { return o.name == e.target; });
      if(e.target.isEmpty())
      {
        error(QStringLiteral("choose the element whose value it displays."));
        continue;
      }
      if(it == fInfo.elements.end() || !hasProperty(it->type))
      {
        error(QStringLiteral("%1 is not a knob, slider, button or option strip.").arg(e.target));
        continue;
      }
      if(!e.font.isEmpty() && !displayFonts().contains(e.font))
      {
        error(QStringLiteral("unknown font %1.").arg(e.font));
        continue;
      }
    }

    const QString path = e.imagePath();
    if(path.isEmpty())
    {
      error(QStringLiteral("choose an image."));
      continue;
    }
    QImageReader reader(path);
    const QSize size = reader.size();
    if(!size.isValid())
    {
      error(QStringLiteral("cannot read the image %1.").arg(path));
      continue;
    }

    if(e.type == ElementType::background)
    {
      // an image of another size is stretched to the panel when the element says so (editor: Resize to Fit)
      const QSize panelSize(width(), height(e.panel));
      if(size != panelSize && QSize(e.width, e.height) != panelSize)
        error(QStringLiteral("the background must be %1 x %2 pixels (the image is %3 x %4).")
                .arg(width()).arg(height(e.panel)).arg(size.width()).arg(size.height()));
      else if(fBackgrounds.contains(e.panel))
        error(QStringLiteral("the %1 panel already has a background.").arg(toString(e.panel)));
      else
      {
        fBackgrounds.insert(e.panel, path);
        fElementKeys.insert(e.name, QStringLiteral("Panel_") + toString(e.panel));
      }
      continue;
    }

    if(e.type == ElementType::option_strip)
    {
      if(!buildOptionStrip(e, path, nodes, keys))
        continue;
      hasProperties = true;
      continue;
    }

    const int frames = numFramesFromFileName(path);
    if(size.height() % frames != 0)
    {
      error(QStringLiteral("the image is %1 pixels high, which does not divide into %2 frames.").arg(size.height()).arg(frames));
      continue;
    }
    int frameWidth = size.width();
    int frameHeight = size.height() / frames;
    // resized: a copy at the new size is written (sockets keep their size)
    const bool resized = isResizable(e.type) && e.width > 0 && e.height > 0 && QSize(e.width, e.height) != QSize(frameWidth, frameHeight);
    if(isResizable(e.type) && (e.width < 0 || e.height < 0 || e.width > width() || e.height > height(e.panel)))
    {
      error(QStringLiteral("size %1 x %2 is not valid.").arg(e.width).arg(e.height));
      continue;
    }
    if((resized || e.type == ElementType::readout) && (e.width % 5 != 0 || e.height % 5 != 0))
    {
      error(QStringLiteral("size %1 x %2: width and height must be multiples of 5 (Reason's panels are drawn at 5 x).")
              .arg(e.width).arg(e.height));
      continue;
    }
    if(resized)
    {
      frameWidth = e.width;
      frameHeight = e.height;
    }
    if(e.x < 0 || e.y < 0 || e.x + frameWidth > width() || e.y + frameHeight > height(e.panel))
    {
      error(QStringLiteral("does not fit on the %1 panel at %2, %3.").arg(toString(e.panel)).arg(e.x).arg(e.y));
      continue;
    }

    // images are stored in GUI2D by key: a different file with a name already used gets a suffix
    // (Knob_63frames -> Knob_2_63frames, as in RE Edit), so the frame count stays at the end
    const QSize resizedTo = resized ? QSize(frameWidth, frameHeight) : QSize();
    auto keyFor = [&](const QString &fileKey) { return resized ? resizedImageKey(fileKey, frameWidth, frameHeight) : fileKey; };
    QString key = keyFor(imageKey(path));
    for(int n = 2;; n++)
    {
      const bool used = fImageSources.contains(key) || fDrawn.contains(key) || keys.contains(key);
      if(!used || (imagePath(key) == path && fResized.value(key) == resizedTo))
        break;
      key = keyFor(imageKey(QString::fromStdString(re::edit::media::withSuffix(QFileInfo(path).fileName().toStdString(), n))));
    }
    fImageSources.insert(key, path);
    if(resized)
      fResized.insert(key, resizedTo);
    fElementKeys.insert(e.name, key);

    const QString ps = toString(e.panel);
    Property prop;
    prop.element = true;
    prop.images << key;

    if(e.type == ElementType::readout)
    {
      // the display draws the value of the target's property over its background (display.lua)
      const QString fn = QStringLiteral("draw_") + e.name;
      const QColor c(e.color);
      const QColor color = c.isValid() ? c : QColor(205, 205, 205);
      prop.widgets << Widget{e.panel, e.name, key, e.x, e.y,
                             QStringLiteral("--- %1 | custom_display (%2)\n%3_widgets[#%3_widgets + 1] = jbox.custom_display {\n"
                                            "  graphics = {\n    node = \"%1\",\n  },\n"
                                            "  values = { \"/custom_properties/%2\" },\n"
                                            "  display_width_pixels = %4,\n  display_height_pixels = %5,\n"
                                            "  draw_function = \"%6\",\n}")
                               .arg(e.name, e.target, ps)
                               .arg(qMax(1, frameWidth / 5))
                               .arg(qMax(1, frameHeight / 5))
                               .arg(fn),
                             frames};
      fProps << prop;
      fDisplayFunctions << QStringLiteral(
                             "--- %1: the value of /custom_properties/%2\n"
                             "function %3(property_values, display_info, dirty_rect)\n"
                             "  local text = jbox_display.value_as_string(1, property_values[1])\n"
                             "  jbox_display.draw_text({ left = 0, top = 0, right = display_info.width, bottom = display_info.height },\n"
                             "                         \"center\", text, \"%4\", { r = %5, g = %6, b = %7 })\n"
                             "end\n")
                             .arg(e.name, e.target, fn, e.font.isEmpty() ? displayFonts().first() : e.font)
                             .arg(color.red())
                             .arg(color.green())
                             .arg(color.blue());
      continue;
    }

    if(e.type == ElementType::decal || e.type == ElementType::label)
    {
      // a blend mode needs a static_decoration widget; otherwise the image is only in device_2D.lua
      const QString hd = e.blendMode.isEmpty() ? QString()
                         : QStringLiteral("--- %1 | static_decoration\n%2_widgets[#%2_widgets + 1] = jbox.static_decoration {\n"
                                          "  graphics = {\n    node = \"%1\",\n  },\n  blend_mode = \"%3\"\n}")
                             .arg(e.name, ps, e.blendMode);
      prop.widgets << Widget{e.panel, e.name, key, e.x, e.y, hd, frames};
      fProps << prop;
      continue;
    }

    QString widget, binding, mbPath;
    const QString uiName = QStringLiteral("ui_name = jbox.ui_text(\"%1 ui_name\")").arg(e.name);
    switch(e.type)
    {
      case ElementType::knob:
      case ElementType::slider:
      {
        // default (raw 0-1, or the step index), then steps, persistence, the name and how Reason shows the value
        QString def, uiType, extra;
        if(e.steps >= 2)
        {
          def = QString::number(int(e.defaultValue.value_or(0)));
          extra = QStringLiteral("  steps = %1,\n").arg(e.steps);
          QStringList items;
          for(int i = 0; i < e.steps; i++)
          {
            const QString textKey = QStringLiteral("%1 step %2").arg(e.name).arg(i + 1);
            items << QStringLiteral("jbox.ui_text(\"%1\")").arg(textKey);
            prop.texts << qMakePair(textKey, e.stepNames.value(i, QString::number(i + 1)).trimmed());
          }
          uiType = QStringLiteral("jbox.ui_selector({ %1 })").arg(items.join(QStringLiteral(", ")));
        }
        else if(e.uiType == QStringLiteral("linear"))
        {
          const double raw = e.defaultValue ? (*e.defaultValue - e.minValue) / (e.maxValue - e.minValue) : 0.5;
          def = QString::number(raw, 'g', 10);
          const QString textKey = e.name + QStringLiteral(" unit");
          uiType = QStringLiteral("jbox.ui_linear({ min = %1, max = %2, units = { { decimals = %3, unit = { template = "
                                  "jbox.ui_text(\"%4\") } } } })")
                     .arg(QString::number(e.minValue, 'g', 10), QString::number(e.maxValue, 'g', 10))
                     .arg(e.decimals)
                     .arg(textKey);
          prop.texts << qMakePair(textKey, e.unit.trimmed().isEmpty() ? QStringLiteral("^0") : QStringLiteral("^0 ") + e.unit.trimmed());
        }
        else
        {
          def = QString::number(e.defaultValue.value_or(50) / 100.0, 'g', 10);
          uiType = QStringLiteral("jbox.ui_percent({ decimals = %1 })").arg(e.decimals);
        }
        if(!e.persistence.isEmpty() && e.persistence != QStringLiteral("patch"))
          extra += QStringLiteral("  persistence = \"%1\",\n").arg(e.persistence);
        prop.motherboard = QStringLiteral("-- %1 (%2)\ndocumentOwnerProperties[\"%1\"] = jbox.number {\n  default = %4,\n%5"
                                          "  %3,\n  ui_type = %6\n}")
                             .arg(e.name, toString(e.type), uiName, def, extra, uiType);
        if(e.persistence.isEmpty() || e.persistence == QStringLiteral("patch"))
          fPatchValues << PatchValue{e.name, QStringLiteral("number"), def};
        widget = e.type == ElementType::knob ? QStringLiteral("analog_knob") : QStringLiteral("sequence_fader");
        break;
      }
      case ElementType::toggle_button:
      case ElementType::momentary_button:
      {
        // momentary buttons are not saved unless asked
        const QString persistence = !e.persistence.isEmpty() ? e.persistence
                                    : e.type == ElementType::momentary_button ? QStringLiteral("none") : QString();
        prop.motherboard = QStringLiteral("-- %1 (%2)\ndocumentOwnerProperties[\"%1\"] = jbox.boolean {\n  default = %5,\n%4"
                                          "  %3,\n  ui_type = jbox.ui_selector({ jbox.UI_TEXT_OFF, jbox.UI_TEXT_ON })\n}")
                             .arg(e.name, toString(e.type), uiName,
                                  persistence.isEmpty() || persistence == QStringLiteral("patch")
                                    ? QString() : QStringLiteral("  persistence = \"%1\",\n").arg(persistence),
                                  e.defaultValue.value_or(0) != 0 ? QStringLiteral("true") : QStringLiteral("false"));
        if(persistence.isEmpty() || persistence == QStringLiteral("patch"))
          fPatchValues << PatchValue{e.name, QStringLiteral("boolean"), e.defaultValue.value_or(0) != 0 ? QStringLiteral("true") : QStringLiteral("false")};
      }
        widget = toString(e.type);
        break;
      case ElementType::cv_input:
      case ElementType::cv_output:
      case ElementType::audio_input:
      case ElementType::audio_output:
      {
        const QString t = toString(e.type);
        mbPath = QStringLiteral("/%1s/%2").arg(t, e.name);
        prop.motherboard = QStringLiteral("-- %1 (%2)\n%2s[\"%1\"] = jbox.%2 {\n  %3\n}").arg(e.name, t, uiName);
        widget = t + QStringLiteral("_socket");
        binding = QStringLiteral("socket = \"%1\"").arg(mbPath);
        break;
      }
      default:
        break;
    }
    if(hasProperty(e.type))
    {
      mbPath = QStringLiteral("/custom_properties/") + e.name;
      binding = QStringLiteral("value = \"%1\"").arg(mbPath);
      prop.rtInputs << mbPath;
    }
    else
    {
      if(fInfo.wired && e.type == ElementType::cv_input)
        prop.rtInputs << mbPath + QStringLiteral("/value");
      prop.rtInputs << mbPath + QStringLiteral("/connected");
    }

    // widget options (as in RE Edit), written only when they differ from Reason's defaults
    QStringList options{binding};
    if(e.type == ElementType::slider)
    {
      if(!e.orientation.isEmpty())
        options << QStringLiteral("orientation = \"%1\"").arg(e.orientation);
      if(e.inverted)
        options << QStringLiteral("inverted = true");
      if(e.inset1 > 0)
        options << QStringLiteral("inset1 = %1").arg(e.inset1);
      if(e.inset2 > 0)
        options << QStringLiteral("inset2 = %1").arg(e.inset2);
      if(e.handleSize > 0)
        options << QStringLiteral("handle_size = %1").arg(e.handleSize);
    }
    if(hasProperty(e.type))
    {
      if(!e.tooltipPosition.isEmpty())
        options << QStringLiteral("tooltip_position = \"%1\"").arg(e.tooltipPosition);
      if(!e.tooltipTemplate.isEmpty())
      {
        options << QStringLiteral("tooltip_template = jbox.ui_text(\"%1 tooltip\")").arg(e.name);
        prop.texts << qMakePair(e.name + QStringLiteral(" tooltip"), e.tooltipTemplate);
      }
      if(!e.showRemoteBox)
        options << QStringLiteral("show_remote_box = false");
      if(!e.showAutomationRect)
        options << QStringLiteral("show_automation_rect = false");
    }
    prop.widgets << Widget{e.panel, e.name, key, e.x, e.y,
                           QStringLiteral("--- %1 | %2\n%3_widgets[#%3_widgets + 1] = jbox.%2 {\n"
                                          "  graphics = {\n    node = \"%1\",\n  },\n  %4\n}")
                             .arg(e.name, widget, ps, options.join(QStringLiteral(",\n  "))),
                           frames};
    prop.texts.prepend(qMakePair(e.name + QStringLiteral(" ui_name"), e.uiName.trimmed().isEmpty() ? e.name : e.uiName.trimmed()));
    fProps << prop;

    if(isSocket(e.type))
      fJacks << Jack{e.name, prop.texts.first().second, e.type, QString(), QString(), QString(), false};
    if(isAudioJack(e.type) && stereoPartner(fInfo.elements, int(&e - fInfo.elements.constData())) < 0)
      fRouting << QStringLiteral("jbox.add_mono_audio_routing_target {\n  signal_type = \"normal\",\n  path = \"%1\",\n"
                                 "  auto_route_enable = false\n}").arg(mbPath);

    // C++ stubs
    const QString member = QStringLiteral("f") + e.name;
    if(hasProperty(e.type))
    {
      hasProperties = true;
      const bool boolean = e.type == ElementType::toggle_button || e.type == ElementType::momentary_button;
      fDeviceMembers << QStringLiteral("  TJBox_PropertyRef %1{}; // %2 (%3)").arg(member, mbPath, toString(e.type));
      fDeviceInit << QStringLiteral("  %1 = JBox_MakePropertyRef(customProperties, \"%2\");").arg(member, e.name);
      fParams << QStringLiteral("    %1 %2{};").arg(boolean ? QStringLiteral("bool") : QStringLiteral("TJBox_Float64"), member);
      if(fInfo.wired)
        fDeviceRender << QStringLiteral("    if(JBox_IsReferencingSameProperty(diff.fPropertyRef, %1))\n    {\n"
                                        "      mParams.%1 = %2(diff.fCurrentValue);\n"
                                        "      DLOG_F(INFO, \"%3 = %4\", mParams.%1%5);\n"
                                        "      // TODO: use %3\n    }")
                           .arg(member, boolean ? QStringLiteral("JBox_GetBoolean") : QStringLiteral("JBox_GetNumber"), e.name,
                                boolean ? QStringLiteral("%s") : QStringLiteral("%f"),
                                boolean ? QStringLiteral(" ? \"on\" : \"off\"") : QString());
      else
        fDeviceRender << QStringLiteral("    if(JBox_IsReferencingSameProperty(diff.fPropertyRef, %1))\n    {\n"
                                      "      auto value = %2(diff.fCurrentValue);\n"
                                      "      DLOG_F(INFO, \"%3 = %4\", %5);\n"
                                      "      // TODO: use %3\n    }")
                         .arg(member, boolean ? QStringLiteral("JBox_GetBoolean") : QStringLiteral("JBox_GetNumber"), e.name,
                              boolean ? QStringLiteral("%s") : QStringLiteral("%f"),
                              boolean ? QStringLiteral("value ? \"on\" : \"off\"") : QStringLiteral("value"));
    }
    else if(!fInfo.wired)
    {
      fDeviceMembers << QStringLiteral("  TJBox_ObjectRef %1{}; // %2 (%3)").arg(member, mbPath, toString(e.type));
      fDeviceInit << QStringLiteral("  %1 = JBox_GetMotherboardObjectRef(\"%2\");").arg(member, mbPath);
      sockets << e;
    }
  }

  // jacks that belong together: those that were generated
  auto generated = [this](const QString &name) {
    return std::find_if(fJacks.begin(), fJacks.end(), [&](const Jack &j) { return !j.fromTemplate && j.name == name; });
  };
  for(int i = 0; i < fInfo.elements.size(); i++)
  {
    const auto jack = generated(fInfo.elements[i].name);
    if(jack == fJacks.end())
      continue;
    const int other = directionPartner(fInfo.elements, i), side = stereoPartner(fInfo.elements, i);
    if(other >= 0 && generated(fInfo.elements[other].name) != fJacks.end())
      jack->pairedWith = fInfo.elements[other].name;
    const auto partner = side >= 0 ? generated(fInfo.elements[side].name) : fJacks.end();
    if(partner == fJacks.end())
      continue;
    jack->channel = fInfo.elements[i].channel;
    jack->stereoWith = partner->name;
    if(jack->channel == QStringLiteral("left"))
    {
      fRouting << QStringLiteral("jbox.add_stereo_audio_routing_pair {\n  left = \"%1\",\n  right = \"%2\",\n}").arg(jack->path(), partner->path());
      fRouting << QStringLiteral("jbox.add_stereo_audio_routing_target {\n  signal_type = \"normal\",\n  left = \"%1\",\n"
                                 "  right = \"%2\",\n  auto_route_enable = false\n}").arg(jack->path(), partner->path());
    }
  }

  if(fInfo.wired || fDeviceMembers.isEmpty())
    return;

  if(hasProperties)
    fDeviceInit.prepend(QStringLiteral("  auto customProperties = JBox_GetMotherboardObjectRef(\"/custom_properties\");"));

  // renderBatch: property changes, then sockets
  QStringList render;
  if(hasProperties)
  {
    render << QStringLiteral("  // property changes (the properties are listed in rt_input_setup in realtime_controller.lua)\n"
                             "  for(TJBox_UInt32 i = 0; i < iDiffCount; i++)\n  {\n    auto const &diff = iPropertyDiffs[i];\n\n") +
                fDeviceRender.join(QStringLiteral("\n\n")) + QStringLiteral("\n  }");
  }
  for(const auto &e: sockets)
  {
    const QString m = QStringLiteral("f") + e.name;
    QString code;
    switch(e.type)
    {
      case ElementType::cv_input:
        code = QStringLiteral("  // %1: CV input\n  if(JBox_GetBoolean(JBox_LoadMOMProperty(JBox_MakePropertyRef(%2, \"connected\"))))\n  {\n"
                              "    auto value = JBox_GetNumber(JBox_LoadMOMProperty(JBox_MakePropertyRef(%2, \"value\")));\n"
                              "    (void) value; // TODO: use value\n  }");
        break;
      case ElementType::cv_output:
        code = QStringLiteral("  // %1: CV output\n  if(JBox_GetBoolean(JBox_LoadMOMProperty(JBox_MakePropertyRef(%2, \"connected\"))))\n  {\n"
                              "    TJBox_Float64 value = 0.0; // TODO: compute value\n"
                              "    JBox_StoreMOMProperty(JBox_MakePropertyRef(%2, \"value\"), JBox_MakeNumber(value));\n  }");
        break;
      case ElementType::audio_input:
        code = QStringLiteral("  // %1: audio input\n  if(JBox_GetBoolean(JBox_LoadMOMProperty(JBox_MakePropertyRef(%2, \"connected\"))))\n  {\n"
                              "    TJBox_AudioSample samples[64];\n"
                              "    JBox_GetDSPBufferData(JBox_LoadMOMProperty(JBox_MakePropertyRef(%2, \"buffer\")), 0, 64, samples);\n"
                              "    // TODO: process samples\n  }");
        break;
      case ElementType::audio_output:
        code = QStringLiteral("  // %1: audio output\n  if(JBox_GetBoolean(JBox_LoadMOMProperty(JBox_MakePropertyRef(%2, \"connected\"))))\n  {\n"
                              "    TJBox_AudioSample samples[64] = {}; // TODO: fill samples\n"
                              "    JBox_SetDSPBufferData(JBox_LoadMOMProperty(JBox_MakePropertyRef(%2, \"buffer\")), 0, 64, samples);\n  }");
        break;
      default:
        break;
    }
    render << code.arg(e.name, m);
  }
  fDeviceRender = QStringList{render.join(QStringLiteral("\n\n"))};
}

// One stepped property, and for each option a jbox.radio_button with its own 2 frame image (unselected, selected), all
// bound to that property: Reason keeps exactly one of them selected
bool Generator::buildOptionStrip(const Element &e, const QString &path, QStringList &nodes, const QStringList &keys)
{
  auto error = [&](const QString &msg) {
    fElementErrors << QStringLiteral("%1: %2").arg(e.name, msg);
    return false;
  };
  const QSize panel(width(), height(e.panel));
  if(e.width < 0 || e.height < 0 || e.width > panel.width() || e.height > panel.height())
    return error(QStringLiteral("size %1 x %2 is not valid.").arg(e.width).arg(e.height));
  if(e.width % 5 != 0 || e.height % 5 != 0)
    return error(QStringLiteral("size %1 x %2: width and height must be multiples of 5 (Reason's panels are drawn at 5 x).")
                   .arg(e.width).arg(e.height));
  const StripArt art = stripArt(e);
  if(!art.error.isEmpty())
    return error(art.error);
  if(e.x < 0 || e.y < 0 || e.x + art.size.width() > panel.width() || e.y + art.size.height() > panel.height())
    return error(QStringLiteral("does not fit on the %1 panel at %2, %3.").arg(toString(e.panel)).arg(e.x).arg(e.y));

  const int options = int(art.parts.size());
  for(int i = 0; i < options; i++)
  {
    const QString node = QStringLiteral("%1_%2").arg(e.name).arg(i + 1);
    if(nodes.contains(node))
      return error(QStringLiteral("the name %1, which it needs for option %2, is already used.").arg(node).arg(i + 1));
  }

  auto used = [&](const QString &key) { return fImageSources.contains(key) || fDrawn.contains(key) || keys.contains(key); };

  // the strip itself is kept in GUI2D, so that the project can be reopened without the original
  QString sheet = imageKey(path);
  for(int n = 2; used(sheet) && !(fImageSources.value(sheet) == path && !fResized.contains(sheet)); n++)
    sheet = imageKey(QString::fromStdString(re::edit::media::withSuffix(QFileInfo(path).fileName().toStdString(), n)));
  fImageSources.insert(sheet, path);
  if(!fKeptImages.contains(sheet))
    fKeptImages << sheet;
  fElementKeys.insert(e.name, sheet);

  const QString ps = toString(e.panel);
  const QString mbPath = QStringLiteral("/custom_properties/") + e.name;
  const int selected = defaultOption(e);
  Property prop;
  prop.element = true;

  QStringList items, cases;
  prop.texts << qMakePair(e.name + QStringLiteral(" ui_name"), e.uiName.trimmed().isEmpty() ? e.name : e.uiName.trimmed());
  for(int i = 0; i < options; i++)
  {
    const QString textKey = QStringLiteral("%1 option %2").arg(e.name).arg(i + 1);
    items << QStringLiteral("jbox.ui_text(\"%1\")").arg(textKey);
    prop.texts << qMakePair(textKey, optionName(e, i));
    cases << QStringLiteral("        case %1: // %2\n          break; // TODO").arg(i).arg(optionName(e, i));
  }
  prop.motherboard = QStringLiteral("-- %1 (%2)\ndocumentOwnerProperties[\"%1\"] = jbox.number {\n  default = %3,\n  steps = %4,\n%5"
                                    "  ui_name = jbox.ui_text(\"%1 ui_name\"),\n  ui_type = jbox.ui_selector({ %6 })\n}")
                       .arg(e.name, toString(e.type))
                       .arg(selected)
                       .arg(options)
                       .arg(e.persistence.isEmpty() || e.persistence == QStringLiteral("patch")
                              ? QString() : QStringLiteral("  persistence = \"%1\",\n").arg(e.persistence),
                            items.join(QStringLiteral(", ")));
  prop.rtInputs << mbPath;
  if(e.persistence.isEmpty() || e.persistence == QStringLiteral("patch"))
    fPatchValues << PatchValue{e.name, QStringLiteral("number"), QString::number(selected)};

  QString settings;
  if(!e.tooltipPosition.isEmpty())
    settings += QStringLiteral(",\n  tooltip_position = \"%1\"").arg(e.tooltipPosition);
  if(!e.tooltipTemplate.isEmpty())
  {
    settings += QStringLiteral(",\n  tooltip_template = jbox.ui_text(\"%1 tooltip\")").arg(e.name);
    prop.texts << qMakePair(e.name + QStringLiteral(" tooltip"), e.tooltipTemplate);
  }
  if(!e.showRemoteBox)
    settings += QStringLiteral(",\n  show_remote_box = false");
  if(!e.showAutomationRect)
    settings += QStringLiteral(",\n  show_automation_rect = false");

  for(int i = 0; i < options; i++)
  {
    const QString node = QStringLiteral("%1_%2").arg(e.name).arg(i + 1);
    nodes << node;
    QString key = node + QStringLiteral("_2frames");
    for(int n = 2; used(key); n++)
      key = QStringLiteral("%1_%2_2frames").arg(node).arg(n);
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    optionImage(art, i).save(&buf, "PNG");
    fDrawn.insert(key, png);
    prop.images << key;
    const QRect part = art.parts[i];
    prop.widgets << Widget{e.panel, node, key, e.x + part.x(), e.y + part.y(),
                           QStringLiteral("--- %1 | radio_button %2 of %3 (%4)\n%5_widgets[#%5_widgets + 1] = jbox.radio_button {\n"
                                          "  graphics = {\n    node = \"%6\",\n  },\n  value = \"%7\",\n  index = %8%9\n}")
                             .arg(e.name, QString::number(i + 1), QString::number(options), optionName(e, i), ps, node, mbPath,
                                  QString::number(i), settings),
                           2, i == selected ? 1 : 0};
  }
  fProps << prop;

  const QString member = QStringLiteral("f") + e.name;
  fDeviceMembers << QStringLiteral("  TJBox_PropertyRef %1{}; // %2 (%3: 0 to %4)").arg(member, mbPath, toString(e.type)).arg(options - 1);
  fDeviceInit << QStringLiteral("  %1 = JBox_MakePropertyRef(customProperties, \"%2\");").arg(member, e.name);
  fParams << QStringLiteral("    int %1{%2};").arg(member).arg(selected);
  fDeviceRender << QStringLiteral("    if(JBox_IsReferencingSameProperty(diff.fPropertyRef, %1))\n    {\n"
                                  "      // the selected option: the index of its radio button in hdgui_2D.lua\n"
                                  "      auto option = static_cast<int>(JBox_GetNumber(diff.fCurrentValue));\n"
                                  "%3"
                                  "      DLOG_F(INFO, \"%2 = %d\", option);\n"
                                  "      switch(option)\n      {\n")
                     .arg(member, e.name, fInfo.wired ? QStringLiteral("      mParams.%1 = option;\n").arg(member) : QString()) +
                     cases.join(u'\n') + QStringLiteral("\n        default:\n          break;\n      }\n    }");
  return true;
}

QList<QPair<QString, QString>> Generator::tokens() const
{
  QList<QPair<QString, QString>> t;
  auto set = [&t](const QString &k, const QString &v) { t << qMakePair(QStringLiteral("[-%1-]").arg(k), v); };

  auto flag = [](bool on) { return on ? QStringLiteral("true") : QStringLiteral("false"); };
  const QStringList idParts = fInfo.productId.split(u'.');

  set(QStringLiteral("re_sdk_version"), QString::fromLatin1(kSdkVersion));
  set(QStringLiteral("cmake_project_name"), idParts.isEmpty() ? QStringLiteral("Blank") : idParts.last());
  set(QStringLiteral("cmake_re_cpp_src_dir"), QStringLiteral("\"${RE_PROJECT_ROOT_DIR}/src/cpp\""));
  {
    QStringList l;
    for(auto f: {"Device.h", "Device.cpp", "JukeboxExports.cpp"})
      l << QStringLiteral("    \"${RE_CPP_SRC_DIR}/%1\"").arg(QLatin1String(f));
    set(QStringLiteral("cmake_re_sources_cpp"), l.join(u'\n'));
  }
  {
    QStringList keys;
    for(auto p: availablePanels())
      keys << QStringLiteral("Panel_") + toString(p);
    QStringList images;
    for(const auto &prop: fProps)
      for(const auto &k: prop.images)
        if(!images.contains(k))
          images << k;
    keys << images;
    QStringList l;
    for(const auto &k: keys)
      l << QStringLiteral("    \"${RE_2D_SRC_DIR}/%1.png\"").arg(k);
    set(QStringLiteral("cmake_re_sources_2d"), l.join(u'\n'));
  }
  set(QStringLiteral("options_re_mock_support_for_audio_file"), QStringLiteral("OFF"));
  set(QStringLiteral("options_extras"), QString());

  set(QStringLiteral("info-long_name"), fInfo.longName);
  set(QStringLiteral("info-medium_name"), fInfo.mediumName);
  set(QStringLiteral("info-short_name"), fInfo.shortName);
  set(QStringLiteral("info-product_id"), fInfo.productId);
  set(QStringLiteral("info-manufacturer"), fInfo.manufacturer);
  set(QStringLiteral("info-version_number"), fInfo.version);
  set(QStringLiteral("info-device_type"), toString(fInfo.type));
  set(QStringLiteral("info-accepts_notes"), flag(fOptions.acceptsNotes));
  set(QStringLiteral("info-auto_create_track"), flag(fOptions.autoCreateTrack));
  set(QStringLiteral("info-auto_create_note_lane"), flag(fOptions.autoCreateNoteLane));
  set(QStringLiteral("info-device_height_ru"), QString::number(fInfo.sizeInU));

  {
    QStringList mb;
    for(const auto &p: fProps)
      if(!p.motherboard.isEmpty())
        mb << p.motherboard;
    set(QStringLiteral("motherboard_def-properties"), mb.join(QStringLiteral("\n\n")));
    set(QStringLiteral("motherboard_def-auto_routing"), fRouting.join(QStringLiteral("\n\n")));
  }
  {
    QStringList rt;
    for(const auto &p: fProps)
      for(const auto &r: p.rtInputs)
        rt << QStringLiteral("    \"%1\"").arg(r);
    set(QStringLiteral("realtime_controller-rt_input_setup"), rt.join(QStringLiteral(",\n")));
  }
  {
    QStringList tx;
    for(const auto &p: fProps)
      for(const auto &kv: p.texts)
        tx << QStringLiteral("    [\"%1\"] = \"%2\"").arg(kv.first, kv.second);
    set(QStringLiteral("texts-text_resources"), tx.join(QStringLiteral(",\n")));
  }

  for(auto panel: availablePanels())
  {
    const QString ps = toString(panel);
    QStringList d2d, hd;
    for(const auto &p: fProps)
    {
      QStringList pd, ph;
      for(const auto &w: p.widgets)
      {
        if(w.panel != panel)
          continue;
        const QString offset = (w.x != 0 || w.y != 0) ? QStringLiteral("offset = { %1, %2 }, ").arg(w.x).arg(w.y) : QString();
        const QString frames = w.frames > 1 ? QStringLiteral(", frames = %1").arg(w.frames) : QString();
        pd << QStringLiteral("%1[\"%2\"] = { %3{ path = \"%4\"%5 } }").arg(ps, w.node, offset, w.image, frames);
        if(!w.hdgui.isEmpty())
          ph << w.hdgui;
      }
      const QString sep = p.pair ? kPairSpacing + u'\n' : QStringLiteral("\n");
      if(!pd.isEmpty())
        d2d << pd.join(sep);
      if(!ph.isEmpty())
        hd << ph.join(sep);
    }
    set(QStringLiteral("device2D-%1_bg").arg(ps), QStringLiteral("Panel_") + ps);
    set(QStringLiteral("device2D-%1").arg(ps), d2d.join(u'\n'));
    set(QStringLiteral("hdgui2D-%1_widgets").arg(ps), hd.join(QStringLiteral("\n\n")));
  }

  // C++ stubs (only used by the Device.h / Device.cpp written when elements need them)
  set(QStringLiteral("device-members"), fDeviceMembers.join(u'\n'));
  set(QStringLiteral("device-init"), fDeviceInit.join(u'\n'));
  set(QStringLiteral("device-render"), fDeviceRender.join(u'\n'));
  set(QStringLiteral("device-methods"), fDeviceMethods);
  set(QStringLiteral("device-definitions"), fDeviceDefinitions);
  set(QStringLiteral("device-state"), fDeviceState);
  set(QStringLiteral("device-helpers"), fDeviceHelpers);
  set(QStringLiteral("device-read"), fDeviceRead);
  set(QStringLiteral("device-process"), fDeviceProcess);
  set(QStringLiteral("device-write"), fDeviceWrite);

  set(QStringLiteral("test_class_name"), QStringLiteral("Device"));
  set(QStringLiteral("test_includes"), QStringLiteral("#include <Device.h>"));
  QString tester, section;
  switch(fInfo.type)
  {
    case DeviceType::instrument: tester = QStringLiteral("InstrumentTester"); section = QStringLiteral("Instruments"); break;
    case DeviceType::creative_fx: tester = QStringLiteral("CreativeEffectTester"); section = QStringLiteral("Effects"); break;
    case DeviceType::studio_fx: tester = QStringLiteral("StudioEffectTester"); section = QStringLiteral("Effects"); break;
    case DeviceType::helper: tester = QStringLiteral("HelperTester"); section = QStringLiteral("Utilities"); break;
    case DeviceType::note_player: tester = QStringLiteral("NotePlayerTester"); section = QStringLiteral("Players"); break;
  }
  set(QStringLiteral("tester_device_type"), tester);
  set(QStringLiteral("re-quickstart-version"), QString::fromLatin1(kQuickstartVersion));
  set(QStringLiteral("reason-browser-section"), section);
  return t;
}

QImage Generator::panelImage(Panel p) const
{
  if(fBackgrounds.contains(p))
  {
    QImage bg(fBackgrounds.value(p));
    const QSize size(width(), height(p));
    if(!bg.isNull() && bg.size() != size)
      bg = bg.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return bg;
  }
  QImage img(width(), height(p), QImage::Format_ARGB32);
  img.fill(Qt::transparent);
  QPainter painter(&img);
  const bool front = p == Panel::front || p == Panel::folded_front;
  const int rail = railSize(p);
  painter.fillRect(rail, 0, img.width() - 2 * rail, img.height(), QColor(front ? "#999999" : "#555555"));
  // (re-quickstart also writes "name | manufacturer | version" at the bottom: left out, on request)
  return img;
}

QImage Generator::panelPreview(Panel p, bool withElements, bool withTemplate) const
{
  QImage img = panelImage(p);
  QPainter painter(&img);
  for(const auto &prop: fProps)
  {
    if((prop.element && !withElements) || (!prop.element && !withTemplate))
      continue;
    for(const auto &w: prop.widgets)
    {
      if(w.panel != p)
        continue;
      const QImage strip = loadImage(w.image);
      const int fh = strip.height() / qMax(1, w.frames);
      painter.drawImage(QPoint(w.x, w.y), strip, QRect(0, w.shown * fh, strip.width(), fh));
    }
  }
  return img;
}

QList<GeneratedFile> Generator::generateFiles()
{
  fErrors = validate(fInfo) + fElementErrors;
  if(!fErrors.isEmpty())
    return {};

  QList<GeneratedFile> files;
  QStringList seen;
  const auto toks = tokens();

  // skeletons/<type> overrides skeletons/common
  for(const QString &prefix: {QStringLiteral("/skeletons/") + toString(fInfo.type), QStringLiteral("/skeletons/common")})
  {
    const QString base = fRoot + prefix;
    if(!QDir(base).exists())
      continue;
    QDirIterator it(base, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while(it.hasNext())
    {
      const QString full = it.next();
      const QString rel = full.mid(base.size() + 1);
      if(seen.contains(rel))
        continue;
      seen << rel;
      // elements backed by a property or a socket get a Device with C++ stubs for them
      const bool stub = !fDeviceMembers.isEmpty() &&
                        (rel == QStringLiteral("src/cpp/Device.h") || rel == QStringLiteral("src/cpp/Device.cpp"));
      QFile f(stub ? (fInfo.wired ? QStringLiteral(":/wired/") : QStringLiteral(":/elements/")) + rel : full);
      if(!f.open(QIODevice::ReadOnly))
      {
        fErrors << QStringLiteral("Cannot read template %1").arg(full);
        return {};
      }
      QString content = QString::fromUtf8(f.readAll());
      if(fInfo.wired && rel == QStringLiteral("info.lua"))
      {
        content.replace(QStringLiteral("supports_performance_automation = [-info-accepts_notes-]"),
                        QStringLiteral("supports_performance_automation = %1")
                          .arg(fOptions.performanceAutomation ? QStringLiteral("true") : QStringLiteral("false")));
        if(fOptions.supportsPatches)
          content.replace(QStringLiteral("supports_patches = false\n-- default_patch = \"/Public/default.repatch\""),
                          QStringLiteral("supports_patches = true\ndefault_patch = \"/Public/Default.repatch\""));
      }
      for(const auto &kv: toks)
        content.replace(kv.first, kv.second);
      files << GeneratedFile{rel, content.toUtf8(), rel == QStringLiteral("configure.py")};
    }
  }

  for(auto p: availablePanels())
  {
    if(fBackgrounds.contains(p) && QImageReader(fBackgrounds.value(p)).size() == QSize(width(), height(p)))
    {
      // copied as is (a background of another size is stretched: written below)
      QFile f(fBackgrounds.value(p));
      if(!f.open(QIODevice::ReadOnly))
      {
        fErrors << QStringLiteral("Cannot read image %1").arg(fBackgrounds.value(p));
        return {};
      }
      files << GeneratedFile{QStringLiteral("GUI2D/Panel_%1.png").arg(toString(p)), f.readAll()};
      continue;
    }
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    panelImage(p).save(&buf, "PNG");
    files << GeneratedFile{QStringLiteral("GUI2D/Panel_%1.png").arg(toString(p)), png};
  }

  if(fOptions.supportsPatches)
    files << GeneratedFile{QStringLiteral("Resources/Public/Default.repatch"), defaultPatch()};

  // custom displays: their draw functions (the SDK loads display.lua from the project root)
  if(!fDisplayFunctions.isEmpty())
    files << GeneratedFile{QStringLiteral("display.lua"),
                           (QStringLiteral("format_version = \"1.0\"\n\n"
                                           "-- Draw functions of the custom displays (jbox.custom_display in GUI2D/hdgui_2D.lua)\n\n") +
                            fDisplayFunctions.join(u'\n'))
                             .toUtf8()};

  QStringList images;
  for(const auto &prop: fProps)
    for(const auto &k: prop.images)
      if(!images.contains(k))
        images << k;
  for(const auto &k: fKeptImages)
    if(!images.contains(k))
      images << k;
  for(const auto &k: images)
  {
    const QByteArray bytes = imageBytes(k);
    if(bytes.isEmpty())
    {
      fErrors << QStringLiteral("Cannot read image %1").arg(k);
      return {};
    }
    files << GeneratedFile{QStringLiteral("GUI2D/%1.png").arg(k), bytes};
  }

  std::sort(files.begin(), files.end(), [](const GeneratedFile &a, const GeneratedFile &b) {
    return a.path.compare(b.path, Qt::CaseInsensitive) < 0;
  });
  return files;
}

} // namespace recreate
