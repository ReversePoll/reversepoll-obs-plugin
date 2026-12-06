#include "reversepoll-state.hpp"
#include <QFontDatabase>

ReversePollState& ReversePollState::instance()
{
    static ReversePollState state;
    return state;
}

ReversePollState::ReversePollState()
{
    QFontDatabase::addApplicationFont(":/reversepoll/fonts/Inter.ttf");
    connect(&m_api, &ReversePollApi::activeQuestionsReady, this,
            [this](QVector<ReversePollQuestion> questions) {
                setQuestions(std::move(questions));
            });
}

void ReversePollState::setBackgroundAlpha(int alpha)
{
    const int bounded = qBound(0, alpha, 255);
    {
        QMutexLocker lock(&m_mutex);
        if (bounded == m_snapshot.backgroundAlpha) return;
        m_snapshot.backgroundAlpha = bounded;
        ++m_snapshot.revision;
    }
    Q_EMIT appearanceChanged();
}

void ReversePollState::setOverlayScroll(int index)
{
    {
        QMutexLocker lock(&m_mutex);
        int count = 0;
        for (const auto& question : m_snapshot.questions)
            if (question.status != "picked_for_answer") ++count;
        const int bounded = qBound(0, index, qMax(0, count - 1));
        if (bounded == m_snapshot.overlayScroll) return;
        m_snapshot.overlayScroll = bounded;
        ++m_snapshot.revision;
    }
    Q_EMIT appearanceChanged();
}

ReversePollSnapshot ReversePollState::snapshot() const
{
    QMutexLocker lock(&m_mutex);
    return m_snapshot;
}

void ReversePollState::setAppearance(int radius, int spacing, int padding, int fontSize,
                                    bool username, bool reactions, bool animations)
{
    {
        QMutexLocker lock(&m_mutex);
        m_snapshot.cardRadius = qBound(0, radius, 24);
        m_snapshot.cardSpacing = qBound(4, spacing, 32);
        m_snapshot.cardPadding = qBound(8, padding, 24);
        m_snapshot.fontSize = qBound(12, fontSize, 28);
        m_snapshot.showUsername = username;
        m_snapshot.showReactions = reactions;
        m_snapshot.animations = animations;
        ++m_snapshot.revision;
    }
    Q_EMIT appearanceChanged();
}

void ReversePollState::setQuestions(QVector<ReversePollQuestion> questions)
{
    {
        QMutexLocker lock(&m_mutex);
        m_snapshot.questions = std::move(questions);
        int count = 0;
        for (const auto& question : m_snapshot.questions)
            if (question.status != "picked_for_answer") ++count;
        m_snapshot.overlayScroll = qMin(m_snapshot.overlayScroll, qMax(0, count - 1));
        ++m_snapshot.revision;
    }
    Q_EMIT questionsChanged();
}
