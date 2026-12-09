#include "Element.h"

#include <QFileInfo>
#include <QImage>
#include <QRegularExpression>
#include <cstring>

namespace recreate {

QString toString(Panel p)
{
  switch(p)
  {
    case Panel::front: return QStringLiteral("front");
    case Panel::back: return QStringLiteral("back");
    case Panel::folded_front: return QStringLiteral("folded_front");
    case Panel::folded_back: return QStringLiteral("folded_back");
  }
  return {};
}

bool panelFromString(const QString &s, Panel &out)
{
  for(auto p: {Panel::front, Panel::back, Panel::folded_front, Panel::folded_back})
  {
    if(toString(p) == s)
    {
      out = p;
      return true;
    }
  }
  return false;
}

QList<ElementType> allElementTypes()
{
  return {ElementType::knob,      ElementType::toggle_button, ElementType::momentary_button, ElementType::slider,
          ElementType::cv_input,  ElementType::cv_output,     ElementType::audio_input,      ElementType::audio_output,
          ElementType::decal,     ElementType::background};
}

QString toString(ElementType t)
{
  switch(t)
  {
    case ElementType::knob: return QStringLiteral("knob");
    case ElementType::toggle_button: return QStringLiteral("toggle_button");
    case ElementType::momentary_button: return QStringLiteral("momentary_button");
    case ElementType::slider: return QStringLiteral("slider");
    case ElementType::cv_input: return QStringLiteral("cv_input");
    case ElementType::cv_output: return QStringLiteral("cv_output");
    case ElementType::audio_input: return QStringLiteral("audio_input");
    case ElementType::audio_output: return QStringLiteral("audio_output");
    case ElementType::decal: return QStringLiteral("decal");
    case ElementType::background: return QStringLiteral("background");
  }
  return {};
}

bool elementTypeFromString(const QString &s, ElementType &out)
{
  for(auto t: allElementTypes())
  {
    if(toString(t) == s)
    {
      out = t;
      return true;
    }
  }
  return false;
}

QString displayName(ElementType t)
{
  switch(t)
  {
    case ElementType::knob: return QStringLiteral("Knob");
    case ElementType::toggle_button: return QStringLiteral("Button (toggle)");
    case ElementType::momentary_button: return QStringLiteral("Button (momentary)");
    case ElementType::slider: return QStringLiteral("Slider");
    case ElementType::cv_input: return QStringLiteral("CV input socket");
    case ElementType::cv_output: return QStringLiteral("CV output socket");
    case ElementType::audio_input: return QStringLiteral("Audio input socket");
    case ElementType::audio_output: return QStringLiteral("Audio output socket");
    case ElementType::decal: return QStringLiteral("Panel decal");
    case ElementType::background: return QStringLiteral("Panel background");
  }
  return {};
}

bool hasProperty(ElementType t)
{
  switch(t)
  {
    case ElementType::knob:
    case ElementType::toggle_button:
    case ElementType::momentary_button:
    case ElementType::slider:
      return true;
    default:
      return false;
  }
}

bool isSocket(ElementType t)
{
  switch(t)
  {
    case ElementType::cv_input:
    case ElementType::cv_output:
    case ElementType::audio_input:
    case ElementType::audio_output:
      return true;
    default:
      return false;
  }
}

bool hasWidget(ElementType t) { return hasProperty(t) || isSocket(t); }

QString defaultNamePrefix(ElementType t)
{
  switch(t)
  {
    case ElementType::knob: return QStringLiteral("Knob");
    case ElementType::toggle_button:
    case ElementType::momentary_button: return QStringLiteral("Button");
    case ElementType::slider: return QStringLiteral("Slider");
    case ElementType::cv_input: return QStringLiteral("CVIn");
    case ElementType::cv_output: return QStringLiteral("CVOut");
    case ElementType::audio_input: return QStringLiteral("AudioIn");
    case ElementType::audio_output: return QStringLiteral("AudioOut");
    case ElementType::decal: return QStringLiteral("Decal");
    case ElementType::background: return QStringLiteral("Background");
  }
  return {};
}

QString defaultImage(ElementType t)
{
  switch(t)
  {
    case ElementType::knob: return QStringLiteral(":/elements/images/Knob_01_63frames.png");
    case ElementType::toggle_button:
    case ElementType::momentary_button: return QStringLiteral(":/elements/images/Button_01_2frames.png");
    case ElementType::slider: return QStringLiteral(":/elements/images/Fader_01_60frames.png");
    case ElementType::cv_input:
    case ElementType::cv_output: return QStringLiteral(":/elements/images/Cable_Attachment_CV_01_1frames.png");
    case ElementType::audio_input:
    case ElementType::audio_output: return QStringLiteral(":/plugin/images/BuiltIn/Cable_Attachment_Audio_01_1frames.png");
    case ElementType::decal: return QStringLiteral(":/plugin/images/BuiltIn/Placeholder.png");
    case ElementType::background: return {};
  }
  return {};
}

QString imageKey(const QString &path)
{
  QString name = QFileInfo(path).fileName();
  if(name.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive))
    name.chop(4);
  return name;
}

int numFramesFromFileName(const QString &fileName)
{
  static const QRegularExpression re(QStringLiteral("(\\d+)_?frames(\\.png)?$"), QRegularExpression::CaseInsensitiveOption);
  const auto m = re.match(fileName);
  if(!m.hasMatch())
    return 1;
  const int n = m.captured(1).toInt();
  return n > 0 ? n : 1;
}

ElementType elementTypeForWidget(const QString &w)
{
  if(w == QStringLiteral("analog_knob") || w == QStringLiteral("pitch_wheel") || w == QStringLiteral("zero_snap_knob"))
    return ElementType::knob;
  if(w == QStringLiteral("sequence_fader"))
    return ElementType::slider;
  if(w == QStringLiteral("toggle_button"))
    return ElementType::toggle_button;
  if(w == QStringLiteral("momentary_button"))
    return ElementType::momentary_button;
  if(w == QStringLiteral("cv_input_socket"))
    return ElementType::cv_input;
  if(w == QStringLiteral("cv_output_socket"))
    return ElementType::cv_output;
  if(w == QStringLiteral("audio_input_socket"))
    return ElementType::audio_input;
  if(w == QStringLiteral("audio_output_socket"))
    return ElementType::audio_output;
  if(w == QStringLiteral("panel_background"))
    return ElementType::background;
  return ElementType::decal;
}

bool isResizable(ElementType t) { return !isSocket(t) && t != ElementType::background; }

QString resizedImageKey(const QString &key, int width, int height)
{
  static const QRegularExpression re(QStringLiteral("^(.*?)(_?\\d+_?frames)$"), QRegularExpression::CaseInsensitiveOption);
  const QString size = QStringLiteral("_%1x%2").arg(width).arg(height);
  const auto m = re.match(key);
  return m.hasMatch() ? m.captured(1) + size + m.captured(2) : key + size;
}

QImage resizeFilmstrip(const QImage &strip, int frames, int width, int height)
{
  frames = qMax(1, frames);
  const int fh = strip.height() / frames;
  QImage out(width, height * frames, QImage::Format_ARGB32);
  out.fill(Qt::transparent);
  for(int i = 0; i < frames; i++)
  {
    const QImage frame = strip.copy(0, i * fh, strip.width(), fh)
                           .scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                           .convertToFormat(QImage::Format_ARGB32);
    for(int y = 0; y < height; y++)
      std::memcpy(out.scanLine(i * height + y), frame.constScanLine(y), size_t(width) * 4);
  }
  return out;
}

QString nextElementName(ElementType t, const QList<Element> &existing)
{
  const QString prefix = defaultNamePrefix(t);
  for(int i = 1;; i++)
  {
    const QString name = prefix + QString::number(i);
    bool used = false;
    for(const auto &e: existing)
      used |= e.name == name;
    if(!used)
      return name;
  }
}

} // namespace recreate
