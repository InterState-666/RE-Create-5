// Form data for a Rack Extension and the rules the re-quickstart 5.0.0 form applies to it.
#pragma once

#include "Element.h"

#include <QMap>
#include <QPoint>

#include <QList>
#include <QString>
#include <QStringList>

namespace recreate {

enum class DeviceType { instrument, creative_fx, studio_fx, helper, note_player };

QString toString(DeviceType t);
bool deviceTypeFromString(const QString &s, DeviceType &out);
QString displayName(DeviceType t);
QList<DeviceType> allDeviceTypes();

// What the device does in Reason: notes, sequencer, patches (info.lua and the declarations that go with it)
struct DeviceOptions
{
  bool acceptsNotes = false;           // MIDI notes: accepts_notes, /note_states/*, note handlers in Device.cpp
  bool autoCreateTrack = false;        // a sequencer track is made with the device
  bool autoCreateNoteLane = false;     // ... with a note lane (devices that accept notes)
  bool performanceAutomation = false;  // automation can be recorded into note clips (devices that accept notes)
  QStringList controllers;             // keys of performanceControllers() (devices that accept notes)
  bool supportsPatches = false;        // patch display and browse buttons, Resources/Public/Default.repatch
  bool bypassSwitch = false;           // effects: the On / Off / Bypass switch on the front panels
  bool operator==(const DeviceOptions &o) const
  {
    return acceptsNotes == o.acceptsNotes && autoCreateTrack == o.autoCreateTrack && autoCreateNoteLane == o.autoCreateNoteLane &&
           performanceAutomation == o.performanceAutomation && controllers == o.controllers &&
           supportsPatches == o.supportsPatches && bypassSwitch == o.bypassSwitch;
  }
};

// MIDI performance controllers: the property, its jbox constructor and its name
struct PerformanceController
{
  QString key;          // "mod_wheel"
  QString property;     // "ModWheel", in /custom_properties
  QString constructor;  // "performance_modwheel"
  QString label;        // "Modulation wheel"
};
QList<PerformanceController> performanceControllers();

bool isEffect(DeviceType t);
// Options that mean something for a type (the form only shows these)
bool canChooseNotes(DeviceType t);     // not players: they always receive notes
bool canCreateTrack(DeviceType t);     // not players
bool canHaveAudioOutputs(DeviceType t);  // not players (SDK: audio inputs only)
// What a new device of this type starts with
DeviceOptions defaultOptions(DeviceType t);

struct REInfo
{
  QString longName;
  QString manufacturer;
  QString mediumName;
  QString shortName;
  QString productId;
  QString version = QStringLiteral("1.0.0d1");
  DeviceType type = DeviceType::studio_fx;
  int sizeInU = 1;
  QList<Element> elements;  // added to the panels (none: same project as the web form)
  bool labelJacks = false;  // labels next to the template's back panel jacks (and their names in Reason)
  // where the template's widgets were moved to: "<panel>/<node>" ("back/MainOutLeft") -> top left on the panel
  QMap<QString, QPoint> templatePositions;
  // false: the files of the re-quickstart web form as they are (jacks without C++, notes not delivered);
  // true (the app): options below, and every jack, note and property declared and wired in all the files
  bool wired = false;
  DeviceOptions options;
  QString overview;         // build sheet: what the device does (RECreate.json and BuildSheet.md only)
};

namespace limits {
constexpr int longName = 40;
constexpr int mediumName = 20;
constexpr int shortName = 10;
constexpr int minU = 1;
constexpr int maxU = 9;
}

// Auto-fill rules from the web form.
QString mediumNameFromLong(const QString &longName);
QString shortNameFromLong(const QString &longName);
// Empty string when shortName is empty (the web form then leaves product_id alone).
QString productIdFrom(const QString &manufacturer, const QString &shortName);

// The options as they are written for this type: those that do not apply are off (wired false: the web form's)
DeviceOptions effectiveOptions(const REInfo &info);
// true when the device gets /note_states (players always do)
bool receivesNotes(const REInfo &info);

// Validation. Returns one message per problem, empty when the info can be generated.
QStringList validate(const REInfo &info);

} // namespace recreate
