// SPDX-License-Identifier: GPL-3.0-only
#include "WindowGeometry.h"

#include <QPoint>

namespace WindowGeometry {
namespace {

QRect intersectionOf(const QRect &a, const QRect &b)
{
    const QRect intersection = a.intersected(b);
    return intersection.isValid() ? intersection : QRect();
}

qint64 intersectionArea(const QRect &a, const QRect &b)
{
    const QRect r = intersectionOf(a, b);
    return r.isValid() ? qint64(r.width()) * qint64(r.height()) : 0;
}

qint64 centreDistance(const QRect &a, const QRect &b)
{
    const QPoint delta = a.center() - b.center();
    return qint64(delta.x()) * delta.x() + qint64(delta.y()) * delta.y();
}

QRect clampInto(const QRect &rect, const QRect &area)
{
    QRect out = rect;
    out.setWidth(qBound(kMinWidth, out.width(), area.width()));
    out.setHeight(qBound(kMinHeight, out.height(), area.height()));

    // Horizontal: at least kMinVisibleWidth of the window must overlap the work
    // area, and the title bar may not be pushed past its right edge.
    const int minX = area.left() - out.width() + kMinVisibleWidth;
    const int maxX = area.right() - kMinVisibleWidth;
    out.moveLeft(qBound(qMin(minX, maxX), out.left(), qMax(minX, maxX)));

    // Vertical: the top edge never goes above the work area (that would hide
    // the title bar), and the bottom keeps a visible strip.
    const int maxY = area.bottom() - kMinVisibleHeight;
    out.moveTop(qBound(qMin(area.top(), maxY), out.top(), qMax(area.top(), maxY)));
    return out;
}

} // namespace

QSize minimumSize()
{
    return QSize(kMinWidth, kMinHeight);
}

QSize firstOpenSize(const QRect &workArea)
{
    if (!workArea.isValid())
        return QSize(kDefaultWidth, kDefaultHeight);

    QSize size(kDefaultWidth, kDefaultHeight);
    if (size.width() > workArea.width() || size.height() > workArea.height()) {
        size = QSize(qMax(1, workArea.width() * 9 / 10), qMax(1, workArea.height() * 9 / 10));
        // Keep 16:9 while shrinking, then fit the result inside the work area.
        const int byWidth = size.width() * 9 / 16;
        if (byWidth <= size.height())
            size.setHeight(byWidth);
        else
            size.setWidth(size.height() * 16 / 9);
    }

    if (size.width() < kMinWidth || size.height() < kMinHeight) {
        // A 480p or smaller display: use what is there, but never exceed it.
        size = QSize(qMin(workArea.width(), qMax(kMinWidth, size.width())),
                     qMin(workArea.height(), qMax(kMinHeight, size.height())));
    }
    size.setWidth(qMin(size.width(), workArea.width()));
    size.setHeight(qMin(size.height(), workArea.height()));
    return size;
}

QRect firstOpenRect(const QRect &workArea)
{
    if (!workArea.isValid())
        return QRect(QPoint(0, 0), QSize(kDefaultWidth, kDefaultHeight));
    const QSize size = firstOpenSize(workArea);
    return QRect(workArea.center() - QPoint(size.width() / 2, size.height() / 2), size);
}

QRect clampRestored(const QRect &saved, const QList<QRect> &workAreas)
{
    if (workAreas.isEmpty())
        return saved;

    if (!saved.isValid())
        return firstOpenRect(workAreas.first());

    // The monitor that holds the largest part of the saved rectangle wins; when
    // none contains it (a disconnected monitor) the nearest one does.
    QRect target = workAreas.first();
    qint64 bestOverlap = -1;
    qint64 bestDistance = -1;
    for (const QRect &area : workAreas) {
        const qint64 overlap = intersectionArea(saved, area);
        const qint64 distance = centreDistance(saved, area);
        if (overlap > bestOverlap || (overlap == bestOverlap && distance < bestDistance)) {
            bestOverlap = overlap;
            bestDistance = distance;
            target = area;
        }
    }

    if (bestOverlap == 0) {
        // The window was saved on a monitor that is no longer there. Open it at
        // the default size, centred on the chosen work area.
        return firstOpenRect(target);
    }
    return clampInto(saved, target);
}

} // namespace WindowGeometry
