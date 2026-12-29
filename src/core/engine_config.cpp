#include "core/vad.h"
#include "core/engine_config.h"

#include <QUrlQuery>
#include <QRegularExpression>

namespace aha
{

QUrl EngineConfig::serviceUrl(const QString &path) const
{
    QString address = baseUrl.trimmed();
    if (address.isEmpty())
        return {};
    if (!address.contains(QStringLiteral("://")))
        address.prepend(QStringLiteral("https://"));
    QUrl url(address, QUrl::StrictMode);
    if (url.scheme() == QStringLiteral("ws"))
        url.setScheme(QStringLiteral("http"));
    else if (url.scheme() == QStringLiteral("wss"))
        url.setScheme(QStringLiteral("https"));
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https"))) {
        return {};
    }
    url.setPath(path);
    url.setQuery(QString());
    url.setFragment(QString());
    return url;
}

bool EngineConfig::isOfficialOpenAi() const
{
    return modelsUrl().host().compare(QStringLiteral("api.openai.com"), Qt::CaseInsensitive) == 0;
}
bool EngineConfig::usesAha() const
{
    return enableAha && !modelsUrl().isEmpty() && !isOfficialOpenAi();
}

bool EngineConfig::validAdapterId(const QString &name)
{
    static const QRegularExpression invalid(QStringLiteral(R"([\s<>/\\\x00-\x1f\x7f])"),
                                            QRegularExpression::UseUnicodePropertiesOption);
    return !name.isEmpty() && name != "." && name != ".." && name.toUtf8().size() <= 256 && !name.contains(invalid);
}

QString EngineConfig::validationError() const
{
    if (modelsUrl().isEmpty())
        return QStringLiteral("请输入有效的 HTTP/HTTPS 服务基地址。");
    if (model.trimmed().isEmpty())
        return QStringLiteral("请选择转写模型。");
    const auto detection = realtimeOptions.value("turn_detection").toObject();
    const auto post = detection.value("post_processing");
    if (usesAha() && !post.isUndefined() && !post.isNull()) {
        if (!post.isObject() || detection.value("type") != "server_vad")
            return "FireRedVAD 需要服务端断句";
        if (realtimeOptions.value("noise_reduction").isObject())
            return "使用 FireRedVAD 时，请将输入降噪设为跟随服务端或关闭。";
        const auto error = VadPostProcessing::validate(post.toObject());
        if (!error.isEmpty())
            return error;
    }
    const auto name = realtimeOptions.value("transcription").toObject().value("soft_prompt");
    if (usesAha() && !name.isUndefined()) {
        if (!validAdapterId(name.toString()))
            return QStringLiteral("请选择软提示词，标识不能包含空白、斜杠或尖括号，最长 256 字节。");
        if (realtimeDraft.value("__unloadedAt").toString() == modelsUrl().toString())
            return "已选软提示词已卸载，请重新选用或关闭软提示词。";
    }
    return {};
}

QStringList EngineConfig::transcriptionModels(const QStringList &models) const
{
    if (!isOfficialOpenAi())
        return models;
    // Official transcription-session model families, including dated snapshots.
    static const QRegularExpression supported(QStringLiteral(
        "^(whisper-1|gpt-(4o-transcribe(-diarize)?|4o-mini-transcribe|live-transcribe|transcribe|realtime-whisper))"
        "(-[0-9]{4}-[0-9]{2}-[0-9]{2})?$"));
    QStringList result;
    for (const auto &model : models)
        if (supported.match(model).hasMatch() && !result.contains(model))
            result.append(model);
    return result;
}

QUrl EngineConfig::modelsUrl() const
{
    return serviceUrl(QStringLiteral("/v1/models"));
}

QUrl EngineConfig::realtimeUrl() const
{
    QUrl url = serviceUrl(QStringLiteral("/v1/realtime"));
    if (url.isEmpty()) {
        return {};
    }
    url.setScheme(url.scheme() == QStringLiteral("https") ? QStringLiteral("wss") : QStringLiteral("ws"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("intent"), QStringLiteral("transcription"));
    if (usesAha()) {
        query.addQueryItem(QStringLiteral("x_aha"), QStringLiteral("v1"));
    }
    url.setQuery(query);
    return url;
}

} // namespace aha
