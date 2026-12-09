// Elements added to the panels of the generated Rack Extension: controls, sockets, decals and backgrounds.
#pragma once

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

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
  cv_input,         // cv_inputs + jbox.cv_input_socket
  cv_output,        // cv_outputs + jbox.cv_output_socket
  audio_input,      // audio_inputs + jbox.audio_input_socket (mono)
  audio_output,     // audio_outputs + jbox.audio_output_socket (mono)
  decal,            // image only (device_2D.lua)
  background        // replaces the panel background image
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

struct Element
{
  ElementType type = ElementType::knob;
  QString name;   // node name in device_2D.lua and property / socket name
  Panel panel = Panel::front;
  int x = 0;      // offset on the panel, in hi-res pixels
  int y = 0;
  QString image;  // PNG file (file system or Qt resource path); empty for defaultImage(type)

  QString imagePath() const { return image.isEmpty() ? defaultImage(type) : image; }
  bool operator==(const Element &o) const
  {
    return type == o.type && name == o.name && panel == o.panel && x == o.x && y == o.y && image == o.image;
  }
};

// Image key (file name without .png) of a PNG path, e.g. "Knob_01_63frames"
QString imageKey(const QString &path);
// Number of frames from a file name ("Knob_01_63frames.png" -> 63), 1 if none
int numFramesFromFileName(const QString &fileName);
// Element type for a widget type suggested by the media library (re-edit's suggestWidgetType: "analog_knob",
// "sequence_fader", "cv_input_socket", "panel_background", ...); decal for anything else
ElementType elementTypeForWidget(const QString &widgetType);

// First unused name "<prefix><n>" for a new element of this type
QString nextElementName(ElementType t, const QList<Element> &existing);

} // namespace recreate

Q_DECLARE_METATYPE(recreate::Element)
