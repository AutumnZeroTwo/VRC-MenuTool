#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

/// 菜单数据模型：载入导出的 menu.json 与 parameters.json，保留菜单富文本。
class MenuModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList rootControls READ rootControls NOTIFY modelChanged)
    Q_PROPERTY(QString title READ title NOTIFY modelChanged)
    Q_PROPERTY(int parameterCount READ parameterCount NOTIFY modelChanged)
    Q_PROPERTY(QVariantMap icons READ icons NOTIFY modelChanged)

public:
    explicit MenuModel(QObject *parent = nullptr);

    /// 根页面控件列表。
    QVariantList rootControls() const;
    /// 菜单标题。
    QString title() const;
    /// 参数类型表中的条目数。
    int parameterCount() const;
    /// 图标映射（guid → 图片字节）。
    QVariantMap icons() const;

    /// 载入 menu.json，同目录会自动读取 parameters.json。
    Q_INVOKABLE QString localPath(const QUrl &url) const { return url.toLocalFile(); }
    Q_INVOKABLE bool load(const QString &path);
    static QString normalizedBlueprint(const QString &id);
    QString blueprintId() const { return m_blueprint; }
    bool loadPackage(const QByteArray &bytes);
    static QByteArray readPackage(const QString &path);
    void clear(const QString &title);
    void replaceWith(MenuModel &candidate);
    /// 返回参数类型（int / float / bool），未记录时返回空串。
    Q_INVOKABLE QString paramType(const QString &name) const;
    /// 去掉 Unity 富文本标签，只保留可见文字。
    Q_INVOKABLE QString cleanName(const QString &name) const;

signals:
    void aboutToLoad();
    void modelChanged();

private:
    QVariantList m_rootControls;
    QVariantMap m_paramTypes;
    QVariantMap m_icons;
    QString m_title, m_blueprint;
};
