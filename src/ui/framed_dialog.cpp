#include "ui/framed_dialog.h"
#include "ui/theme.h"
#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QWindow>

namespace aha
{
namespace
{
constexpr int frameInset = 7;

class WindowButton final : public QToolButton
{
  public:
    enum Action { Minimize, Maximize, Close };
    WindowButton(Action action, const QString &name, const QString &description) : action_(action)
    {
        setObjectName(name);
        setAccessibleName(description);
        setToolTip(description);
        setFixedSize(40, 32);
        setFocusPolicy(Qt::TabFocus);
    }

  protected:
    void paintEvent(QPaintEvent *event) override
    {
        QToolButton::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(width() / 2., height() / 2.);
        painter.setPen(QPen(palette().buttonText().color(), 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (action_ == Minimize)
            painter.drawLine(-5, 0, 5, 0);
        else if (action_ == Close) {
            painter.drawLine(-5, -5, 5, 5);
            painter.drawLine(5, -5, -5, 5);
        } else if (window()->isMaximized()) {
            painter.drawRect(-6, -3, 9, 9);
            painter.drawPolyline(QPolygon({{-3, -3}, {-3, -6}, {6, -6}, {6, 3}, {3, 3}}));
        } else
            painter.drawRect(-5, -5, 10, 10);
    }

  private:
    Action action_;
};

} // namespace

FramedDialog::FramedDialog(QWidget *parent, const QString &title, Qt::WindowType type)
    : QDialog(parent, type | Qt::FramelessWindowHint | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                          Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint)
{
    const bool mainWindow = type == Qt::Window;
    const QString prefix = mainWindow ? "settings" : "dialog";
    setWindowTitle(title);
    setAttribute(Qt::WA_QuitOnClose, false);
    setAttribute(Qt::WA_TranslucentBackground);
    setFont(uiFont());
    if (parent) {
        setProperty("theme", parent->window()->property("theme"));
        setPalette(themePalette(property("theme") == "abyssus"));
    }
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(frameInset, frameInset, frameInset, frameInset);
    if (mainWindow)
        root->setSizeConstraint(QLayout::SetNoConstraint);
    shell_ = new QFrame(this);
    shell_->setObjectName("settingsShell");
    root->addWidget(shell_);
    columns_ = new QHBoxLayout(shell_);
    if (mainWindow)
        columns_->setSizeConstraint(QLayout::SetNoConstraint);
    columns_->setContentsMargins(0, 0, 0, 0);
    columns_->setSpacing(0);
    auto *main = new QVBoxLayout;
    main->setSpacing(0);
    columns_->addLayout(main, 1);
    titleBar_ = new QWidget(shell_);
    titleBar_->setObjectName(prefix + "TitleBar");
    titleBar_->setFixedHeight(mainWindow ? 36 : 52);
    titleBar_->installEventFilter(this);
    auto *bar = new QHBoxLayout(titleBar_);
    bar->setContentsMargins(mainWindow ? 0 : 20, mainWindow ? 4 : 0, mainWindow ? 4 : 8, 0);
    bar->setSpacing(0);
    if (mainWindow) {
        bar->addStretch();
    } else {
        auto *caption = new QLabel(title);
        caption->setTextFormat(Qt::PlainText);
        caption->setFont(uiFont(16, true));
        caption->setAttribute(Qt::WA_TransparentForMouseEvents);
        bar->addWidget(caption, 1);
    }
    minimize_ = new WindowButton(WindowButton::Minimize, prefix + "Minimize", "最小化");
    maximize_ = new WindowButton(WindowButton::Maximize, prefix + "Maximize", "最大化");
    close_ = new WindowButton(WindowButton::Close, prefix + "Close", mainWindow ? "关闭设置" : "关闭");
    bar->addWidget(minimize_);
    bar->addWidget(maximize_);
    bar->addWidget(close_);
    main->addWidget(titleBar_);
    connect(minimize_, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(maximize_, &QToolButton::clicked, this, &FramedDialog::toggleMaximized);
    connect(close_, &QToolButton::clicked, this, &QWidget::close);

    body_ = new QVBoxLayout;
    if (mainWindow) {
        body_->setSpacing(0);
    } else {
        body_->setContentsMargins(20, 4, 20, 20);
        body_->setSpacing(10);
    }
    main->addLayout(body_, 1);
    for (Qt::Edges edges :
         QList<Qt::Edges>{Qt::LeftEdge, Qt::RightEdge, Qt::TopEdge, Qt::BottomEdge, Qt::TopEdge | Qt::LeftEdge,
                          Qt::TopEdge | Qt::RightEdge, Qt::BottomEdge | Qt::LeftEdge, Qt::BottomEdge | Qt::RightEdge}) {
        auto *grip = new QWidget(this);
        grip->setProperty("resizeEdge", int(edges));
        grip->installEventFilter(this);
        grips_.append(grip);
    }
    updateFrame();
}

void FramedDialog::insertSidebar(QWidget *sidebar)
{
    columns_->insertWidget(0, sidebar);
}

void FramedDialog::setTitleBarTabOrder(QWidget *after)
{
    QWidget::setTabOrder(after, minimize_);
    QWidget::setTabOrder(minimize_, maximize_);
    QWidget::setTabOrder(maximize_, close_);
}

void FramedDialog::toggleMaximized()
{
    setWindowState(windowState() ^ Qt::WindowMaximized);
}

void FramedDialog::updateFrame()
{
    const QString description = isMaximized() ? "还原" : "最大化";
    maximize_->setAccessibleName(description);
    maximize_->setToolTip(description);
    maximize_->update();
    // Keep transparent resize targets above the frame and its contents.
    constexpr int edge = 10, corner = 15;
    for (auto *grip : grips_) {
        grip->setVisible(!isMaximized());
        const Qt::Edges edges(grip->property("resizeEdge").toInt());
        const bool left = edges.testFlag(Qt::LeftEdge), top = edges.testFlag(Qt::TopEdge);
        const bool side = left || edges.testFlag(Qt::RightEdge);
        const bool end = top || edges.testFlag(Qt::BottomEdge);
        if (side && end) {
            grip->setCursor(left == top ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
            grip->setGeometry(left ? 0 : width() - corner, top ? 0 : height() - corner, corner, corner);
        } else if (side) {
            grip->setCursor(Qt::SizeHorCursor);
            grip->setGeometry(left ? 0 : width() - edge, corner, edge, height() - 2 * corner);
        } else {
            grip->setCursor(Qt::SizeVerCursor);
            grip->setGeometry(corner, top ? 0 : height() - edge, width() - 2 * corner, edge);
        }
    }
}

void FramedDialog::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        const int inset = isMaximized() ? 0 : frameInset;
        layout()->setContentsMargins(inset, inset, inset, inset);
        layout()->activate();
        shell_->setStyleSheet(isMaximized() ? QStringLiteral("QFrame#settingsShell { border: 0; border-radius: 0; }")
                                            : QString());
        updateFrame();
    }
}

void FramedDialog::paintEvent(QPaintEvent *event)
{
    QDialog::paintEvent(event);
    paintWindowShadow(this);
}

void FramedDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    updateFrame();
}

bool FramedDialog::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonDblClick && object == titleBar_ &&
        static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        toggleMaximized();
        return true;
    }
    if (object == titleBar_ && event->type() == QEvent::MouseButtonRelease)
        dragStart_.reset();
    if (dragStart_ && object == titleBar_ && event->type() == QEvent::MouseMove && windowHandle()) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->buttons().testFlag(Qt::LeftButton) &&
            (mouse->position().toPoint() - *dragStart_).manhattanLength() >= QApplication::startDragDistance()) {
            dragStart_.reset();
            return windowHandle()->startSystemMove();
        }
    }
    if (event->type() == QEvent::MouseButtonPress && windowHandle() &&
        static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        if (object == titleBar_) {
            // Starting a native drag on press can swallow the second click on X11.
            dragStart_ = static_cast<QMouseEvent *>(event)->position().toPoint();
            return true;
        }
        const auto edge = object->property("resizeEdge");
        if (edge.isValid() && !isMaximized())
            return windowHandle()->startSystemResize(Qt::Edges(edge.toInt()));
    }
    return QDialog::eventFilter(object, event);
}
} // namespace aha
