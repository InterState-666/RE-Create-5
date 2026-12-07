#include "MainWindow.h"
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
  parser.process(app);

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
