#include <QBuffer>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QSvgRenderer>
#include <QXmlStreamReader>
#include <cmath>

// Generate a self-contained resource set when building the text-only source distribution.
static bool makeIcon()
{
    QSvgRenderer svg(QStringLiteral("assets/VRC-MenuTool.svg"));
    QFile file("assets/VRC-MenuTool.ico");
    if (!svg.isValid() || !file.open(QIODevice::WriteOnly)) return false;
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    const QList<int> sizes{16, 20, 24, 32, 40, 48, 64, 96, 128, 256};
    stream << quint16(0) << quint16(1) << quint16(sizes.size());
    QByteArray images;
    for (int side : sizes) {
        QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        svg.render(&painter);
        painter.end();
        QBuffer png;
        png.open(QIODevice::WriteOnly);
        if (!image.save(&png, "PNG")) return false;
        stream << quint8(side) << quint8(side) << quint16(0) << quint16(1) << quint16(32)
               << quint32(png.size()) << quint32(6 + 16 * sizes.size() + images.size());
        images += png.data();
    }
    return stream.status() == QDataStream::Ok && file.write(images) == images.size();
}

static bool tone(const QString &path, double frequency, int samples)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + 2 * samples);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << quint32(44100) << quint32(88200)
        << quint16(2) << quint16(16);
    out.writeRawData("data", 4);
    out << quint32(2 * samples);
    for (int i = 0; i < samples; ++i) {
        const double t = double(i) / samples;
        const double envelope = qMin(1., 32 * t) * std::exp(-5 * t) * (1 - t);
        out << qint16(9000 * envelope * std::sin(6.28318530718 * frequency * i / 44100));
    }
    return out.status() == QDataStream::Ok;
}

static bool makeSymbol(const QString &path)
{
    static const QHash<QString,QString> marks{
        {"Back","↶"}, {"BackHome","⌂"}, {"Gear","⚙"}, {"Tools","⚒"}, {"Avatar_Height","↕"},
        {"2_Axis","↗"}, {"4_Axis","✥"}, {"Toggle","✓"}, {"Tool_Click","◎"}, {"Radial","◔"},
        {"CustomColorMain","❯"}, {"Clones","▣"}, {"VRMode","VR"}, {"FullBody","PC"},
        {"Earmuffs","♫"}, {"HuePicker","◈"}, {"SaturationPicker","◐"}, {"Looks","✧"},
        {"HandsOnly","✋"}, {"Tool_Camera","◉"}, {"Reset","↺"}, {"MuteSelf","×"},
        {"Support_Heart","♥"}, {"Emojis","☺"}, {"Option","⋯"}, {"Default","◆"},
        {"Axis_Down","↓"}, {"Axis_Up","↑"}, {"Axis_Left","←"}, {"Axis_Right","→"}
    };
    const auto key = QFileInfo(path).baseName();
    const auto mark = marks.value(key, key.left(2));
    QImage image(192,192,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor("#164653"));
    painter.setPen(QPen(QColor("#65efd3"), 6));
    painter.drawEllipse(QRectF(9,9,174,174));
    painter.setPen(Qt::white);
    QFont font("Segoe UI Symbol");
    font.setPixelSize(mark.size() > 1 ? 74 : 106);
    painter.setFont(font);
    painter.drawText(image.rect(),Qt::AlignCenter,mark);
    painter.end();
    return image.save(path);
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc,argv);
    QFile file("resources.qrc");
    if (!file.open(QIODevice::ReadOnly) || !QDir().mkpath("assets/icons") ||
        !QDir().mkpath("assets/sounds") || !makeIcon() ||
        !tone("assets/sounds/focus.wav", 790, 1800) || !tone("assets/sounds/confirm.wav", 1120, 3800)) return 1;
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == QStringLiteral("file")) {
            const auto path = xml.readElementText();
            if (path.startsWith("assets/icons/") && !makeSymbol(path)) return 2;
        }
    }
    return xml.hasError() ? 3 : 0;
}
