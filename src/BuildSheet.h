// Build sheet: the elements of each panel with what they should do, written by the user for the developer (or an
// AI tool) who builds out the Rack Extension. Kept in RECreate.json; written as BuildSheet.md next to it, and
// exported as Markdown or CSV. Not part of the generated project (the zip stays the same).
#pragma once

#include "Generator.h"

#include <QByteArray>
#include <QSize>

namespace recreate {


constexpr const char *kBuildSheetFileName = "BuildSheet.md";

// Panels in build sheet order (the ones the device has elements on, or all of them for the device type)
QList<Panel> buildSheetPanels(const REInfo &info);

// Motherboard path of the element ("/custom_properties/Gain", "/cv_inputs/GainCV"), empty for decals and backgrounds
QString motherboardPath(const Element &e);
// C++ member in the Device stub ("fGain"), empty when there is none
QString deviceMember(const Element &e);
// Size of the element on the panel (its own size, or the size it was resized to)
QSize elementFrameSize(const Element &e);
// One line describing the element: "Knob · front · 180 x 200 at (400, 200) · /custom_properties/Gain"
QString elementSummary(const Element &e);

// Device setup: notes, sequencer, patches and what is still missing, as (setting, value)
QList<QPair<QString, QString>> deviceSetup(const REInfo &info);
// "Audio input, left of a stereo pair with SideChainInputRight, output with the same name: ..."
QString jackDescription(const Generator::Jack &jack);

// generator (optional): the one for this info, for the image names in the project
QByteArray buildSheetMarkdown(const REInfo &info, const Generator *generator = nullptr);
QByteArray buildSheetCsv(const REInfo &info);

} // namespace recreate
