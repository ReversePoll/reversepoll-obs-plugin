#pragma once

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QVector>
#include <QString>
#include <QTimer>
#include <QWebSocket>
#include <QJsonObject>
#include <QMap>

struct ReversePollQuestion {
    QString id;
    QString username;
    QString message;
    QString status;
    QString createdAt;
    QString answerText;
    QMap<QString, int> reactions;
    qint64 boostScore = 0;
    QString answeredAt;
    QString reactionSummary() const;
    /** Ranking weight: reaction upvotes minus downvotes plus boost score. */
    qint64 weight() const;
};

class ReversePollApi final : public QObject {
    Q_OBJECT

public:
    explicit ReversePollApi(QObject* parent = nullptr);

    void configure(QString baseUrl, QString token);
    void refresh();
    void stop();
    void changePage(const QString& status, int delta);
    void updateAnswer(const QString& id, const QString& answerText);
    void markAnswered(const QString& id, const QString& answerText = {});
    void pick(const QString& id);
    void unpick(const QString& id);
    void remove(const QString& id);
    void createQuestion(const QString& message);

Q_SIGNALS:
    void activeQuestionsReady(QVector<ReversePollQuestion> questions);
    void answeredQuestionsReady(QVector<ReversePollQuestion> questions);
    void operationFailed(QString message);
    void connectionChanged(QString message);
    void pageReady(QString status, int page, bool hasMore);
    void pageWindowChanged();
    void loadingChanged(bool loading);
    void questionSubmissionFinished(bool success);

private:
    void getQuestions(const QString& status);
    void send(const QString& method, const QString& path, const QByteArray& body = {}, const QJsonObject& confirmedEvent = {});
    QNetworkRequest request(const QString& path) const;
    bool validateConfiguration() const;
    bool checkReply(QNetworkReply* reply, const QByteArray& payload);
    void finishRead();
    void openRealtime(const QString& channel);
    void receiveRealtime(const QString& frame);
    void scheduleRefresh();
    void publishCachedQuestions();
    void applyQuestionEvent(const QJsonObject& data);
    void sortQuestions();

    QNetworkAccessManager m_network;
    QString m_baseUrl;
    QString m_token;
    QWebSocket m_socket;
    QTimer m_reconnect;
    QTimer m_debounce;
    QTimer m_watchdog;
    QString m_channelName;
    bool m_realtimeReady = false;
    int m_retryDelay = 1000;
    QVector<ReversePollQuestion> m_activeQuestions;
    QVector<ReversePollQuestion> m_answeredQuestions;
    QJsonObject m_reactionUpdates;
    QVector<QJsonObject> m_questionEvents;
    quint64 m_generation = 0;
    int m_pendingReads = 0;
    bool m_refreshPending = false;
    bool m_pageWindowDirty = false;
    bool m_connected = false;
    int m_activePage = 1;
    int m_answeredPage = 1;
    bool m_activeHasMore = false;
    bool m_answeredHasMore = false;
};
