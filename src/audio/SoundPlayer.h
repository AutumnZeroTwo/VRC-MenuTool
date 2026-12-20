#pragma once

#include <QHash>
#include <QElapsedTimer>
#include <QObject>

class QSoundEffect;

/// 界面音效播放器：预载内置短音效，按设置里的音量播放。
class SoundPlayer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)

public:
    explicit SoundPlayer(QObject *parent = nullptr);

    /// 音量（0 ~ 1），0 表示静音。
    qreal volume() const;
    void setVolume(qreal value);

    /// 播放指定音效，音量为 0 时直接跳过。
    Q_INVOKABLE void play(const QString &name);

signals:
    void volumeChanged();

private:
    QElapsedTimer m_lastStep;
    QHash<QString, QSoundEffect *> m_effects;
    qreal m_volume = 0.6;
};
