#include "BuildSheet.h"
#include "Generator.h"
#include "ProjectFile.h"
#include "ProjectWriter.h"
#include "REInfo.h"

#include <QCryptographicHash>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <miniz.h>

using namespace recreate;

class TestGenerator : public QObject
{
  Q_OBJECT

  static REInfo testInfo(DeviceType type, int u)
  {
    // the inputs used to capture the golden files from the live web form
    REInfo info;
    info.longName = QStringLiteral("Test Device Long Name");
    info.manufacturer = QStringLiteral("Acme Audio");
    info.mediumName = QStringLiteral("Test Device");
    info.shortName = QStringLiteral("TestDev");
    info.productId = QStringLiteral("com.acmeaudio.TestDev");
    info.type = type;
    info.sizeInU = u;
    return info;
  }

  // one of each element type, on a 2U studio effect
  static REInfo elementsInfo()
  {
    REInfo info = testInfo(DeviceType::studio_fx, 2);
    auto add = [&info](ElementType t, const QString &name, Panel p, int x, int y) {
      info.elements << Element{t, name, p, x, y, QString()};
    };
    add(ElementType::knob, QStringLiteral("Gain"), Panel::front, 400, 200);
    add(ElementType::toggle_button, QStringLiteral("Bypass"), Panel::front, 700, 200);
    add(ElementType::momentary_button, QStringLiteral("Reset"), Panel::front, 1000, 200);
    add(ElementType::slider, QStringLiteral("Mix"), Panel::front, 1300, 300);
    add(ElementType::toggle_button, QStringLiteral("FoldedBypass"), Panel::folded_front, 700, 20);
    add(ElementType::decal, QStringLiteral("Logo"), Panel::front, 2500, 300);
    add(ElementType::cv_input, QStringLiteral("GainCV"), Panel::back, 400, 300);
    add(ElementType::cv_output, QStringLiteral("EnvOut"), Panel::back, 600, 300);
    add(ElementType::audio_input, QStringLiteral("Sidechain"), Panel::back, 800, 300);
    add(ElementType::audio_output, QStringLiteral("DryOut"), Panel::back, 1000, 300);
    return info;
  }

  static QString sha(const QByteArray &b)
  {
    return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex().left(16));
  }

private slots:
  void initTestCase() { Q_INIT_RESOURCE(templates); }

  void autoFill()
  {
    QCOMPARE(mediumNameFromLong(QStringLiteral("Test Device Long Name")), QStringLiteral("Test Device Long Nam"));
    QCOMPARE(shortNameFromLong(QStringLiteral("Test Device Long Name")), QStringLiteral("Test Devic"));
    QCOMPARE(shortNameFromLong(QStringLiteral("Abc")), QStringLiteral("Abc"));
    QCOMPARE(productIdFrom(QStringLiteral("Acme Audio"), QStringLiteral("TestDev")), QStringLiteral("com.acmeaudio.TestDev"));
    QCOMPARE(productIdFrom(QStringLiteral("Mr. X & Co"), QStringLiteral("My Synth!")), QStringLiteral("com.mr.xco.MySynth"));
    QVERIFY(productIdFrom(QStringLiteral("Acme"), QString()).isEmpty());
  }

  void validation()
  {
    QVERIFY(validate(testInfo(DeviceType::instrument, 1)).isEmpty());

    auto info = testInfo(DeviceType::instrument, 1);
    info.longName.clear();
    QCOMPARE(validate(info).size(), 1);

    info = testInfo(DeviceType::instrument, 1);
    info.shortName = QStringLiteral("12345678901");
    QCOMPARE(validate(info).size(), 1);

    info = testInfo(DeviceType::instrument, 1);
    info.productId = QStringLiteral("com.acme.Bad-Id");
    QCOMPARE(validate(info).size(), 1);

    info = testInfo(DeviceType::instrument, 1);
    info.longName = QStringLiteral("Say \"hi\"");
    QCOMPARE(validate(info).size(), 1);

    info = testInfo(DeviceType::instrument, 10);
    QCOMPARE(validate(info).size(), 1);
  }

  void golden_data()
  {
    QTest::addColumn<QString>("config");
    QFile f(QStringLiteral(RECREATE_FIXTURES_DIR "/golden-hashes.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const auto obj = QJsonDocument::fromJson(f.readAll()).object();
    for(const auto &k: obj.keys())
      QTest::newRow(qPrintable(k)) << k;
  }

  // Every text file must be byte-identical to what the web form produced; PNGs must have the same size.
  void golden()
  {
    QFETCH(QString, config);
    QFile f(QStringLiteral(RECREATE_FIXTURES_DIR "/golden-hashes.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const auto expected = QJsonDocument::fromJson(f.readAll()).object().value(config).toObject();

    const int sep = config.lastIndexOf(u'_');
    DeviceType type;
    QVERIFY(deviceTypeFromString(config.left(sep), type));
    Generator gen(testInfo(type, config.mid(sep + 1).toInt()));
    const auto files = gen.generateFiles();
    QVERIFY2(gen.errors().isEmpty(), qPrintable(gen.errors().join(u'\n')));

    const QString root = gen.rootName() + u'/';
    QStringList actualPaths;
    for(const auto &file: files)
      actualPaths << root + file.path;
    QStringList expectedPaths = expected.keys();
    actualPaths.sort();
    expectedPaths.sort();
    QCOMPARE(actualPaths, expectedPaths);

    for(const auto &file: files)
    {
      const QStringList spec = expected.value(root + file.path).toString().split(u' ');
      if(file.path.endsWith(QStringLiteral(".png")))
      {
        QImage img;
        QVERIFY(img.loadFromData(file.content));
        QCOMPARE(QStringLiteral("%1x%2").arg(img.width()).arg(img.height()), spec.value(2));
        if(!file.path.contains(QStringLiteral("/Panel_")))  // stock images are copied as is
          QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(file.content, QCryptographicHash::Sha256).toHex().left(16)), spec.value(0));
      }
      else
      {
        const QString hash = QString::fromLatin1(QCryptographicHash::hash(file.content, QCryptographicHash::Sha256).toHex().left(16));
        QVERIFY2(hash == spec.value(0) && QString::number(file.content.size()) == spec.value(1),
                 qPrintable(QStringLiteral("%1: got %2 %3, expected %4").arg(file.path, hash).arg(file.content.size()).arg(spec.join(u' '))));
      }
    }
  }

  // No elements: same project as the web form (also covered by golden), and the C++ is untouched
  void elementsNone()
  {
    Generator gen(testInfo(DeviceType::instrument, 1));
    QVERIFY(gen.elementErrors().isEmpty());
    for(const auto &f: gen.generateFiles())
      QVERIFY(!f.content.contains("initProperties"));
  }

  // Elements: every text file is byte-identical to the captured hashes, and generating twice gives the same bytes
  void elementsGolden()
  {
    Generator gen(elementsInfo());
    const auto files = gen.generateFiles();
    QVERIFY2(gen.errors().isEmpty(), qPrintable(gen.errors().join(u'\n')));
    QCOMPARE(Generator(elementsInfo()).generateFiles().size(), files.size());
    {
      Generator again(elementsInfo());
      const auto files2 = again.generateFiles();
      for(int i = 0; i < files.size(); i++)
      {
        QCOMPARE(files2[i].path, files[i].path);
        if(!files[i].path.contains(QStringLiteral("/Panel_")))
          QCOMPARE(files2[i].content, files[i].content);
      }
    }

    QJsonObject actual;
    for(const auto &f: files)
      if(!f.path.contains(QStringLiteral("/Panel_")))  // panels are drawn with the system font
        actual.insert(f.path, QStringLiteral("%1 %2").arg(sha(f.content)).arg(f.content.size()));

    const QByteArray dump = qgetenv("RECREATE_DUMP_DIR");
    if(!dump.isEmpty())
    {
      QCOMPARE(writeFolder(QString::fromLocal8Bit(dump), gen.rootName(), files), QString());
      QFile out(QString::fromLocal8Bit(dump) + QStringLiteral("/elements-hashes.json"));
      QVERIFY(out.open(QIODevice::WriteOnly));
      out.write(QJsonDocument(actual).toJson());
    }

    QFile f(QStringLiteral(RECREATE_FIXTURES_DIR "/elements-hashes.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const auto expected = QJsonDocument::fromJson(f.readAll()).object();
    QCOMPARE(QStringList(actual.keys()), QStringList(expected.keys()));
    for(const auto &k: expected.keys())
      QVERIFY2(actual.value(k) == expected.value(k),
               qPrintable(QStringLiteral("%1: got %2, expected %3").arg(k, actual.value(k).toString(), expected.value(k).toString())));
  }

  void elementsContent()
  {
    Generator gen(elementsInfo());
    QMap<QString, QByteArray> files;
    for(const auto &f: gen.generateFiles())
      files.insert(f.path, f.content);
    QVERIFY(files.contains(QStringLiteral("GUI2D/Knob_01_63frames.png")));
    QVERIFY(files.contains(QStringLiteral("GUI2D/Fader_01_60frames.png")));
    QVERIFY(files.contains(QStringLiteral("GUI2D/Cable_Attachment_CV_01_1frames.png")));
    QVERIFY(files.value(QStringLiteral("GUI2D/device_2D.lua")).contains(
      "front[\"Gain\"] = { offset = { 400, 200 }, { path = \"Knob_01_63frames\", frames = 63 } }"));
    QVERIFY(files.value(QStringLiteral("GUI2D/hdgui_2D.lua")).contains("value = \"/custom_properties/Gain\""));
    QVERIFY(files.value(QStringLiteral("GUI2D/hdgui_2D.lua")).contains("socket = \"/cv_inputs/GainCV\""));
    QVERIFY(!files.value(QStringLiteral("GUI2D/hdgui_2D.lua")).contains("\"Logo\""));  // decals are device_2D only
    QVERIFY(files.value(QStringLiteral("motherboard_def.lua")).contains("documentOwnerProperties[\"Gain\"] = jbox.number"));
    QVERIFY(files.value(QStringLiteral("motherboard_def.lua")).contains("audio_inputs[\"Sidechain\"] = jbox.audio_input"));
    QVERIFY(files.value(QStringLiteral("realtime_controller.lua")).contains("\"/custom_properties/Gain\""));
    QVERIFY(files.value(QStringLiteral("Resources/English/texts.lua")).contains("[\"Gain ui_name\"] = \"Gain\""));
    QVERIFY(files.value(QStringLiteral("src/cpp/Device.h")).contains("TJBox_PropertyRef fGain{};"));
    QVERIFY(files.value(QStringLiteral("src/cpp/Device.cpp")).contains("JBox_IsReferencingSameProperty(diff.fPropertyRef, fGain)"));
    QVERIFY(files.value(QStringLiteral("CMakeLists.txt")).size() > 0);
    QVERIFY(files.value(QStringLiteral("GUI2D/gui_2D.cmake")).contains("Knob_01_63frames.png"));
  }

  void elementsBackground()
  {
    QTemporaryDir dir;
    QImage bg(3770, 345, QImage::Format_ARGB32);
    bg.fill(Qt::red);
    const QString path = dir.filePath(QStringLiteral("MyFront.png"));
    QVERIFY(bg.save(path));
    REInfo info = testInfo(DeviceType::helper, 1);
    info.elements << Element{ElementType::background, QStringLiteral("Front"), Panel::front, 0, 0, path};
    Generator gen(info);
    const auto files = gen.generateFiles();
    QVERIFY2(gen.errors().isEmpty(), qPrintable(gen.errors().join(u'\n')));
    QFile src(path);
    QVERIFY(src.open(QIODevice::ReadOnly));
    const QByteArray bytes = src.readAll();
    bool found = false;
    for(const auto &f: files)
      if(f.path == QStringLiteral("GUI2D/Panel_front.png"))
      {
        found = true;
        QCOMPARE(f.content, bytes);  // copied as is
      }
    QVERIFY(found);
    QCOMPARE(gen.panelImage(Panel::front).pixelColor(10, 10), QColor(Qt::red));

    // wrong size
    info.sizeInU = 2;
    QCOMPARE(Generator(info).elementErrors().size(), 1);
  }

  void elementsValidation()
  {
    auto errors = [](QList<Element> elements, DeviceType type = DeviceType::studio_fx) {
      REInfo info = testInfo(type, 1);
      info.elements = elements;
      return Generator(info).elementErrors();
    };
    const auto knob = [](const QString &name, Panel p = Panel::front, int x = 100, int y = 100) {
      return Element{ElementType::knob, name, p, x, y, QString()};
    };
    QVERIFY(errors({knob(QStringLiteral("A"))}).isEmpty());
    QCOMPARE(errors({knob(QStringLiteral("1A"))}).size(), 1);                       // bad name
    QCOMPARE(errors({knob(QStringLiteral("A")), knob(QStringLiteral("A"))}).size(), 1); // duplicate
    QCOMPARE(errors({knob(QStringLiteral("MainInLeft"))}).size(), 1);               // used by the template
    QCOMPARE(errors({knob(QStringLiteral("A"), Panel::front, 3700, 100)}).size(), 1);  // does not fit
    QCOMPARE(errors({knob(QStringLiteral("A"), Panel::folded_front)}, DeviceType::note_player).size(), 1);
    QCOMPARE(errors({Element{ElementType::cv_input, QStringLiteral("CV"), Panel::front, 100, 100, QString()}}).size(), 1);
    QCOMPARE(errors({Element{ElementType::knob, QStringLiteral("A"), Panel::front, 100, 100, QStringLiteral("/nope.png")}}).size(), 1);
    QCOMPARE(errors({Element{ElementType::background, QStringLiteral("B"), Panel::front, 0, 0, QString()}}).size(), 1);
    // a different image with a name already used gets a suffix
    {
      QTemporaryDir dir;
      QImage img(40, 40, QImage::Format_ARGB32);
      img.fill(Qt::blue);
      const QString other = dir.filePath(QStringLiteral("Cable_Attachment_Audio_01_1frames.png"));
      QVERIFY(img.save(other));
      REInfo info = testInfo(DeviceType::studio_fx, 1);
      info.elements << Element{ElementType::decal, QStringLiteral("D"), Panel::front, 100, 100, other};
      Generator gen(info);
      QMap<QString, QByteArray> files;
      for(const auto &f: gen.generateFiles())
        files.insert(f.path, f.content);
      QVERIFY2(gen.errors().isEmpty(), qPrintable(gen.errors().join(u'\n')));
      QVERIFY(files.contains(QStringLiteral("GUI2D/Cable_Attachment_Audio_01_2_1frames.png")));
      QVERIFY(files.value(QStringLiteral("GUI2D/device_2D.lua")).contains("path = \"Cable_Attachment_Audio_01_2_1frames\""));
    }
    // the stock audio socket image is shared with the template sockets
    QVERIFY(errors({Element{ElementType::audio_input, QStringLiteral("In"), Panel::back, 100, 100, QString()}}).isEmpty());
    // and an element cannot generate files with errors
    REInfo info = testInfo(DeviceType::studio_fx, 1);
    info.elements << knob(QStringLiteral("1A"));
    Generator gen(info);
    QVERIFY(gen.generateFiles().isEmpty());
    QVERIFY(!gen.errors().isEmpty());
  }

  // Static labels (text rendered to an image, device_2D only) and value displays (custom_display + display.lua)
  void elementsLabels()
  {
    REInfo info = testInfo(DeviceType::studio_fx, 1);
    info.shortName = QStringLiteral("LblDev");
    info.productId = QStringLiteral("com.acmeaudio.LblDev");
    info.elements << Element{ElementType::knob, QStringLiteral("Gain"), Panel::front, 400, 60, QString()};
    Element label{ElementType::label, QStringLiteral("GainLabel"), Panel::front, 400, 10, QString()};
    label.text = QStringLiteral("GAIN");
    info.elements << label;
    Element display{ElementType::readout, QStringLiteral("GainDisplay"), Panel::front, 700, 60, QString()};
    display.target = QStringLiteral("Gain");
    display.width = 300;
    display.height = 90;
    info.elements << display;

    Generator gen(info);
    QVERIFY2(gen.elementErrors().isEmpty(), qPrintable(gen.elementErrors().join(u'\n')));
    const auto files = gen.generateFiles();
    QVERIFY2(gen.errors().isEmpty(), qPrintable(gen.errors().join(u'\n')));
    QMap<QString, QByteArray> byPath;
    for(const auto &f: files)
      byPath.insert(f.path, f.content);

    const QString d2d = QString::fromUtf8(byPath.value(QStringLiteral("GUI2D/device_2D.lua")));
    const QString hd = QString::fromUtf8(byPath.value(QStringLiteral("GUI2D/hdgui_2D.lua")));
    const QString display_lua = QString::fromUtf8(byPath.value(QStringLiteral("display.lua")));
    QVERIFY(d2d.contains(QStringLiteral("GainLabel")));
    QVERIFY(!hd.contains(QStringLiteral("\"GainLabel\"")));  // a label has no widget
    QVERIFY2(hd.contains(QStringLiteral("jbox.custom_display {\n  graphics = {\n    node = \"GainDisplay\",\n  },\n"
                                        "  values = { \"/custom_properties/Gain\" },\n"
                                        "  display_width_pixels = 60,\n  display_height_pixels = 18,\n"
                                        "  draw_function = \"draw_GainDisplay\",\n}")),
             qPrintable(hd));
    QVERIFY(display_lua.startsWith(QStringLiteral("format_version = \"1.0\"\n")));
    QVERIFY(display_lua.contains(QStringLiteral("function draw_GainDisplay(property_values, display_info, dirty_rect)")));
    QVERIFY(display_lua.contains(QStringLiteral("\"LCD font\"")));
    QVERIFY(byPath.contains(QStringLiteral("GUI2D/GainLabel.png")));
    {
      // RE2DRender wants sizes in multiples of 5
      QImage labelImage;
      QVERIFY(labelImage.loadFromData(byPath.value(QStringLiteral("GUI2D/GainLabel.png"))));
      QCOMPARE(labelImage.width() % 5, 0);
      QCOMPARE(labelImage.height() % 5, 0);
      REInfo odd = info;
      odd.elements.last().width = 302;
      QVERIFY(Generator(odd).elementErrors().join(u' ').contains(QStringLiteral("multiples of 5")));
    }
    QImage img;
    QVERIFY(img.loadFromData(byPath.value(QStringLiteral("GUI2D/GainDisplay.png"))));
    QCOMPARE(img.size(), QSize(300, 90));

    // no display: no display.lua
    REInfo plain = info;
    plain.elements.removeLast();
    for(const auto &f: Generator(plain).generateFiles())
      QVERIFY(f.path != QStringLiteral("display.lua"));

    // the target must be a property
    REInfo bad = info;
    bad.elements.last().target = QStringLiteral("GainLabel");
    QVERIFY(Generator(bad).elementErrors().join(u' ').contains(QStringLiteral("is not a knob")));
    bad.elements.last().target.clear();
    QVERIFY(!Generator(bad).elementErrors().isEmpty());

    // round trip through RECreate.json
    QTemporaryDir dir;
    const QString root = dir.filePath(gen.rootName());
    QCOMPARE(updateFolder(root, files, {}, projectFileContent(info, gen, files)).error, QString());
    auto opened = openProject(root, nullptr);
    QVERIFY(opened);
    QCOMPARE(opened->info.elements.size(), 3);
    QCOMPARE(opened->info.elements[1].text, QStringLiteral("GAIN"));
    QCOMPARE(opened->info.elements[2].target, QStringLiteral("Gain"));
    QVERIFY(opened->info.elements[1].image.isEmpty());
    QVERIFY(opened->info.elements[1] == info.elements[1]);
    QVERIFY(opened->info.elements[2] == info.elements[2]);

    const QByteArray dump = qgetenv("RECREATE_DUMP_DIR");
    if(!dump.isEmpty())
      QCOMPARE(writeFolder(QString::fromLocal8Bit(dump), gen.rootName(), files), QString());
  }

  // Property and widget settings (as in RE Edit): written only when set, checked before generating
  void elementsSettings()
  {
    REInfo info = testInfo(DeviceType::studio_fx, 1);
    info.shortName = QStringLiteral("SetDev");
    info.productId = QStringLiteral("com.acmeaudio.SetDev");
    Element mode{ElementType::knob, QStringLiteral("Mode"), Panel::front, 300, 40, QString()};
    mode.uiName = QStringLiteral("Filter Mode");
    mode.steps = 3;
    mode.stepNames = QStringList{QStringLiteral("LP"), QStringLiteral("BP"), QStringLiteral("HP")};
    mode.defaultValue = 1;
    mode.persistence = QStringLiteral("song");
    mode.tooltipPosition = QStringLiteral("top");
    mode.tooltipTemplate = QStringLiteral("^0");
    mode.showRemoteBox = false;
    Element cutoff{ElementType::slider, QStringLiteral("Cutoff"), Panel::front, 600, 20, QString()};
    cutoff.uiType = QStringLiteral("linear");
    cutoff.minValue = 20;
    cutoff.maxValue = 20000;
    cutoff.unit = QStringLiteral("Hz");
    cutoff.defaultValue = 10010;
    cutoff.orientation = QStringLiteral("horizontal");
    cutoff.inverted = true;
    cutoff.handleSize = 30;
    Element on{ElementType::toggle_button, QStringLiteral("On"), Panel::front, 1500, 40, QString()};
    on.defaultValue = 1;
    on.showAutomationRect = false;
    Element logo{ElementType::decal, QStringLiteral("Logo"), Panel::front, 2000, 40, QString()};
    logo.blendMode = QStringLiteral("luminance");
    info.elements << mode << cutoff << on << logo;

    Generator gen(info);
    QVERIFY2(gen.elementErrors().isEmpty(), qPrintable(gen.elementErrors().join(u'\n')));
    const auto files = gen.generateFiles();
    QMap<QString, QString> byPath;
    for(const auto &f: files)
      byPath.insert(f.path, QString::fromUtf8(f.content));
    const QString mb = byPath.value(QStringLiteral("motherboard_def.lua"));
    const QString hd = byPath.value(QStringLiteral("GUI2D/hdgui_2D.lua"));
    const QString tx = byPath.value(QStringLiteral("Resources/English/texts.lua"));
    QVERIFY2(mb.contains(QStringLiteral("documentOwnerProperties[\"Mode\"] = jbox.number {\n  default = 1,\n  steps = 3,\n"
                                        "  persistence = \"song\",\n  ui_name = jbox.ui_text(\"Mode ui_name\"),\n"
                                        "  ui_type = jbox.ui_selector({ jbox.ui_text(\"Mode step 1\"), jbox.ui_text(\"Mode step 2\"), "
                                        "jbox.ui_text(\"Mode step 3\") })\n}")),
             qPrintable(mb));
    QVERIFY2(mb.contains(QStringLiteral("documentOwnerProperties[\"Cutoff\"] = jbox.number {\n  default = 0.5,\n"
                                        "  ui_name = jbox.ui_text(\"Cutoff ui_name\"),\n"
                                        "  ui_type = jbox.ui_linear({ min = 20, max = 20000, units = { { decimals = 0, unit = "
                                        "{ template = jbox.ui_text(\"Cutoff unit\") } } } })\n}")),
             qPrintable(mb));
    QVERIFY(mb.contains(QStringLiteral("documentOwnerProperties[\"On\"] = jbox.boolean {\n  default = true,\n")));
    QVERIFY2(hd.contains(QStringLiteral("  value = \"/custom_properties/Mode\",\n  tooltip_position = \"top\",\n"
                                        "  tooltip_template = jbox.ui_text(\"Mode tooltip\"),\n  show_remote_box = false\n}")),
             qPrintable(hd));
    QVERIFY(hd.contains(QStringLiteral("  value = \"/custom_properties/Cutoff\",\n  orientation = \"horizontal\",\n"
                                       "  inverted = true,\n  handle_size = 30\n}")));
    QVERIFY(hd.contains(QStringLiteral("  value = \"/custom_properties/On\",\n  show_automation_rect = false\n}")));
    QVERIFY(hd.contains(QStringLiteral("jbox.static_decoration {\n  graphics = {\n    node = \"Logo\",\n  },\n  blend_mode = \"luminance\"\n}")));
    QVERIFY(tx.contains(QStringLiteral("[\"Mode ui_name\"] = \"Filter Mode\"")));
    QVERIFY(tx.contains(QStringLiteral("[\"Mode step 2\"] = \"BP\"")));
    QVERIFY(tx.contains(QStringLiteral("[\"Cutoff unit\"] = \"^0 Hz\"")));
    QVERIFY(tx.contains(QStringLiteral("[\"Mode tooltip\"] = \"^0\"")));

    // round trip
    QTemporaryDir dir;
    const QString root = dir.filePath(gen.rootName());
    QCOMPARE(updateFolder(root, files, {}, projectFileContent(info, gen, files)).error, QString());
    auto opened = openProject(root, nullptr);
    QVERIFY(opened);
    for(int i = 0; i < info.elements.size(); i++)
      QVERIFY2(opened->info.elements[i] == info.elements[i], qPrintable(info.elements[i].name));

    // checks
    auto problem = [&](const std::function<void(Element &)> &change, int index, const QString &expected) {
      REInfo bad = info;
      change(bad.elements[index]);
      const QString errors = Generator(bad).elementErrors().join(u' ');
      return errors.contains(expected) ? QString() : QStringLiteral("expected '%1' in '%2'").arg(expected, errors);
    };
    QCOMPARE(problem([](Element &e) { e.defaultValue = 5; }, 0, QStringLiteral("default step must be 0 to 2")), QString());
    QCOMPARE(problem([](Element &e) { e.stepNames.removeLast(); }, 0, QStringLiteral("2 step names for 3 steps")), QString());
    QCOMPARE(problem([](Element &e) { e.steps = 1; }, 0, QStringLiteral("steps must be 0")), QString());
    QCOMPARE(problem([](Element &e) { e.maxValue = 10; }, 1, QStringLiteral("maximum must be more")), QString());
    QCOMPARE(problem([](Element &e) { e.defaultValue = 1; }, 1, QStringLiteral("outside 20 to 20000")), QString());
    QCOMPARE(problem([](Element &e) { e.uiName = QStringLiteral("a \"b\""); }, 2, QStringLiteral("quotes")), QString());
    QCOMPARE(problem([](Element &e) { e.defaultValue = 0.5; }, 2, QStringLiteral("off (0) or on (1)")), QString());

    const QByteArray dump = qgetenv("RECREATE_DUMP_DIR");
    if(!dump.isEmpty())
      QCOMPARE(writeFolder(QString::fromLocal8Bit(dump), gen.rootName(), files), QString());
  }

  // Labels next to the template's jacks (an option: off gives the web form's files)
  void jackLabels_data()
  {
    QTest::addColumn<int>("type");
    QTest::newRow("effect") << int(DeviceType::studio_fx);
    QTest::newRow("instrument") << int(DeviceType::instrument);
  }
  void jackLabels()
  {
    QFETCH(int, type);
    REInfo info = testInfo(DeviceType(type), 1);
    info.shortName = QStringLiteral("JackDev");
    info.productId = QStringLiteral("com.acmeaudio.JackDev");
    info.labelJacks = true;
    Generator gen(info);
    const auto files = gen.generateFiles();
    QVERIFY2(gen.errors().isEmpty(), qPrintable(gen.errors().join(u'\n')));
    QMap<QString, QByteArray> byPath;
    for(const auto &f: files)
      byPath.insert(f.path, f.content);
    const QString d2d = QString::fromUtf8(byPath.value(QStringLiteral("GUI2D/device_2D.lua")));
    const QString tx = QString::fromUtf8(byPath.value(QStringLiteral("Resources/English/texts.lua")));
    // L / R over the top row only
    QStringList labels{QStringLiteral("MainOutLabel")};
    if(DeviceType(type) == DeviceType::studio_fx)
      labels << QStringLiteral("MainInLeftLabel") << QStringLiteral("MainInRightLabel") << QStringLiteral("MainInLabel");
    else
      labels << QStringLiteral("MainOutLeftLabel") << QStringLiteral("MainOutRightLabel");
    for(const auto &l: labels)
    {
      QVERIFY2(d2d.contains(QStringLiteral("back[\"%1\"] = {").arg(l)), qPrintable(l));
      QImage img;
      QVERIFY2(img.loadFromData(byPath.value(QStringLiteral("GUI2D/%1.png").arg(l))), qPrintable(l));
      QCOMPARE(img.width() % 5, 0);
      QCOMPARE(img.height() % 5, 0);
    }
    QVERIFY(tx.contains(QStringLiteral("[\"MainOutLeft ui_name\"] = \"Main Out Left\"")));
    QVERIFY(!tx.contains(QStringLiteral("TBD")));

    // the labels are on the panel and clear of the jacks
    const QImage back = gen.panelPreview(Panel::back, false);
    QVERIFY(!back.isNull());

    // off: no labels, TBD names (as the web form)
    info.labelJacks = false;
    for(const auto &f: Generator(info).generateFiles())
    {
      QVERIFY(!f.path.contains(QStringLiteral("Label")));
      if(f.path == QStringLiteral("Resources/English/texts.lua"))
        QVERIFY(f.content.contains("TBD"));
    }

    // remembered in RECreate.json
    QTemporaryDir dir;
    info.labelJacks = true;
    const QString root = dir.filePath(gen.rootName());
    QCOMPARE(updateFolder(root, files, {}, projectFileContent(info, gen, files)).error, QString());
    QVERIFY(openProject(root, nullptr)->info.labelJacks);

    const QByteArray dump = qgetenv("RECREATE_DUMP_DIR");
    if(!dump.isEmpty() && DeviceType(type) == DeviceType::studio_fx)
      QCOMPARE(writeFolder(QString::fromLocal8Bit(dump), gen.rootName(), files), QString());
  }

  // The template's widgets can be moved: their new place is in device_2D.lua and RECreate.json
  void templatePositions()
  {
    REInfo info = testInfo(DeviceType::studio_fx, 1);
    info.labelJacks = true;
    const auto home = Generator(info).templateWidgets(Panel::back);
    QPoint outLeft;
    for(const auto &t: home)
      if(t.node == QStringLiteral("MainOutLeft"))
        outLeft = t.pos;
    QVERIFY(!outLeft.isNull());

    info.templatePositions.insert(QStringLiteral("back/MainOutLeft"), QPoint(300, 100));
    info.templatePositions.insert(QStringLiteral("back/MainOutLabel"), QPoint(100, 110));
    Generator gen(info);
    QVERIFY2(gen.elementErrors().isEmpty(), qPrintable(gen.elementErrors().join(u'\n')));
    const auto files = gen.generateFiles();
    QString d2d;
    for(const auto &f: files)
      if(f.path == QStringLiteral("GUI2D/device_2D.lua"))
        d2d = QString::fromUtf8(f.content);
    QVERIFY2(d2d.contains(QStringLiteral("back[\"MainOutLeft\"] = { offset = { 300, 100 }, ")), qPrintable(d2d));
    QVERIFY(d2d.contains(QStringLiteral("back[\"MainOutLabel\"] = { offset = { 100, 110 }, ")));
    for(const auto &t: gen.templateWidgets(Panel::back))
      if(t.node == QStringLiteral("MainOutLeft"))
      {
        QCOMPARE(t.pos, QPoint(300, 100));
        QCOMPARE(t.home, outLeft);
      }

    // off the panel: a problem
    REInfo bad = info;
    bad.templatePositions.insert(QStringLiteral("back/MainOutLeft"), QPoint(5000, 100));
    QVERIFY(Generator(bad).elementErrors().join(u' ').contains(QStringLiteral("MainOutLeft: does not fit")));

    // remembered
    QTemporaryDir dir;
    const QString root = dir.filePath(gen.rootName());
    QCOMPARE(updateFolder(root, files, {}, projectFileContent(info, gen, files)).error, QString());
    QCOMPARE(openProject(root, nullptr)->info.templatePositions, info.templatePositions);
  }

  void elementsResized()
  {
    REInfo info = testInfo(DeviceType::studio_fx, 1);
    Element knob{ElementType::knob, QStringLiteral("Small"), Panel::front, 100, 100, QString()};
    knob.width = 90;
    knob.height = 100;
    Element same{ElementType::knob, QStringLiteral("Big"), Panel::front, 400, 100, QString()};
    info.elements << knob << same;
    Generator gen(info);
    QMap<QString, QByteArray> files;
    for(const auto &f: gen.generateFiles())
      files.insert(f.path, f.content);
    QVERIFY2(gen.errors().isEmpty(), qPrintable(gen.errors().join(u'\n')));
    QVERIFY(files.contains(QStringLiteral("GUI2D/Knob_01_90x100_63frames.png")));
    QVERIFY(files.contains(QStringLiteral("GUI2D/Knob_01_63frames.png")));  // the full size one is still used
    QImage small;
    QVERIFY(small.loadFromData(files.value(QStringLiteral("GUI2D/Knob_01_90x100_63frames.png"))));
    QCOMPARE(small.size(), QSize(90, 100 * 63));
    const QByteArray d2d = files.value(QStringLiteral("GUI2D/device_2D.lua"));
    QVERIFY(d2d.contains("front[\"Small\"] = { offset = { 100, 100 }, { path = \"Knob_01_90x100_63frames\", frames = 63 } }"));
    QVERIFY(files.value(QStringLiteral("GUI2D/gui_2D.cmake")).contains("Knob_01_90x100_63frames.png"));
    QCOMPARE(gen.elementImageKey(QStringLiteral("Small")), QStringLiteral("Knob_01_90x100_63frames"));
    // same bytes every time
    Generator again(info);
    for(const auto &f: again.generateFiles())
      if(f.path.contains(QStringLiteral("90x100")))
        QCOMPARE(f.content, files.value(f.path));
    // sockets are not resized
    QCOMPARE(resizedImageKey(QStringLiteral("Logo"), 10, 20), QStringLiteral("Logo_10x20"));
    QVERIFY(!isResizable(ElementType::cv_input));
  }

  void elementNames()
  {
    QCOMPARE(numFramesFromFileName(QStringLiteral("Knob_01_63frames.png")), 63);
    QCOMPARE(numFramesFromFileName(QStringLiteral("/a/b/Lamp_2_frames.png")), 2);
    QCOMPARE(numFramesFromFileName(QStringLiteral("Logo.png")), 1);
    QCOMPARE(imageKey(QStringLiteral("/a/Knob_01_63frames.png")), QStringLiteral("Knob_01_63frames"));
    QList<Element> l{Element{ElementType::knob, QStringLiteral("Knob1"), Panel::front, 0, 0, QString()}};
    QCOMPARE(nextElementName(ElementType::knob, l), QStringLiteral("Knob2"));
    QCOMPARE(nextElementName(ElementType::cv_input, l), QStringLiteral("CVIn1"));
  }

  // A project written with RECreate.json reopens with the same form and elements, and regenerates the same files
  void reopenProject()
  {
    QTemporaryDir dir;
    REInfo info = elementsInfo();
    QImage img(60, 120, QImage::Format_ARGB32);
    img.fill(Qt::green);
    const QString lamp = dir.filePath(QStringLiteral("Lamp_2frames.png"));
    QVERIFY(img.save(lamp));
    info.elements << Element{ElementType::toggle_button, QStringLiteral("Lamp"), Panel::front, 2000, 100, lamp};

    Generator gen(info);
    const auto files = gen.generateFiles();
    QVERIFY(gen.errors().isEmpty());
    const QString root = dir.filePath(gen.rootName());
    QCOMPARE(updateFolder(root, files, {}, projectFileContent(info, gen, files)).error, QString());
    QVERIFY(QFile::exists(root + QStringLiteral("/RECreate.json")));
    QVERIFY(QFile::exists(root + QStringLiteral("/GUI2D/Lamp_2frames.png")));

    QString error;
    auto opened = openProject(root, &error);
    QVERIFY2(opened, qPrintable(error));
    QVERIFY(opened->hasProjectFile);
    QCOMPARE(opened->info.longName, info.longName);
    QVERIFY(opened->info.type == info.type);
    QCOMPARE(opened->info.sizeInU, info.sizeInU);
    QCOMPARE(opened->info.elements.size(), info.elements.size());
    // images now come from the copy in the project
    QCOMPARE(opened->info.elements.last().image, QDir::cleanPath(root + QStringLiteral("/GUI2D/Lamp_2frames.png")));
    QVERIFY(opened->info.elements.first().image.isEmpty());  // default image

    // same files again: nothing to write
    Generator again(opened->info);
    const auto files2 = again.generateFiles();
    QVERIFY(again.errors().isEmpty());
    const auto r = updateFolder(root, files2, opened->hashes, projectFileContent(opened->info, again, files2));
    QCOMPARE(r.error, QString());
    QVERIFY2(r.written.isEmpty() || (r.written.size() == 0), qPrintable(r.written.join(u',')));
    QVERIFY(r.kept.isEmpty());
  }

  // Instructions and overview: kept in RECreate.json and the build sheet, never in the generated files
  void buildSheet()
  {
    REInfo info = elementsInfo();
    const auto plain = Generator(info).generateFiles();
    info.overview = QStringLiteral("A gain stage.");
    info.elements[0].notes = QStringLiteral("Gain from -inf to +6 dB.\nLog | taper, \"smooth\"");
    Generator gen(info);
    const auto files = gen.generateFiles();
    QCOMPARE(files.size(), plain.size());
    for(int i = 0; i < files.size(); i++)
      QVERIFY2(files[i].content == plain[i].content, qPrintable(files[i].path));

    const QString md = QString::fromUtf8(buildSheetMarkdown(info, &gen));
    QVERIFY(md.contains(QStringLiteral("## Overview\n\nA gain stage.")));
    QVERIFY(md.contains(QStringLiteral("## Front panel\n\n| Element | Instructions |")));
    QVERIFY2(md.contains(QStringLiteral("| **%1**<br>").arg(info.elements[0].name)), qPrintable(md));
    QVERIFY2(md.contains(QStringLiteral("Gain from -inf to +6 dB.<br>Log \\| taper, \"smooth\" |")), qPrintable(md));
    QVERIFY(md.contains(QStringLiteral("/custom_properties/") + info.elements[0].name));
    QVERIFY(md.contains(QStringLiteral("## Back panel")));

    const QByteArray csvBytes = buildSheetCsv(info);
    QVERIFY(csvBytes.startsWith("\xEF\xBB\xBF"));
    const QString csv = QString::fromUtf8(csvBytes.mid(3));
    QVERIFY(csv.startsWith(QStringLiteral("Panel,Element,Type,X,Y,Width,Height,Motherboard path,Instructions\r\n")));
    QVERIFY2(csv.contains(QStringLiteral(",\"Gain from -inf to +6 dB.\nLog | taper, \"\"smooth\"\"\"\r\n")), qPrintable(csv));

    // round trip
    QTemporaryDir dir;
    const QString root = dir.filePath(gen.rootName());
    QCOMPARE(updateFolder(root, files, {}, projectFileContent(info, gen, files)).error, QString());
    auto opened = openProject(root, nullptr);
    QVERIFY(opened);
    QCOMPARE(opened->info.overview, info.overview);
    QCOMPARE(opened->info.elements[0].notes, info.elements[0].notes);
    QVERIFY(opened->info.elements[1].notes.isEmpty());
  }

  // Changing the size updates the files that were not edited, and keeps the ones that were
  void updateProjectKeepsEdits()
  {
    QTemporaryDir dir;
    REInfo info = testInfo(DeviceType::instrument, 1);
    info.elements << Element{ElementType::knob, QStringLiteral("Cutoff"), Panel::front, 400, 100, QString()};
    Generator gen(info);
    const auto files = gen.generateFiles();
    const QString root = dir.filePath(gen.rootName());
    QCOMPARE(updateFolder(root, files, {}, projectFileContent(info, gen, files)).error, QString());

    // the developer writes code in Device.cpp
    {
      QFile f(root + QStringLiteral("/src/cpp/Device.cpp"));
      QVERIFY(f.open(QIODevice::Append));
      f.write("\n// my DSP code\n");
    }

    auto opened = openProject(root, nullptr);
    QVERIFY(opened);
    opened->info.sizeInU = 3;
    opened->info.elements << Element{ElementType::cv_input, QStringLiteral("CutoffCV"), Panel::back, 400, 400, QString()};
    Generator gen3(opened->info);
    const auto files3 = gen3.generateFiles();
    QVERIFY2(gen3.errors().isEmpty(), qPrintable(gen3.errors().join(u'\n')));
    const auto r = updateFolder(root, files3, opened->hashes, projectFileContent(opened->info, gen3, files3));
    QCOMPARE(r.error, QString());
    QVERIFY(r.written.contains(QStringLiteral("info.lua")));
    QVERIFY(r.written.contains(QStringLiteral("GUI2D/hdgui_2D.lua")));
    QVERIFY(r.written.contains(QStringLiteral("GUI2D/Panel_front.png")));
    QVERIFY(r.written.contains(QStringLiteral("GUI2D/Cable_Attachment_CV_01_1frames.png")));
    QCOMPARE(r.kept, QStringList{QStringLiteral("src/cpp/Device.cpp")});
    {
      QFile f(root + QStringLiteral("/src/cpp/Device.cpp"));
      QVERIFY(f.open(QIODevice::ReadOnly));
      QVERIFY(f.readAll().contains("my DSP code"));  // untouched
      QFile n(root + QStringLiteral("/src/cpp/Device.cpp.recreate-new"));
      QVERIFY(n.open(QIODevice::ReadOnly));
      QVERIFY(n.readAll().contains("fCutoffCV"));
    }
    {
      QFile f(root + QStringLiteral("/info.lua"));
      QVERIFY(f.open(QIODevice::ReadOnly));
      QVERIFY(f.readAll().contains("device_height_ru = 3"));
    }
    QCOMPARE(QImage(root + QStringLiteral("/GUI2D/Panel_front.png")).height(), 3 * 345);
  }

  // A project from the web form (no RECreate.json) opens from info.lua; unchanged files can be updated
  void openWebFormProject()
  {
    QTemporaryDir dir;
    const REInfo info = testInfo(DeviceType::studio_fx, 2);
    Generator gen(info);
    const auto files = gen.generateFiles();
    QCOMPARE(writeFolder(dir.path(), gen.rootName(), files), QString());
    const QString root = dir.filePath(gen.rootName());
    QString error;
    auto opened = openProject(root, &error);
    QVERIFY2(opened, qPrintable(error));
    QVERIFY(!opened->hasProjectFile);
    QCOMPARE(opened->info.longName, info.longName);
    QCOMPARE(opened->info.manufacturer, info.manufacturer);
    QCOMPARE(opened->info.mediumName, info.mediumName);
    QCOMPARE(opened->info.shortName, info.shortName);
    QCOMPARE(opened->info.productId, info.productId);
    QCOMPARE(opened->info.version, info.version);
    QVERIFY(opened->info.type == info.type);
    QCOMPARE(opened->info.sizeInU, 2);
    QVERIFY(!openProject(dir.path(), &error));  // not a project
  }

  void zipLayout()
  {
    Generator gen(testInfo(DeviceType::studio_fx, 1));
    const auto files = gen.generateFiles();
    QTemporaryDir dir;
    const QString zipPath = dir.filePath(QStringLiteral("out.zip"));
    QCOMPARE(writeZip(zipPath, gen.rootName(), files), QString());

    mz_zip_archive zip{};
    QVERIFY(mz_zip_reader_init_file(&zip, QFile::encodeName(zipPath).constData(), 0));
    QCOMPARE(int(mz_zip_reader_get_num_files(&zip)), files.size());
    bool sawConfigure = false;
    for(mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); i++)
    {
      mz_zip_archive_file_stat st;
      QVERIFY(mz_zip_reader_file_stat(&zip, i, &st));
      const QString name = QString::fromUtf8(st.m_filename);
      QVERIFY(name.startsWith(QStringLiteral("com.acmeaudio.TestDev-plugin/")));
      const mz_uint32 mode = st.m_external_attr >> 16;
      if(name.endsWith(QStringLiteral("/configure.py")))
      {
        sawConfigure = true;
        QCOMPARE(mode, mz_uint32(0100755));
      }
      else
        QCOMPARE(mode, mz_uint32(0100644));
    }
    QVERIFY(sawConfigure);
    mz_zip_reader_end(&zip);
  }

  void folderOutput()
  {
    Generator gen(testInfo(DeviceType::note_player, 2));
    const auto files = gen.generateFiles();
    QTemporaryDir dir;
    QCOMPARE(writeFolder(dir.path(), gen.rootName(), files), QString());
    const QString root = dir.filePath(gen.rootName());
    QVERIFY(QFile::exists(root + QStringLiteral("/GUI2D/Panel_front.png")));
    QVERIFY(!QFile::exists(root + QStringLiteral("/GUI2D/Panel_folded_front.png")));
    QVERIFY(QFileInfo(root + QStringLiteral("/configure.py")).isExecutable());
    // refuses to overwrite
    QVERIFY(!writeFolder(dir.path(), gen.rootName(), files).isEmpty());
  }
};

QTEST_MAIN(TestGenerator)
#include "test_generator.moc"
