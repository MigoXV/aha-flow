#include "network/adapter_client.h"
#include "network/realtime_client.h"
#include "core/vad.h"
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

using namespace aha;
class AdapterTest final : public QObject
{
    Q_OBJECT
  private slots:
    void validation()
    {
        for (auto id : {"", ".", "..", "a/b", "a\\b", "x y", "x\ty", "<bad>", "x\x7f"})
            QVERIFY(!EngineConfig::validAdapterId(id));
        QVERIFY(EngineConfig::validAdapterId("人名+%#?"));
        QVERIFY(!EngineConfig::validAdapterId(QString(86, QChar(0x4E00))));
        AdapterClient client;
        QSignalSpy failed(&client, &AdapterClient::failed);
        EngineConfig config;
        config.enableAha = false;
        client.request(config, AdapterClient::List);
        config.enableAha = true;
        config.baseUrl = "https://api.openai.com";
        client.request(config, AdapterClient::List);
        QCOMPARE(failed.size(), 2);
        QVERIFY(!client.busy());
    }
    void writesAndErrors()
    {
        QTemporaryDir tmp;
        QFile file(tmp.filePath("weight.safetensors"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("binary\0body", 11);
        file.close();
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        EngineConfig config;
        config.apiKey = "placeholder";
        config.baseUrl = QString("http://127.0.0.1:%1/v1").arg(server.serverPort());
        const QString id = "人名+%?#";
        const QByteArray item =
            R"({"object":"adapter","type":"prompt_tuning","id":"人名+%?#","model":"test","config":{"num_virtual_tokens":2},"description":"姓名"})";
        QByteArray request;
        QByteArray body;
        int status = 200;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto *s = server.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [&, s] {
                request += s->readAll();
                int end = request.indexOf("\r\n\r\n");
                if (end < 0)
                    return;
                for (auto line : request.left(end).split('\n')) {
                    if (line.toLower().startsWith("content-length:") &&
                        request.size() < end + 4 + line.mid(15).trimmed().toInt())
                        return;
                }
                s->write("HTTP/1.1 " + QByteArray::number(status) + " Result\r\nConnection: close\r\nContent-Length: " +
                         QByteArray::number(body.size()) + "\r\n\r\n" + body);
                s->disconnectFromHost();
            });
        });
        AdapterClient client;
        QSignalSpy writes(&client, &AdapterClient::changed), errors(&client, &AdapterClient::failed);
        QList<Adapter> items;
        connect(&client, &AdapterClient::listed, this, [&](const QList<Adapter> &result) { items = result; });
        body = R"({"object":"list","data":[{"type":"new"},)" + item + "]}";
        client.request(config, AdapterClient::List);
        QTRY_COMPARE(items.size(), 1);
        QCOMPARE(items[0].description, "姓名");
        QVERIFY(request.toLower().contains("authorization: bearer placeholder"));
        QVERIFY(request.startsWith("GET /v1/audio/transcriptions/adapters HTTP/"));
        request.clear();
        body = item;
        status = 201;
        client.request(config, AdapterClient::Create, id, {file.fileName(), "姓名", "文字"});
        QTRY_COMPARE(writes.size(), 1);
        QVERIFY(request.contains("name=\"id\""));
        QVERIFY(request.contains("name=\"description\""));
        QVERIFY(request.contains(QByteArray("binary\0body", 11)));
        request.clear();
        status = 200;
        client.request(config, AdapterClient::Replace, id, {file.fileName(), std::nullopt, ""});
        QTRY_COMPARE(writes.size(), 2);
        QVERIFY(request.startsWith("PUT /v1/audio/transcriptions/adapters/" + QUrl::toPercentEncoding(id) + " HTTP/"));
        QVERIFY(!request.contains("name=\"id\""));
        QVERIFY(!request.contains("name=\"description\""));
        QVERIFY(request.contains("name=\"details\""));
        status = 204;
        body.clear();
        request.clear();
        client.request(config, AdapterClient::Remove, id);
        QTRY_COMPARE(writes.size(), 3);
        QVERIFY(
            request.startsWith("DELETE /v1/audio/transcriptions/adapters/" + QUrl::toPercentEncoding(id) + " HTTP/"));
        for (int code : {200, 301, 400, 401, 403, 404, 405, 409, 413, 429, 500}) {
            status = code;
            request.clear();
            body = "placeholder";
            client.request(config, AdapterClient::List);
            QTRY_COMPARE(errors.size(), 1);
            QCOMPARE(errors[0][1].toInt(), code);
            QVERIFY(!errors.takeFirst()[2].toString().contains("placeholder"));
        }
        client.request(config, AdapterClient::List);
        client.cancel();
        QVERIFY(!client.busy());
        QVERIFY(errors.isEmpty());
    }
    void isolatedEngine()
    {
        const auto port = qEnvironmentVariableIntValue("AHA_FLOW_TEST_STORE_PORT");
        if (!port)
            QSKIP("Requires a disposable local qwen-asr prompt store.");
        EngineConfig cfg;
        cfg.baseUrl = QString("http://127.0.0.1:%1").arg(port);
        cfg.model = "qwen3-asr";
        AdapterClient client;
        QString error;
        connect(&client, &AdapterClient::failed, this, [&](auto, int, const QString &msg) { error = msg; });
        QList<Adapter> items;
        connect(&client, &AdapterClient::listed, this, [&](const QList<Adapter> &list) { items = list; });
        const QString id = "aha-flow-测试%#";
        const auto file = qEnvironmentVariable("AHA_FLOW_TEST_STORE_FILE");
        client.request(cfg, AdapterClient::Create, id, {file, "临时", "示例"});
        QTRY_VERIFY(!client.busy());
        QVERIFY2(error.isEmpty(), qPrintable(error));
        client.request(cfg, AdapterClient::Replace, id, {file, std::nullopt, ""});
        QTRY_VERIFY(!client.busy());
        QVERIFY2(error.isEmpty(), qPrintable(error));
        client.request(cfg, AdapterClient::List);
        QTRY_VERIFY(!client.busy());
        QCOMPARE(items.size(), 2);
        QCOMPARE(items.first().id, id);
        QCOMPARE(items.first().description, "临时");
        QVERIFY(items.first().details.isEmpty());
        auto vad = VadPostProcessing().json();
        vad["min_silence_frame"] = 40;
        cfg.realtimeOptions = {{"turn_detection", QJsonObject{{"type", "server_vad"}, {"post_processing", vad}}},
                               {"transcription", QJsonObject{{"soft_prompt", id}}}};
        RealtimeClient realtime;
        QSignalSpy ready(&realtime, &RealtimeClient::ready);
        connect(&realtime, &RealtimeClient::failed, this, [&](const QString &msg) { error = msg; });
        realtime.start(cfg);
        QTRY_VERIFY(!ready.isEmpty() || !error.isEmpty());
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto input = realtime.effectiveConfiguration()["audio"].toObject()["input"].toObject();
        QCOMPARE(input["turn_detection"].toObject()["post_processing"].toObject(), vad);
        QCOMPARE(input["transcription"].toObject()["soft_prompt"].toString(), id);
        realtime.stop();
        client.request(cfg, AdapterClient::Remove, id);
        QTRY_VERIFY(!client.busy());
        QVERIFY2(error.isEmpty(), qPrintable(error));
        client.request(cfg, AdapterClient::List);
        QTRY_VERIFY(!client.busy());
        QCOMPARE(items.size(), 1);
        QCOMPARE(items.first().id, "initial");
    }
};
QTEST_GUILESS_MAIN(AdapterTest)
#include "adapter_test.moc"
