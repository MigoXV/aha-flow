#pragma once
#include "network/adapter_client.h"
#include <QWidget>

class QGridLayout;
class QLabel;
class QPushButton;
namespace aha
{
class AdapterPanel final : public QWidget
{
    Q_OBJECT
  public:
    AdapterPanel(QPushButton *refresh, QPushButton *add, QWidget *parent = nullptr);
    void configure(const EngineConfig &engine);
    void select(const QString &id, bool enabled, bool unloaded);
    void applyTheme(bool dark);
    bool manual() const
    {
        return manual_;
    }
  signals:
    void selected(const QString &id);
    void missing(const QString &id);
    void modeChanged();

  protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

  private:
    void load();
    void refreshCards();
    void sync();
    void edit(const Adapter &item);
    void unload(const Adapter &item);
    void details(const Adapter &item);
    void status(const QString &text);
    AdapterClient client_;
    EngineConfig engine_;
    QList<Adapter> items_;
    QString id_, notice_;
    bool enabled_ = false, unloaded_ = false, manual_ = false, readOnly_ = false, loaded_ = false, dark_ = false;
    int columns_ = 3, page_ = 0;
    QGridLayout *grid_;
    QLabel *engineLabel_, *count_, *message_;
    QPushButton *refresh_, *add_, *prev_, *next_;
};
} // namespace aha
