#pragma once

#include "reversepoll-state.hpp"
#include <QImage>
#include <QElapsedTimer>

inline constexpr int ReversePollOverlayWidth = 450;
inline constexpr int ReversePollOverlayHeight = 800;

QImage renderReversePoll(const ReversePollSnapshot& snapshot, int width, int height);
QString reversePollCompactNumber(qint64 value);

// Each source owns its transition state; stable question IDs survive reordering.
class ReversePollAnimator {
public:
    QImage render(const ReversePollSnapshot& snapshot, int width, int height, qint64 now);
    bool active() const { return m_active; }
private:
    struct Card {
        QString id;
        QImage image;
        qreal fromY = 0, targetY = 0, fromAlpha = 0, targetAlpha = 1;
        qint64 started = 0;
        bool removing = false;
        QImage previousImage;
    };
    QVector<Card> m_cards;
    quint64 m_revision = 0;
    int m_width = 0, m_height = 0;
    int m_scroll = 0;
    bool m_active = false;
};
