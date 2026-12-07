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
