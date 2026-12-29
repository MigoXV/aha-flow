#pragma once

#include <QDialog>
#include <optional>

class QFrame;
class QHBoxLayout;
class QToolButton;
class QVBoxLayout;

namespace aha
{
// The settings window and its child dialogs share window decorations on every desktop.
class FramedDialog : public QDialog
{
  public:
    explicit FramedDialog(QWidget *parent, const QString &title, Qt::WindowType type = Qt::Dialog);
    QVBoxLayout *bodyLayout() const
    {
        return body_;
    }

  protected:
    void insertSidebar(QWidget *sidebar);
    void setTitleBarTabOrder(QWidget *after);
    bool eventFilter(QObject *object, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

  private:
    void updateFrame();
    void toggleMaximized();
    QFrame *shell_;
    QHBoxLayout *columns_;
    QVBoxLayout *body_;
    QWidget *titleBar_;
    QToolButton *minimize_, *maximize_, *close_;
    std::optional<QPoint> dragStart_;
    QList<QWidget *> grips_;
};
} // namespace aha
