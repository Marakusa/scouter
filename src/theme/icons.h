#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>

namespace Icons
{
// Monochrome rendering of a themed icon in the given colour (Finder-style symbols).
QPixmap tinted(const QString &name, const QColor &color, int size, qreal dpr);
QPixmap tinted(const QIcon &icon, const QColor &color, int size, qreal dpr);
// First icon name in the list that exists in the theme.
QIcon firstOf(const QStringList &names);
}
