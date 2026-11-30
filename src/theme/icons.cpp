#include "icons.h"

#include <QPainter>

namespace Icons
{
QPixmap tinted(const QIcon &icon, const QColor &color, int size, qreal dpr)
{
    QPixmap pm = icon.pixmap(QSize(size, size), dpr);
    if (pm.isNull()) {
        return pm;
    }
    QPixmap out(pm.size());
    out.setDevicePixelRatio(pm.devicePixelRatio());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.drawPixmap(0, 0, pm);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(QRect(QPoint(0, 0), pm.size()), color);
    return out;
}

QPixmap tinted(const QString &name, const QColor &color, int size, qreal dpr)
{
    return tinted(QIcon::fromTheme(name), color, size, dpr);
}

QIcon firstOf(const QStringList &names)
{
    for (const QString &n : names) {
        if (QIcon::hasThemeIcon(n)) {
            return QIcon::fromTheme(n);
        }
    }
    return names.isEmpty() ? QIcon() : QIcon::fromTheme(names.constFirst());
}
}
