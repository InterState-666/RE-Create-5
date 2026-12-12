// Elements added to the panels of the generated Rack Extension: controls, sockets, decals and backgrounds.
#pragma once

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <optional>

namespace recreate {

enum class Panel { front, back, folded_front, folded_back };
QString toString(Panel p);
bool panelFromString(const QString &s, Panel &out);

enum class ElementType
{
  knob,             // jbox.number property + jbox.analog_knob
  toggle_button,    // jbox.boolean property + jbox.toggle_button
  momentary_button, // jbox.boolean property + jbox.momentary_button
  slider,           // jbox.number property + jbox.sequence_fader
  option_strip,     // stepped jbox.number property + one jbox.radio_button per option (see OptionStrip.h)
  cv_input,         // cv_inputs + jbox.cv_input_socket
  cv_output,        // cv_outputs + jbox.cv_output_socket
  audio_input,      // audio_inputs + jbox.audio_input_socket (mono)
  audio_output,     // audio_outputs + jbox.audio_output_socket (mono)
  decal,            // image only (device_2D.lua)
  background,       // replaces the panel background image
  label,            // static text: rendered to an image placed like a decal (device_2D.lua)
  readout           // dynamic text: jbox.custom_display showing another element's value (draw function in display.lua)
};

QString toString(ElementType t);
bool elementTypeFromString(const QString &s, ElementType &out);
QString displayName(ElementType t);
QList<ElementType> allElementTypes();

// true for the types backed by a property in /custom_properties
bool hasProperty(ElementType t);
// true for the types backed by a socket
bool isSocket(ElementType t);
// true for the types that have a widget in hdgui_2D.lua
bool hasWidget(ElementType t);
// Name used for the element when none is given ("Knob", "CVIn", ...), followed by a number
QString defaultNamePrefix(ElementType t);
// Resource path of the image used when the element has none
QString defaultImage(ElementType t);
// true for the types whose image is made by RE Create (label text, display background)
bool hasGeneratedImage(ElementType t);
// true for the types that can have a label added under them
bool canHaveLabel(ElementType t);

// Positions of a widget's tooltip in hdgui_2D.lua (as in RE Edit)
QStringList tooltipPositions();
// true for the number properties (knob, slider)
bool isNumber(ElementType t);

// Fonts of jbox_display.draw_text (used by the Rack Extension SDK examples)
QStringList displayFonts();
constexpr int kDefaultLabelSize = 40;          // text height in hi-res pixels (8 px at 1x)
constexpr int kDefaultReadoutWidth = 300;      // display size in hi-res pixels
constexpr int kDefaultReadoutHeight = 90;
constexpr int kMaxStripOptions = 8;

struct Element
{
  ElementType type = ElementType::knob;
  QString name;   // node name in device_2D.lua and property / socket name
  Panel panel = Panel::front;
  int x = 0;      // offset on the panel, in hi-res pixels
  int y = 0;
  QString image;  // PNG file (file system or Qt resource path); empty for defaultImage(type)
  int width = 0;  // size of one frame on the panel; 0 x 0: the image's own size (otherwise a resized copy is written)
  int height = 0;
  QString notes;  // build sheet: what the element does, for whoever implements it (not in the generated files)
  // label: text (empty: the name), size, color and "bold"; readout: the element shown (target), font and color
  QString text;
  int textSize = 0;   // 0: kDefaultLabelSize
  QString color;      // #rrggbb, empty: default
  QString font;       // label: "bold" or empty; readout: one of displayFonts(), empty: the first
  QString target;     // readout: name of the element (knob, slider, button) whose value is displayed

  // Property (knobs, sliders, buttons) in motherboard_def.lua; sockets use uiName only
  QString uiName;           // name shown in Reason (texts.lua), empty: the element's name
  std::optional<double> defaultValue;  // in display units: percent 0-100, linear min-max, step index, button 0/1
  int steps = 0;            // knob / slider: 0 continuous, 2+ stepped (ui_selector with stepNames); option strip: the
                            // number of options (0: from the image)
  QString uiType;           // knob / slider, continuous: "percent" (default) or "linear"
  double minValue = 0;      // linear: shown range
  double maxValue = 100;
  QString unit;             // linear: text after the value ("dB", "Hz")
  int decimals = 0;         // percent / linear
  QStringList stepNames;    // stepped: one name per step (empty: 1, 2, 3...); options may be left without a name
  QString persistence;      // "" (patch), "song" or "none"

  // Widget (hdgui_2D.lua), as in RE Edit
  bool showRemoteBox = true;
  bool showAutomationRect = true;
  QString tooltipPosition;  // "" (Reason's default) or one of tooltipPositions()
  QString tooltipTemplate;  // e.g. "^0" (empty: Reason's default)
  QString blendMode;        // decal / label: "" (normal) or "luminance" (written as a static_decoration widget)
  // slider (sequence_fader)
  QString orientation;      // "" (vertical) or "horizontal"
  bool inverted = false;
  int inset1 = 0;           // handle insets and size (0: not written)
  int inset2 = 0;
  int handleSize = 0;
  // jacks added together (Jacks.h): the name they share, and "left" / "right" for a stereo pair
  QString jackGroup;
  QString channel;
  // option strip (orientation: "" as in the artwork, "horizontal" or "vertical")
  bool noneFrame = false;   // the first frame has nothing selected
  QString frameLayout;      // "" (frames stacked) or "horizontal" (side by side)
  QString optionSplit;      // "" (between the buttons of the artwork) or "equal" (equal parts)

  // The image file; for labels and readouts an image rendered into a cache folder (named after the element)
  QString imagePath() const;
  bool operator==(const Element &o) const
  {
    return type == o.type && name == o.name && panel == o.panel && x == o.x && y == o.y && image == o.image &&
           width == o.width && height == o.height && notes == o.notes && text == o.text && textSize == o.textSize &&
           color == o.color && font == o.font && target == o.target && uiName == o.uiName &&
           defaultValue == o.defaultValue && steps == o.steps && uiType == o.uiType && minValue == o.minValue &&
           maxValue == o.maxValue && unit == o.unit && decimals == o.decimals && stepNames == o.stepNames &&
           persistence == o.persistence && showRemoteBox == o.showRemoteBox &&
           showAutomationRect == o.showAutomationRect && tooltipPosition == o.tooltipPosition &&
           tooltipTemplate == o.tooltipTemplate && blendMode == o.blendMode && orientation == o.orientation &&
           inverted == o.inverted && inset1 == o.inset1 && inset2 == o.inset2 && handleSize == o.handleSize && noneFrame == o.noneFrame &&
           frameLayout == o.frameLayout && optionSplit == o.optionSplit && jackGroup == o.jackGroup && channel == o.channel;
  }
};

// Problems with the property / widget settings of e, as (field, message); field is the Element member name
QList<QPair<QString, QString>> settingsProblems(const Element &e);

// Image key (file name without .png) of a PNG path, e.g. "Knob_01_63frames"
QString imageKey(const QString &path);
// Number of frames from a file name ("Knob_01_63frames.png" -> 63), 1 if none
int numFramesFromFileName(const QString &fileName);
// Element type for a widget type suggested by the media library (re-edit's suggestWidgetType: "analog_knob",
// "sequence_fader", "cv_input_socket", "panel_background", ...); decal for anything else
ElementType elementTypeForWidget(const QString &widgetType);

// true for the types whose image can be resized (not sockets, whose graphics Reason expects as is, nor backgrounds)
bool isResizable(ElementType t);
// Image key of a resized copy: Knob_01_63frames at 90 x 100 -> Knob_01_90x100_63frames (frame count stays last)
QString resizedImageKey(const QString &key, int width, int height);
// Filmstrip with every frame resized to width x height (smooth)
QImage resizeFilmstrip(const QImage &strip, int frames, int width, int height);
// Image of a label (its text) and of a readout (the display background, at its size)
QImage renderLabel(const Element &e);
QImage renderReadoutBackground(const Element &e);

// First unused name "<prefix><n>" for a new element of this type
QString nextElementName(ElementType t, const QList<Element> &existing);

} // namespace recreate

Q_DECLARE_METATYPE(recreate::Element)
