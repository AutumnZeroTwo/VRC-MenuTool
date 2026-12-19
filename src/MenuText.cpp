#include "MenuText.h"

#include <QPainter>
#include <QRegularExpression>
#include <cmath>

MenuText MenuText::parse(const QString &source, qreal baseSize)
{
    static const QRegularExpression tag(R"(<(/?)([A-Za-z-]+|#[\da-fA-F]+)(?:=([^<>]*))?\s*/?>)");
    MenuText result;
    struct Style { QString name; QTextCharFormat format; };
    QList<Style> styles;
    auto append = [&](QString text) {
        if (text.isEmpty()) return;
        text.replace('\n', ' ').replace('\r', ' ');
        if (!styles.isEmpty()) {
            QTextCharFormat format;
            for (const auto &style : styles) format.merge(style.format);
            result.formats.append({int(result.text.size()), int(text.size()), format});
        }
        result.text += text;
    };

    qsizetype pos = 0;
    auto matches = tag.globalMatch(source);
    while (matches.hasNext()) {
        const auto match = matches.next();
        append(source.mid(pos, match.capturedStart() - pos));
        pos = match.capturedEnd();
        QString name = match.captured(2).toLower();
        QString arg = match.captured(3).trimmed().remove('"').remove('\'');
        if (name.startsWith('#')) {
            arg = name;
            name = "color";
        }
        if (!match.captured(1).isEmpty()) {
            for (int i = styles.size() - 1; i >= 0; --i) {
                if (styles.at(i).name == name) {
                    styles.removeAt(i);
                    break;
                }
            }
            continue;
        }
        QTextCharFormat fmt;
        if (name == "br") append(" ");
        else if (name == "b") fmt.setFontWeight(QFont::Bold);
        else if (name == "i") fmt.setFontItalic(true);
        else if (name == "u") fmt.setFontUnderline(true);
        else if (name == "s") fmt.setFontStrikeOut(true);
        else if (name == "color") {
            // Unity #RRGGBBAA -> Qt #AARRGGBB
            if (arg.startsWith('#') && arg.size() == 9)
                arg = "#" + arg.right(2) + arg.mid(1, 6);
            const QColor color(arg);
            if (color.isValid()) fmt.setForeground(color);
        } else if (name == "size") {
            const bool percent = arg.endsWith('%');
            bool ok = false;
            const double size = arg.remove('%').toDouble(&ok);
            if (ok) {
                const double points = percent ? baseSize * size / 100 : size * .75;
                fmt.setFontPointSize(qBound(baseSize * .65, points, baseSize * 1.5));
            }
        } else continue;
        if (name != "br" && styles.size() < 32) styles.append({name, fmt});
    }
    append(source.mid(pos));
    return result;
}

bool MenuText::draw(QPainter *painter, const QRectF &box, qreal phase) const
{
    if (text.isEmpty() || box.isEmpty()) return false;
    QTextLayout layout(text, painter->font(), painter->device());
    layout.setFormats(formats);
    layout.beginLayout();
    auto line = layout.createLine();
    line.setLineWidth(1e6);
    layout.endLayout();
    const auto width = line.naturalTextWidth();
    const bool scroll = width > box.width();
    painter->save();
    painter->setClipRect(box, Qt::IntersectClip);
    const qreal y = box.center().y() - line.height() / 2;
    if (scroll) {
        const auto cycle = width + 40;
        const double x = box.x() - std::fmod(phase, cycle);
        line.draw(painter, {x, y});
        line.draw(painter, {x + cycle, y});
    } else {
        line.draw(painter, {box.center().x() - width / 2, y});
    }
    painter->restore();
    return scroll;
}
