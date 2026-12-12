#include "REInfo.h"

#include <QRegularExpression>

namespace recreate {

QString toString(DeviceType t)
{
  switch(t)
  {
    case DeviceType::instrument: return QStringLiteral("instrument");
    case DeviceType::creative_fx: return QStringLiteral("creative_fx");
    case DeviceType::studio_fx: return QStringLiteral("studio_fx");
    case DeviceType::helper: return QStringLiteral("helper");
    case DeviceType::note_player: return QStringLiteral("note_player");
  }
  return {};
}

bool deviceTypeFromString(const QString &s, DeviceType &out)
{
  for(auto t: allDeviceTypes())
  {
    if(toString(t) == s)
    {
      out = t;
      return true;
    }
  }
  return false;
}

QString displayName(DeviceType t)
{
  switch(t)
  {
    case DeviceType::instrument: return QStringLiteral("Instrument");
    case DeviceType::creative_fx: return QStringLiteral("Creative FX");
    case DeviceType::studio_fx: return QStringLiteral("Studio FX");
    case DeviceType::helper: return QStringLiteral("Helper / Utility");
    case DeviceType::note_player: return QStringLiteral("Note Player");
  }
  return {};
}

QList<DeviceType> allDeviceTypes()
{
  return {DeviceType::instrument, DeviceType::creative_fx, DeviceType::studio_fx, DeviceType::helper,
          DeviceType::note_player};
}

QList<PerformanceController> performanceControllers()
{
  auto c = [](const char *key, const char *property, const char *constructor, const char *label) {
    return PerformanceController{QString::fromLatin1(key), QString::fromLatin1(property), QString::fromLatin1(constructor),
                                 QString::fromLatin1(label)};
  };
  return {c("pitch_bend", "PitchBend", "performance_pitchbend", "Pitch bend"),
          c("mod_wheel", "ModWheel", "performance_modwheel", "Mod wheel"),
          c("sustain_pedal", "SustainPedal", "performance_sustainpedal", "Sustain pedal"),
          c("expression", "Expression", "performance_expression", "Expression"),
          c("breath_control", "BreathControl", "performance_breathcontrol", "Breath control"),
          c("aftertouch", "Aftertouch", "performance_aftertouch", "Aftertouch")};
}

bool isEffect(DeviceType t) { return t == DeviceType::studio_fx || t == DeviceType::creative_fx; }
bool canChooseNotes(DeviceType t) { return t != DeviceType::note_player; }
bool canCreateTrack(DeviceType t) { return t != DeviceType::note_player; }
bool canHaveAudioOutputs(DeviceType t) { return t != DeviceType::note_player; }

DeviceOptions defaultOptions(DeviceType t)
{
  DeviceOptions o;
  if(t == DeviceType::instrument)
  {
    o.acceptsNotes = o.autoCreateTrack = o.autoCreateNoteLane = o.performanceAutomation = true;
    o.controllers = QStringList{QStringLiteral("pitch_bend"), QStringLiteral("mod_wheel")};
  }
  o.bypassSwitch = isEffect(t);
  return o;
}

DeviceOptions effectiveOptions(const REInfo &info)
{
  DeviceOptions o;
  if(!info.wired)
  {
    o.acceptsNotes = o.autoCreateTrack = o.autoCreateNoteLane = o.performanceAutomation = info.type == DeviceType::instrument;
    return o;
  }
  o = info.options;
  o.acceptsNotes &= canChooseNotes(info.type);
  o.autoCreateTrack &= canCreateTrack(info.type);
  o.autoCreateNoteLane &= o.acceptsNotes && o.autoCreateTrack;  // the lane is made in the track
  o.performanceAutomation &= o.acceptsNotes;
  QStringList controllers;  // in a fixed order
  if(o.acceptsNotes)
    for(const auto &c: performanceControllers())
      if(o.controllers.contains(c.key))
        controllers << c.key;
  o.controllers = controllers;
  o.bypassSwitch &= isEffect(info.type);
  return o;
}

bool receivesNotes(const REInfo &info)
{
  return info.wired && (info.type == DeviceType::note_player || effectiveOptions(info).acceptsNotes);
}

QString mediumNameFromLong(const QString &longName) { return longName.left(limits::mediumName); }
QString shortNameFromLong(const QString &longName) { return longName.left(limits::shortName); }

static const QRegularExpression kIllegalIdChars(QStringLiteral("[^A-Za-z0-9._]"));

QString productIdFrom(const QString &manufacturer, const QString &shortName)
{
  if(shortName.isEmpty())
    return {};
  QString m = manufacturer;
  m.remove(kIllegalIdChars);
  QString s = shortName;
  s.remove(kIllegalIdChars);
  return QStringLiteral("com.%1.%2").arg(m.toLower(), s);
}

static void checkText(QStringList &errors, const QString &label, const QString &value, int maxLength)
{
  if(value.isEmpty())
    errors << QStringLiteral("%1 is required.").arg(label);
  else if(maxLength > 0 && value.size() > maxLength)
    errors << QStringLiteral("%1 must be %2 characters or fewer.").arg(label).arg(maxLength);
  // values are pasted into Lua strings without escaping
  if(value.contains(u'"') || value.contains(u'\\') || value.contains(u'\n'))
    errors << QStringLiteral("%1 cannot contain quotes, backslashes or line breaks.").arg(label);
}

QStringList validate(const REInfo &info)
{
  QStringList errors;
  checkText(errors, QStringLiteral("Plugin Name (Long)"), info.longName, limits::longName);
  checkText(errors, QStringLiteral("Manufacturer"), info.manufacturer, 0);
  checkText(errors, QStringLiteral("Plugin Name (Medium)"), info.mediumName, limits::mediumName);
  checkText(errors, QStringLiteral("Plugin Name (Short)"), info.shortName, limits::shortName);

  if(info.productId.isEmpty())
    errors << QStringLiteral("Product identifier is required.");
  else
  {
    if(info.productId.contains(kIllegalIdChars))
      errors << QStringLiteral("Product identifier may only contain letters, digits, dots and underscores.");
    if(info.productId.startsWith(u'.') || info.productId.endsWith(u'.') || info.productId.contains(QStringLiteral("..")))
      errors << QStringLiteral("Product identifier must use reverse domain notation, e.g. com.acme.MyDevice.");
  }

  if(info.sizeInU < limits::minU || info.sizeInU > limits::maxU)
    errors << QStringLiteral("Device size must be between %1U and %2U.").arg(limits::minU).arg(limits::maxU);

  return errors;
}

} // namespace recreate
