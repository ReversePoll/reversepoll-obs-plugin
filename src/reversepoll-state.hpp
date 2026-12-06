#pragma once

#include "reversepoll-api.hpp"

#include <QObject>
#include <QMutex>

struct ReversePollSnapshot {
    QVector<ReversePollQuestion> questions;
    int backgroundAlpha = 224;
    int cardRadius = 8;
    int cardSpacing = 8;
    int cardPadding = 12;
    int fontSize = 15;
    bool showUsername = true;
    bool showReactions = true;
    bool animations = true;
    int overlayScroll = 0;
    quint64 revision = 1;
};

class ReversePollState final : public QObject {
    Q_OBJECT
public:
    static ReversePollState& instance();

    ReversePollApi* api() { return &m_api; }
    ReversePollSnapshot snapshot() const;
    void setQuestions(QVector<ReversePollQuestion> questions);
    void setBackgroundAlpha(int alpha);
    void setOverlayScroll(int index);
    void setAppearance(int radius, int spacing, int padding, int fontSize,
                       bool username, bool reactions, bool animations);

Q_SIGNALS:
    void questionsChanged();
    void appearanceChanged();

private:
    ReversePollState();
    ReversePollApi m_api;
    mutable QMutex m_mutex;
    ReversePollSnapshot m_snapshot;
};
