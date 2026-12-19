#pragma once
#include <QSqlDatabase>
#include <QSettings>

// Connections are named so tests and separate windows can coexist.
class MenuLibrary {
public:
    MenuLibrary() = default;
    ~MenuLibrary();
    Q_DISABLE_COPY(MenuLibrary)
    bool open(const QString &path, QSettings *legacy = nullptr, const QString &historical = {},
              bool existingOnly = false);
    QSqlDatabase db;
private:
    bool importLegacy(const QString &directory, QSettings &ini);
};
