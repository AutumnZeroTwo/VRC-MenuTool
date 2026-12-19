#pragma once

#include <QTextLayout>

/// Single-line Unity labels. No HTML engine, external images or font loading.
struct MenuText
{
    QString text;
    QList<QTextLayout::FormatRange> formats;
    static MenuText parse(const QString &source, qreal baseSize);

    // Returns true when horizontal scrolling is needed.
    bool draw(QPainter *painter, const QRectF &box, qreal phase) const;
};
