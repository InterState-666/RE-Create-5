// Generates the blank Rack Extension project, matching re-quickstart 2.0.5 (RE SDK 5.0.0).
#pragma once

#include "REInfo.h"

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>

namespace recreate {

enum class Panel { front, back, folded_front, folded_back };
QString toString(Panel p);

constexpr const char *kQuickstartVersion = "2.0.5";
constexpr const char *kSdkVersion = "5.0.0";

struct GeneratedFile
{
  QString path;        // relative to the project root, e.g. "GUI2D/device_2D.lua"
  QByteArray content;
  bool executable = false;
};

class Generator
{
public:
  // templateRoot: folder holding images/ and skeletons/ (defaults to the built-in resources)
  explicit Generator(REInfo info, QString templateRoot = QStringLiteral(":/plugin"));

  QList<Panel> availablePanels() const;
  int width() const;
  int height(Panel p) const;
  int railSize(Panel p) const;

  // Background image written to GUI2D/Panel_<panel>.png
  QImage panelImage(Panel p) const;
  // Background plus tape, sockets and placeholder, for on-screen preview
  QImage panelPreview(Panel p) const;

  // All files of the project, sorted by path. Empty with errors() set when generation fails.
  QList<GeneratedFile> generateFiles();
  QStringList errors() const { return fErrors; }

  // Name of the root folder / zip, e.g. "com.acme.Blank-plugin"
  QString rootName() const;

private:
  struct Widget
  {
    Panel panel;
    QString node;
    QString image;  // image key (file name without .png)
    int x = 0;
    int y = 0;
    QString hdgui;
  };
  struct Property
  {
    QString motherboard;
    QList<Widget> widgets;
    QStringList rtInputs;
    QList<QPair<QString, QString>> texts;
    QStringList images;
    bool pair = false;  // stereo pair: device2D / hdgui entries joined with trailing spaces
  };

  void build();
  QImage loadImage(const QString &key) const;
  QList<QPair<QString, QString>> tokens() const;

  REInfo fInfo;
  QString fRoot;
  QList<Property> fProps;
  QStringList fRouting;
  QStringList fErrors;
};

} // namespace recreate
