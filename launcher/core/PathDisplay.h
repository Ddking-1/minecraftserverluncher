// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>

// Display-only helpers for text that has to fit in a narrow label without
// being clipped.
namespace PathDisplay {

// A filesystem path is one long word as far as line breaking is concerned: the
// separators are not spaces, so QLabel::setWordWrap cannot break
// "C:/Program Files/Microsoft/jdk-25.0.5.103-hotspot/bin/java.exe" and a label
// with an even longer, space-free path asks the layout for a width it cannot
// have. That made the Java status label overflow its column.
//
// This inserts a zero-width space (U+200B) after every separator, which is a
// break opportunity for Qt's text engine and is not rendered, so the path stays
// complete and selectable and simply wraps at its own separators.
[[nodiscard]] QString withSoftBreaks(const QString &path);

} // namespace PathDisplay
