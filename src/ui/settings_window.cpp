#include "ui/settings_window.h"
#include "ui/theme.h"
#include "ui/adapter_panel.h"
#include "vad_editor.h"
#include <QMessageBox>
#include "network/realtime_client.h"
#include "ui/widgets.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCoreApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QHideEvent>
#include <QScrollArea>
#include <QPainter>
#include <QMouseEvent>
#include <QSvgRenderer>
#include <QScreen>
#include <QShowEvent>
#include <QSlider>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPlainTextEdit>
#include <QStackedWidget>
#include <QToolButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

namespace aha
{
namespace
{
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

QLabel *label(const QString &text, QWidget *parent, bool caption = false)
{
    auto *l = new QLabel(text, parent);
    l->setFont(uiFont(caption ? 13 : 14, !caption));
    l->setProperty("role", caption ? "caption" : "label");
    l->setMinimumHeight(caption ? 16 : 18);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    return l;
}

QWidget *field(const QString &name, QWidget *control, QWidget *parent)
{
    auto *group = new QWidget(parent);
    auto *layout = new QVBoxLayout(group);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    auto *l = label(name, group);
    l->setBuddy(control);
    control->setAccessibleName(name);
    control->setFixedHeight(40);
    control->setFont(uiFont(14));
    layout->addWidget(l);
    layout->addWidget(control);
    return group;
}

QCheckBox *preference(QVBoxLayout *layout, const QString &name, const QString &help, bool checked, bool prompt = false)
{
    auto *row = new QWidget;
    auto *horizontal = new QHBoxLayout(row);
    const int padding = prompt ? 12 : 0;
    horizontal->setContentsMargins(0, padding, 0, padding);
    horizontal->setSpacing(12);
    auto *copy = new QVBoxLayout;
    copy->setSpacing(4);
    auto *heading = label(name, row);
    auto *detail = label(help, row, true);
    if (prompt) {
        auto font = uiFont(16);
        font.setWeight(QFont::DemiBold);
        heading->setFont(font);
        detail->setFont(uiFont(14));
    }
    copy->addWidget(heading);
    copy->addWidget(detail);
    horizontal->addLayout(copy, 1);
    auto *toggle = new ToggleSwitch(name, row);
    toggle->setChecked(checked);
    horizontal->addWidget(toggle);
    layout->addWidget(row);
    return toggle;
}

void divider(QVBoxLayout *layout)
{
    auto *line = new QFrame;
    line->setProperty("role", "divider");
    line->setFixedHeight(1);
    layout->addWidget(line);
}

void section(QVBoxLayout *layout, const QString &text)
{
    if (layout->count()) {
        layout->addSpacing(8);
        divider(layout);
        layout->addSpacing(8);
    }
    auto *heading = label(text, nullptr);
    heading->setFont(uiFont(18, true));
    layout->addWidget(heading);
}

QPushButton *action(const QString &name, const char *id)
{
    auto *button = new QPushButton(name);
    button->setObjectName(id);
    button->setAutoDefault(false);
    button->setFixedHeight(40);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

bool audioField(const QString &key)
{
    return key == "__vad" || key == "__noise" || key == "__fireRed" || key.startsWith("turn_detection/") ||
           key.startsWith("noise_reduction/");
}
QJsonObject audioFields(const QJsonObject &draft)
{
    QJsonObject audio;
    for (auto it = draft.begin(); it != draft.end(); ++it)
        if (audioField(it.key()))
            audio.insert(it.key(), it.value());
    return audio;
}
QJsonObject wireOptions(const QJsonObject &draft);

QVBoxLayout *foldout(QVBoxLayout *parent, const QString &title, const char *id, bool open)
{
    auto *button = action(title, id);
    button->setCheckable(true);
    button->setChecked(open);
    auto *container = new QWidget;
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    parent->addWidget(button);
    parent->addWidget(container);
    auto *row = new QHBoxLayout(button);
    row->setContentsMargins(0, 0, 6, 0);
    auto *summary = label("", button, true);
    summary->setObjectName(QString(id) + "Summary");
    summary->setAttribute(Qt::WA_TransparentForMouseEvents);
    summary->setWordWrap(false);
    row->addStretch();
    row->addWidget(summary);
    auto *arrow = label("", button, true);
    arrow->setAttribute(Qt::WA_TransparentForMouseEvents);
    row->addWidget(arrow);
    auto update = [=](bool expanded) {
        container->setVisible(expanded);
        arrow->setText(expanded ? "⌃" : "⌄");
    };
    button->setStyleSheet("QPushButton,QPushButton:checked {text-align:left; padding:0; "
                          "background:transparent;border:none;border-top:1px solid palette(mid);border-radius:0;}");
    update(open);
    QObject::connect(button, &QPushButton::toggled, container, update);
    return layout;
}

enum Page { Engine, Recognition, Soft, Prompts, Audio, Correction, Cache, Appearance };

QVBoxLayout *body(QStackedWidget *pages, Page page)
{
    auto *scroll = static_cast<QScrollArea *>(pages->widget(page));
    return static_cast<QVBoxLayout *>(scroll->widget()->layout());
}
} // namespace

SettingsWindow::SettingsWindow(const AppSettings &settings, QWidget *parent)
    : QDialog(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                          Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint),
      realtimeDraft_(settings.engine.realtimeDraft)
{
    setObjectName("settingsDialog");
    setWindowTitle(QStringLiteral("aha-flow 设置"));
    setAttribute(Qt::WA_QuitOnClose, false);
    setAttribute(Qt::WA_TranslucentBackground);
    setFont(uiFont());
    buildShell();
    buildEngine(settings);
    buildRecognition(settings.engine);
    appliedAudio_ = audioFields(realtimeDraft_);
    buildPreferences(settings);
    for (Qt::Edges edges :
         QList<Qt::Edges>{Qt::LeftEdge, Qt::RightEdge, Qt::TopEdge, Qt::BottomEdge, Qt::TopEdge | Qt::LeftEdge,
                          Qt::TopEdge | Qt::RightEdge, Qt::BottomEdge | Qt::LeftEdge, Qt::BottomEdge | Qt::RightEdge}) {
        auto *grip = new QWidget(this);
        grip->setProperty("resizeEdge", int(edges));
        grip->installEventFilter(this);
        grips_.append(grip);
    }
    updateFrame();
    connect(this, &SettingsWindow::realtimeChanged, this, &SettingsWindow::resetVerification);
    connect(controls_.models, &QComboBox::currentTextChanged, this, &SettingsWindow::resetVerification);
    connect(controls_.address, &QComboBox::editTextChanged, this, &SettingsWindow::resetVerification);
    for (auto *line : {controls_.language, controls_.apiKey})
        connect(line, &QLineEdit::textChanged, this, &SettingsWindow::resetVerification);
    for (auto *toggle : {controls_.enableAha, controls_.allowUntrusted})
        connect(toggle, &QCheckBox::toggled, this, &SettingsWindow::resetVerification);
    updateSoftPrompt();
    applyTheme(settings.theme);
    pages_->setCurrentIndex(qBound(0, settings.settingsPage, pages_->count() - 1));
    resize(settings.settingsSize.isValid() ? settings.settingsSize : QSize(1040, 720));
    updateLayout();
}

void SettingsWindow::buildShell()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(7, 7, 7, 7);
    root->setSizeConstraint(QLayout::SetNoConstraint);
    shell_ = new QFrame(this);
    shell_->setObjectName("settingsShell");
    root->addWidget(shell_);
    auto *outer = new QHBoxLayout(shell_);
    // fitToContents sets the screen-aware minimum. The desktop rail is hidden on narrow screens.
    outer->setSizeConstraint(QLayout::SetNoConstraint);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *rail = new QScrollArea;
    rail->setObjectName("rail");
    rail->setFixedWidth(232);
    rail->setWidgetResizable(true);
    rail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    rail->setFrameShape(QFrame::NoFrame);
    sidebar_ = rail;
    outer->addWidget(rail);
    auto *menu = new QWidget;
    auto *nav = new QVBoxLayout(menu);
    nav->setContentsMargins(16, 32, 16, 24);
    nav->setSpacing(4);
    rail->setWidget(menu);
    auto *brand = new QHBoxLayout;
    brand->setContentsMargins(12, 0, 0, 0);
    auto *logo = new QLabel;
    QPixmap mark(72, 72);
    mark.setDevicePixelRatio(2);
    mark.fill(Qt::transparent);
    QPainter painter(&mark);
    QSvgRenderer renderer(QStringLiteral(":/aha/ui/aha-flow.svg"));
    renderer.render(&painter, QRectF(0, 0, 36, 36));
    painter.end();
    logo->setPixmap(mark);
    logo->setFixedSize(36, 36);
    brand->addWidget(logo);
    auto *name = label("aha-flow", menu);
    name->setFont(uiFont(20, true));
    brand->addWidget(name, 1);
    nav->addLayout(brand);
    const QStringList titles{"识别引擎",   "转写选项", "软提示词", "提示词与关键词",
                             "断句与降噪", "文本纠错", "录音缓存", "外观"};
    auto *buttons = new QButtonGroup(this);
    auto *main = new QVBoxLayout;
    main->setSpacing(0);
    outer->addLayout(main, 1);
    titleBar_ = new QWidget;
    titleBar_->setObjectName("settingsTitleBar");
    titleBar_->setFixedHeight(36);
    titleBar_->installEventFilter(this);
    auto *bar = new QHBoxLayout(titleBar_);
    bar->setContentsMargins(0, 4, 4, 0);
    bar->setSpacing(0);
    bar->addStretch();
    auto *minimize = new WindowButton(WindowButton::Minimize, "settingsMinimize", "最小化");
    maximize_ = new WindowButton(WindowButton::Maximize, "settingsMaximize", "最大化");
    auto *closeButton = new WindowButton(WindowButton::Close, "settingsClose", "关闭设置");
    bar->addWidget(minimize);
    bar->addWidget(maximize_);
    bar->addWidget(closeButton);
    main->addWidget(titleBar_);
    connect(minimize, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(maximize_, &QToolButton::clicked, this, &SettingsWindow::toggleMaximized);
    connect(closeButton, &QToolButton::clicked, this, &QWidget::close);

    header_ = new QWidget;
    auto *heading = new QHBoxLayout(header_);
    heading->setSpacing(8);
    title_ = label(titles.first(), header_);
    auto titleFont = uiFont(25);
    titleFont.setWeight(QFont::DemiBold);
    title_->setFont(titleFont);
    title_->setObjectName("pageTitle");
    title_->setMinimumHeight(44);
    title_->setWordWrap(false);
    heading->addWidget(title_, 1);
    pagePicker_ = new IconComboBox;
    pagePicker_->setObjectName("pagePicker");
    pagePicker_->setAccessibleName("设置页面");
    pagePicker_->setFixedHeight(40);
    pagePicker_->addItems(titles);
    heading->addWidget(pagePicker_, 1);
    verify_ = action("验证配置", "verifyConfig");
    verify_->setToolTip("仅检查会话配置，不采集音频，不影响当前识别。");
    heading->addWidget(verify_);
    reloadAdapters_ = action("刷新", "refreshAdapters");
    addAdapter_ = action("新增", "addAdapter");
    heading->addWidget(reloadAdapters_);
    heading->addWidget(addAdapter_);
    connect(verify_, &QPushButton::clicked, this, [this] {
        if (probe_)
            resetVerification();
        else
            emit verifyRequested();
    });
    main->addWidget(header_);
    banner_ = new QFrame;
    banner_->setObjectName("verificationBanner");
    auto *note = new QHBoxLayout(banner_);
    verification_ = label({}, this, true);
    verification_->setObjectName("verificationResult");
    verification_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    note->addWidget(verification_, 1);
    auto *dismiss = new QToolButton;
    dismiss->setObjectName("dismissVerification");
    dismiss->setAccessibleName("关闭验证结果");
    dismiss->setProperty("iconName", "close");
    dismiss->setFixedSize(32, 32);
    note->addWidget(dismiss);
    connect(dismiss, &QToolButton::clicked, this, [this] { setVerificationMessage({}); });
    banner_->hide();
    main->addWidget(banner_);
    pages_ = new QStackedWidget;
    pages_->setObjectName("settingsPages");
    pages_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    main->addWidget(pages_, 1);
    for (int i = 0; i < titles.size(); ++i) {
        if (i == Engine || i == Correction || i == Appearance) {
            nav->addSpacing(i == Engine ? 28 : 20);
            auto *group = label(i == Engine ? "语音识别" : i == Correction ? "处理与存储" : "应用", menu, true);
            group->setFont(uiFont(12));
            group->setContentsMargins(12, 0, 0, 4);
            nav->addWidget(group);
        }
        auto *item = action(titles[i], "navItem");
        item->setFocusPolicy(Qt::TabFocus);
        item->setCheckable(true);
        item->setChecked(i == 0);
        buttons->addButton(item, i);
        nav->addWidget(item);
        auto *scroll = new QScrollArea;
        scroll->setAccessibleName(titles[i]);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setFrameShape(QFrame::NoFrame);
        auto *contents = new QWidget;
        auto *layout = new QVBoxLayout(contents);
        layout->setSpacing(16);
        layout->setAlignment(Qt::AlignTop);
        layout->setSizeConstraint(QLayout::SetMinimumSize);
        scroll->setWidget(contents);
        pages_->addWidget(scroll);
    }
    nav->addStretch();
    inspect_ = action("查看会话配置", "inspectSession");
    inspect_->setToolTip("查看最近一次连接的请求与服务端有效配置");
    connect(inspect_, &QPushButton::clicked, this, &SettingsWindow::showConfiguration);

    footer_ = new QWidget;
    footer_->setObjectName("settingsFooter");
    auto *actions = new QHBoxLayout(footer_);
    actions->setSpacing(12);
    saveHint_ = label({}, footer_, true);
    actions->addWidget(saveHint_, 1);
    saveHint_->setObjectName("saveStatus");
    retry_ = action("重试保存", "retrySave");
    actions->addWidget(retry_);
    connect(retry_, &QPushButton::clicked, this, &SettingsWindow::retrySave);
    actions->addWidget(inspect_);
    undo_ = action("撤销更改", "undoAudio");
    apply_ = action("应用", "applyAudio");
    apply_->setMinimumWidth(86);
    actions->addWidget(undo_);
    actions->addWidget(apply_);
    connect(undo_, &QPushButton::clicked, this, &SettingsWindow::undoAudio);
    connect(apply_, &QPushButton::clicked, this, &SettingsWindow::applyAudio);
    auto *done = done_ = action("完成", "settingsDone");
    done->setAccessibleName("完成设置");
    done->setMinimumWidth(88);
    actions->addWidget(done);
    connect(done, &QPushButton::clicked, this, &QDialog::accept);
    main->addWidget(footer_);
    connect(buttons, &QButtonGroup::idClicked, pages_, &QStackedWidget::setCurrentIndex);
    connect(pagePicker_, &QComboBox::currentIndexChanged, pages_, &QStackedWidget::setCurrentIndex);
    connect(pages_, &QStackedWidget::currentChanged, this, [this, buttons, titles](int i) {
        buttons->button(i)->setChecked(true);
        pagePicker_->setCurrentIndex(i);
        title_->setText(titles[i]);
        if (vadEditor_)
            vadEditor_->stop();
        updateLayout();
    });
    QWidget::setTabOrder(buttons->button(Appearance), pagePicker_);
    QWidget::setTabOrder(done, minimize);
    QWidget::setTabOrder(minimize, maximize_);
    QWidget::setTabOrder(maximize_, closeButton);
}

void SettingsWindow::buildEngine(const AppSettings &settings)
{
    auto *engine = body(pages_, Engine);
    section(engine, "连接");
    controls_.address = new IconComboBox;
    controls_.address->setObjectName("engineAddress");
    controls_.address->setEditable(true);
    controls_.address->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    controls_.address->setMinimumContentsLength(16);
    controls_.address->addItems(settings.recentServers);
    controls_.address->setEditText(settings.engine.baseUrl);
    controls_.address->setInsertPolicy(QComboBox::NoInsert);
    engine->addWidget(field(QStringLiteral("服务基地址"), controls_.address, this));
    controls_.models = new IconComboBox;
    controls_.models->setObjectName("model");
    controls_.models->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    controls_.models->setMinimumContentsLength(12);
    controls_.models->addItem(settings.engine.model);
    auto *modelRow = new QHBoxLayout;
    modelRow->setSpacing(12);
    modelRow->addWidget(field("模型", controls_.models, this), 1);
    auto *refresh = action("刷新模型", "refreshModels");
    connect(refresh, &QPushButton::clicked, this, &SettingsWindow::refreshModels);
    modelRow->addWidget(refresh, 0, Qt::AlignBottom);
    engine->addLayout(modelRow);
    controls_.modelsError = label({}, this, true);
    controls_.modelsError->setObjectName("modelsError");
    controls_.modelsError->setMinimumWidth(0);
    controls_.modelsError->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    controls_.modelsError->hide();
    engine->addWidget(controls_.modelsError);
    controls_.apiKey = new QLineEdit(settings.engine.apiKey);
    controls_.apiKey->setEchoMode(QLineEdit::Password);
    controls_.apiKey->setPlaceholderText(QStringLiteral("可选；仅用于识别引擎"));
    engine->addWidget(field(QStringLiteral("API Key"), controls_.apiKey, this));
    section(engine, "安全与协议");
    controls_.allowUntrusted =
        preference(engine, QStringLiteral("允许自签名证书"), QStringLiteral("仅用于你信任的局域网服务。"),
                   settings.engine.allowUntrustedCertificate);
    controls_.enableAha = preference(engine, QStringLiteral("AHA 扩展协议"),
                                     QStringLiteral("支持中间预览、语义轮次和软提示词。"), settings.engine.enableAha);
}
void SettingsWindow::buildRecognition(const EngineConfig &settings)
{
    const auto initial = [this, settings](const QString &path, QJsonValue fallback) {
        if (realtimeDraft_.contains(path))
            return realtimeDraft_.value(path).toObject();
        QJsonValue wire = settings.realtimeOptions;
        for (const auto &part : path.split('/'))
            wire = wire.toObject().value(part);
        QJsonObject entry{{"enabled", !wire.isUndefined()}, {"value", wire.isUndefined() ? fallback : wire}};
        realtimeDraft_.insert(path, entry);
        return entry;
    };
    const auto optional = [this, initial](QVBoxLayout *layout, const QString &title, const QString &path,
                                          QWidget *editor, QJsonValue fallback) {
        const auto entry = initial(path, fallback);
        const QString help = path == "transcription/prompt"     ? "补充对话背景和专业术语，帮助引擎理解语音。"
                             : path == "transcription/keywords" ? "每行填写一个词或短语，需引擎支持。"
                                                                : "关闭此项则不发送，使用服务端设置。";
        const bool prompt = layout == body(pages_, Prompts);
        auto *toggle = preference(layout, title, help, entry.value("enabled").toBool(), prompt);
        toggle->setObjectName(path + "/send");
        editor->setEnabled(toggle->isChecked());
        layout->addWidget(editor);
        if (prompt) {
            editor->setVisible(toggle->isChecked());
            auto *scroll = static_cast<QScrollArea *>(pages_->widget(Prompts));
            connect(toggle, &QCheckBox::toggled, editor, [editor, scroll](bool enabled) {
                editor->setVisible(enabled);
                if (enabled)
                    QTimer::singleShot(0, editor, [editor, scroll] {
                        if (editor->isVisible()) {
                            // QPlainTextEdit exposes the caret to ensureWidgetVisible. Reveal the whole field.
                            const int center = editor->mapTo(scroll->widget(), editor->rect().center()).y();
                            scroll->ensureVisible(0, center, 0, editor->height() / 2 + 16);
                        }
                    });
            });
        }
        connect(toggle, &QCheckBox::toggled, this, [this, path, editor](bool enabled) {
            editor->setEnabled(enabled);
            auto entry = realtimeDraft_.value(path).toObject();
            entry.insert("enabled", enabled);
            realtimeDraft_.insert(path, entry);
            optionEdited(path);
        });
    };
    const auto setValue = [this](const QString &path, QJsonValue value) {
        auto entry = realtimeDraft_.value(path).toObject();
        entry.insert("value", value);
        realtimeDraft_.insert(path, entry);
        optionEdited(path);
    };
    const auto numeric = [this, initial, optional, setValue](QVBoxLayout *layout, const QString &title,
                                                             const QString &path, int minimum, int maximum,
                                                             int fallback, int scale, const QString &unit) {
        auto *row = new QWidget;
        auto *vertical = new QVBoxLayout(row);
        vertical->setContentsMargins(0, 0, 0, 0);
        vertical->setSpacing(0);
        auto *horizontal = new QHBoxLayout;
        horizontal->setContentsMargins(0, 0, 0, 0);
        horizontal->setSpacing(12);
        vertical->addLayout(horizontal);
        auto *slider = new QSlider(Qt::Horizontal, row);
        slider->setObjectName(path);
        slider->setAccessibleName(title);
        slider->setRange(minimum, maximum);
        slider->setSingleStep(1);
        slider->setValue(qRound(initial(path, double(fallback) / scale).value("value").toDouble() * scale));
        slider->setMinimumHeight(32);
        auto *value = label({}, row);
        value->setMinimumWidth(72);
        const auto update = [slider, value, scale, unit] {
            value->setText(QString::number(double(slider->value()) / scale, 'f', scale == 100 ? 2 : 0) + unit);
        };
        update();
        slider->setToolTip(QStringLiteral("范围 %1–%2%3；方向键微调，Home/End 选择端点")
                               .arg(double(minimum) / scale)
                               .arg(double(maximum) / scale)
                               .arg(unit));
        horizontal->addWidget(slider, 1);
        horizontal->addWidget(value);
        vertical->addWidget(
            label(QStringLiteral("范围 %1–%2%3").arg(double(minimum) / scale).arg(double(maximum) / scale).arg(unit),
                  row, true));
        slider->installEventFilter(this);
        optional(layout, title, path, row, double(fallback) / scale);
        connect(slider, &QSlider::valueChanged, this, [setValue, path, scale, update](int value) {
            update();
            setValue(path, double(value) / scale);
        });
    };
    const auto mode = [this](QVBoxLayout *layout, const QString &title, const QString &key, const QStringList &labels,
                             const QStringList &values, const QString &fallback) {
        const QString selected = realtimeDraft_.value(key).toString(fallback);
        realtimeDraft_.insert(key, selected);
        auto *combo = new IconComboBox;
        combo->setObjectName(key);
        for (int i = 0; i < values.size(); ++i)
            combo->addItem(labels[i], values[i]);
        combo->setCurrentIndex(qMax(0, values.indexOf(selected)));
        combo->setMaximumWidth(360);
        layout->addWidget(field(title, combo, this));
        connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, key] {
            realtimeDraft_.insert(key, combo->currentData().toString());
            optionEdited(key);
        });
        return combo;
    };
    auto *vad = body(pages_, Audio);
    vad->setSpacing(6);
    vadEditor_ = new VadEditor;
    vad->addWidget(vadEditor_);
    const auto wireVad = settings.realtimeOptions.value("turn_detection");
    const auto post = wireVad.toObject().value("post_processing");
    if (post.isObject() && !realtimeDraft_.contains("__vad"))
        realtimeDraft_["__vad"] = "firered";
    auto params = VadPostProcessing::fromJson(realtimeDraft_.value("__fireRed").toObject(post.toObject()));
    realtimeDraft_["__fireRed"] = params.json();
    vadEditor_->setParameters(params);
    auto *other = foldout(vad, "其他断句方式", "otherModes", !post.isObject() && !wireVad.isUndefined());
    auto *vadMode = mode(other, QStringLiteral("断句方式"), "__vad",
                         {"不发送 · 服务端设置", "音量断句", "语义断句", "关闭 · 手动提交", "FireRedVAD · AHA"},
                         {"omit", "server_vad", "semantic_vad", "off", "firered"},
                         wireVad.isNull() ? "off" : wireVad.toObject().value("type").toString("omit"));
    auto *server = new QWidget;
    auto *serverLayout = new QVBoxLayout(server);
    serverLayout->setContentsMargins(0, 0, 0, 0);
    other->addWidget(server);
    connect(vadEditor_, &VadEditor::customChanged, this,
            [vadMode](bool enabled) { vadMode->setCurrentIndex(vadMode->findData(enabled ? "firered" : "omit")); });
    connect(vadEditor_, &VadEditor::edited, this, [this] {
        realtimeDraft_["__fireRed"] = vadEditor_->parameters();
        optionEdited("__fireRed");
    });
    numeric(serverLayout, QStringLiteral("触发阈值"), "turn_detection/threshold", 0, 100, 50, 100, "");
    numeric(serverLayout, QStringLiteral("句首前置音频"), "turn_detection/prefix_padding_ms", 0, 5000, 300, 1, " ms");
    numeric(serverLayout, QStringLiteral("结束静音时长"), "turn_detection/silence_duration_ms", 100, 10000, 500, 1,
            " ms");
    auto *semantic = new QWidget;
    auto *semanticLayout = new QVBoxLayout(semantic);
    semanticLayout->setContentsMargins(0, 0, 0, 0);
    other->addWidget(semantic);
    const auto steppedSlider = [this, initial, optional, setValue](QVBoxLayout *layout, const QString &title,
                                                                   const QString &path, const QStringList &labels,
                                                                   const QStringList &values, const QString &fallback) {
        auto *row = new QWidget;
        auto *vertical = new QVBoxLayout(row);
        vertical->setContentsMargins(0, 0, 0, 0);
        vertical->setSpacing(0);
        auto *horizontal = new QHBoxLayout;
        auto *slider = new QSlider(Qt::Horizontal, row);
        slider->setObjectName(path);
        slider->setAccessibleName(title);
        slider->setRange(0, values.size() - 1);
        slider->setSingleStep(1);
        slider->setPageStep(1);
        slider->setTickPosition(QSlider::TicksBelow);
        slider->setTickInterval(1);
        slider->setMinimumHeight(32);
        slider->setValue(qMax(0, values.indexOf(initial(path, fallback).value("value").toString())));
        auto *current = label(labels[slider->value()], row);
        current->setFixedWidth(44);
        horizontal->setSpacing(12);
        horizontal->addWidget(slider, 1);
        horizontal->addWidget(current);
        vertical->addLayout(horizontal);
        auto *ticks = new QHBoxLayout;
        ticks->setContentsMargins(0, 0, current->width() + horizontal->spacing(), 0);
        for (int i = 0; i < labels.size(); ++i) {
            if (i)
                ticks->addStretch();
            ticks->addWidget(label(labels[i], row, true));
        }
        vertical->addLayout(ticks);
        slider->installEventFilter(this);
        optional(layout, title, path, row, fallback);
        connect(slider, &QSlider::valueChanged, this, [current, labels, values, path, setValue](int index) {
            current->setText(labels[index]);
            setValue(path, values[index]);
        });
    };
    steppedSlider(semanticLayout, QStringLiteral("语义断句积极程度"), "turn_detection/eagerness",
                  {"低", "中", "高", "自动"}, {"low", "medium", "high", "auto"}, "auto");
    const auto showVad = [vadMode, server, semantic] {
        server->setVisible(vadMode->currentData() == "server_vad");
        semantic->setVisible(vadMode->currentData() == "semantic_vad");
    };
    showVad();
    connect(vadMode, &QComboBox::currentIndexChanged, this, showVad);
    auto *recognition = body(pages_, Recognition);
    section(recognition, "语言");
    auto *languageMode =
        mode(recognition, QStringLiteral("语言发送方式"), "__language", {"不发送", "单语言", "多语言 · 逗号分隔"},
             {"omit", "single", "multiple"}, settings.languageMode);
    controls_.language = new QLineEdit(settings.language);
    controls_.language->setPlaceholderText("留空使用服务端默认值");
    controls_.language->setMaximumWidth(360);
    recognition->addWidget(field("语言代码", controls_.language, this));
    section(recognition, "转写输出");
    controls_.language->setEnabled(languageMode->currentData() != "omit");
    connect(languageMode, &QComboBox::currentIndexChanged, this,
            [this, languageMode] { controls_.language->setEnabled(languageMode->currentData() != "omit"); });
    auto *prompts = body(pages_, Prompts);
    const QString key = "transcription/soft_prompt";
    const auto soft = initial(key, QStringLiteral(""));
    auto *library = body(pages_, Soft);
    library->setSpacing(8);
    softToggle_ = preference(library, "启用软提示词", "选用一项已加载的权重，帮助识别人名或专业术语。",
                             soft.value("enabled").toBool(), true);
    softToggle_->setObjectName(key + "/send");
    divider(library);
    softName_ = new QLineEdit(soft.value("value").toString());
    softName_->setObjectName(key);
    softName_->setAccessibleName("软提示词标识");
    softName_->setPlaceholderText("输入已加载的标识");
    softName_->setFixedHeight(40);
    softField_ = field("提示词标识", softName_, this);
    library->addWidget(softField_);
    softHelp_ = label({}, this, true);
    softHelp_->setObjectName("softPromptHelp");
    library->addWidget(softHelp_);
    adapters_ = new AdapterPanel(reloadAdapters_, addAdapter_);
    library->addWidget(adapters_);
    adapters_->configure(settings);
    connect(softToggle_, &QCheckBox::toggled, this, [this, key](bool enabled) {
        auto entry = realtimeDraft_.value(key).toObject();
        entry.insert("enabled", enabled);
        realtimeDraft_.insert(key, entry);
        rebuildRealtimeOptions();
    });
    connect(softName_, &QLineEdit::textChanged, this, [this, setValue, key](const QString &name) {
        realtimeDraft_.remove("__unloadedAt");
        setValue(key, name);
    });
    connect(adapters_, &AdapterPanel::selected, this, [this, key](const QString &id) {
        QSignalBlocker name(softName_), toggle(softToggle_);
        softName_->setText(id);
        softToggle_->setChecked(true);
        realtimeDraft_.remove("__unloadedAt");
        realtimeDraft_[key] = QJsonObject{{"enabled", true}, {"value", id}};
        rebuildRealtimeOptions();
    });
    connect(adapters_, &AdapterPanel::modeChanged, this, &SettingsWindow::updateSoftPrompt);
    connect(adapters_, &AdapterPanel::missing, this, &SettingsWindow::markUnloaded);
    for (const auto &path : {QString("transcription/prompt"), QString("transcription/keywords")}) {
        if (prompts->count())
            divider(prompts);
        auto *text = new QPlainTextEdit;
        text->setObjectName(path);
        text->setFixedHeight(80);
        text->setTabChangesFocus(true);
        const auto entry = initial(path, path.endsWith("keywords") ? QJsonValue(QJsonArray{}) : QJsonValue(""));
        if (path.endsWith("keywords")) {
            QStringList words;
            for (auto word : entry.value("value").toArray())
                words.append(word.toString());
            text->setPlainText(words.join('\n'));
        } else
            text->setPlainText(entry.value("value").toString());
        const QString title = path.endsWith("keywords") ? QStringLiteral("关键词") : QStringLiteral("识别提示");
        text->setPlaceholderText(path.endsWith("keywords") ? "例如，项目名称、专有名词" : "输入背景、术语或上下文");
        text->setAccessibleName(title);
        optional(prompts, title, path, text, "");
        connect(text, &QPlainTextEdit::textChanged, this, [text, path, setValue] {
            if (path.endsWith("keywords")) {
                QJsonArray words;
                for (const auto &word : text->toPlainText().split('\n', Qt::SkipEmptyParts))
                    words.append(word.trimmed());
                setValue(path, words);
            } else
                setValue(path, text->toPlainText());
        });
    }
    steppedSlider(recognition, QStringLiteral("出字延迟"), "transcription/delay", {"极低", "低", "中", "高", "极高"},
                  {"minimal", "low", "medium", "high", "xhigh"}, "medium");
    auto *probability =
        preference(recognition, QStringLiteral("请求识别对数概率"), QStringLiteral("诊断输出；是否支持由服务端决定。"),
                   initial("logprobs", true).value("enabled").toBool());
    probability->setObjectName("logprobs/send");
    connect(probability, &QCheckBox::toggled, this, [this](bool enabled) {
        realtimeDraft_.insert("logprobs", QJsonObject{{"enabled", enabled}, {"value", true}});
        rebuildRealtimeOptions();
    });
    auto *noise = foldout(vad, "输入降噪", "noiseModes", settings.realtimeOptions.contains("noise_reduction"));
    noiseWarning_ = label("使用 FireRedVAD 时，请将输入降噪设为跟随服务端或关闭。", this, true);
    noiseWarning_->setObjectName("noiseWarning");
    vad->addWidget(noiseWarning_);
    const auto wireNoise = settings.realtimeOptions.value("noise_reduction");
    auto *noiseMode = mode(noise, QStringLiteral("降噪方式"), "__noise",
                           {"不发送 · 服务端设置", "关闭", "近场 · 耳麦", "远场 · 会议麦克风"},
                           {"omit", "off", "near_field", "far_field"},
                           wireNoise.isNull() ? "off" : wireNoise.toObject().value("type").toString("omit"));
    auto *strength = new QWidget;
    auto *strengthLayout = new QVBoxLayout(strength);
    strengthLayout->setContentsMargins(0, 0, 0, 0);
    noise->addWidget(strength);
    numeric(strengthLayout, QStringLiteral("降噪强度"), "noise_reduction/strength", 0, 100, 100, 100, "");
    const auto showNoise = [noiseMode, strength] {
        strength->setVisible(noiseMode->currentData() == "near_field" || noiseMode->currentData() == "far_field");
    };
    showNoise();
    connect(noiseMode, &QComboBox::currentIndexChanged, this, showNoise);
}
void SettingsWindow::buildPreferences(const AppSettings &settings)
{
    auto *correction = body(pages_, Correction);
    controls_.enableCorrection =
        preference(correction, QStringLiteral("启用文本纠错"), QStringLiteral("完成转写后，按轮次优化文字。"),
                   settings.correction.enabled);
    controls_.correctionUrl = new QLineEdit(settings.correction.responsesUrl);
    correction->addWidget(field(QStringLiteral("Responses API 地址"), controls_.correctionUrl, this));
    auto *recovery = label(QStringLiteral("纠错超时、截断或请求失败时，会恢复识别原文并显示原因。"), this, true);
    recovery->setFont(uiFont(13));
    correction->addWidget(recovery);

    auto *cache = body(pages_, Cache);
    controls_.enableCache = preference(cache, QStringLiteral("启用录音缓存"),
                                       QStringLiteral("保存原始音频与 VAD 分段。"), settings.cache.enabled);
    controls_.enableCache->setObjectName("cacheEnabled");
    controls_.cacheDirectory = new QLineEdit(
        settings.cache.rootDirectory.isEmpty() ? AppSettings::defaultCacheDirectory() : settings.cache.rootDirectory);
    controls_.cacheDirectory->setObjectName("cacheDirectory");
    controls_.cacheDirectory->setFixedHeight(40);
    controls_.cacheDirectory->setFont(uiFont(14));
    controls_.cacheDirectory->setCursorPosition(0);
    controls_.cacheDirectory->setToolTip(controls_.cacheDirectory->text());
    auto *directoryRow = new QWidget;
    auto *directoryLayout = new QHBoxLayout(directoryRow);
    directoryLayout->setContentsMargins(0, 0, 0, 0);
    directoryLayout->setSpacing(8);
    directoryLayout->addWidget(controls_.cacheDirectory, 1);
    directoryRow->setFocusProxy(controls_.cacheDirectory);
    controls_.browse = new QToolButton(directoryRow);
    controls_.browse->setProperty("iconName", "folder");
    controls_.browse->setFixedSize(40, 40);
    controls_.browse->setIconSize(QSize(16, 16));
    controls_.browse->setAccessibleName(QStringLiteral("选择录音缓存目录"));
    controls_.browse->setToolTip(QStringLiteral("选择录音缓存目录"));
    directoryLayout->addWidget(controls_.browse);
    cache->addWidget(field(QStringLiteral("缓存目录"), directoryRow, this));
    cache->addWidget(label(QStringLiteral("请选择绝对路径；不存在的目录会自动创建。"), this, true));
    connect(controls_.cacheDirectory, &QLineEdit::textChanged, controls_.cacheDirectory, &QWidget::setToolTip);
    connect(controls_.cacheDirectory, &QLineEdit::editingFinished, this,
            [this] { controls_.cacheDirectory->setCursorPosition(0); });
    auto *duration = new QWidget;
    auto *durationLayout = new QHBoxLayout(duration);
    durationLayout->setContentsMargins(0, 0, 0, 0);
    durationLayout->setSpacing(8);
    controls_.sliceSeconds = new QSlider(Qt::Horizontal, duration);
    controls_.sliceSeconds->setObjectName("cacheSliceSeconds");
    controls_.sliceSeconds->setRange(1, 3600);
    controls_.sliceSeconds->installEventFilter(this);
    controls_.sliceSeconds->setValue(settings.cache.rawSliceSeconds);
    controls_.sliceSeconds->setMinimumWidth(100);
    controls_.sliceSeconds->setMinimumHeight(32);
    duration->setFocusProxy(controls_.sliceSeconds);
    durationLayout->addWidget(controls_.sliceSeconds, 1);
    auto *seconds = label(QString::number(settings.cache.rawSliceSeconds) + QStringLiteral(" 秒"), duration);
    seconds->setMinimumWidth(62);
    durationLayout->addWidget(seconds);
    connect(controls_.sliceSeconds, &QSlider::valueChanged, this,
            [seconds](int value) { seconds->setText(QString::number(value) + QStringLiteral(" 秒")); });
    cache->addWidget(field(QStringLiteral("原始录音切片时长 · 1–3600 秒"), duration, this));
    controls_.sliceSeconds->setAccessibleName(QStringLiteral("原始录音切片时长，秒"));
    auto *retention = label(QStringLiteral("缓存按会话分别保存，历史录音不会自动清理。"), this, true);
    retention->setFont(uiFont(13));
    cache->addWidget(retention);

    auto *appearance = body(pages_, Appearance);
    auto *alwaysOnTop = preference(appearance, QStringLiteral("转写窗始终置顶"),
                                   QStringLiteral("仅让转写窗和悬浮条保持在其他窗口前面。"), settings.alwaysOnTop);
    alwaysOnTop->setObjectName("alwaysOnTop");
    connect(alwaysOnTop, &QCheckBox::toggled, this, &SettingsWindow::alwaysOnTopChanged);
    section(appearance, "界面主题");
    choices_ = new QHBoxLayout;
    choices_->setSpacing(16);
    auto *themeGroup = new QButtonGroup(this);
    themeGroup->setExclusive(true);
    for (const bool dark : {false, true}) {
        auto *choice = new ThemeChoice(dark, this);
        choices_->addWidget(choice, 1);
        themeGroup->addButton(choice);
        connect(choice, &QPushButton::clicked, this, [this, dark] { emit themeSelected(dark ? "abyssus" : "vallum"); });
    }
    appearance->addLayout(choices_);
    auto *immediate = label(QStringLiteral("主题立即生效，转写窗和设置中心会同步切换。"), this, true);
    immediate->setFont(uiFont(13));
    appearance->addWidget(immediate);
    appearance->addWidget(label(QStringLiteral("展开窗适合查看完整转写，紧凑窗便于与其他应用并行使用。"), this, true));

    section(appearance, "关于");
    appearance->addWidget(
        label(QStringLiteral("版本信息 · aha-flow v%1").arg(QCoreApplication::applicationVersion()), this, true));
}
namespace
{
QJsonObject wireOptions(const QJsonObject &draft)
{
    QJsonObject options, transcription, detection, noise;
    const QString vad = draft.value("__vad").toString("omit");
    const QString reduction = draft.value("__noise").toString("omit");
    for (auto it = draft.begin(); it != draft.end(); ++it) {
        const auto entry = it.value().toObject();
        if (!entry.value("enabled").toBool())
            continue;
        const auto parts = it.key().split('/');
        const auto value = entry.value("value");
        if (parts.size() == 2) {
            if (parts[0] == "transcription")
                transcription.insert(parts[1], value);
            if (parts[0] == "turn_detection" && ((vad == "semantic_vad" && parts[1] == "eagerness") ||
                                                 (vad == "server_vad" && parts[1] != "eagerness")))
                detection.insert(parts[1], value);
            if (parts[0] == "noise_reduction")
                noise.insert(parts[1], value);
        } else if (it.key() == "logprobs")
            options.insert("logprobs", value);
    }
    if (!transcription.isEmpty())
        options.insert("transcription", transcription);
    if (vad == "off")
        options.insert("turn_detection", QJsonValue::Null);
    else if (vad == "firered")
        options.insert("turn_detection",
                       QJsonObject{{"type", "server_vad"}, {"post_processing", draft.value("__fireRed")}});
    else if (vad != "omit") {
        detection.insert("type", vad);
        options.insert("turn_detection", detection);
    }
    if (reduction == "off")
        options.insert("noise_reduction", QJsonValue::Null);
    else if (reduction != "omit") {
        noise.insert("type", reduction);
        options.insert("noise_reduction", noise);
    }
    return options;
}
} // namespace

void SettingsWindow::rebuildRealtimeOptions()
{
    auto saved = realtimeDraft_;
    // Other pages autosave independently of the audio preview.
    for (auto it = appliedAudio_.begin(); it != appliedAudio_.end(); ++it)
        saved.insert(it.key(), it.value());
    emit realtimeChanged(wireOptions(saved), saved, saved.value("__language").toString("single"));
}
void SettingsWindow::optionEdited(const QString &path)
{
    if (restoring_)
        return;
    if (!audioField(path)) {
        rebuildRealtimeOptions();
        return;
    }
    resetVerification();
    refreshAudio();
    showSaveStatus(saveStatus_);
}
void SettingsWindow::refreshAudio()
{
    const bool custom = realtimeDraft_.value("__vad") == "firered";
    vadEditor_->setEditing(custom);
    EngineConfig config;
    config.baseUrl = runtimeAddress_.isEmpty() ? controls_.address->currentText() : runtimeAddress_;
    config.enableAha = controls_.enableAha->isChecked();
    vadEditor_->setAvailable(config.usesAha());
    auto *vad = findChild<QComboBox *>("__vad");
    auto *noise = findChild<QComboBox *>("__noise");
    const auto summary = [](const QComboBox *box) {
        return box->currentData() == "omit" ? QStringLiteral("跟随服务端") : box->currentText().section(" · ", 0, 0);
    };
    findChild<QLabel *>("otherModesSummary")->setText(summary(vad));
    findChild<QLabel *>("noiseModesSummary")->setText(summary(noise));
    const bool conflict = custom && (noise->currentData() == "near_field" || noise->currentData() == "far_field");
    noiseWarning_->setVisible(conflict);
    undo_->setEnabled(audioDirty());
    apply_->setEnabled(
        audioDirty() && !conflict &&
        (!custom || (config.usesAha() && VadPostProcessing::validate(vadEditor_->parameters()).isEmpty())));
}
bool SettingsWindow::audioDirty() const
{
    return appliedAudio_ != audioFields(realtimeDraft_);
}
bool SettingsWindow::applyAudio()
{
    if (!audioDirty())
        return true;
    if (!apply_->isEnabled()) {
        pages_->setCurrentIndex(Audio);
        setVerificationMessage("请先检查断句参数和 AHA 设置。");
        return false;
    }
    const auto old = appliedAudio_;
    appliedAudio_ = audioFields(realtimeDraft_);
    rebuildRealtimeOptions();
    if (saveStatus_ != QSettings::NoError) {
        appliedAudio_ = old;
        rebuildRealtimeOptions();
        refreshAudio();
        return false;
    }
    refreshAudio();
    showSaveStatus(saveStatus_);
    return true;
}
void SettingsWindow::undoAudio()
{
    restoring_ = true;
    for (auto it = appliedAudio_.begin(); it != appliedAudio_.end(); ++it) {
        const auto &path = it.key();
        if (path == "__fireRed") {
            vadEditor_->setParameters(VadPostProcessing::fromJson(it.value().toObject()));
        } else if (auto *mode = findChild<QComboBox *>(path)) {
            mode->setCurrentIndex(mode->findData(it.value().toString()));
        } else {
            const auto entry = it.value().toObject();
            if (auto *toggle = findChild<QCheckBox *>(path + "/send"))
                toggle->setChecked(entry.value("enabled").toBool());
            if (auto *slider = findChild<QSlider *>(path)) {
                const auto val = entry.value("value");
                if (path.endsWith("eagerness"))
                    slider->setValue(QStringList{"low", "medium", "high", "auto"}.indexOf(val.toString()));
                else
                    slider->setValue(qRound(val.toDouble() * (path.endsWith("_ms") ? 1 : 100)));
            }
        }
        realtimeDraft_[path] = it.value();
    }
    restoring_ = false;
    optionEdited("__vad");
}
bool SettingsWindow::confirmClose()
{
    if (!audioDirty())
        return true;
    QMessageBox box(QMessageBox::Question, "断句与降噪", "应用断句与降噪的更改？", QMessageBox::NoButton, this);
    box.setInformativeText("放弃后将恢复上一次应用的设置。");
    auto *save = box.addButton("应用", QMessageBox::AcceptRole);
    auto *discard = box.addButton("放弃", QMessageBox::DestructiveRole);
    auto *cancel = box.addButton("取消", QMessageBox::RejectRole);
    box.setEscapeButton(cancel);
    box.setDefaultButton(cancel);
    box.exec();
    if (box.clickedButton() == save)
        return applyAudio();
    if (box.clickedButton() == discard) {
        undoAudio();
        return true;
    }
    return false;
}
void SettingsWindow::done(int result)
{
    if (confirmClose())
        QDialog::done(result);
}
void SettingsWindow::setSessionConfiguration(const QJsonObject &requested, const QJsonObject &effective)
{
    requested_ = requested;
    effective_ = effective;
}

void SettingsWindow::setVerificationMessage(const QString &message)
{
    verification_->setText(message);
    banner_->setVisible(!message.isEmpty() && pages_->currentIndex() <= Audio);
}

void SettingsWindow::resetVerification()
{
    if (probe_) {
        probe_->disconnect(this);
        probe_->stop();
        probe_->deleteLater();
        probe_ = nullptr;
    }
    checkRequest_ = {};
    checkResponse_ = {};
    checkError_.clear();
    verify_->setText(pages_->currentIndex() == Soft && width() < 560 ? "验证" : "验证配置");
    setVerificationMessage({});
    updateSoftPrompt();
}

void SettingsWindow::verify(const EngineConfig &config)
{
    resetVerification();
    EngineConfig candidate = config;
    if (pages_->currentIndex() == Audio) {
        candidate.realtimeOptions = wireOptions(realtimeDraft_);
        if (realtimeDraft_["__vad"] == "firered" && !candidate.usesAha()) {
            setVerificationMessage("自定义断句需要启用 AHA 扩展协议。");
            return;
        }
    }
    verify_->setText("取消验证");
    setVerificationMessage("正在验证配置，不会采集音频。");
    probe_ = new RealtimeClient(this);
    connect(probe_, &RealtimeClient::ready, this, [this] { finishVerification({}); });
    connect(probe_, &RealtimeClient::failed, this, &SettingsWindow::finishVerification);
    probe_->start(candidate);
}

void SettingsWindow::finishVerification(const QString &error)
{
    const auto request = probe_->requestedConfiguration();
    const auto response = probe_->effectiveConfiguration();
    resetVerification();
    checkRequest_ = request;
    checkResponse_ = response;
    checkError_ = error;
    if (!error.isEmpty()) {
        if (error.contains("post_processing")) {
            setVerificationMessage("验证失败 · 请检查 FireRedVAD 参数及引擎支持情况。");
            return;
        }
        if (error.contains("session.audio.input.transcription.soft_prompt") || error.contains("软提示词")) {
            const QString hint =
                error.contains("No soft prompt file")   ? "引擎未加载软提示词文件，请关闭此项或联系引擎管理员。"
                : error.contains("Unknown soft prompt") ? "引擎未找到这个软提示词。请检查名称或关闭此项。"
                : error.contains("软提示词")            ? error
                                                        : "引擎拒绝了软提示词，请检查名称和 AHA 支持情况。";
            setVerificationMessage("验证失败 · " + hint);
            softHelp_->setText(hint);
            softHelp_->show();
            softName_->setAccessibleDescription(hint);
        } else {
            const QString detail = error.section('\n', -1).left(80);
            setVerificationMessage("验证失败 · " + detail + "  请查看会话配置了解详情。");
        }
        return;
    }
    const auto post = [](QJsonObject session) {
        return session["audio"].toObject()["input"].toObject()["turn_detection"].toObject().value("post_processing");
    };
    const auto sent = post(request["session"].toObject());
    if (sent.isObject() && pages_->currentIndex() == Audio) {
        setVerificationMessage(sent == post(response) ? "服务端已回显 FireRedVAD 参数。"
                                                      : "服务端未回显相同参数，无法确认后处理是否启用。");
        return;
    }
    const auto prompt = [](const QJsonObject &session) {
        return session["audio"].toObject()["input"].toObject()["transcription"].toObject().value("soft_prompt");
    };
    const auto requested = prompt(request["session"].toObject());
    if (requested.isUndefined()) {
        setVerificationMessage("服务端已接受配置。");
    } else if (prompt(response) == requested && !requested.toString().contains("[redacted]")) {
        setVerificationMessage(QString("服务端已接受配置，已回显软提示词 %1。").arg(requested.toString().left(48)));
    } else {
        setVerificationMessage("服务端已接受配置，未回显相同的软提示词，无法确认是否启用。");
    }
}

void SettingsWindow::showConfiguration()
{
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("会话配置");
    dialog->resize(QSize(720, 540).boundedTo(screen()->availableSize()));
    auto *layout = new QVBoxLayout(dialog);
    auto *text = new QPlainTextEdit(dialog);
    text->setReadOnly(true);
    text->setAccessibleName("请求与服务端有效配置");
    const auto describe = [](const QJsonObject &obj) {
        return obj.isEmpty() ? QStringLiteral("暂无数据") : QString::fromUtf8(QJsonDocument(obj).toJson());
    };
    text->setObjectName("sessionDetails");
    QString details;
    if (!checkRequest_.isEmpty())
        details = QString("本次验证请求\n%1\n验证回显\n%2\n%3\n\n")
                      .arg(describe(checkRequest_), describe(checkResponse_), checkError_);
    details += QString("最近一次识别请求\n%1\n服务端有效配置\n%2").arg(describe(requested_), describe(effective_));
    text->setPlainText(details);
    layout->addWidget(text);
    dialog->open();
}

void SettingsWindow::markUnloaded(const QString &id)
{
    if (id.isEmpty() || softName_->text() != id)
        return;
    EngineConfig engine;
    engine.baseUrl = runtimeAddress_.isEmpty() ? controls_.address->currentText() : runtimeAddress_;
    const auto url = engine.modelsUrl().toString();
    if (realtimeDraft_.value("__unloadedAt") != url) {
        realtimeDraft_["__unloadedAt"] = url;
        rebuildRealtimeOptions();
    }
}

void SettingsWindow::setEffectiveEngine(const EngineConfig &engine)
{
    const auto address = engine.baseUrl == controls_.address->currentText() ? QString() : engine.baseUrl;
    adapters_->configure(engine);
    if (runtimeAddress_ != address) {
        runtimeAddress_ = address;
        resetVerification();
    }
}

void SettingsWindow::updateSoftPrompt()
{
    EngineConfig config;
    config.baseUrl = runtimeAddress_.isEmpty() ? controls_.address->currentText() : runtimeAddress_;
    config.enableAha = controls_.enableAha->isChecked();
    refreshAudio();
    const bool available = config.usesAha();
    softToggle_->setEnabled(available);
    const bool editing = available && softToggle_->isChecked();
    softName_->setEnabled(editing);
    softField_->setVisible(editing && adapters_->manual());
    adapters_->setVisible(available);
    const bool unloaded = realtimeDraft_.value("__unloadedAt").toString() == config.modelsUrl().toString();
    adapters_->select(softName_->text(), editing, unloaded);
    addAdapter_->setEnabled(available && addAdapter_->isEnabled());
    reloadAdapters_->setEnabled(available && reloadAdapters_->isEnabled());
    QString help;
    if (!available) {
        help = config.isOfficialOpenAi()      ? "官方 OpenAI 连接不发送软提示词。"
               : config.modelsUrl().isEmpty() ? "请先填写有效的引擎地址。"
                                              : "请先在「识别引擎」中开启 AHA 扩展协议。";
    } else if (softToggle_->isChecked()) {
        config.realtimeDraft = realtimeDraft_;
        config.realtimeOptions = {{"transcription", QJsonObject{{"soft_prompt", softName_->text()}}}};
        help = config.validationError();
    }
    softHelp_->setText(help);
    softHelp_->setVisible(!help.isEmpty());
    softName_->setAccessibleDescription(help.isEmpty() ? QStringLiteral("输入引擎已加载的标识。") : help);
}

void SettingsWindow::showSaveStatus(QSettings::Status status)
{
    saveStatus_ = status;
    retry_->setVisible(status != QSettings::NoError);
    const QString message = status == QSettings::AccessError       ? "保存失败，请检查配置目录的写入权限。"
                            : status == QSettings::FormatError     ? "保存失败，请检查配置文件格式。"
                            : pages_->currentIndex() == Audio      ? (audioDirty() ? "尚未应用" : "下次识别时生效")
                            : pages_->currentIndex() == Appearance ? "自动保存 · 外观立即生效"
                                                                   : "自动保存 · 下次开始识别时生效";
    saveHint_->setText(width() < 520 && status != QSettings::NoError ? QStringLiteral("保存失败") : message);
    saveHint_->setToolTip(message);
    saveHint_->setAccessibleDescription(message);
}

void SettingsWindow::updateLayout()
{
    const bool compact = width() < 880;
    const int margin = (compact ? 16 : 40) - layout()->contentsMargins().left();
    const bool library = pages_->currentIndex() == Soft;
    reloadAdapters_->setVisible(library);
    addAdapter_->setVisible(library);
    verify_->setText(probe_ ? "取消验证" : library && width() < 560 ? "验证" : "验证配置");
    verify_->setVisible(pages_->currentIndex() <= Audio);
    banner_->layout()->setContentsMargins(margin, 4, margin, 4);
    const bool audio = pages_->currentIndex() == Audio;
    done_->setVisible(!audio);
    apply_->setVisible(audio);
    undo_->setVisible(audio);
    undo_->setText(width() < 560 ? "撤销" : "撤销更改");
    inspect_->setVisible(!audio || width() >= 660);
    banner_->setVisible(!verification_->text().isEmpty() && pages_->currentIndex() <= Audio);
    sidebar_->setVisible(!compact);
    pagePicker_->setVisible(compact);
    title_->setVisible(!compact);
    header_->setFixedHeight(compact ? 56 : 64);
    header_->layout()->setContentsMargins(margin, 8, margin, compact ? 8 : 16);
    for (int i = 0; i < pages_->count(); ++i) {
        auto *scroll = static_cast<QScrollArea *>(pages_->widget(i));
        scroll->widget()->layout()->setContentsMargins(margin, 8, margin, i == Audio ? 12 : 32);
    }
    choices_->setDirection(width() < 520 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    footer_->layout()->setContentsMargins(margin, 9, margin, 9);
    inspect_->setText(width() < 580 ? "详情" : "查看会话配置");
    inspect_->setAccessibleName("查看会话配置");
    showSaveStatus(saveStatus_);
}

void SettingsWindow::fitToContents()
{
    if (isMaximized() || isMinimized())
        return;
    const auto available = screen()->availableGeometry();
    const QSize limit(qMax(1, available.width() - 16), qMax(1, available.height() - 56));
    setMinimumSize(QSize(400, 340).boundedTo(limit));
    resize(size().boundedTo(limit));
    if (isVisible() && !available.contains(frameGeometry()))
        move(available.center() - rect().center());
}

void SettingsWindow::watchScreen(QScreen *screen)
{
    disconnect(geometryConnection_);
    disconnect(dpiConnection_);
    if (!screen)
        return;
    geometryConnection_ = connect(screen, &QScreen::availableGeometryChanged, this, &SettingsWindow::fitToContents);
    dpiConnection_ = connect(screen, &QScreen::logicalDotsPerInchChanged, this, &SettingsWindow::fitToContents);
    fitToContents();
}

void SettingsWindow::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (!screenConnected_) {
        connect(windowHandle(), &QWindow::screenChanged, this, &SettingsWindow::watchScreen);
        screenConnected_ = true;
        watchScreen(screen());
    }
}

void SettingsWindow::hideEvent(QHideEvent *event)
{
    QDialog::hideEvent(event);
    if (isMinimized() && event->spontaneous())
        return;
    if (probe_)
        resetVerification();
    emit windowHidden(normalGeometry().isValid() ? normalGeometry().size() : size(), pages_->currentIndex());
}

void SettingsWindow::toggleMaximized()
{
    setWindowState(windowState() ^ Qt::WindowMaximized);
}

void SettingsWindow::updateFrame()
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

void SettingsWindow::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        const int inset = isMaximized() ? 0 : 7;
        layout()->setContentsMargins(inset, inset, inset, inset);
        layout()->activate();
        shell_->setStyleSheet(isMaximized() ? QStringLiteral("QFrame#settingsShell { border: 0; border-radius: 0; }")
                                            : QString());
        updateFrame();
    }
}

void SettingsWindow::paintEvent(QPaintEvent *event)
{
    QDialog::paintEvent(event);
    paintWindowShadow(this);
}
void SettingsWindow::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    updateFrame();
    updateLayout();
}
void SettingsWindow::applyTheme(const QString &name)
{
    const bool dark = name == "abyssus";
    setProperty("theme", name);
    adapters_->applyTheme(dark);
    setPalette(themePalette(dark));
    setStyleSheet(themeStyleSheet(dark));
    for (auto *toggle : findChildren<QCheckBox *>()) {
        toggle->setProperty("dark", dark);
        toggle->update();
    }
    for (auto *combo : findChildren<QComboBox *>()) {
        combo->setProperty("dark", dark);
        combo->update();
    }
    for (auto *choice : findChildren<QPushButton *>()) {
        if (!choice->objectName().startsWith("theme"))
            continue;
        choice->setProperty("dark", dark);
        choice->setChecked(choice->objectName() == (dark ? "themeAbyssus" : "themeVallum"));
        choice->update();
    }
    for (auto *button : findChildren<QToolButton *>()) {
        const QString name = button->property("iconName").toString();
        if (!name.isEmpty())
            button->setIcon(uiIcon(name, dark));
    }
}

bool SettingsWindow::eventFilter(QObject *object, QEvent *event)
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
    if (event->type() == QEvent::Wheel && qobject_cast<QSlider *>(object) &&
        !static_cast<QWidget *>(object)->hasFocus()) {
        event->ignore();
        return true;
    }
    return QDialog::eventFilter(object, event);
}
} // namespace aha
