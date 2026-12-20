#include "MenuPackage.h"
#include "menu/MenuModel.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>
#include <zlib.h>

namespace {
constexpr int MiB = 1024 * 1024, MaxData = 256 * MiB, MaxField = 32 * MiB;
constexpr int MaxIcons = 4096;
const QByteArray magic("AVTRMENU1");

// gzip is shared with Unity's GZipStream. Verify its CRC and reject trailing data.
QByteArray gzipData(const QByteArray &src, bool encode)
{
    if (src.isEmpty()) return {};
    z_stream z{};
    z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(src.constData()));
    z.avail_in = src.size();
    int status = encode ? deflateInit2(&z, 1, Z_DEFLATED, 31, 8, Z_DEFAULT_STRATEGY)
                        : inflateInit2(&z, 31);
    if (status != Z_OK) return {};
    QByteArray out, chunk(64 * 1024, Qt::Uninitialized);
    do {
        z.next_out = reinterpret_cast<Bytef *>(chunk.data());
        z.avail_out = chunk.size();
        status = encode ? deflate(&z, Z_FINISH) : inflate(&z, Z_NO_FLUSH);
        out.append(chunk.constData(), chunk.size() - z.avail_out);
    } while (status == Z_OK && out.size() <= (encode ? MaxData + MiB : MaxData));
    if (encode) deflateEnd(&z);
    else inflateEnd(&z);
    if (status != Z_STREAM_END || z.avail_in || out.size() > (encode ? MaxData + MiB : MaxData)) return {};
    return out;
}

QByteArray readFile(const QString &path, int limit = MaxField)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > limit) return {};
    const auto data = f.read(limit + 1);
    return data.size() == f.size() && data.size() <= limit ? data : QByteArray();
}
}

bool MenuPackage::decode(const QByteArray &bytes)
{
    const auto data = gzipData(bytes, false);
    if (!data.startsWith(magic)) return false;
    QByteArrayView rest(data);
    rest = rest.sliced(magic.size());
    auto number = [&]() -> int {
        if (rest.size() < 4) return -1;
        const int n = qFromLittleEndian<qint32>(rest.data());
        rest = rest.sliced(4);
        return n;
    };
    auto field = [&]() -> QByteArray {
        const auto n = number();
        if (n <= 0 || n > MaxField || n > rest.size()) return {};
        auto bytes = rest.first(n).toByteArray();
        rest = rest.sliced(n);
        return bytes;
    };
    menu = field();
    types = field();
    if (menu.isEmpty() || !QJsonDocument::fromJson(types).isObject()) return false;
    const int count = number();
    if (count < 0 || count > MaxIcons) return false;
    for (int i = 0; i < count; ++i) {
        const auto id = QString::fromUtf8(field());
        auto image = field();
        if (id.isEmpty() || icons.contains(id) || image.isEmpty()) return false;
        icons.insert(id, image);
    }
    return rest.isEmpty();
}

QByteArray MenuModel::readPackage(const QString &path)
{
    const QFileInfo file(path);
    if (file.suffix().compare("avtrmenu", Qt::CaseInsensitive) == 0)
        return readFile(path, MaxData + MiB);
    const auto dir = file.dir();
    QByteArray data = magic;
    auto number = [&](qint32 n) {
        n = qToLittleEndian(n);
        data.append(reinterpret_cast<const char *>(&n), 4);
    };
    auto field = [&](const QByteArray &bytes) {
        if (bytes.isEmpty() || bytes.size() > MaxField || data.size() + bytes.size() + 4 > MaxData) return false;
        number(bytes.size());
        data += bytes;
        return true;
    };
    if (!field(readFile(path)) || !field(dir.exists("parameters.json")
        ? readFile(dir.filePath("parameters.json")) : QByteArray("{}"))) return {};
    const auto index = QJsonDocument::fromJson(dir.exists("icons.json")
        ? readFile(dir.filePath("icons.json")) : QByteArray("{}"));
    if (!index.isObject() || index.object().size() > MaxIcons) return {};
    const auto icons = index.object();
    number(icons.size());
    const auto root = dir.canonicalPath() + "/";
    for (auto it = icons.begin(); it != icons.end(); ++it) {
        const auto relative = QDir::fromNativeSeparators(it.value().toObject().value("file").toString());
        if (!relative.startsWith("icons/") || relative.contains("..") || relative.contains(':')) return {};
        const auto absolute = QFileInfo(dir.filePath(relative)).canonicalFilePath();
        if (!absolute.startsWith(root, Qt::CaseInsensitive) || !field(it.key().toUtf8())
            || !field(readFile(absolute))) return {};
    }
    return gzipData(data, true);
}
