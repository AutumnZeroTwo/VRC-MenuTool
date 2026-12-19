#include "SoundPlayer.h"

#include <QDebug>
#include <QSoundEffect>
#include <QStringList>
#include <QUrl>
#include <QtGlobal>

SoundPlayer::SoundPlayer(QObject *parent)
    : QObject(parent)
{
    const QStringList names = {"click", "back", "hover", "tick", "on", "off"};
    for (const QString &name : names) {
        auto *effect = new QSoundEffect(this);
        effect->setSource(QUrl(QStringLiteral("qrc:/sounds/%1.wav").arg(name)));
        effect->setVolume(m_volume);
        connect(effect, &QSoundEffect::statusChanged, effect, [name, effect]() {
            if (effect->status() == QSoundEffect::Error) {
                qWarning() << "[音效] 加载失败：" << name;
            }
        });
        m_effects.insert(name, effect);
    }
}

qreal SoundPlayer::volume() const
{
    return m_volume;
}

void SoundPlayer::setVolume(qreal value)
{
    const qreal clamped = qBound(0.0, value, 1.0);
    if (qFuzzyCompare(m_volume, clamped)) {
        return;
    }
    m_volume = clamped;
    for (QSoundEffect *effect : m_effects) {
        effect->setVolume(m_volume);
    }
    emit volumeChanged();
}

void SoundPlayer::play(const QString &name)
{
    if (m_volume <= 0.0) {
        return;
    }
    if (name == "hover" || name == "tick") {
        if (m_lastStep.isValid() && m_lastStep.elapsed() < 55) return;
        m_lastStep.start();
    }
    QSoundEffect *effect = m_effects.value(name);
    if (!effect) {
        effect = m_effects.value(QStringLiteral("click"));
    }
    if (effect) {
        effect->play();
    }
}
