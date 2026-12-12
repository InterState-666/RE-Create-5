#include "Element.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QImage>
#include <QRegularExpression>
#include <cmath>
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
          ElementType::option_strip,
          ElementType::cv_input,  ElementType::cv_output,     ElementType::audio_input,      ElementType::audio_output,
          ElementType::decal,     ElementType::background,    ElementType::label,            ElementType::readout};
}

QString toString(ElementType t)
{
  switch(t)
  {
    case ElementType::knob: return QStringLiteral("knob");
    case ElementType::toggle_button: return QStringLiteral("toggle_button");
    case ElementType::momentary_button: return QStringLiteral("momentary_button");
    case ElementType::slider: return QStringLiteral("slider");
    case ElementType::option_strip: return QStringLiteral("option_strip");
    case ElementType::cv_input: return QStringLiteral("cv_input");
    case ElementType::cv_output: return QStringLiteral("cv_output");
    case ElementType::audio_input: return QStringLiteral("audio_input");
    case ElementType::audio_output: return QStringLiteral("audio_output");
    case ElementType::decal: return QStringLiteral("decal");
    case ElementType::background: return QStringLiteral("background");
    case ElementType::label: return QStringLiteral("label");
    case ElementType::readout: return QStringLiteral("readout");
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
    case ElementType::option_strip: return QStringLiteral("Option strip (radio buttons)");
    case ElementType::cv_input: return QStringLiteral("CV input socket");
    case ElementType::cv_output: return QStringLiteral("CV output socket");
    case ElementType::audio_input: return QStringLiteral("Audio input socket");
    case ElementType::audio_output: return QStringLiteral("Audio output socket");
    case ElementType::decal: return QStringLiteral("Panel decal");
    case ElementType::background: return QStringLiteral("Panel background");
    case ElementType::label: return QStringLiteral("Label (static text)");
    case ElementType::readout: return QStringLiteral("Value display (dynamic text)");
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
    case ElementType::option_strip:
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
    case ElementType::option_strip: return QStringLiteral("Options");
    case ElementType::cv_input: return QStringLiteral("CVIn");
    case ElementType::cv_output: return QStringLiteral("CVOut");
    case ElementType::audio_input: return QStringLiteral("AudioIn");
    case ElementType::audio_output: return QStringLiteral("AudioOut");
    case ElementType::decal: return QStringLiteral("Decal");
    case ElementType::background: return QStringLiteral("Background");
    case ElementType::label: return QStringLiteral("Label");
    case ElementType::readout: return QStringLiteral("Display");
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
    case ElementType::option_strip: return QStringLiteral(":/elements/images/OptionStrip_01_4frames.png");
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

bool isResizable(ElementType t) { return !isSocket(t) && t != ElementType::background && t != ElementType::label; }

bool hasGeneratedImage(ElementType t) { return t == ElementType::label || t == ElementType::readout; }

bool canHaveLabel(ElementType t) { return hasProperty(t) || isSocket(t) || t == ElementType::readout; }

QStringList tooltipPositions()
{
  return {QStringLiteral("bottom_left"), QStringLiteral("bottom"), QStringLiteral("bottom_right"),
          QStringLiteral("right"),       QStringLiteral("top_right"), QStringLiteral("top"),
          QStringLiteral("top_left"),    QStringLiteral("left"),     QStringLiteral("no_tooltip")};
}

bool isNumber(ElementType t) { return t == ElementType::knob || t == ElementType::slider; }

QList<QPair<QString, QString>> settingsProblems(const Element &e)
{
  QList<QPair<QString, QString>> p;
  auto add = [&p](const char *field, const QString &msg) { p << qMakePair(QString::fromLatin1(field), msg); };
  if(e.uiName.size() > 64)
    add("uiName", QStringLiteral("the name shown in Reason is longer than 64 characters."));
  if(e.uiName.contains(u'"') || e.uiName.contains(u'\\'))
    add("uiName", QStringLiteral("the name shown in Reason cannot contain quotes or backslashes."));
  if(!e.persistence.isEmpty() && e.persistence != QStringLiteral("song") && e.persistence != QStringLiteral("none") &&
     e.persistence != QStringLiteral("patch"))
    add("persistence", QStringLiteral("unknown persistence %1.").arg(e.persistence));
  if(!e.tooltipPosition.isEmpty() && !tooltipPositions().contains(e.tooltipPosition))
    add("tooltipPosition", QStringLiteral("unknown tooltip position %1.").arg(e.tooltipPosition));
  if(e.tooltipTemplate.contains(u'"') || e.tooltipTemplate.contains(u'\\'))
    add("tooltipTemplate", QStringLiteral("the tooltip cannot contain quotes or backslashes."));
  if(!e.blendMode.isEmpty() && e.blendMode != QStringLiteral("normal") && e.blendMode != QStringLiteral("luminance"))
    add("blendMode", QStringLiteral("unknown blend mode %1.").arg(e.blendMode));

  if(isNumber(e.type))
  {
    if(e.steps == 1 || e.steps < 0 || e.steps > 128)
      add("steps", QStringLiteral("steps must be 0 (continuous) or 2 to 128."));
    else if(e.steps >= 2)
    {
      if(!e.stepNames.isEmpty() && e.stepNames.size() != e.steps)
        add("stepNames", QStringLiteral("%1 step names for %2 steps.").arg(e.stepNames.size()).arg(e.steps));
      for(const auto &n: e.stepNames)
        if(n.trimmed().isEmpty() || n.contains(u'"') || n.contains(u'\\'))
        {
          add("stepNames", QStringLiteral("step names cannot be empty or contain quotes or backslashes."));
          break;
        }
      if(e.defaultValue && (*e.defaultValue < 0 || *e.defaultValue > e.steps - 1 || *e.defaultValue != std::floor(*e.defaultValue)))
        add("defaultValue", QStringLiteral("the default step must be 0 to %1.").arg(e.steps - 1));
    }
    else if(e.uiType == QStringLiteral("linear"))
    {
      if(!(e.minValue < e.maxValue))
        add("maxValue", QStringLiteral("the maximum must be more than the minimum."));
      else if(e.defaultValue && (*e.defaultValue < e.minValue || *e.defaultValue > e.maxValue))
        add("defaultValue", QStringLiteral("the default %1 is outside %2 to %3.").arg(*e.defaultValue).arg(e.minValue).arg(e.maxValue));
      if(e.unit.contains(u'"') || e.unit.contains(u'\\') || e.unit.size() > 16)
        add("unit", QStringLiteral("the unit must be 16 characters at most, without quotes or backslashes."));
    }
    else
    {
      if(!e.uiType.isEmpty() && e.uiType != QStringLiteral("percent"))
        add("uiType", QStringLiteral("unknown display %1.").arg(e.uiType));
      if(e.defaultValue && (*e.defaultValue < 0 || *e.defaultValue > 100))
        add("defaultValue", QStringLiteral("the default %1 % is outside 0 to 100 %.").arg(*e.defaultValue));
    }
    if(e.decimals < 0 || e.decimals > 6)
      add("decimals", QStringLiteral("decimals must be 0 to 6."));
    if(e.type == ElementType::slider)
    {
      if(!e.orientation.isEmpty() && e.orientation != QStringLiteral("vertical") && e.orientation != QStringLiteral("horizontal"))
        add("orientation", QStringLiteral("unknown orientation %1.").arg(e.orientation));
      if(e.inset1 < 0 || e.inset2 < 0 || e.handleSize < 0)
        add("handleSize", QStringLiteral("handle insets and size cannot be negative."));
    }
  }
  else if(e.type == ElementType::option_strip)
  {
    if(e.steps != 0 && (e.steps < 2 || e.steps > kMaxStripOptions))
      add("steps", QStringLiteral("an option strip has 2 to %1 options.").arg(kMaxStripOptions));
    else if(e.steps > 0 && e.stepNames.size() > e.steps)
      add("stepNames", QStringLiteral("%1 option names for %2 options.").arg(e.stepNames.size()).arg(e.steps));
    for(const auto &n: e.stepNames)
      if(n.contains(u'"') || n.contains(u'\\'))
      {
        add("stepNames", QStringLiteral("option names cannot contain quotes or backslashes."));
        break;
      }
    const int last = (e.steps > 0 ? e.steps : kMaxStripOptions) - 1;
    if(e.defaultValue && (*e.defaultValue < 0 || *e.defaultValue > last || *e.defaultValue != std::floor(*e.defaultValue)))
      add("defaultValue", QStringLiteral("the default option must be 0 to %1.").arg(last));
    if(!e.orientation.isEmpty() && e.orientation != QStringLiteral("vertical") && e.orientation != QStringLiteral("horizontal"))
      add("orientation", QStringLiteral("unknown orientation %1.").arg(e.orientation));
  }
  else if(e.type == ElementType::toggle_button || e.type == ElementType::momentary_button)
  {
    if(e.defaultValue && *e.defaultValue != 0 && *e.defaultValue != 1)
      add("defaultValue", QStringLiteral("a button's default is off (0) or on (1)."));
  }
  return p;
}

QStringList displayFonts()
{
  // the SDK's text styles (as listed by RE Edit)
  QStringList fonts;
  for(const char *f: {"LCD font", "Bold LCD font", "Small LCD font", "Big bold LCD font", "Huge bold LCD font", "Label font",
                      "Small label font", "Arial small font", "Arial medium small font", "Arial medium font",
                      "Arial medium bold font", "Arial medium large font", "Arial medium large bold font",
                      "Arial large font", "Arial large bold font", "Arial medium large toolbar font"})
    fonts << QString::fromLatin1(f);
  return fonts;
}

namespace {
QColor colorOr(const QString &name, QColor fallback)
{
  const QColor c(name);
  return c.isValid() ? c : fallback;
}
} // namespace

QImage renderLabel(const Element &e)
{
  QFont f(QStringLiteral("Arial"));
  f.setStyleHint(QFont::SansSerif);
  f.setPixelSize(e.textSize > 0 ? e.textSize : kDefaultLabelSize);
  f.setBold(e.font == QStringLiteral("bold"));
  const QString text = e.text.isEmpty() ? e.name : e.text;
  const QFontMetrics fm(f);
  const QRect bounds = fm.boundingRect(QRect(0, 0, 4000, 4000), Qt::AlignLeft | Qt::AlignTop, text);
  // RE2DRender wants image sizes in multiples of 5 (hi-res pixels: 1 pixel at 1x)
  auto five = [](int v) { return qMax(5, (v + 4) / 5 * 5); };
  QImage img(five(bounds.width() + 4), five(bounds.height() + 2), QImage::Format_ARGB32);
  img.fill(Qt::transparent);
  QPainter p(&img);
  p.setRenderHint(QPainter::TextAntialiasing);
  p.setFont(f);
  p.setPen(colorOr(e.color, QColor(0xe6, 0xe6, 0xe6)));
  p.drawText(img.rect(), Qt::AlignCenter, text);
  return img;
}

QImage renderReadoutBackground(const Element &e)
{
  const int w = e.width > 0 ? e.width : kDefaultReadoutWidth;
  const int h = e.height > 0 ? e.height : kDefaultReadoutHeight;
  QImage img(w, h, QImage::Format_ARGB32);
  img.fill(Qt::transparent);
  QPainter p(&img);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(QColor(0x4a, 0x50, 0x4c), 3));
  p.setBrush(QColor(0x14, 0x18, 0x16));
  const double r = qMin(w, h) * 0.12;
  p.drawRoundedRect(QRectF(1.5, 1.5, w - 3, h - 3), r, r);
  return img;
}

QString Element::imagePath() const
{
  if(!hasGeneratedImage(type))
    return image.isEmpty() ? defaultImage(type) : image;
  // rendered once per look, into <temp>/recreate-generated/<hash>/<name>.png (the file name gives the image key)
  QByteArray id = QByteArrayLiteral("2:") + toString(type).toUtf8();  // bump when the drawing changes
  for(const auto &v: {name, text, color, font, QString::number(textSize), QString::number(width), QString::number(height)})
    id += '\0' + v.toUtf8();
  const QString hash = QString::fromLatin1(QCryptographicHash::hash(id, QCryptographicHash::Sha1).toHex().left(16));
  const QString dir = QDir(QDir::tempPath()).filePath(QStringLiteral("recreate-generated/") + hash);
  const QString path = QDir(dir).filePath((name.isEmpty() ? QStringLiteral("element") : name) + QStringLiteral(".png"));
  if(!QFileInfo::exists(path))
  {
    QDir().mkpath(dir);
    const QImage img = type == ElementType::label ? renderLabel(*this) : renderReadoutBackground(*this);
    img.save(path, "PNG");
  }
  return path;
}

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
