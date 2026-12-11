#include "BigIndicatorStyle.h"
#include "MainWindow.h"
#include "ProjectFile.h"
#include "ProjectWriter.h"

#include <QDir>
#include <cstdio>

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QTimer>

int main(int argc, char *argv[])
{
  Q_INIT_RESOURCE(templates);
  QApplication app(argc, argv);
  QApplication::setOrganizationName(QStringLiteral("RE Create"));
  QApplication::setApplicationName(QStringLiteral("RE Create"));
  QApplication::setApplicationVersion(QStringLiteral(RECREATE_VERSION));
  QApplication::setWindowIcon(QIcon(QStringLiteral(":/icon/RECreate.png")));
  // Button Designer's look: the native style with larger check boxes and radio buttons
  QApplication::setStyle(new BigIndicatorStyle);

  QCommandLineParser parser;
  parser.addHelpOption();
  parser.addVersionOption();
  QCommandLineOption screenshot(QStringLiteral("screenshot"),
                                QStringLiteral("Fill the form with sample values, save a screenshot to <file> and quit."),
                                QStringLiteral("file"));
  parser.addOption(screenshot);
  QCommandLineOption samples(QStringLiteral("sample-projects"),
                             QStringLiteral("Write one sample project per device type into <dir> and quit."),
                             QStringLiteral("dir"));
  parser.addOption(samples);
  QCommandLineOption elementsSample(QStringLiteral("elements-sample"),
                                    QStringLiteral("Write a sample studio effect with one element of each type into <dir> and quit."),
                                    QStringLiteral("dir"));
  parser.addOption(elementsSample);
  parser.addPositionalArgument(QStringLiteral("project"), QStringLiteral("Project folder to open (optional)."));
  parser.process(app);

  if(parser.isSet(elementsSample))
  {
    using namespace recreate;
    REInfo info;
    info.longName = QStringLiteral("Sample Elements Effect");
    info.manufacturer = QStringLiteral("RE Create");
    info.mediumName = mediumNameFromLong(info.longName);
    info.shortName = QStringLiteral("SmpElems");
    info.productId = productIdFrom(info.manufacturer, info.shortName);
    info.type = DeviceType::studio_fx;
    info.sizeInU = 2;
    info.labelJacks = true;
    auto add = [&info](ElementType t, const QString &name, Panel p, int x, int y) { info.elements << Element{t, name, p, x, y, QString()}; };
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
    // labels, a value display and property / widget settings
    {
      Element label{ElementType::label, QStringLiteral("GainLabel"), Panel::front, 430, 420, QString()};
      label.text = QStringLiteral("GAIN");
      Element display{ElementType::readout, QStringLiteral("GainDisplay"), Panel::front, 650, 420, QString()};
      display.target = QStringLiteral("Gain");
      info.elements << label << display;
      for(auto &e: info.elements)
      {
        if(e.name == QStringLiteral("Mix"))
        {
          e.uiName = QStringLiteral("Dry/Wet");
          e.uiType = QStringLiteral("linear");
          e.minValue = -24;
          e.maxValue = 12;
          e.unit = QStringLiteral("dB");
          e.decimals = 1;
          e.defaultValue = 0;
          e.tooltipPosition = QStringLiteral("top");
          e.tooltipTemplate = QStringLiteral("Mix ^0");
        }
        if(e.name == QStringLiteral("Bypass"))
        {
          e.defaultValue = 1;
          e.showAutomationRect = false;
        }
        if(e.name == QStringLiteral("Reset"))
        {
          e.persistence = QStringLiteral("none");
          e.showRemoteBox = false;
        }
      }
    }
    Generator gen(info);
    const auto files = gen.generateFiles();
    QString error = gen.errors().join(u' ');
    const QString root = QDir(parser.value(elementsSample)).filePath(gen.rootName());
    if(error.isEmpty())
      error = updateFolder(root, files, {}, projectFileContent(info, gen, files)).error;
    std::printf("%s %s\n", qPrintable(root), error.isEmpty() ? "OK" : qPrintable(error));
    return error.isEmpty() ? 0 : 1;
  }

  if(parser.isSet(samples))
  {
    const QString dir = parser.value(samples);
    QDir().mkpath(dir);
    int failures = 0;
    for(auto type: recreate::allDeviceTypes())
    {
      recreate::REInfo info;
      const QString t = recreate::toString(type);
      QString shortName = QStringLiteral("Smp") + t.left(1).toUpper() + t.mid(1, 5);
      shortName.remove(u'_');
      info.longName = QStringLiteral("Sample %1").arg(recreate::displayName(type));
      info.manufacturer = QStringLiteral("RE Create");
      info.mediumName = recreate::mediumNameFromLong(info.longName);
      info.shortName = shortName.left(10);
      info.productId = recreate::productIdFrom(info.manufacturer, info.shortName);
      info.type = type;
      info.sizeInU = type == recreate::DeviceType::note_player ? 1 : 2;
      recreate::Generator gen(info);
      const auto files = gen.generateFiles();
      QString error = gen.errors().join(u' ');
      if(error.isEmpty())
        error = recreate::writeFolder(dir, gen.rootName(), files);
      std::printf("%s %s\n", qPrintable(QDir(dir).filePath(gen.rootName())), error.isEmpty() ? "OK" : qPrintable(error));
      failures += error.isEmpty() ? 0 : 1;
    }
    return failures == 0 ? 0 : 1;
  }

  recreate::MainWindow w;
  w.show();
  if(!parser.positionalArguments().isEmpty())
    w.open(parser.positionalArguments().first());

  if(parser.isSet(screenshot))
  {
    w.fillSample();
    QTimer::singleShot(500, &w, [&w, path = parser.value(screenshot)] {
      w.grab().save(path);
      QApplication::quit();
    });
  }
  return QApplication::exec();
}
