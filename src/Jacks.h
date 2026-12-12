// Audio and CV jacks: what is asked when they are added, the elements that makes, and how they belong together
#pragma once

#include "Element.h"

namespace recreate {

struct JackRequest
{
  bool audio = false;   // otherwise CV
  bool input = true;    // both: a pair, with the same name and an Input / Output suffix
  bool output = false;
  bool stereo = false;  // audio: a left and a right jack each
  QString name;         // "Side Chain"; empty: Audio1, CV1...
};

// The jacks of a request: inputs first, left before right. Names are unused in existing, e.g. SideChainInputLeft
// ("Side Chain Input Left" in Reason). Positions are left at 0, 0.
QList<Element> jackElements(const JackRequest &request, const QList<Element> &existing, const QStringList &reserved = {},
                            const QString &image = QString());
// What is wrong with the name typed, empty when it can be used
QString jackNameProblem(const QString &name);

bool isAudioJack(ElementType t);
bool isInputJack(ElementType t);

// The other channel of a stereo pair, and the output made with an input (or the other way round): an index in elements,
// -1 if none
int stereoPartner(const QList<Element> &elements, int index);
int directionPartner(const QList<Element> &elements, int index);

} // namespace recreate
