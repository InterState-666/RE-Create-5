#include "Generator.h"

#include <QBuffer>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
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

const QString kTape = QStringLiteral("Tape_Horizontal_1frames");
const QString kPlaceholder = QStringLiteral("Placeholder");
const QString kSocket = QStringLiteral("Cable_Attachment_Audio_01_1frames");
const QString kPairSpacing = QStringLiteral("            "); // 12 trailing spaces, as in the original
} // namespace

QString toString(Panel p)
{
  switch(p)
  {
    case Panel::front: return QStringLiteral("front");
    case Panel::back: return QStringLiteral("back");
    case Panel::folded_front: return QStringLiteral("folded_front");
    case Panel::folded_back: return QStringLiteral("folded_back");
  }
  return {};
}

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

QImage Generator::loadImage(const QString &key) const
{
  return QImage(fRoot + QStringLiteral("/images/BuiltIn/") + key + QStringLiteral(".png"));
}

void Generator::build()
{

  // device name (tape) on every panel
  {
    Property tape;
    for(auto p: availablePanels())
    {
      const QString ps = toString(p);
      tape.widgets << Widget{p, QStringLiteral("DeviceName"), kTape, kEmptyMargin + railSize(p) + kMargin,
                             kEmptyMargin + kMargin,
                             QStringLiteral("-- device name / tape\n%1_widgets[#%1_widgets + 1] = jbox.device_name {\n"
                                            "  graphics = {\n    node = \"DeviceName\",\n  }\n}").arg(ps)};
    }
    tape.images << kTape;
    fProps << tape;
  }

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
      prop.texts << qMakePair(s.name + QStringLiteral(" ui_name"), QStringLiteral("TBD [%1 ui_name]").arg(s.name));
      prop.images << kSocket;
    }
    fProps << prop;
    fRouting << QStringLiteral("jbox.add_stereo_audio_routing_pair {\n  left = \"%1\",\n  right = \"%2\",\n}").arg(l.path(), r.path());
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
}

QList<QPair<QString, QString>> Generator::tokens() const
{
  QList<QPair<QString, QString>> t;
  auto set = [&t](const QString &k, const QString &v) { t << qMakePair(QStringLiteral("[-%1-]").arg(k), v); };

  const bool isInstrument = fInfo.type == DeviceType::instrument;
  const QString instr = isInstrument ? QStringLiteral("true") : QStringLiteral("false");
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
  set(QStringLiteral("info-accepts_notes"), instr);
  set(QStringLiteral("info-auto_create_track"), instr);
  set(QStringLiteral("info-auto_create_note_lane"), instr);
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
        pd << QStringLiteral("%1[\"%2\"] = { %3{ path = \"%4\" } }").arg(ps, w.node, offset, w.image);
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
  QImage img(width(), height(p), QImage::Format_ARGB32);
  img.fill(Qt::transparent);
  QPainter painter(&img);
  const bool front = p == Panel::front || p == Panel::folded_front;
  const int rail = railSize(p);
  painter.fillRect(rail, 0, img.width() - 2 * rail, img.height(), QColor(front ? "#999999" : "#555555"));

  QFont font(QStringLiteral("Menlo"));
  font.setStyleHint(QFont::Monospace);
  font.setPixelSize(50);
  painter.setFont(font);
  painter.setPen(Qt::white);
  const QString text = QStringLiteral("%1 | %2 | %3").arg(fInfo.longName, fInfo.manufacturer, fInfo.version);
  QFontMetrics fm(font);
  const int tw = fm.horizontalAdvance(text);
  painter.drawText((img.width() - tw) / 2, img.height() - fm.descent() - 5, text);
  return img;
}

QImage Generator::panelPreview(Panel p) const
{
  QImage img = panelImage(p);
  QPainter painter(&img);
  for(const auto &prop: fProps)
    for(const auto &w: prop.widgets)
      if(w.panel == p)
        painter.drawImage(w.x, w.y, loadImage(w.image));
  return img;
}

QList<GeneratedFile> Generator::generateFiles()
{
  fErrors = validate(fInfo);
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
      QFile f(full);
      if(!f.open(QIODevice::ReadOnly))
      {
        fErrors << QStringLiteral("Cannot read template %1").arg(full);
        return {};
      }
      QString content = QString::fromUtf8(f.readAll());
      for(const auto &kv: toks)
        content.replace(kv.first, kv.second);
      files << GeneratedFile{rel, content.toUtf8(), rel == QStringLiteral("configure.py")};
    }
  }

  for(auto p: availablePanels())
  {
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    panelImage(p).save(&buf, "PNG");
    files << GeneratedFile{QStringLiteral("GUI2D/Panel_%1.png").arg(toString(p)), png};
  }

  QStringList images;
  for(const auto &prop: fProps)
    for(const auto &k: prop.images)
      if(!images.contains(k))
        images << k;
  for(const auto &k: images)
  {
    QFile f(fRoot + QStringLiteral("/images/BuiltIn/") + k + QStringLiteral(".png"));
    if(!f.open(QIODevice::ReadOnly))
    {
      fErrors << QStringLiteral("Cannot read image %1").arg(k);
      return {};
    }
    files << GeneratedFile{QStringLiteral("GUI2D/%1.png").arg(k), f.readAll()};
  }

  std::sort(files.begin(), files.end(), [](const GeneratedFile &a, const GeneratedFile &b) {
    return a.path.compare(b.path, Qt::CaseInsensitive) < 0;
  });
  return files;
}

} // namespace recreate
