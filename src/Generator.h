// Generates the blank Rack Extension project, matching re-quickstart 2.0.5 (RE SDK 5.0.0).
#pragma once

#include "REInfo.h"

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QMap>
#include <QString>

namespace recreate {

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
  // Background plus tape, sockets and placeholder (and the elements unless withElements is false), for on-screen
  // preview; filmstrips show their first frame
  QImage panelPreview(Panel p, bool withElements = true, bool withTemplate = true) const;

  // The template's widgets (jacks, their labels, placeholder, device name), which can be moved
  struct TemplateWidget
  {
    QString id;     // "<panel>/<node>", the key of REInfo::templatePositions
    Panel panel;
    QString node;
    QImage image;   // first frame
    QPoint pos;     // where it is (moved or not)
    QPoint home;    // where the template puts it
  };
  QList<TemplateWidget> templateWidgets(Panel p) const;
  static QString templateId(Panel p, const QString &node);

  // Problems with the elements (also part of errors() after generateFiles)
  QStringList elementErrors() const { return fElementErrors; }

  // All files of the project, sorted by path. Empty with errors() set when generation fails.
  QList<GeneratedFile> generateFiles();
  QStringList errors() const { return fErrors; }

  // Image key (file name in GUI2D without .png) used by an element, empty if none / unknown
  QString elementImageKey(const QString &name) const { return fElementKeys.value(name); }

  // Every jack of the device, the template's and the added ones, as it is declared and wired
  struct Jack
  {
    QString name;          // node, and socket name
    QString uiName;        // in Reason
    ElementType type;
    QString channel;       // "left", "right" or empty (mono, CV)
    QString stereoWith;    // the other channel (a routing pair in motherboard_def.lua)
    QString pairedWith;    // the jack with the same name in the other direction
    bool fromTemplate = false;
    QString path() const { return QStringLiteral("/%1s/%2").arg(toString(type), name); }
  };
  QList<Jack> jacks() const { return fJacks; }
  // Names in use that are not elements (the template's jacks, reserved names)
  QStringList reservedNames() const { return fReserved; }

  const REInfo &info() const { return fInfo; }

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
    QString hdgui;  // empty for decals (device_2D.lua only)
    int frames = 1;
    int shown = 0;  // frame drawn in the previews
  };
  struct Property
  {
    QString motherboard;
    QList<Widget> widgets;
    QStringList rtInputs;
    QList<QPair<QString, QString>> texts;
    QStringList images;
    bool pair = false;  // stereo pair: device2D / hdgui entries joined with trailing spaces
    bool element = false;  // added by an element (not part of the template)
  };

  void build();
  void buildElements();
  void buildOptions();
  void buildWiredDevice();
  QByteArray defaultPatch() const;
  bool buildOptionStrip(const Element &e, const QString &path, QStringList &nodes, const QStringList &keys);
  QImage loadImage(const QString &key) const;
  QString imagePath(const QString &key) const;
  QList<QPair<QString, QString>> tokens() const;

  REInfo fInfo;
  QString fRoot;
  QList<Property> fProps;
  QStringList fRouting;
  DeviceOptions fOptions;
  QList<Jack> fJacks;
  QStringList fReserved;
  struct PatchValue { QString property, type, value; };
  QList<PatchValue> fPatchValues;  // Default.repatch
  QStringList fErrors;

  // elements
  QStringList fElementErrors;
  QMap<QString, QString> fImageSources;  // image key -> file of the images added by elements
  QMap<Panel, QString> fBackgrounds;     // panel -> file replacing the generated background
  QMap<QString, QString> fElementKeys;   // element name -> image key
  QMap<QString, QSize> fResized;         // image key -> frame size of a resized copy of fImageSources[key]
  mutable QMap<QString, QByteArray> fResizedPng;
  QMap<QString, QByteArray> fDrawn;      // image key -> image made by RE Create (the options of a strip)
  QStringList fKeptImages;               // image keys written to GUI2D but not used by Reason (the strips themselves)
  QByteArray imageBytes(const QString &key) const;
  QStringList fDisplayFunctions;  // display.lua
  QMap<QString, QPoint> fTemplateHome;  // template widget -> where the template puts it
  static QString jackUiName(const QString &node);
  QStringList fDeviceMembers, fDeviceInit, fDeviceRender;  // C++ stubs (Device.h / Device.cpp)
  QStringList fParams;                                     // wired: the values of the properties (struct Params)
  QString fDeviceMethods, fDeviceDefinitions, fDeviceHelpers, fDeviceState, fDeviceRead, fDeviceProcess, fDeviceWrite;
};

} // namespace recreate
