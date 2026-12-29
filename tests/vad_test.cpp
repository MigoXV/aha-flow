#include "core/vad.h"
#include "core/transcription.h"
#include <QTest>
#include <QJsonArray>
#include <QJsonDocument>

using namespace aha;
class VadTest : public QObject
{
    Q_OBJECT
  private slots:
    void reference()
    {
        // qwen-asr 0f97568, StreamVadPostprocessor.process_one_frame, zero-based indices.
        QFile reference(QFINDTESTDATA("fixtures/firered.json"));
        QVERIFY(reference.open(QFile::ReadOnly));
        auto cases = QJsonDocument::fromJson(reference.readAll()).array();
        QCOMPARE(cases.size(), 7);
        for (const auto &entry : cases) {
            const auto o = entry.toObject();
            auto v = VadPostProcessing::fromJson(o["config"].toObject());
            QCOMPARE(v.json(), o["config"].toObject());
            auto result = simulateVad(v, exampleProbabilities());
            const auto smooth = o["smooth"].toArray();
            QCOMPARE(result.smoothed.size(), smooth.size());
            QJsonArray transitions, segments;
            for (int i = 0; i < smooth.size(); ++i) {
                QVERIFY(qAbs(result.smoothed[i] - smooth[i].toDouble()) <= .00050001);
                if (!i || result.speech[i] != result.speech[i - 1])
                    transitions.append(QJsonArray{i, int(result.speech[i])});
            }
            for (auto seg : result.segments)
                segments.append(QJsonArray{seg.start, seg.confirmed, seg.end});
            QCOMPARE(transitions, o["transitions"].toArray());
            QCOMPARE(segments, o["segments"].toArray());
        }
    }
    void wire()
    {
        EngineConfig cfg;
        cfg.baseUrl = "http://localhost:50052";
        const auto data = VadPostProcessing{}.json();
        cfg.realtimeOptions = {
            {"turn_detection", QJsonObject{{"type", "server_vad"}, {"post_processing", data}, {"threshold", .4}}}};
        auto input = [&] { return sessionUpdate(cfg)["session"].toObject()["audio"].toObject()["input"].toObject(); };
        auto d = input()["turn_detection"].toObject();
        QCOMPARE(d["post_processing"].toObject(), data);
        QVERIFY(!d.contains("threshold"));
        cfg.realtimeOptions["turn_detection"] = d;
        cfg.realtimeOptions["noise_reduction"] = QJsonObject{{"type", "near_field"}};
        QVERIFY(cfg.validationError().contains("降噪"));
        cfg.realtimeOptions["noise_reduction"] = QJsonValue::Null;
        QVERIFY(cfg.validationError().isEmpty());
        cfg.enableAha = false;
        QVERIFY(!input().contains("turn_detection"));
        cfg.enableAha = true;
        cfg.baseUrl = "https://api.openai.com";
        QVERIFY(!input().contains("turn_detection"));
        for (const QJsonValue &invalid : QJsonArray{false, 0, 2001, 2.5, "8"})
            QVERIFY(!VadPostProcessing::validate({{"min_speech_frame", invalid}}).isEmpty());
        QVERIFY(!VadPostProcessing::validate({{"max_speech_frame", 7}}).isEmpty());
        QVERIFY(!VadPostProcessing::validate({{"speech_threshold", 1.1}}).isEmpty());
        QVERIFY(VadPostProcessing::validate({{"speech_threshold", 0}, {"max_speech_frame", 2000}}).isEmpty());
    }
};
QTEST_GUILESS_MAIN(VadTest)
#include "vad_test.moc"
