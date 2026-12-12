#include "OptionStrip.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QPainter>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace recreate {

namespace {

constexpr int kMaxFrames = kMaxStripOptions + 1;  // with the "nothing selected" frame

int ceil5(int v) { return qMax(5, (v + 4) / 5 * 5); }

QString fileStamp(const QString &path)
{
  const QFileInfo info(path);
  return QStringLiteral("%1|%2|%3").arg(path).arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size());
}

// frame i of a sheet
QRect frameRect(QSize sheet, int frames, bool sideBySide, int i)
{
  if(sideBySide)
    return {i * (sheet.width() / frames), 0, sheet.width() / frames, sheet.height()};
  return {0, i * (sheet.height() / frames), sheet.width(), sheet.height() / frames};
}

bool divides(QSize sheet, int frames, bool sideBySide)
{
  return frames > 0 && (sideBySide ? sheet.width() : sheet.height()) % frames == 0;
}

bool differs(QRgb a, QRgb b)
{
  constexpr int t = 24;
  return std::abs(qRed(a) - qRed(b)) > t || std::abs(qGreen(a) - qGreen(b)) > t || std::abs(qBlue(a) - qBlue(b)) > t ||
         std::abs(qAlpha(a) - qAlpha(b)) > t;
}

struct Found
{
  bool noneFrame = false;
  bool vertical = false;
  QList<QRect> buttons;  // what changes when each option is selected
};

// average color of r in the frame at origin
QColor average(const QImage &sheet, QPoint origin, const QRect &r)
{
  qint64 sum[4]{};
  for(int y = r.top(); y <= r.bottom(); y++)
  {
    auto l = reinterpret_cast<const QRgb *>(sheet.constScanLine(origin.y() + y)) + origin.x();
    for(int x = r.left(); x <= r.right(); x++)
    {
      sum[0] += qRed(l[x]);
      sum[1] += qGreen(l[x]);
      sum[2] += qBlue(l[x]);
      sum[3] += qAlpha(l[x]);
    }
  }
  const qint64 n = qint64(r.width()) * r.height();
  return QColor(int(sum[0] / n), int(sum[1] / n), int(sum[2] / n), int(sum[3] / n));
}

// Two options: both buttons differ between the two frames, so they are the two halves of what changes, with a gap, and
// they swap their looks (an on / off button with two lights changes both the same way)
std::optional<Found> findTwo(const QImage &sheet, const QRect &a, const QRect &b)
{
  QList<bool> cols(a.width()), rows(a.height());
  for(int y = 0; y < a.height(); y++)
  {
    auto la = reinterpret_cast<const QRgb *>(sheet.constScanLine(a.y() + y)) + a.x();
    auto lb = reinterpret_cast<const QRgb *>(sheet.constScanLine(b.y() + y)) + b.x();
    for(int x = 0; x < a.width(); x++)
      if(differs(la[x], lb[x]))
        cols[x] = rows[y] = true;
  }
  if(!cols.contains(true))
    return std::nullopt;
  const QRect box(QPoint(int(cols.indexOf(true)), int(rows.indexOf(true))), QPoint(int(cols.lastIndexOf(true)), int(rows.lastIndexOf(true))));
  for(const bool vertical: {box.height() > box.width(), box.height() <= box.width()})
  {
    const auto &used = vertical ? rows : cols;
    const int first = vertical ? box.top() : box.left(), last = vertical ? box.bottom() : box.right();
    const int mid = (first + last) / 2;
    if(used[mid])
      continue;
    int lo = mid, hi = mid;
    while(!used[lo - 1])
      lo--;
    while(!used[hi + 1])
      hi++;
    Found f;
    f.vertical = vertical;
    if(vertical)
      f.buttons << QRect(QPoint(box.left(), first), QPoint(box.right(), lo - 1)) << QRect(QPoint(box.left(), hi + 1), QPoint(box.right(), last));
    else
      f.buttons << QRect(QPoint(first, box.top()), QPoint(lo - 1, box.bottom())) << QRect(QPoint(hi + 1, box.top()), QPoint(last, box.bottom()));
    const QRect &one = f.buttons[0], &two = f.buttons[1];
    const int l1 = vertical ? one.height() : one.width(), l2 = vertical ? two.height() : two.width();
    const QColor on1 = average(sheet, a.topLeft(), one), off1 = average(sheet, b.topLeft(), one);
    const QColor off2 = average(sheet, a.topLeft(), two), on2 = average(sheet, b.topLeft(), two);
    auto distance = [](const QColor &c, const QColor &d) {
      return std::abs(c.red() - d.red()) + std::abs(c.green() - d.green()) + std::abs(c.blue() - d.blue()) + std::abs(c.alpha() - d.alpha());
    };
    const int change = qMin(distance(on1, off1), distance(on2, off2));
    if(std::abs(l1 - l2) > qMax(l1, l2) / 4 || change < 12 || distance(on1, on2) > change / 2 || distance(off1, off2) > change / 2)
      continue;
    return f;
  }
  return std::nullopt;
}

// sheet: ARGB32 premultiplied
std::optional<Found> findButtons(const QImage &sheet, int frames, bool sideBySide)
{
  if(frames < 2 || frames > kMaxFrames || !divides(sheet.size(), frames, sideBySide))
    return std::nullopt;
  const QSize fs = frameRect(sheet.size(), frames, sideBySide, 0).size();
  if(fs.width() < 5 || fs.height() < 5)
    return std::nullopt;
  if(frames == 2)
    return findTwo(sheet, frameRect(sheet.size(), 2, sideBySide, 0), frameRect(sheet.size(), 2, sideBySide, 1));

  // where each frame differs from every other one: the button only it selects (large images: not every pixel)
  const int step = qMax(1, int(std::sqrt(double(fs.width()) * fs.height() / 40000.0)));
  QList<QRect> box(frames);
  QList<int> count(frames, 0);
  QList<const QRgb *> line(frames);
  for(int y = 0; y < fs.height(); y += step)
  {
    for(int i = 0; i < frames; i++)
    {
      const QRect r = frameRect(sheet.size(), frames, sideBySide, i);
      line[i] = reinterpret_cast<const QRgb *>(sheet.constScanLine(r.y() + y)) + r.x();
    }
    for(int x = 0; x < fs.width(); x += step)
      for(int i = 0; i < frames; i++)
      {
        bool unique = true;
        for(int k = 0; k < frames && unique; k++)
          unique = k == i || differs(line[i][x], line[k][x]);
        if(unique)
        {
          box[i] |= QRect(x, y, step, step);
          count[i]++;
        }
      }
  }
  Found f;
  f.noneFrame = count[0] == 0;
  const int first = f.noneFrame ? 1 : 0;
  for(int i = first; i < frames; i++)
  {
    if(count[i] < 8)
      return std::nullopt;
    f.buttons << (box[i] & QRect(QPoint(0, 0), fs));
  }
  const int n = int(f.buttons.size());
  if(n < 2)
    return std::nullopt;

  // in a row or a column, in order, about evenly spaced and hardly overlapping
  auto cx = [&](int i) { return f.buttons[i].x() + f.buttons[i].width() / 2.0; };
  auto cy = [&](int i) { return f.buttons[i].y() + f.buttons[i].height() / 2.0; };
  f.vertical = std::abs(cy(n - 1) - cy(0)) > std::abs(cx(n - 1) - cx(0));
  auto along = [&](int i) { return f.vertical ? cy(i) : cx(i); };
  auto across = [&](int i) { return f.vertical ? cx(i) : cy(i); };
  const double pitch = (along(n - 1) - along(0)) / (n - 1);
  if(pitch < 4)
    return std::nullopt;
  for(int i = 0; i < n; i++)
  {
    const QRect &r = f.buttons[i];
    const int length = f.vertical ? r.height() : r.width(), thickness = f.vertical ? r.width() : r.height();
    if(length > pitch * 1.3 || std::abs(across(i) - across(0)) > qMax(4.0, thickness * 0.5))
      return std::nullopt;
    if(i > 0 && std::abs(along(i) - along(i - 1) - pitch) > qMax(3.0, pitch * 0.35))
      return std::nullopt;
  }
  return f;
}

QImage loadSheet(const QString &path)
{
  QImage img = QImage(path).convertToFormat(QImage::Format_ARGB32_Premultiplied);
  img.setDevicePixelRatio(1);  // Qt reads a ratio from names like "strip@3x.png": every pixel counts here
  return img;
}

// frame count in the file name, 0 when it says nothing
int namedFrames(const QString &path)
{
  const int n = numFramesFromFileName(path);
  return n > 1 ? n : 0;
}

} // namespace

std::optional<StripGuess> detectStrip(const QString &path, int frames)
{
  static QHash<QString, std::optional<StripGuess>> known;
  if(path.isEmpty())
    return std::nullopt;
  const QString key = fileStamp(path) + QStringLiteral("|%1").arg(frames);
  if(const auto it = known.constFind(key); it != known.constEnd())
    return *it;
  std::optional<StripGuess> guess;
  const QImage sheet = loadSheet(path);
  if(!sheet.isNull())
  {
    // more frames first: half the frames of an 8 option sheet also look like a 4 option one
    bool certain = false;
    for(int n = frames > 0 ? frames : kMaxFrames; n >= (frames > 0 ? frames : 2) && !certain; n--)
      for(const bool sideBySide: {false, true})
        if(const auto f = findButtons(sheet, n, sideBySide); f && f->buttons.size() <= kMaxStripOptions)
        {
          // a button cut in two by the wrong layout also changes at both ends, but right up to the edges of the frame:
          // the other layout is better when it has room around the buttons
          const QRect frame(QPoint(0, 0), frameRect(sheet.size(), n, sideBySide, 0).size());
          const QRect box = f->buttons.first() | f->buttons.last();
          certain = f->vertical ? box.top() > 0 && box.bottom() < frame.bottom() : box.left() > 0 && box.right() < frame.right();
          if(certain || !guess)
            guess = StripGuess{int(f->buttons.size()), f->noneFrame, sideBySide, f->vertical};
          if(certain)
            break;
        }
  }
  known.insert(key, guess);
  return guess;
}

bool looksLikeStrip(const QString &path, int frames)
{
  static const QRegularExpression named(QStringLiteral("option|radio"), QRegularExpression::CaseInsensitiveOption);
  if(frames > kMaxFrames)
    return false;
  const bool byName = named.match(QFileInfo(path).fileName()).hasMatch();
  if(byName && (frames >= 2 || detectStrip(path)))
    return true;
  // two frames are nearly always an on / off button: an option strip of two needs its name, or the type set by hand
  const auto g = frames >= 3 ? detectStrip(path, frames) : frames < 2 ? detectStrip(path) : std::nullopt;
  return g && g->options + (g->noneFrame ? 1 : 0) >= 3;
}

int optionCount(const Element &e)
{
  if(e.steps > 0)
    return e.steps;
  const QString path = e.imagePath();
  const int named = namedFrames(path);
  if(const auto g = detectStrip(path, named))
    return g->options;
  return qBound(2, named > 0 ? named - (e.noneFrame ? 1 : 0) : 4, kMaxStripOptions);
}

QString optionName(const Element &e, int i)
{
  const QString name = e.stepNames.value(i).trimmed();
  return name.isEmpty() ? QString::number(i + 1) : name;
}

int defaultOption(const Element &e) { return qBound(0, int(e.defaultValue.value_or(0)), optionCount(e) - 1); }

void setupStrip(Element &e)
{
  e.steps = 0;
  e.noneFrame = false;
  e.frameLayout.clear();
  e.orientation.clear();
  const QString path = e.imagePath();
  if(const auto g = detectStrip(path, namedFrames(path)))
  {
    e.steps = g->options;
    e.noneFrame = g->noneFrame;
    if(g->sideBySide)
      e.frameLayout = QStringLiteral("horizontal");
  }
  else
    e.steps = optionCount(e);
  while(e.stepNames.size() > e.steps)
    e.stepNames.removeLast();
  if(e.defaultValue && *e.defaultValue > e.steps - 1)
    e.defaultValue.reset();
}

StripArt stripArt(const Element &e)
{
  static QHash<QString, StripArt> cache;
  const QString path = e.imagePath();
  const int options = optionCount(e);
  const QString key = fileStamp(path) + QStringLiteral("|%1|%2|%3|%4|%5|%6|%7")
                                          .arg(options)
                                          .arg(int(e.noneFrame))
                                          .arg(e.frameLayout, e.orientation, e.optionSplit)
                                          .arg(e.width)
                                          .arg(e.height);
  if(const auto it = cache.constFind(key); it != cache.constEnd())
    return *it;

  auto make = [&]() -> StripArt {
    StripArt art;
    const QImage sheet = loadSheet(path);
    if(sheet.isNull())
    {
      art.error = QStringLiteral("cannot read the image %1.").arg(path);
      return art;
    }
    const bool sideBySide = e.frameLayout == QStringLiteral("horizontal");
    const int frames = options + (e.noneFrame ? 1 : 0);
    const int named = namedFrames(path);
    const QString needed = e.noneFrame ? QStringLiteral("%1 options and a frame with nothing selected need %2 frames").arg(options).arg(frames)
                                       : QStringLiteral("%1 options need %1 frames").arg(options);
    if(options < 2 || options > kMaxStripOptions)
      art.error = QStringLiteral("an option strip has 2 to %1 options.").arg(kMaxStripOptions);
    else if(named > 0 && named != frames)
      art.error = QStringLiteral("%1, but the image has %2.").arg(needed).arg(named);
    else if(!divides(sheet.size(), frames, sideBySide))
      art.error = QStringLiteral("%1, but the image is %2 pixels %3, which does not divide into %4.")
                    .arg(needed)
                    .arg(sideBySide ? sheet.width() : sheet.height())
                    .arg(sideBySide ? QStringLiteral("wide") : QStringLiteral("high"))
                    .arg(frames);
    // shown whole when it cannot be cut
    const int cut = art.error.isEmpty() ? frames : 1;
    const QSize natural = frameRect(sheet.size(), cut, sideBySide, 0).size();
    const bool resized = e.width > 0 && e.height > 0 && QSize(e.width, e.height) != natural;
    art.size = resized || (e.width > 0 && e.height > 0) ? QSize(e.width, e.height) : QSize(ceil5(natural.width()), ceil5(natural.height()));
    QList<QImage> all;
    for(int i = 0; i < cut; i++)
    {
      QImage frame = sheet.copy(frameRect(sheet.size(), cut, sideBySide, i));
      if(frame.size() != art.size)
      {
        if(resized)
          frame = frame.scaled(art.size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        else
        {
          // a few transparent pixels around it keep the artwork sharp
          QImage padded(art.size, QImage::Format_ARGB32_Premultiplied);
          padded.fill(Qt::transparent);
          QPainter(&padded).drawImage((art.size.width() - natural.width()) / 2, (art.size.height() - natural.height()) / 2, frame);
          frame = padded;
        }
      }
      all << frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    if(!art.error.isEmpty())
    {
      art.frames = all;
      return art;
    }

    // the buttons, at the size on the panel
    QImage stacked(art.size.width(), art.size.height() * frames, QImage::Format_ARGB32_Premultiplied);
    stacked.fill(Qt::transparent);
    {
      QPainter p(&stacked);
      p.setCompositionMode(QPainter::CompositionMode_Source);
      for(int i = 0; i < frames; i++)
        p.drawImage(0, i * art.size.height(), all[i]);
    }
    const auto found = findButtons(stacked, frames, false);
    if(e.noneFrame)
      art.none = all.takeFirst();
    art.frames = all;

    if(!e.orientation.isEmpty())
      art.vertical = e.orientation == QStringLiteral("vertical");
    else
      art.vertical = found ? found->vertical : art.size.height() > art.size.width();
    const int length = art.vertical ? art.size.height() : art.size.width();
    art.fromArtwork = e.optionSplit != QStringLiteral("equal") && found && found->vertical == art.vertical &&
                      found->buttons.size() == options && found->noneFrame == e.noneFrame;
    if(length / 5 < options)
    {
      art.error = QStringLiteral("the strip is too small for %1 options.").arg(options);
      return art;
    }
    // cut halfway between the buttons, in multiples of 5
    QList<int> cuts{0};
    for(int i = 1; i < options; i++)
    {
      double at = double(length) * i / options;
      if(art.fromArtwork)
      {
        const QRect &a = found->buttons[i - 1], &b = found->buttons[i];
        at = art.vertical ? (a.bottom() + 1 + b.top()) / 2.0 : (a.right() + 1 + b.left()) / 2.0;
      }
      cuts << qBound(cuts.last() + 5, int(std::lround(at / 5)) * 5, length - 5 * (options - i));
    }
    cuts << length;
    for(int i = 0; i < options; i++)
      art.parts << (art.vertical ? QRect(0, cuts[i], art.size.width(), cuts[i + 1] - cuts[i])
                                 : QRect(cuts[i], 0, cuts[i + 1] - cuts[i], art.size.height()));
    return art;
  };

  if(cache.size() > 100)
    cache.clear();
  return *cache.insert(key, make());
}

QImage optionImage(const StripArt &art, int i)
{
  const QRect part = art.parts.value(i);
  if(part.isEmpty())
    return {};
  // unselected: from the frame with nothing selected, else from the one whose selected button is furthest away (a glow
  // around it does not reach this one)
  const int n = int(art.frames.size());
  const QImage off = !art.none.isNull() ? art.none : art.frames[i < (n + 1) / 2 ? n - 1 : 0];
  QImage out(part.width(), part.height() * 2, QImage::Format_ARGB32_Premultiplied);
  out.fill(Qt::transparent);
  QPainter p(&out);
  p.setCompositionMode(QPainter::CompositionMode_Source);
  p.drawImage(QPoint(0, 0), off, part);
  p.drawImage(QPoint(0, part.height()), art.frames[i], part);
  p.end();
  return out.convertToFormat(QImage::Format_ARGB32);
}

} // namespace recreate
