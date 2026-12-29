#pragma once
#include "core/vad.h"
#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <array>

class QLabel;
class QBoxLayout;
class QSlider;
class QDoubleSpinBox;
class QPushButton;
namespace aha
{
class VadChart;
class VadEditor final : public QWidget
{
    Q_OBJECT
  public:
    explicit VadEditor(QWidget *parent = nullptr, bool enlarged = false);
    void setParameters(const VadPostProcessing &parameters);
    void setEditing(bool enabled);
    void setAvailable(bool enabled);
    QJsonObject parameters() const;
    void stop();
  signals:
    void edited();
    void customChanged(bool enabled);

  protected:
    void hideEvent(QHideEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

  private:
    void refresh();
    void enlarge();
    void sample(int index);
    VadChart *chart_;
    QWidget *legend_ = nullptr;
    QLabel *summary_;
    QPushButton *play_, *reset_;
    class ToggleSwitch *custom_;
    std::array<QBoxLayout *, 6> titles_;
    std::array<QSlider *, 6> sliders_;
    std::array<QDoubleSpinBox *, 6> values_;
    std::array<QLabel *, 6> hints_;
    std::array<QPushButton *, 6> names_;
    QTimer animation_;
    QElapsedTimer clock_;
    bool editing_ = false;
};
} // namespace aha
