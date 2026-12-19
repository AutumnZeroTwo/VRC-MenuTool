#pragma once
#include <QVariantMap>

struct MenuPackage {
    QByteArray menu, types;
    QVariantMap icons;
    bool decode(const QByteArray &bytes);
};
