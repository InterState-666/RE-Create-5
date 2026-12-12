#include "Jacks.h"

#include <QRegularExpression>

namespace recreate {

bool isAudioJack(ElementType t) { return t == ElementType::audio_input || t == ElementType::audio_output; }
bool isInputJack(ElementType t) { return t == ElementType::audio_input || t == ElementType::cv_input; }

namespace {
// the name without a direction typed by hand ("Gate In" -> "Gate"), which the suffix says
QString baseName(QString name)
{
  static const QRegularExpression kDirection(QStringLiteral("^(.*[a-z0-9 _])(?:In|Input|Out|Output)$"));
  name = name.simplified();
  const auto m = kDirection.match(name);
  if(m.hasMatch())
    name = m.captured(1);
  while(name.endsWith(u' ') || name.endsWith(u'_'))
    name.chop(1);
  return name;
}

// "side chain" -> "SideChain"
QString identifier(const QString &name)
{
  QString out;
  bool upper = true;
  for(const QChar c: name)
  {
    if((c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || (c >= u'0' && c <= u'9') || c == u'_')
    {
      out += upper ? c.toUpper() : c;
      upper = false;
    }
    else
      upper = true;
  }
  return out;
}
} // namespace

QString jackNameProblem(const QString &name)
{
  if(name.trimmed().isEmpty())
    return {};
  const QString id = identifier(baseName(name));
  if(id.isEmpty() || !((id[0] >= u'A' && id[0] <= u'Z')))
    return QStringLiteral("The name must start with a letter.");
  if(name.contains(u'"') || name.contains(u'\\'))
    return QStringLiteral("The name cannot contain quotes or backslashes.");
  if(id.size() > 40)
    return QStringLiteral("The name must be 40 characters or fewer.");
  return {};
}

QList<Element> jackElements(const JackRequest &r, const QList<Element> &existing, const QStringList &reserved, const QString &image)
{
  const QString typed = baseName(r.name);
  const QString prefix = r.audio ? QStringLiteral("Audio") : QStringLiteral("CV");
  auto make = [&](int n) {
    // "Gate", "Gate 2"...; "CV 1", "CV 2"... without a name
    const QString ui = typed.isEmpty() ? QStringLiteral("%1 %2").arg(prefix).arg(n) : n > 1 ? QStringLiteral("%1 %2").arg(typed).arg(n) : typed;
    const QString group = identifier(ui);
    QList<Element> jacks;
    for(bool input: {true, false})
    {
      if(!(input ? r.input : r.output))
        continue;
      const QString direction = input ? QStringLiteral("Input") : QStringLiteral("Output");
      for(const QString &channel: r.audio && r.stereo ? QStringList{QStringLiteral("left"), QStringLiteral("right")} : QStringList{QString()})
      {
        Element e;
        e.type = r.audio ? (input ? ElementType::audio_input : ElementType::audio_output)
                         : (input ? ElementType::cv_input : ElementType::cv_output);
        e.panel = Panel::back;
        e.image = image;
        e.jackGroup = group;
        e.channel = channel;
        const QString side = channel.isEmpty() ? QString() : channel == QStringLiteral("left") ? QStringLiteral("Left") : QStringLiteral("Right");
        e.name = group + direction + side;
        e.uiName = ui + u' ' + direction + (side.isEmpty() ? QString() : u' ' + side);
        jacks << e;
      }
    }
    return jacks;
  };
  for(int n = 1;; n++)
  {
    const auto jacks = make(n);
    bool used = jacks.isEmpty() ? false : reserved.contains(jacks.first().jackGroup);
    for(const auto &j: jacks)
    {
      used |= reserved.contains(j.name);
      for(const auto &e: existing)
        used |= e.name == j.name || e.jackGroup == j.jackGroup;
    }
    if(!used)
      return jacks;
  }
}

namespace {
// the only element for which match is true, -1 if none or several (a copied jack belongs to nothing)
template<typename F>
int only(const QList<Element> &elements, F match)
{
  int found = -1;
  for(int i = 0; i < elements.size(); i++)
    if(match(elements[i]))
    {
      if(found >= 0)
        return -1;
      found = i;
    }
  return found;
}
} // namespace

int stereoPartner(const QList<Element> &elements, int index)
{
  const Element e = elements.value(index);
  if(!isAudioJack(e.type) || e.jackGroup.isEmpty() || e.channel.isEmpty())
    return -1;
  auto side = [&](const QString &channel) {
    return only(elements, [&](const Element &o) { return o.type == e.type && o.jackGroup == e.jackGroup && o.channel == channel; });
  };
  const int left = side(QStringLiteral("left")), right = side(QStringLiteral("right"));
  if(left < 0 || right < 0)
    return -1;
  return index == left ? right : index == right ? left : -1;
}

int directionPartner(const QList<Element> &elements, int index)
{
  const Element e = elements.value(index);
  if(!isSocket(e.type) || e.jackGroup.isEmpty())
    return -1;
  return only(elements, [&](const Element &o) {
    return isSocket(o.type) && o.type != e.type && isAudioJack(o.type) == isAudioJack(e.type) && o.jackGroup == e.jackGroup &&
           o.channel == e.channel;
  });
}

} // namespace recreate
