#include "vad_editor.h"
#include "theme.h"
#include "widgets.h"
#include <QBoxLayout>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <cmath>

namespace aha
{
namespace
{
const QStringList keys = {"min_speech_frame", "smooth_window_size", "speech_threshold",
                          "pad_start_frame",  "max_speech_frame",   "min_silence_frame"};
const QStringList labels = {"最短语音", "平滑窗口", "语音阈值", "句首回补", "最长语音", "结束静音"};
const QStringList descriptions = {"过滤过短的声音", "平均最近几帧", "达到阈值算语音",
                                  "保留开口前音频", "达到上限切分", "静音多久才断句"};
const Theme &colors(const QWidget *w)
{
    return theme(w->window()->property("theme") == "abyssus");
}
QColor rawColor(const Theme &t)
{
    return t.background.lightness() < 128 ? t.info : t.accent;
}
class CurveLegend final : public QWidget
{
  public:
    CurveLegend()
    {
        setObjectName("vadLegend");
        setAccessibleName("原始概率、平滑概率和语音阈值");
        setFixedSize(306, 32);
    }

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const auto &t = colors(this);
        p.setFont(uiFont(12));
        p.setRenderHint(QPainter::Antialiasing);
        const QStringList labels = {"原始概率", "平滑概率", "语音阈值"};
        for (int i = 0; i < 3; ++i) {
            const int x = i * 102;
            p.setPen(QPen(i == 0   ? rawColor(t)
                          : i == 1 ? t.strongAccent
                                   : t.secondaryText,
                          i == 1 ? 2. : 1.2, i == 2 ? Qt::DashLine : Qt::SolidLine));
            p.drawLine(x, 16, x + 23, 16);
            p.setPen(t.secondaryText);
            p.drawText(QRect(x + 30, 0, 70, 32), Qt::AlignVCenter | Qt::AlignLeft, labels[i]);
        }
    }
};
class TimeSlider final : public QSlider
{
  public:
    explicit TimeSlider(bool probability) : QSlider(Qt::Horizontal), probability_(probability)
    {
        setRange(probability ? 0 : 1, probability ? 100 : 2000);
        setFixedHeight(25);
        setMinimumWidth(24);
        setFocusPolicy(Qt::StrongFocus);
    }

  protected:
    void wheelEvent(QWheelEvent *e) override
    {
        e->ignore();
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton) {
            setSliderDown(true);
            seek(e);
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (isSliderDown())
            seek(e);
    }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        setSliderDown(false);
    }
    void paintEvent(QPaintEvent *) override
    {
        const auto &t = colors(this);
        const double ratio = probability_ ? value() / 100. : std::log(value()) / std::log(2000.);
        const QPointF knob(7 + ratio * (width() - 14), height() * .5);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(t.strongBorder, 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(6, knob.y()), QPointF(width() - 6, knob.y()));
        const auto c = isEnabled() ? t.strongAccent : t.secondaryText;
        p.setPen(QPen(c, 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(6, knob.y()), knob);
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        p.drawEllipse(knob, 5.5, 5.5);
        if (hasFocus()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(t.focus);
            p.drawEllipse(knob, 7., 7.);
        }
    }

  private:
    void seek(QMouseEvent *e)
    {
        double x = qBound(0., (e->position().x() - 7) / (width() - 14), 1.);
        setValue(qRound(probability_ ? x * 100 : std::pow(2000., x)));
    }
    bool probability_;
};
class ValueBox final : public QDoubleSpinBox
{
  public:
    void wheelEvent(QWheelEvent *e) override
    {
        e->ignore();
    }
};
QPushButton *flatButton(QString name)
{
    auto *b = new QPushButton(name);
    b->setAutoDefault(false);
    b->setFlat(true);
    b->setCursor(Qt::PointingHandCursor);
    b->setMinimumHeight(28);
    b->setStyleSheet("QPushButton {padding:0 3px; background:transparent;border:none;} QPushButton:focus {border:1px "
                     "solid palette(highlight);} QPushButton:hover{text-decoration:underline;}");
    return b;
}
} // namespace

class VadChart final : public QWidget
{
  public:
    VadPreview preview;
    VadPostProcessing params;
    double progress = -1;
    int highlight = -1;
    void paintEvent(QPaintEvent *) override
    {
        const auto &t = colors(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool small = width() < 600;
        const double w = width(), h = height(), l = small ? 14 : 35, r = w - (small ? 14 : 28), top = h * .17,
                     bottom = h * .61, output = h * .76;
        auto x = [=](int f) { return l + (r - l) * f / 300.; };
        auto y = [=](double prob) { return bottom - prob * (bottom - top); };
        auto caption = [&](double cx, double cy, QString str, QColor c) {
            p.setPen(c);
            p.setFont(uiFont(11));
            p.drawText(QRectF(cx - 40, cy - 9, 80, 18), Qt::AlignCenter, str);
        };
        for (int i = 0; i <= 300; i += small ? 100 : 50) {
            p.setPen(QPen(t.border, 1, Qt::DotLine));
            p.drawLine(QPointF(x(i), top - 4), QPointF(x(i), bottom));
            caption(x(i), bottom + 12, QString::number(i / 100., 'f', 1) + (i == 300 ? " s" : ""), t.secondaryText);
        }
        for (double level : {0., .5, 1.}) {
            p.setPen(t.border);
            p.drawLine(QPointF(l, y(level)), QPointF(r, y(level)));
            if (!small)
                caption(12, y(level), QString::number(level, 'f', 1), t.secondaryText);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(t.subtle);
        p.drawRoundedRect(QRectF(l, output, r - l, 20), 3, 3);
        if (preview.smoothed.isEmpty())
            return;
        const auto &raw = exampleProbabilities();
        QPolygonF original, smoothed;
        int peak = 22;
        for (int i = 0; i < raw.size(); ++i) {
            original << QPointF(x(i), y(raw[i]));
            smoothed << QPointF(x(i), y(preview.smoothed[i]));
            if (i < 36 && i > 22 && preview.smoothed[i] > preview.smoothed[peak])
                peak = i;
        }
        auto area = smoothed;
        area << QPointF(r, bottom) << QPointF(l, bottom);
        p.setBrush(t.selected);
        p.drawPolygon(area);
        const QColor muted = rawColor(t);
        p.setPen(QPen(muted, 1.2));
        p.drawPolyline(original);
        p.setPen(QPen(t.strongAccent, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(smoothed);
        p.setPen(QPen(t.secondaryText, 1.1, Qt::DashLine));
        p.drawLine(QPointF(l, y(params.threshold)), QPointF(r, y(params.threshold)));
        for (int i = 0; i < raw.size(); i++)
            if (preview.speech[i])
                p.fillRect(QRectF(x(i), bottom - 1, x(i + 1) - x(i) + .2, 3), t.strongAccent);
        double first = l, last = r;
        int index = 0;
        for (const auto &seg : preview.segments) {
            const double a = x(seg.start), b = x(seg.end), len = qMax(1., b - a - 1);
            if (!index || (seg.confirmed >= 50 && seg.confirmed < 90)) {
                first = a;
                last = b;
            }
            ++index;
            p.setPen(Qt::NoPen);
            p.setBrush(t.strongAccent);
            p.drawRoundedRect(QRectF(a, output, len, 20), 3, 3);
            int prefix = seg.confirmed;
            while (prefix > seg.start && preview.speech[prefix - 1])
                --prefix;
            if (prefix > seg.start)
                p.fillRect(QRectF(a, output, x(prefix) - a, 20), muted);
            int tail = seg.end;
            while (tail > seg.confirmed && !preview.speech[tail - 1])
                --tail;
            if (tail < seg.end) {
                const QRectF stripe(x(tail), output, b - x(tail), 20);
                p.fillRect(stripe, muted);
                p.fillRect(stripe, QBrush(t.background, Qt::BDiagPattern));
            }
            if (x(tail) - x(prefix) > 65)
                caption((x(prefix) + x(tail)) / 2, output + 10, QString("第 %1 段").arg(index), t.background);
        }
        const double base = output + 20;
        const QPointF anchors[] = {smoothed[peak],
                                   smoothed[144],
                                   QPointF(x(285), y(params.threshold)),
                                   QPointF(first, base),
                                   QPointF((first + last) / 2, base + 6),
                                   QPointF(last, base)};
        p.setPen(t.strongBorder);
        p.drawLine(QPointF(first, base + 6), QPointF(last, base + 6));
        for (int i = 0; i < 6; i++) {
            if (i >= 3 && preview.segments.isEmpty())
                break;
            const auto end = anchors[i];
            const bool upper = i < 3;
            const double sx = (i % 3 + .5) * w / 3;
            QPolygonF lead;
            lead << QPointF(sx, upper ? 0 : h) << QPointF(sx, upper ? 7 : h - 7)
                 << QPointF(end.x(), upper ? top - 10 : base + 11) << end;
            p.setPen(QPen(i == highlight ? t.strongAccent : t.secondaryText, i == highlight ? 1.8 : 1));
            p.drawPolyline(lead);
            p.setBrush(t.strongAccent);
            p.setPen(QPen(t.background, 1.5));
            p.drawEllipse(end, 3.5, 3.5);
        }
        if (progress >= 0) {
            const double cursor = l + (r - l) * progress;
            auto pending = t.background;
            pending.setAlphaF(.66);
            p.fillRect(QRectF(cursor, top - 5, r - cursor, base - top + 5), pending);
            p.setPen(QPen(t.text, 1.5));
            p.drawLine(QPointF(cursor, top - 6), QPointF(cursor, base));
            const int frame = qBound(0, int(progress * 300), 299);
            const double badge = qBound(l + 24, cursor, r - 24);
            p.setPen(Qt::NoPen);
            p.setBrush(t.text);
            p.drawRoundedRect(QRectF(badge - 24, top - 23, 48, 18), 4, 4);
            caption(badge, top - 14, QString::number(frame / 100., 'f', 2) + " s", t.background);
        }
    }
};
VadEditor::VadEditor(QWidget *parent, bool enlarged) : QWidget(parent)
{
    setObjectName("vadEditor");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(enlarged ? 12 : 4);
    auto *head = new QHBoxLayout;
    head->setSpacing(6);
    layout->addLayout(head);
    auto *title = new QLabel("FireRedVAD");
    title->setObjectName("vadTitle");
    title->setFont(uiFont(enlarged ? 20 : 16, true));
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    head->addWidget(title, 1);
    if (enlarged) {
        legend_ = new CurveLegend;
        head->addWidget(legend_);
    }
    if (enlarged)
        head->addStretch();
    play_ = flatButton("演示断句");
    play_->setObjectName("vadPlay");
    head->addWidget(play_);
    if (!enlarged) {
        auto *zoom = flatButton("放大调参");
        zoom->setObjectName("vadZoom");
        head->addWidget(zoom);
        connect(zoom, &QPushButton::clicked, this, &VadEditor::enlarge);
    }
    head->addWidget(new QLabel("自定义"));
    custom_ = new ToggleSwitch("自定义参数", this);
    custom_->setObjectName("vadCustom");
    head->addWidget(custom_);
    connect(custom_, &QCheckBox::toggled, this, &VadEditor::customChanged);
    chart_ = new VadChart;
    chart_->setObjectName("vadChart");
    chart_->setAccessibleName("语音概率与断句结果");
    chart_->setToolTip(
        "细线表示原始语音概率，粗线表示平滑结果，虚线表示阈值。下方色条展示保留的段落，斜纹表示结束静音。");
    chart_->setMinimumHeight(214);
    chart_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    for (int group = 0; group < 2; ++group) {
        if (group == 1)
            layout->addWidget(chart_, 1);
        auto *row = new QHBoxLayout;
        row->setSpacing(enlarged ? 50 : 14);
        layout->addLayout(row);
        for (int i = group * 3; i < group * 3 + 3; ++i) {
            auto *column = new QVBoxLayout;
            column->setSpacing(0);
            row->addLayout(column, 1);
            auto *first = titles_[i] = new QBoxLayout(QBoxLayout::LeftToRight);
            first->setSpacing(0);
            column->addLayout(first);
            auto *name = names_[i] = flatButton(labels[i]);
            name->setFont(uiFont(14, true));
            name->setToolTip(descriptions[i] + "，点击预览示例");
            first->addWidget(name, 0, Qt::AlignLeft);
            auto *edit = values_[i] = new ValueBox;
            edit->setObjectName(keys[i]);
            edit->setAccessibleName(labels[i]);
            edit->setButtonSymbols(QAbstractSpinBox::NoButtons);
            edit->setAlignment(Qt::AlignRight);
            edit->setDecimals(i == 2 || i == 4 ? 2 : 0);
            edit->setRange(i == 2 ? 0 : i == 4 ? .01 : 10, i == 2 ? 1 : i == 4 ? 20 : 20000);
            edit->setSingleStep(i == 2 || i == 4 ? .01 : 10);
            edit->setKeyboardTracking(false);
            // Native spin-box hints include padding and arrow space even without buttons.
            // Keep the editor shrinkable so the parent can switch to stacked labels.
            edit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            edit->setMinimumWidth(64);
            edit->setFixedHeight(28);
            edit->setFont(uiFont(13, true));
            edit->setSuffix(i == 2 ? "" : i == 4 ? " s" : " ms");
            edit->setStyleSheet("QDoubleSpinBox{border:0;padding:0;background:transparent;} "
                                "QDoubleSpinBox:focus{border-bottom:1px solid palette(highlight);}");
            first->addWidget(edit, 1);
            auto *hint = hints_[i] = new QLabel;
            hint->setProperty("role", "caption");
            hint->setFont(uiFont(12));
            hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            column->addWidget(hint);
            auto *slider = sliders_[i] = new TimeSlider(i == 2);
            slider->setObjectName("vad/" + keys[i]);
            slider->setAccessibleName(labels[i]);
            column->addWidget(slider);
            connect(slider, &QSlider::valueChanged, this, [this, i] {
                stop();
                chart_->highlight = i;
                refresh();
                emit edited();
            });
            connect(edit, &QDoubleSpinBox::valueChanged, this, [this, i, slider](double v) {
                slider->setValue(qRound(i == 2 || i == 4 ? v * 100 : v / 10));
                refresh();
            });
            connect(name, &QPushButton::clicked, this, [this, i] { sample(i); });
        }
    }
    auto *row = new QHBoxLayout;
    layout->addLayout(row);
    summary_ = new QLabel;
    summary_->setObjectName("vadSummary");
    summary_->setProperty("role", "caption");
    summary_->setWordWrap(true);
    summary_->setFont(uiFont(13));
    row->addWidget(summary_, 1);
    reset_ = flatButton("恢复默认");
    reset_->setObjectName("vadReset");
    row->addWidget(reset_);
    connect(reset_, &QPushButton::clicked, this, [this] {
        setParameters({});
        emit edited();
    });
    connect(play_, &QPushButton::clicked, this, [this] {
        if (animation_.isActive()) {
            stop();
            return;
        }
        clock_.start();
        play_->setText("停止演示");
        animation_.start(16);
    });
    connect(&animation_, &QTimer::timeout, this, [this] {
        if (clock_.elapsed() >= 3000) {
            stop();
            return;
        }
        chart_->progress = clock_.elapsed() / 3000.;
        chart_->update();
    });
    setParameters({});
    setEditing(false);
}
void VadEditor::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    findChild<QLabel *>("vadTitle")->setText(width() >= 540 ? "FireRedVAD 后处理" : "FireRedVAD");
    if (legend_)
        legend_->setVisible(width() >= 730);
    for (auto *row : titles_)
        row->setDirection(width() < 540 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    refresh();
}
void VadEditor::sample(int i)
{
    static const int examples[] = {4, 12, 75, 18, 80, 40};
    const auto defaults = VadPostProcessing{}.json();
    sliders_[i]->setValue(
        sliders_[i]->value() == examples[i] ? qRound(defaults[keys[i]].toDouble() * (i == 2 ? 100 : 1)) : examples[i]);
}
void VadEditor::stop()
{
    animation_.stop();
    chart_->progress = -1;
    play_->setText("演示断句");
    chart_->update();
}
void VadEditor::hideEvent(QHideEvent *e)
{
    stop();
    QWidget::hideEvent(e);
}
QJsonObject VadEditor::parameters() const
{
    QJsonObject o;
    for (int i = 0; i < 6; i++)
        o[keys[i]] = i == 2 ? QJsonValue(sliders_[i]->value() / 100.) : QJsonValue(sliders_[i]->value());
    return o;
}
void VadEditor::setParameters(const VadPostProcessing &cfg)
{
    stop();
    const auto o = cfg.json();
    for (int i = 0; i < 6; i++) {
        QSignalBlocker block(sliders_[i]);
        sliders_[i]->setValue(qRound(o[keys[i]].toDouble() * (i == 2 ? 100 : 1)));
    }
    chart_->highlight = -1;
    refresh();
}
void VadEditor::setAvailable(bool b)
{
    custom_->setEnabled(b || editing_);
    refresh();
}
void VadEditor::setEditing(bool enabled)
{
    editing_ = enabled;
    {
        QSignalBlocker blocker(custom_);
        custom_->setChecked(enabled);
    }
    for (int i = 0; i < 6; i++) {
        sliders_[i]->setEnabled(enabled);
        values_[i]->setEnabled(enabled);
        names_[i]->setEnabled(enabled);
    }
    reset_->setEnabled(enabled);
    refresh();
}
void VadEditor::refresh()
{
    for (int i = 0; i < 6; i++) {
        int value = sliders_[i]->value();
        QSignalBlocker block(values_[i]);
        values_[i]->setValue(i == 2 || i == 4 ? value / 100. : value * 10);
        hints_[i]->setText((width() >= 600 ? descriptions[i] + " · " : "") +
                           (i == 2 ? "0 – 1" : QString::number(value) + " 帧"));
        sliders_[i]->setAccessibleDescription(values_[i]->text());
    }
    auto cfg = VadPostProcessing::fromJson(parameters());
    chart_->params = cfg;
    chart_->preview = simulateVad(cfg, exampleProbabilities());
    chart_->update();
    auto err = VadPostProcessing::validate(parameters());
    play_->setEnabled(err.isEmpty());
    chart_->setAccessibleDescription(QString("3 秒模拟，保留 %1 段").arg(chart_->preview.segments.size()));
    const auto count = chart_->preview.segments.size();
    QString s = QString("模拟 3 秒 · 保留 %1 段").arg(count);
    if (!custom_->isEnabled())
        s += " · 请启用 AHA 扩展协议";
    else if (!editing_)
        s += " · 参考值，未发送";
    else if (!err.isEmpty())
        s = err;
    else if (cfg.padding < cfg.window)
        s += QString(" · 实际回补下限 %1 ms").arg(cfg.window * 10);
    else if (cfg.silence == 40 && count == 1)
        s += " · 300 ms 的停顿未触发断句";
    else if (cfg.json() == VadPostProcessing{}.json())
        s += " · 300 ms 的停顿触发断句";
    summary_->setText(s);
}
void VadEditor::enlarge()
{
    stop();
    QDialog d(this);
    d.setObjectName("vadZoomDialog");
    d.setProperty("theme", window()->property("theme"));
    d.setWindowTitle("放大调参 · 断句与降噪");
    d.setPalette(palette());
    d.setAutoFillBackground(true);
    auto *layout = new QVBoxLayout(&d);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *large = new VadEditor(&d, true);
    large->setParameters(VadPostProcessing::fromJson(parameters()));
    large->setEditing(editing_);
    large->setAvailable(custom_->isEnabled());
    large->custom_->setProperty("dark", colors(this).background.lightness() < 128);
    scroll->setWidget(large);
    layout->setContentsMargins(24, 18, 24, 12);
    layout->addWidget(scroll);
    auto *back = flatButton("返回设置");
    layout->addWidget(back, 0, Qt::AlignRight);
    connect(back, &QPushButton::clicked, &d, &QDialog::accept);
    connect(large, &VadEditor::edited, this, [this, large] {
        setParameters(VadPostProcessing::fromJson(large->parameters()));
        emit edited();
    });
    connect(large, &VadEditor::customChanged, this, [this, large](bool on) {
        custom_->setChecked(on);
        large->setEditing(editing_);
        large->setAvailable(custom_->isEnabled());
    });
    d.resize(QSize(1120, 752).boundedTo(screen()->availableSize() - QSize(24, 64)));
    d.exec();
}
} // namespace aha
