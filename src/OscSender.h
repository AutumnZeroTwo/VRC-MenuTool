#pragma once

#include <QHostAddress>
#include <QJsonArray>
#include <QObject>
#include <QUdpSocket>

/// OSC 发送器：把菜单参数发到 VRChat 的 /avatar/parameters/ 地址。
class OscSender : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString target READ target WRITE setTarget NOTIFY targetChanged)

public:
    explicit OscSender(QObject *parent = nullptr);

    /// 返回当前目标地址（ip:port）。
    QString target() const;
    /// 设置目标地址，格式 ip:port。
    void setTarget(const QString &target);

    /// 发送 int 参数。
    Q_INVOKABLE void sendInt(const QString &parameter, int value);
    /// 发送 bool 参数。
    Q_INVOKABLE void sendBool(const QString &parameter, bool value);
    /// 发送 float 参数。
    Q_INVOKABLE void sendFloat(const QString &parameter, double value);
    /// 按参数类型自动选择 OSC 类型发送。
    Q_INVOKABLE void sendTyped(const QString &parameter, const QString &type,
                               double value, bool axis = false);

    static QString defaultAddress(const QString &parameter);
    QString inputAddress(const QString &name) const;
    QString inputType(const QString &name) const { return m_types.value(name); }
    QString parameterFor(const QString &address) const { return m_names.value(address); }
    void setMappings(const QJsonArray &parameters);
    void loadAvatar(const QString &id);

signals:
    void targetChanged();

private:
    /// 打包并发送一条 OSC 消息。
    void sendMessage(const QString &address, const QByteArray &tags, const QByteArray &payload);

    QHash<QString, QString> m_inputs, m_names, m_types;
    QUdpSocket m_socket;
    QHostAddress m_address;
    quint16 m_port = 9000;
};
