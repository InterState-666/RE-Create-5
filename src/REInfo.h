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

// Validation. Returns one message per problem, empty when the info can be generated.
QStringList validate(const REInfo &info);

} // namespace recreate
