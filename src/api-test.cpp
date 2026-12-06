#include "reversepoll-api.hpp"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QWebSocketServer>
#include <QWebSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost)) return 1;
    int mode = 0;
    int reads = 0;
    int httpReads = 0;
    bool delaySnapshots = false;
    bool pickedSnapshot = false;
    bool reactionRankedSnapshot = false;
    bool equalWeightSnapshot = false;
    int failures = 0;
    bool headersValid = true;
    bool writeSeen = false;
    bool deleteSeen = false;
    bool createSeen = false;
    QVector<bool> submissions;
    QVector<bool> loadingStates;
    bool cleared = false;
    QWebSocketServer websocket("Mock Centrifugo", QWebSocketServer::NonSecureMode);
    QWebSocket* peer = nullptr;
    int connections = 0;
    bool pongSeen = false;
    bool wsHasNoToken = true;
    int fireCount = -1;
    QVector<ReversePollQuestion> active, answered;
    QObject::connect(&websocket, &QWebSocketServer::newConnection, &app, [&] {
        peer = websocket.nextPendingConnection();
        QObject::connect(peer, &QWebSocket::disconnected, peer, &QObject::deleteLater);
        QObject::connect(peer, &QWebSocket::textMessageReceived, &app, [&](const QString& text) {
            if (text == "{}") { pongSeen = true; return; }
            const auto command = QJsonDocument::fromJson(text.toUtf8()).object();
            if (command.contains("connect")) {
                ++connections;
                peer->sendTextMessage("{\"id\":1,\"connect\":{\"subs\":{\"owner-channel\":{}},\"ping\":25,\"pong\":true}}\n{}");
            }
        });
    });
    QObject::connect(&server, &QTcpServer::newConnection, &app, [&] {
        while (auto* socket = server.nextPendingConnection()) {
            socket->setProperty("request", QByteArray());
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                if (socket->peek(4096).startsWith("GET /connection/websocket ")) {
                    wsHasNoToken = wsHasNoToken && !socket->peek(4096).contains("rp_obs_");
                    QObject::disconnect(socket, &QTcpSocket::readyRead, socket, nullptr);
                    websocket.handleConnection(socket);
                    return;
                }
                QByteArray request = socket->property("request").toByteArray() + socket->readAll();
                socket->setProperty("request", request);
                if (!request.contains("\r\n\r\n") || socket->property("done").toBool()) return;
                const int headerEnd = request.indexOf("\r\n\r\n");
                int contentLength = 0;
                for (const auto& line : request.left(headerEnd).split('\n'))
                    if (line.toLower().startsWith("content-length:")) contentLength = line.mid(15).trimmed().toInt();
                if (request.size() < headerEnd + 4 + contentLength) return;
                socket->setProperty("done", true);
                headersValid = headersValid && request.contains("Authorization: Bearer rp_obs_" + QByteArray(64, 'a') + "\r\n")
                    && !request.contains("channel_id=") && !request.contains("X-Auth-Token:");
                const bool deletion = request.startsWith("DELETE /api/obs/questions/question-1 ");
                deleteSeen = deleteSeen || deletion;
                const bool creation = request.startsWith("POST /api/obs/questions ");
                if (creation) {
                    const auto input = QJsonDocument::fromJson(request.mid(headerEnd + 4)).object();
                    createSeen = input.value("message").toString() == QString::fromUtf8("Привет из OBS") && input.size() == 1;
                }
                const bool write = creation || deletion || request.startsWith("POST /api/obs/questions/question-1/respond ");
                if (!write) ++httpReads;
                writeSeen = writeSeen || write;
                QByteArray body = write ? "{\"success\":true}" : "{\"questions\":[{\"id\":\"question-1\",\"username\":\"Viewer\",\"message\":\"Hello\",\"status\":\"new\",\"reactions\":{\"🔥\":2}}],\"channel_name\":\"owner-channel\",\"page\":1,\"has_more\":false}";
                if (creation) body = "{\"success\":true,\"question\":{\"type\":\"message\",\"id\":\"created-obs\",\"username\":\"Owner\",\"message\":\"Привет из OBS\",\"status\":\"new\"}}";
                if (creation && mode == 3) body = "{\"success\":false}";
                if (!write && pickedSnapshot) body.replace("\"questions\":[", "\"questions\":[{\"id\":\"boosted\",\"username\":\"Viewer\",\"message\":\"Boosted\",\"status\":\"new\",\"total_boost_score\":100},");
                if (!write && pickedSnapshot) body.replace("\"status\":\"new\",\"reactions\"", "\"status\":\"picked_for_answer\",\"reactions\"");
                // HTTP order is boost-only; the client must rank the page by reaction weight.
                if (!write && reactionRankedSnapshot) {
                    body.replace("\"questions\":[", "\"questions\":[{\"id\":\"low-react\",\"username\":\"Viewer\",\"message\":\"Low reactions\",\"status\":\"new\",\"created_at\":\"2026-11-22T16:00:00+00:00\",\"total_boost_score\":50},");
                    body.replace("\"reactions\":{\"🔥\":2}", "\"reactions\":{\"🔥\":60}");
                }
                if (!write && equalWeightSnapshot) body = R"({"questions":[{"id":"first","username":"Viewer","message":"First","status":"new","created_at":"2026-12-06T10:37:26+00:00","total_boost_score":0},{"id":"second","username":"Viewer","message":"Second","status":"new","created_at":"2026-12-06T10:37:32+00:00","total_boost_score":0},{"id":"third","username":"Viewer","message":"Third","status":"new","created_at":"2026-12-06T10:37:38+00:00","total_boost_score":0}],"channel_name":"owner-channel","page":1,"has_more":false})";
                if (mode == 1) body = "<html>not JSON</html>";
                if (mode == 2) body = "{\"error\":\"Unauthorized\"}";
                const QByteArray response = "HTTP/1.1 " + QByteArray(mode == 2 ? "401 Unauthorized" : "200 OK")
                    + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body;
                QTimer::singleShot(delaySnapshots && !write ? 250 : 0, socket, [socket, response] {
                    socket->write(response);
                    socket->disconnectFromHost();
                });
            });
        }
    });
    ReversePollApi api;
    QObject::connect(&api, &ReversePollApi::loadingChanged, &app, [&](bool loading) { loadingStates.push_back(loading); });
    QObject::connect(&api, &ReversePollApi::questionSubmissionFinished, &app, [&](bool success) { submissions.push_back(success); });
    QObject::connect(&api, &ReversePollApi::activeQuestionsReady, &app, [&](auto questions) {
        active = questions;
        if (questions.isEmpty()) cleared = true;
        else if (questions[0].message == "Hello") {
            ++reads;
            fireCount = questions[0].reactions.value("🔥");
        }
    });
    QObject::connect(&api, &ReversePollApi::answeredQuestionsReady, &app, [&](auto questions) { answered = questions; });
    QObject::connect(&api, &ReversePollApi::operationFailed, &app, [&](QString) { ++failures; });
    auto wait = [] {
        QEventLoop loop;
        QTimer::singleShot(650, &loop, &QEventLoop::quit);
        loop.exec();
    };
    api.configure("http://127.0.0.1:" + QString::number(server.serverPort()), "rp_obs_" + QString(64, 'a'));
    api.refresh();
    wait();
    if (reads < 2 || httpReads != 4 || !headersValid || failures != 0 || connections != 1 || !pongSeen || !wsHasNoToken || fireCount != 2) return 2;
    const int beforeIdle = reads;
    const int requestsBeforeIdle = httpReads;
    for (int i = 0; i < 9; ++i) wait();
    if (reads != beforeIdle || httpReads != requestsBeforeIdle) return 7;
    peer->sendTextMessage("{\"push\":{\"channel\":\"owner-channel\",\"pub\":{\"data\":{\"type\":\"reaction_batch_update\",\"updates\":{\"question-1\":{\"🔥\":7}}}}}}");
    wait();
    if (fireCount != 7 || httpReads != requestsBeforeIdle) return 8;
    peer->sendTextMessage("{\"push\":{\"channel\":\"owner-channel\",\"pub\":{\"data\":{\"type\":\"reaction_batch_update\",\"updates\":{\"question-1\":{}}}}}}");
    wait();
    if (fireCount != 0 || httpReads != requestsBeforeIdle) return 9;
    peer->sendTextMessage("{\"push\":{\"channel\":\"foreign-channel\",\"pub\":{\"data\":{\"type\":\"question:answered\"}}}}");
    wait();
    if (httpReads != requestsBeforeIdle) return 12;
    auto publish = [&](QJsonObject data) {
        peer->sendTextMessage(QString::fromUtf8(QJsonDocument(QJsonObject{{"push", QJsonObject{
            {"channel", "owner-channel"}, {"pub", QJsonObject{{"data", data}}}}}}).toJson(QJsonDocument::Compact)));
        wait();
    };
    publish({{"type", "message"}, {"id", "question-2"}, {"username", "New viewer"}, {"message", "New question"},
        {"created_at", "2026-11-22T17:00:00+00:00"}});
    if (active.size() != 2 || httpReads != requestsBeforeIdle) return 10;
    publish({{"type", "question:update"}, {"question_id", "question-2"}, {"message", "Edited"}});
    publish({{"type", "question:pick_for_respond"}, {"question_id", "question-2"}});
    bool edited = false;
    for (const auto& q : active) if (q.id == "question-2") edited = q.message == "Edited" && q.status == "picked_for_answer";
    if (!edited) return 14;
    publish({{"type", "question:unpicked"}, {"question_id", "question-2"}});
    for (const auto& q : active) if (q.id == "question-2" && q.status != "new") return 15;
    publish({{"type", "boost_update"}, {"updates", QJsonObject{{"question-2", QJsonObject{{"ranking_score", 100}}}}}});
    if (active.first().id != "question-2") return 16;
    publish({{"type", "question:pick_for_respond"}, {"question_id", "question-1"}});
    if (active.first().id != "question-1") return 23;
    publish({{"type", "question:unpicked"}, {"question_id", "question-1"}});
    if (active.first().id != "question-2") return 24;
    // Reactions re-rank loaded rows like on the website: upvotes minus downvotes plus boost.
    // Unknown emojis are displayed but never ranked.
    publish({{"type", "reaction_batch_update"}, {"updates", QJsonObject{{"question-1", QJsonObject{{"👍", 150}, {"👎", 30}}}}}});
    if (active.first().id != "question-1") return 33;
    publish({{"type", "reaction_batch_update"}, {"updates", QJsonObject{{"question-1", QJsonObject{{"👍", 150}, {"👎", 60}, {"🗿", 10}, {"🎉", 500}}}}}});
    if (active.first().id != "question-2") return 34;
    publish({{"type", "reaction_batch_update"}, {"updates", QJsonObject{{"question-1", QJsonObject{}}}}});
    if (active.first().id != "question-2" || httpReads != requestsBeforeIdle) return 35;
    // Website order for ties and picked questions: newest first; weight is ignored once picked.
    publish({{"type", "message"}, {"id", "question-4"}, {"username", "Viewer"}, {"message", "Newest"},
        {"created_at", "2026-11-22T18:00:00+00:00"}});
    publish({{"type", "boost_update"}, {"updates", QJsonObject{{"question-2", QJsonObject{{"ranking_score", 0}}}}}});
    if (active.first().id != "question-4" || active.last().id != "question-1") return 37;
    publish({{"type", "reaction_batch_update"}, {"updates", QJsonObject{{"question-1", QJsonObject{{"👍", 500}}}}}});
    publish({{"type", "question:pick_for_respond"}, {"question_id", "question-1"}});
    publish({{"type", "question:pick_for_respond"}, {"question_id", "question-2"}});
    if (active.first().id != "question-2" || active.last().id != "question-4") return 38;
    publish({{"type", "question:unpicked"}, {"question_id", "question-1"}});
    publish({{"type", "reaction_batch_update"}, {"updates", QJsonObject{{"question-1", QJsonObject{}}}}});
    publish({{"type", "question:removed"}, {"question_id", "question-4"}});
    if (active.size() != 2 || httpReads != requestsBeforeIdle) return 39;
    publish({{"type", "question:answered"}, {"question_id", "question-2"}, {"username", "New viewer"}, {"message", "Edited"},
        {"answered_at", "2026-11-22T17:01:00+00:00"}, {"answer_text", "Answer"}});
    if (active.size() != 1 || answered.first().id != "question-2") return 17;
    publish({{"type", "question:answer_update"}, {"question_id", "question-2"}, {"answer_text", "New answer"}});
    if (answered.first().answerText != "New answer") return 18;
    publish({{"type", "message"}, {"id", "question-3"}, {"username", "Viewer"}, {"message", "Duplicate"}});
    publish({{"type", "message"}, {"id", "question-3"}, {"username", "Viewer"}, {"message", "Duplicate updated"}});
    if (active.size() != 2) return 21;
    publish({{"type", "question:removed"}, {"question_id", "question-3"}});
    publish({{"type", "question:removed"}, {"question_id", "question-1"}});
    if (!active.isEmpty() || httpReads != requestsBeforeIdle) return 19;
    int previousRequests = httpReads;
    peer->close();
    for (int i = 0; i < 4; ++i) wait();
    if (connections != 2 || httpReads != previousRequests + 2) return 11;
    previousRequests = httpReads;
    api.pick("question-1");
    wait();
    if (!writeSeen || httpReads != previousRequests) return 3;
    delaySnapshots = true;
    api.refresh();
    QTimer::singleShot(100, &app, [&] {
        peer->sendTextMessage("{\"push\":{\"channel\":\"owner-channel\",\"pub\":{\"data\":{\"type\":\"question:removed\",\"question_id\":\"question-1\"}}}}");
    });
    wait();
    if (!active.isEmpty() || !answered.isEmpty() || httpReads != previousRequests + 2) return 20;
    delaySnapshots = false;
    int dirtyWindows = 0;
    QObject::connect(&api, &ReversePollApi::pageWindowChanged, &app, [&] { ++dirtyWindows; });
    const int beforeBurst = httpReads;
    for (int i = 0; i < 55; ++i) {
        const QJsonObject data{{"type", "message"}, {"id", QString("burst-%1").arg(i)},
            {"username", "Viewer"}, {"message", "Burst"}, {"total_boost_score", i}};
        peer->sendTextMessage(QString::fromUtf8(QJsonDocument(QJsonObject{{"push", QJsonObject{
            {"channel", "owner-channel"}, {"pub", QJsonObject{{"data", data}}}}}}).toJson(QJsonDocument::Compact)));
    }
    wait();
    if (active.size() != 50 || active.first().boostScore != 54 || dirtyWindows == 0 || httpReads != beforeBurst) return 22;
    reactionRankedSnapshot = true;
    api.refresh();
    wait();
    // The snapshot arrives boost-first (50 > 0); 60 upvotes outrank it after the client sort.
    if (active.size() != 2 || active.first().id != "question-1" || active.last().id != "low-react") return 36;
    reactionRankedSnapshot = false;
    equalWeightSnapshot = true;
    api.refresh();
    wait();
    if (active.size() != 3 || active[0].id != "third" || active[1].id != "second" || active[2].id != "first") return 40;
    equalWeightSnapshot = false;
    pickedSnapshot = true;
    api.refresh();
    wait();
    if (active.size() != 2 || active.first().id != "question-1" || active.first().status != "picked_for_answer") return 25;
    pickedSnapshot = false;
    const int beforeDelete = httpReads;
    api.remove("question-1");
    wait();
    if (!deleteSeen || active.size() != 1 || active.first().id != "boosted" || httpReads != beforeDelete) return 26;
    // Reload is explicit and must replace, rather than merge, the current list.
    loadingStates.clear();
    api.refresh();
    wait();
    if (httpReads != beforeDelete + 2 || active.size() != 1 || active.first().id != "question-1"
        || loadingStates != QVector<bool>({true, false})) return 27;
    delaySnapshots = true;
    api.refresh();
    QTimer::singleShot(100, &app, [&] { api.remove("question-1"); });
    wait();
    if (!active.isEmpty() || !answered.isEmpty()) return 28;
    delaySnapshots = false;
    submissions.clear();
    const int beforeCreate = httpReads;
    api.createQuestion(QString::fromUtf8("  Привет из OBS  "));
    wait();
    if (!createSeen || active.size() != 1 || active.first().id != "created-obs"
        || httpReads != beforeCreate || submissions != QVector<bool>({true})) return 29;
    publish({{"type", "message"}, {"id", "created-obs"}, {"username", "Owner"}, {"message", "Привет из OBS"}});
    if (active.size() != 1 || httpReads != beforeCreate) return 30;
    delaySnapshots = true;
    api.refresh();
    QTimer::singleShot(100, &app, [&] { api.createQuestion(QString::fromUtf8("Привет из OBS")); });
    wait();
    if (active.size() != 2) return 31;
    delaySnapshots = false;
    const int beforeFailure = failures;
    mode = 3;
    api.createQuestion(QString::fromUtf8("Привет из OBS"));
    wait();
    if (active.size() != 2 || submissions.last() || failures != beforeFailure + 1) return 32;
    // Restore the shared error counter expected by the existing read-failure checks.
    failures = beforeFailure;
    int previousReads = reads;
    mode = 1;
    api.refresh();
    wait();
    if (reads != previousReads || failures != 2) return 4;
    mode = 2;
    cleared = false;
    api.refresh();
    wait();
    if (!cleared || failures != 3) return 5;
    api.refresh();
    wait();
    if (failures != 3) return 6;
    const int readsAfterStop = httpReads;
    for (int i = 0; i < 3; ++i) wait();
    if (httpReads != readsAfterStop || connections != 2) return 13;
    std::puts("PASS: WS local create/edit/pick/unpick/answer/remove/boost, no event or write GETs, reactions, reconnect sync and 401");
    return 0;
}
