#include "network/adapter_client.h"
#include "network/proxy.h"
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkReply>
#include <QSslError>
#include <QTimer>
#include <memory>

namespace aha
{
namespace
{
constexpr qint64 maxResponse = 2 * 1024 * 1024;
QString reason(int status)
{
    switch (status) {
    case 400:
        return "请检查标识和权重文件。文件应包含一个维度匹配的浮点张量。";
    case 401:
    case 403:
        return "没有操作权限，请检查 API Key 或联系管理员。";
    case 404:
        return "未找到该软提示词，请刷新列表。";
    case 405:
        return "此引擎仅支持查看和选用软提示词。";
    case 409:
        return "标识已存在或引擎加载数量已达上限，请刷新列表。";
    case 413:
        return "文件或说明超过引擎的大小限制。";
    case 429:
        return "引擎繁忙，请稍后再试。";
    case 500:
        return "引擎保存失败，请检查服务端存储。";
    default:
        return status ? QString("请求失败（HTTP %1），请刷新确认。").arg(status) : "连接失败，请检查引擎地址和证书。";
    }
}
std::optional<Adapter> parse(const QJsonObject &o)
{
    Adapter a{o["id"].toString(), o["model"].toString(), o["description"].toString(), o["details"].toString(),
              o["config"].toObject()["num_virtual_tokens"].toInt()};
    if (o["object"] != "adapter" || o["type"] != "prompt_tuning" || a.id.isEmpty() || a.model.isEmpty() ||
        a.tokens <= 0)
        return {};
    for (const auto field : {"description", "details"})
        if (o.contains(field) && !o[field].isNull() && !o[field].isString())
            return {};
    return a;
}
} // namespace
QString AdapterUpload::validationError() const
{
    if (file.isEmpty() || !file.endsWith(".safetensors", Qt::CaseInsensitive))
        return "请选择 .safetensors 权重文件。";
    if (description && description->toUtf8().size() > 4096)
        return "简介不能超过 4096 字节。";
    if (details && details->toUtf8().size() > 32768)
        return "详情不能超过 32768 字节。";
    return {};
}
void AdapterClient::cancel()
{
    network_.clearConnectionCache();
    if (auto *reply = active_.data()) {
        active_.clear();
        reply->abort();
    }
}
bool AdapterClient::busy() const
{
    return !active_.isNull();
}
void AdapterClient::request(const EngineConfig &engine, Operation op, const QString &id, const AdapterUpload &upload)
{
    if (busy())
        return;
    if (!engine.usesAha())
        return emit failed(op, 0, "请先连接支持 AHA 的引擎。");
    if (op != List && !EngineConfig::validAdapterId(id))
        return emit failed(op, 0, "软提示词标识无效。");
    auto url = engine.modelsUrl();
    url.setPath("/v1/audio/transcriptions/adapters");
    if (op == Replace || op == Remove)
        url = QUrl::fromEncoded(url.toEncoded() + "/" + QUrl::toPercentEncoding(id));
    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    const int duration = op == List ? 10000 : 60000;
    req.setTransferTimeout(duration);
    if (!engine.apiKey.trimmed().isEmpty())
        req.setRawHeader("Authorization", "Bearer " + engine.apiKey.trimmed().toUtf8());
    try {
        network_.setProxy(engineProxy(url));
    } catch (const std::exception &) {
        return emit failed(op, 0, "引擎代理配置无效。");
    }
    QNetworkReply *reply;
    if (op == List)
        reply = network_.get(req);
    else if (op == Remove)
        reply = network_.deleteResource(req);
    else {
        const auto error = upload.validationError();
        if (!error.isEmpty())
            return emit failed(op, 0, error);
        auto form = std::make_unique<QHttpMultiPart>(QHttpMultiPart::FormDataType);
        auto *file = new QFile(upload.file, form.get());
        if (!QFileInfo(*file).isFile() || !file->open(QIODevice::ReadOnly) || file->size() == 0)
            return emit failed(op, 0, "无法读取权重文件，文件为空或不可用。");
        auto field = [&](const QByteArray &name, const QString &text) {
            QHttpPart part;
            part.setRawHeader("Content-Disposition", "form-data; name=\"" + name + "\"");
            part.setBody(text.toUtf8());
            form->append(part);
        };
        if (op == Create)
            field("id", id);
        if (upload.description)
            field("description", *upload.description);
        if (upload.details)
            field("details", *upload.details);
        QHttpPart part;
        part.setRawHeader("Content-Disposition", "form-data; name=\"file\"; filename=\"prompt.safetensors\"");
        part.setRawHeader("Content-Type", "application/octet-stream");
        part.setBodyDevice(file);
        form->append(part);
        reply = op == Create ? network_.post(req, form.get()) : network_.put(req, form.get());
        form.release()->setParent(reply);
    }
    active_ = reply;
    reply->setReadBufferSize(maxResponse + 1);
    if (engine.allowUntrustedCertificate)
        connect(reply, &QNetworkReply::sslErrors, reply,
                [reply](const QList<QSslError> &) { reply->ignoreSslErrors(); });
    QTimer::singleShot(duration, reply, [reply] {
        if (!reply->isFinished()) {
            reply->setProperty("failure", "请求超时，请刷新确认引擎状态。");
            reply->abort();
        }
    });
    connect(reply, &QIODevice::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > maxResponse) {
            reply->setProperty("failure", "软提示词响应超过 2 MiB 限制。");
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, op, id] {
        reply->deleteLater();
        if (reply != active_)
            return;
        active_.clear();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error = reply->property("failure").toString();
        if (!error.isEmpty())
            return emit failed(op, 0, error);
        if (reply->error() != QNetworkReply::NoError || status != (op == Remove ? 204 : op == Create ? 201 : 200))
            return emit failed(op, status, reason(status));
        if (op == Remove)
            return emit changed(op, id);
        const auto doc = QJsonDocument::fromJson(reply->readAll()).object();
        if (op != List) {
            auto item = parse(doc);
            if (!item || item->id != id)
                return emit failed(op, status, "写入响应无效，请刷新确认。");
            return emit changed(op, id);
        }
        const auto invalid = [&] { emit failed(op, status, "软提示词列表格式无效。"); };
        if (doc["object"] != "list" || !doc["data"].isArray())
            return invalid();
        QList<Adapter> items;
        QSet<QString> ids;
        const auto data = doc["data"].toArray();
        for (const auto &value : data) {
            const auto obj = value.toObject();
            if (obj["type"].toString().isEmpty())
                return invalid();
            if (obj["type"] != "prompt_tuning")
                continue;
            const auto item = parse(obj);
            if (!item || ids.contains(item->id))
                return invalid();
            ids.insert(item->id);
            items.append(*item);
        }
        emit listed(items);
    });
}
} // namespace aha
