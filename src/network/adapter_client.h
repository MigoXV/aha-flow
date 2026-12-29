#pragma once
#include "core/engine_config.h"
#include <QNetworkAccessManager>
#include <QPointer>
#include <optional>

namespace aha
{
struct Adapter {
    QString id, model, description, details;
    int tokens = 0;
};
struct AdapterUpload {
    QString file;
    // Omitted fields retain their current value on replacement. Empty strings clear them.
    std::optional<QString> description, details;
    QString validationError() const;
};
class AdapterClient final : public QObject
{
    Q_OBJECT
  public:
    using QObject::QObject;
    enum Operation { List, Create, Replace, Remove };
    Q_ENUM(Operation)
    void request(const EngineConfig &engine, Operation operation, const QString &id = {},
                 const AdapterUpload &upload = {});
    void cancel();
    bool busy() const;
  signals:
    void listed(const QList<aha::Adapter> &items);
    void changed(aha::AdapterClient::Operation operation, const QString &id);
    void failed(aha::AdapterClient::Operation operation, int status, const QString &message);

  private:
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> active_;
};
} // namespace aha
