#pragma once

#include <QWidget>
#include "reversepoll-api.hpp"

class QLineEdit;
class QSlider;
class QListWidget;

class ReversePollDock final : public QWidget {
    Q_OBJECT
public:
    explicit ReversePollDock(QWidget* parent = nullptr);

private:
    void renderQuestions(QListWidget* list, const QVector<struct ReversePollQuestion>& questions, bool actions);

    QLineEdit* m_baseUrl;
    QLineEdit* m_token;
    QSlider* m_alpha;
    QListWidget* m_active;
    QListWidget* m_answered;
};
