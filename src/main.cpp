#include "MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
  Q_INIT_RESOURCE(templates);
  QApplication app(argc, argv);
  QApplication::setOrganizationName(QStringLiteral("RE Create"));
  QApplication::setApplicationName(QStringLiteral("RE Create"));
  QApplication::setApplicationVersion(QStringLiteral(RECREATE_VERSION));

  QCommandLineParser parser;
  parser.addHelpOption();
  parser.addVersionOption();
  QCommandLineOption screenshot(QStringLiteral("screenshot"),
                                QStringLiteral("Fill the form with sample values, save a screenshot to <file> and quit."),
                                QStringLiteral("file"));
  parser.addOption(screenshot);
  parser.process(app);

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
