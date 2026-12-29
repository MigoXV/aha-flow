#include "adapter_panel.h"
#include "theme.h"
#include "widgets.h"
#include <QDialog>
#include <algorithm>
#include <QDropEvent>
#include <QFileDialog>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScreen>
#include <QToolButton>
#include <QTextOption>
#include <QVBoxLayout>

namespace aha
{
namespace
{
constexpr int pageSize = 24;
class AdapterCard final : public QPushButton
{
  public:
    AdapterCard(const Adapter &item, bool dark, QWidget *parent) : QPushButton(parent), item_(item), dark_(dark)
    {
        setObjectName("adapterCard");
        setAutoDefault(false);
        setAccessibleName("选用 " + item.id + " " + item.description);
        setProperty("adapterId", item.id);
        setFixedHeight(160);
        setMinimumWidth(150);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
        auto *glow = new QGraphicsDropShadowEffect(this);
        glow->setColor(dark ? QColor(231, 238, 244, 13) : QColor(0, 0, 0, 24));
        glow->setOffset(0, dark ? 0 : 2);
        glow->setBlurRadius(dark ? 14 : 7);
        setGraphicsEffect(glow);
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(7, 116, 7, 8);
        row->setSpacing(3);
        auto button = [&](QString text, QString id) {
            auto *b = new QToolButton(this);
            b->setText(text);
            b->setObjectName(id);
            b->setAccessibleName(text + " " + item.id);
            b->setCursor(Qt::PointingHandCursor);
            b->setFixedSize(42, 32);
            b->setFont(uiFont(13));
            row->addWidget(b);
            return b;
        };
        info = button("详情", "adapterInfo");
        row->addStretch();
        replace = button("替换", "adapterReplace");
        remove = button("卸载", "adapterRemove");
    }
    QToolButton *info, *replace, *remove;
    void mark(bool selected, bool writable)
    {
        chosen_ = selected;
        setProperty("chosen", selected);
        replace->setEnabled(writable);
        remove->setEnabled(writable);
        update();
    }

  protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &t = theme(dark_);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        auto border = t.border;
        border.setAlphaF(dark_ ? .65 : .6);
        p.setPen(hasFocus() ? t.focus : border);
        p.setBrush(chosen_        ? (dark_ ? t.surface : t.selected)
                   : underMouse() ? t.hover
                   : dark_        ? QColor("#0C1116")
                                  : t.surface);
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 6, 6);
        p.setPen(QPen(chosen_ ? t.strongAccent : t.strongBorder, 1.5));
        p.drawEllipse(QPointF(22, 23), 9, 9);
        if (chosen_) {
            p.setPen(Qt::NoPen);
            p.setBrush(t.strongAccent);
            p.drawEllipse(QPointF(22, 23), 5, 5);
        }
        auto text = [&](int x, int y, int w, const QString &s, QColor color, int size) {
            p.setPen(color);
            p.setFont(uiFont(size, size == 14));
            p.drawText(QRect(x, y, w, 21), Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(s, Qt::ElideRight, w));
        };
        text(40, 12, width() - 52, item_.description.isEmpty() ? item_.id : item_.description.simplified(), t.text, 14);
        const int available = width() - (chosen_ ? 70 : 24);
        const auto units = QString(" · %1 tokens").arg(item_.tokens);
        const auto fm = QFontMetrics(uiFont(12));
        text(12, 38, available,
             fm.elidedText(item_.id, Qt::ElideRight, qMax(12, available - fm.horizontalAdvance(units))) + units,
             t.secondaryText, 12);
        if (chosen_)
            text(width() - 51, 38, 43, "已选用", t.strongAccent, 12);
        p.setFont(uiFont(12));
        p.setPen(t.text);
        // Let Qt keep punctuation next to the preceding word, including Chinese full stops.
        QTextOption wrap;
        wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        p.drawText(QRectF(12, 62, width() - 24, 44),
                   item_.details.isEmpty() ? item_.model : item_.details.left(180).simplified(), wrap);
    }

  private:
    Adapter item_;
    bool dark_, chosen_ = false;
};

class WeightPicker final : public QPushButton
{
  public:
    QString path;
    explicit WeightPicker(QWidget *parent) : QPushButton("点击选择或拖入 .safetensors 文件", parent)
    {
        setObjectName("adapterFile");
        setAutoDefault(false);
        setAcceptDrops(true);
        setFixedHeight(64);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
        connect(this, &QPushButton::clicked, this, [this] {
            choose(QFileDialog::getOpenFileName(this, "选择软提示词权重", {}, "Safetensors (*.safetensors)"));
        });
    }

  protected:
    void dragEnterEvent(QDragEnterEvent *e) override
    {
        auto urls = e->mimeData()->urls();
        if (urls.size() == 1 && urls.first().isLocalFile() &&
            urls.first().toLocalFile().endsWith(".safetensors", Qt::CaseInsensitive))
            e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override
    {
        choose(e->mimeData()->urls().value(0).toLocalFile());
        e->acceptProposedAction();
    }

  private:
    void choose(const QString &file)
    {
        if (file.isEmpty())
            return;
        path = file;
        setText(fontMetrics().elidedText(QFileInfo(path).fileName(), Qt::ElideMiddle, width() - 40));
    }
};
bool confirm(QWidget *parent, const QString &verb, const QString &id, const QString &effect)
{
    QMessageBox box(QMessageBox::Question, verb + "软提示词", QString("确定%1共享引擎中的「%2」？").arg(verb, id),
                    QMessageBox::NoButton, parent);
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(effect);
    auto *ok = box.addButton(verb, QMessageBox::DestructiveRole);
    auto *cancel = box.addButton("取消", QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    return box.clickedButton() == ok;
}
} // namespace
AdapterPanel::AdapterPanel(QPushButton *refresh, QPushButton *add, QWidget *parent)
    : QWidget(parent), refresh_(refresh), add_(add)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    auto *summary = new QHBoxLayout;
    engineLabel_ = new ElidedLabel;
    engineLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    engineLabel_->setTextFormat(Qt::PlainText);
    summary->addWidget(engineLabel_, 1);
    count_ = new QLabel;
    count_->setProperty("role", "caption");
    count_->setFont(uiFont(13));
    summary->addWidget(count_);
    layout->addLayout(summary);
    message_ = new QLabel;
    message_->setObjectName("adapterStatus");
    message_->setWordWrap(true);
    message_->setTextFormat(Qt::PlainText);
    message_->setProperty("role", "caption");
    layout->addWidget(message_);
    grid_ = new QGridLayout;
    grid_->setContentsMargins(0, 10, 0, 10);
    grid_->setSpacing(12);
    layout->addLayout(grid_);
    auto *row = new QHBoxLayout;
    prev_ = new QPushButton("上一页");
    next_ = new QPushButton("下一页");
    for (auto *b : {prev_, next_}) {
        b->setAutoDefault(false);
        b->setFixedHeight(34);
        row->addWidget(b);
    }
    layout->addLayout(row);
    connect(prev_, &QPushButton::clicked, this, [this] {
        --page_;
        refreshCards();
    });
    connect(next_, &QPushButton::clicked, this, [this] {
        ++page_;
        refreshCards();
    });
    connect(refresh_, &QPushButton::clicked, this, &AdapterPanel::load);
    connect(add_, &QPushButton::clicked, this, [this] { edit({}); });
    connect(&client_, &AdapterClient::listed, this, [this](const QList<Adapter> &items) {
        items_ = items;
        loaded_ = true;
        manual_ = false;
        if (!id_.isEmpty() &&
            std::none_of(items.cbegin(), items.cend(), [this](const auto &item) { return item.id == id_; }))
            emit missing(id_);
        emit modeChanged();
        status(readOnly_            ? "当前引擎只允许查看和选用。"
               : !notice_.isEmpty() ? notice_
               : items.isEmpty()    ? "引擎尚未加载软提示词。"
                                    : "");
        notice_.clear();
        refreshCards();
    });
    connect(&client_, &AdapterClient::changed, this, [this](auto op, const QString &id) {
        if (op == AdapterClient::Remove && id == id_)
            emit missing(id);
        notice_ = op == AdapterClient::Remove   ? "已从共享引擎卸载。"
                  : op == AdapterClient::Create ? "新增成功，可在下方选用。"
                                                : "已替换，使用此权重的会话从下一句起生效。";
        load();
    });
    connect(&client_, &AdapterClient::failed, this, [this](auto op, int code, const QString &why) {
        if (op == AdapterClient::List) {
            manual_ = code == 404 || code == 405;
            loaded_ = false;
            items_.clear();
            status(manual_ ? "引擎未提供列表接口，启用后可手动输入已加载的标识。" : why + "  点击「刷新」重试。");
            emit modeChanged();
        } else {
            if (code == 405)
                readOnly_ = true;
            if (code == 404) {
                notice_ = why;
                load();
                return;
            }
            status(why);
        }
        refreshCards();
    });
    refreshCards();
}
void AdapterPanel::status(const QString &s)
{
    message_->setText(s);
    message_->setVisible(!s.isEmpty());
}
void AdapterPanel::configure(const EngineConfig &cfg)
{
    const bool changed = engine_.modelsUrl() != cfg.modelsUrl() || engine_.apiKey != cfg.apiKey ||
                         engine_.allowUntrustedCertificate != cfg.allowUntrustedCertificate ||
                         engine_.enableAha != cfg.enableAha;
    engine_ = cfg;
    if (changed) {
        client_.cancel();
        page_ = 0;
        items_.clear();
        notice_.clear();
        manual_ = readOnly_ = loaded_ = false;
        status({});
        refreshCards();
        if (isVisible())
            load();
    } else
        sync();
}
void AdapterPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    load();
}
void AdapterPanel::load()
{
    if (client_.busy() || !engine_.usesAha())
        return;
    status("正在读取软提示词…");
    client_.request(engine_, AdapterClient::List);
    sync();
}
void AdapterPanel::select(const QString &id, bool enabled, bool unloaded)
{
    id_ = id;
    enabled_ = enabled;
    unloaded_ = unloaded;
    sync();
}
void AdapterPanel::sync()
{
    const bool available = engine_.usesAha() && !client_.busy();
    const bool writable = available && loaded_ && !readOnly_;
    refresh_->setEnabled(available);
    add_->setEnabled(writable);
    engineLabel_->setText("当前引擎  " + engine_.model);
    count_->setText(loaded_ ? QString("已加载 %1 项").arg(items_.size()) : "");
    for (int i = 0; i < grid_->count(); i++) {
        auto *card = static_cast<AdapterCard *>(grid_->itemAt(i)->widget());
        card->setEnabled(available);
        card->mark(enabled_ && !unloaded_ && id_ == card->property("adapterId").toString(), writable);
    }
}
void AdapterPanel::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    const int cols = width() >= 660 ? 3 : width() >= 330 ? 2 : 1;
    if (cols != columns_) {
        columns_ = cols;
        refreshCards();
    }
}
void AdapterPanel::applyTheme(bool dark)
{
    if (dark_ != dark) {
        dark_ = dark;
        refreshCards();
    }
}
void AdapterPanel::refreshCards()
{
    while (auto *item = grid_->takeAt(0)) {
        item->widget()->hide();
        item->widget()->deleteLater();
        delete item;
    }
    page_ = qBound(0, page_, qMax(0, int(items_.size() - 1) / pageSize));
    prev_->setVisible(items_.size() > pageSize);
    next_->setVisible(items_.size() > pageSize);
    prev_->setEnabled(page_ > 0);
    next_->setEnabled((page_ + 1) * pageSize < items_.size());
    for (int i = 0; i < 3; i++)
        grid_->setColumnStretch(i, i < columns_ ? 1 : 0);
    for (int i = 0; i < pageSize && i + page_ * pageSize < items_.size(); ++i) {
        const auto item = items_.at(i + page_ * pageSize);
        auto *card = new AdapterCard(item, dark_, this);
        grid_->addWidget(card, i / columns_, i % columns_);
        connect(card, &QPushButton::clicked, this, [this, id = item.id] { emit selected(id); });
        connect(card->replace, &QToolButton::clicked, this, [this, item] { edit(item); });
        connect(card->remove, &QToolButton::clicked, this, [this, item] { unload(item); });
        connect(card->info, &QToolButton::clicked, this, [this, item] { details(item); });
    }
    sync();
}
void AdapterPanel::details(const Adapter &item)
{
    QDialog d(this);
    d.setObjectName("adapterDialog");
    d.setWindowTitle("软提示词详情");
    auto *layout = new QVBoxLayout(&d);
    auto *text = new QPlainTextEdit;
    text->setReadOnly(true);
    text->setPlainText(QString("%1\n%2 · %3 tokens\n\n%4\n\n%5")
                           .arg(item.id, item.model, QString::number(item.tokens), item.description, item.details));
    layout->addWidget(text);
    d.resize(QSize(480, 380).boundedTo(screen()->availableSize()));
    d.exec();
}
void AdapterPanel::edit(const Adapter &item)
{
    const bool replace = !item.id.isEmpty();
    const QString verb = replace ? "替换" : "新增";
    QDialog d(this);
    d.setObjectName("adapterDialog");
    d.setWindowTitle(verb + "软提示词");
    auto *layout = new QVBoxLayout(&d);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(10);
    auto *id = new QLineEdit(item.id);
    id->setReadOnly(replace);
    id->setPlaceholderText("标识，例如 names");
    id->setObjectName("adapterId");
    auto *desc = new QLineEdit(item.description);
    desc->setObjectName("adapterDescription");
    desc->setPlaceholderText("简介（可选）");
    auto *details = new QPlainTextEdit;
    details->setPlainText(item.details);
    details->setPlaceholderText("使用场景与详细说明（可选）");
    details->setTabChangesFocus(true);
    details->setObjectName("adapterDetails");
    auto *picker = new WeightPicker(&d);
    auto *heading = new QLabel(verb + "共享引擎中的软提示词");
    heading->setFont(uiFont(18, true));
    layout->addWidget(heading);
    for (auto *edit : {id, desc}) {
        edit->setAccessibleName(edit->placeholderText());
        edit->setFixedHeight(40);
        layout->addWidget(edit);
    }
    layout->addWidget(details, 1);
    layout->addWidget(picker);
    auto *error = new QLabel;
    error->setWordWrap(true);
    error->setProperty("role", "caption");
    layout->addWidget(error);
    auto *actions = new QHBoxLayout;
    actions->addStretch();
    auto *cancel = new QPushButton("取消");
    auto *submit = new QPushButton(verb);
    submit->setObjectName("submitAdapter");
    for (auto *b : {cancel, submit}) {
        b->setFixedHeight(38);
        actions->addWidget(b);
    }
    layout->addLayout(actions);
    connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    connect(&client_, &AdapterClient::changed, &d, &QDialog::accept);
    connect(&client_, &AdapterClient::failed, &d, [=](auto, int code, const QString &why) {
        error->setText(why);
        submit->setEnabled(code != 405);
        cancel->setText("取消");
    });
    connect(submit, &QPushButton::clicked, &d, [&] {
        AdapterUpload upload;
        upload.file = picker->path;
        if (desc->text() != item.description)
            upload.description = desc->text();
        if (details->toPlainText() != item.details)
            upload.details = details->toPlainText();
        if (!EngineConfig::validAdapterId(id->text())) {
            error->setText("标识最长 256 字节，不能含空白、斜杠、尖括号或控制字符，也不能是 . 或 ..。");
            return;
        }
        error->setText(upload.validationError());
        if (!error->text().isEmpty())
            return;
        if (replace && !confirm(&d, verb, item.id, "会影响所有使用此权重的用户，从下一句开始生效。"))
            return;
        submit->setEnabled(false);
        error->setText("正在上传，关闭窗口后将在后台继续。");
        cancel->setText("关闭");
        status("正在上传软提示词…");
        client_.request(engine_, replace ? AdapterClient::Replace : AdapterClient::Create, id->text(), upload);
        sync();
    });
    d.resize(QSize(480, 460).boundedTo(screen()->availableSize()));
    d.exec();
}
void AdapterPanel::unload(const Adapter &item)
{
    if (!confirm(this, "卸载", item.id,
                 "会影响所有使用此权重的用户。使用中的会话需要重新选用或关闭软提示词后再开始识别。"))
        return;
    status("正在卸载软提示词…");
    client_.request(engine_, AdapterClient::Remove, item.id);
    sync();
}
} // namespace aha
