// Option strips: a filmstrip whose frames each show a whole row (or column) of buttons with another one selected, as
// Button Designer exports them. Reason has no widget for that: a radio button is one jbox.radio_button per option, each
// with a 2 frame image (unselected, selected), all bound to the same stepped property. The strip is cut into those.
#pragma once

#include "Element.h"

#include <QImage>
#include <QList>
#include <QRect>
#include <QSize>
#include <QString>
#include <optional>

namespace recreate {

// What the artwork says about itself
struct StripGuess
{
  int options = 0;
  bool noneFrame = false;    // an extra first frame with nothing selected
  bool sideBySide = false;   // the frames are next to each other instead of stacked
  bool vertical = false;     // the buttons are in a column
};

// Finds the options in a sheet: each frame must differ from all the others in one place only (its selected button), and
// those places must be in a row. frames: the number of frames when known (0: 9 to 2 are tried). Remembered per file.
std::optional<StripGuess> detectStrip(const QString &path, int frames = 0);

// true when an image of the media library or a dropped file is an option strip: found in the artwork, or its name says so
bool looksLikeStrip(const QString &path, int frames);

// Number of options of e (its setting, else from the artwork)
int optionCount(const Element &e);
// Name of option i (its number when it has none)
QString optionName(const Element &e, int i);
// The option selected in a new device
int defaultOption(const Element &e);
// Sets the options of e from its image (when it is added, gets another image or becomes an option strip)
void setupStrip(Element &e);

// A strip ready to be cut: sizes are multiples of 5, as RE2DRender wants
struct StripArt
{
  QString error;           // why it cannot be used (then the rest may be empty)
  QSize size;              // one frame on the panel
  QList<QImage> frames;    // one per option: the whole strip with that option selected
  QImage none;             // nothing selected (null when the sheet has no such frame)
  bool vertical = false;
  bool fromArtwork = false;  // the cuts are between the buttons found in the artwork (otherwise equal parts)
  QList<QRect> parts;      // the part of the strip each option takes; together they cover all of it
};
StripArt stripArt(const Element &e);
// The 2 frame image of option i: unselected, then selected
QImage optionImage(const StripArt &art, int i);

} // namespace recreate
