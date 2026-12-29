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
        const auto error = VadPostProcessing::validate(post.toObject());
        if (!error.isEmpty())
            return error;
    }
    const auto name = realtimeOptions.value("transcription").toObject().value("soft_prompt");
    if (usesAha() && !name.isUndefined()) {
        static const QRegularExpression invalid(QStringLiteral("[\\s<>]"),
                                                QRegularExpression::UseUnicodePropertiesOption);
        if (name.toString().isEmpty() || name.toString().contains(invalid))
            return QStringLiteral("请输入软提示词名称，不能包含空白或尖括号。");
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
