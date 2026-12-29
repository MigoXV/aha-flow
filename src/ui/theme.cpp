#include "ui/theme.h"

#include <QFontDatabase>
#include <QRawFont>
#include <QResource>
#include <QPainter>
#include <QWidget>
#include <QLayout>
#include <QSvgRenderer>

static void registerUiResources()
{
    Q_INIT_RESOURCE(aha_ui_assets);
    Q_INIT_RESOURCE(aha_brand);
}

namespace aha
{
namespace
{
QString installedFontFamily(const QStringList &preferred, bool chinese = false)
{
    static const QStringList available = QFontDatabase::families();
    for (const QString &candidate : preferred)
        for (const QString &family : available)
            if (family.compare(candidate, Qt::CaseInsensitive) == 0) {
                if (chinese) {
                    QFont probe(family);
                    probe.setPixelSize(14);
                    const auto face = QRawFont::fromFont(probe);
                    if (!face.isValid() || !face.supportsCharacter(QChar(0x4E2D)) ||
                        !face.supportsCharacter(QChar(0x6587)))
                        continue;
                }
                return family;
            }
    return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
}
} // namespace

void initializeUiResources()
{
    static const bool initialized = [] {
        registerUiResources();
        return true;
    }();
    Q_UNUSED(initialized);
}

void paintWindowShadow(QWidget *window)
{
    const int inset = window->layout()->contentsMargins().left();
    if (!inset)
        return;
    // Paint only a few translucent contours. No offscreen copy of the animated window.
    const bool dark = window->property("theme") == "abyssus";
    QPainter p(window);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    QColor shade = dark ? theme(true).text : QColor(Qt::black);
    const qreal y = dark ? 0. : inset * .2;
    for (int i = 0; i < inset; ++i) {
        shade.setAlphaF((dark ? .075 : .14) * (2 * i + 1) / (inset * inset));
        const int radius = 8 + inset - i;
        p.setBrush(shade);
        p.drawRoundedRect(QRectF(window->rect()).adjusted(i, i + y, -i, -i), radius, radius);
    }
}

const Theme &theme(bool dark)
{
    static const Theme vallum{QColor("#F8F7F2"), QColor("#F3F1EA"), QColor("#FCFBF8"), QColor("#EEECE5"),
                              QColor("#E3E9E5"), QColor("#EDF1EE"), QColor("#D8DCD7"), QColor("#C7CDC8"),
                              QColor("#252A2A"), QColor("#656C69"), QColor("#AFC2BC"), QColor("#5D706C"),
                              QColor("#78968F"), QColor("#252A2A"), QColor("#F8F7F2")};
    static const Theme abyssus{QColor("#080A0D"), QColor("#0B0F13"), QColor("#111820"), QColor("#151E27"),
                               QColor("#1D2B37"), QColor("#16212A"), QColor("#273746"), QColor("#3A5268"),
                               QColor("#E7EEF4"), QColor("#AAB7C3"), QColor("#9FC4E2"), QColor("#B4D2E9"),
                               QColor("#789FBE"), QColor("#9FC4E2"), QColor("#080A0D")};
    return dark ? abyssus : vallum;
}

QFont uiFont(int pixels, bool medium, bool latin)
{
    // Stylesheets can retain only the primary family. Resolve an installed face first
    // so missing Noto fonts do not turn into serif substitutes on Windows.
    static const QString chinese =
        installedFontFamily({"Noto Sans SC", "Noto Sans CJK SC", "Source Han Sans SC", "思源黑体", "Microsoft YaHei UI",
                             "微软雅黑 UI", "Microsoft YaHei", "微软雅黑", "DengXian", "等线", "PingFang SC", "苹方-简",
                             "Heiti SC", "黑体-简", "WenQuanYi Micro Hei", "WenQuanYi Zen Hei"},
                            true);
    static const QString western =
        installedFontFamily({"Inter", "Segoe UI", "Noto Sans", "DejaVu Sans", "Liberation Sans", "Arial"});
    QFont font(latin ? western : chinese);
    font.setStyleHint(QFont::SansSerif);
    font.setPixelSize(pixels);
    font.setWeight(medium ? QFont::Medium : QFont::Normal);
    // Qt's Windows font database selects DirectWrite at high DPI with default
    // hinting. Forcing full hinting instead selects the GDI path in Qt 6.8.
    return font;
}

QString assetPath(const QString &name, bool dark)
{
    return QStringLiteral(":/aha/ui/%1/%2.svg").arg(dark ? "abyssus" : "vallum", name);
}

QIcon uiIcon(const QString &name, bool dark)
{
    // Render bundled SVGs directly; distribution-specific SVG icon plugins are optional.
    QSvgRenderer renderer(assetPath(name, dark));
    QPixmap pixmap(40, 40);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter, QRectF(0, 0, 20, 20));
    return QIcon(pixmap);
}

QPalette themePalette(bool dark)
{
    const auto &t = theme(dark);
    QPalette p;
    p.setColor(QPalette::Window, t.background);
    p.setColor(QPalette::WindowText, t.text);
    p.setColor(QPalette::Base, t.surface);
    p.setColor(QPalette::AlternateBase, t.secondaryBackground);
    p.setColor(QPalette::Text, t.text);
    p.setColor(QPalette::PlaceholderText, t.secondaryText);
    p.setColor(QPalette::Button, t.surface);
    p.setColor(QPalette::ButtonText, t.text);
    p.setColor(QPalette::Highlight, t.strongAccent);
    p.setColor(QPalette::HighlightedText, dark ? t.background : t.onPrimaryButton);
    p.setColor(QPalette::Disabled, QPalette::Text, t.secondaryText);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, t.secondaryText);
    return p;
}

QString themeStyleSheet(bool dark)
{
    const auto &t = theme(dark);
    QString css = QStringLiteral(R"(
        QWidget { color: @text; background: transparent; }
        QMessageBox { background: @bg; }
        QFrame#shell, QFrame#settingsShell {
            background: @bg; border: 1px solid @border; border-radius: 8px;
        }
        QLabel[role="caption"], QLabel#version { color: @secondary; }
        QLabel#title { font-size: 15px; font-weight: 600; }
        QLabel[role="heading"] { font-size: 14px; font-weight: 600; }
        QFrame[role="divider"] { background: @border; border: 0; }
        QToolButton {
            background: transparent; border: 1px solid transparent; border-radius: 3px;
        }
        QToolButton:hover { background: @hover; }
        QToolButton:focus { border: 1.5px solid @focus; }
        QToolButton[primary="true"] { background: @primary; color: @onPrimary; }
        QToolButton[primary="true"]:hover { background: @primary; }
        QToolButton[primary="true"]:disabled { background: @subtle; color: @secondary; }
        QToolButton#recordButton { border-radius: 4px; }
        QToolButton#recordButton[primary="false"] { background: @surface; border: 1px solid @border; }
        QToolButton#recordButton[primary="false"]:hover { background: @hover; }
        QToolButton#recordButton:focus { border: 1.5px solid @focus; }
        QToolButton#resizeHandle { border: 0; }
        QPushButton {
            background: @surface; border: 1px solid @border; border-radius: 4px; padding: 0 10px;
        }
        QPushButton:hover { background: @hover; }
        QPushButton:focus { border: 1.5px solid @focus; }
        QPushButton#applyAudio { background:@primary; color:@onPrimary; }
        QPushButton#applyAudio:disabled {background:@subtle; color:@secondary;}
        QSlider::groove:horizontal { height: 4px; background: @border; border-radius: 2px; }
        QSlider::sub-page:horizontal { background: @strongAccent; border-radius: 2px; }
        QSlider::handle:horizontal { width: 14px; margin: -6px 0; background: @surface;
            border: 1px solid @strongAccent; border-radius: 8px; }
        QSlider::handle:horizontal:focus { border: 1px solid @focus; background: @strongAccent; }
        QSlider::handle:horizontal:disabled { background: @subtle; border-color: @border; }
        QSlider::sub-page:horizontal:disabled { background: @border; }
        QPushButton:checked { background: @hover; border-color: @strongAccent; }
        QPlainTextEdit { background: @surface; border: 1px solid @border; border-radius: 4px; padding: 4px; }
        QPlainTextEdit:focus { border: 1.5px solid @focus; }
        QPlainTextEdit:disabled { color: @secondary; background: @subtle; }
        QLineEdit, QComboBox {
            background: @surface; border: 1px solid @border; border-radius: 4px; padding: 0 10px;
        }
        QLineEdit:focus, QComboBox:focus { border: 1.5px solid @focus; }
        QLineEdit:disabled, QComboBox:disabled { background: @subtle; color: @secondary; }
        QComboBox { padding-right: 28px; combobox-popup: 0; }
        QComboBox QLineEdit { background: transparent; border: 0; padding: 0; }
        QComboBox::drop-down { border: 0; width: 28px; }
        QComboBox::down-arrow { image: none; width: 0; height: 0; }
        QComboBox QAbstractItemView { background: @surface; selection-background-color: @hover; color: @text; }
        QMenu { background: @surface; border: 1px solid @border; padding: 4px; }
        QMenu::item { padding: 6px 24px 6px 12px; }
        QMenu::item:selected { background: @hover; }
        QMenu::item:disabled { color: @secondary; }
        QMenu::separator { height: 1px; background: @border; margin: 4px 8px; }
        QScrollArea#rail { border-right: 1px solid @border; }
        QFrame#verificationBanner, QLabel#verificationResult { background: @subtle; color: @text; }
        QWidget#settingsFooter { border-top: 1px solid @border; }
        QDialog#settingsDialog QPushButton { border-radius: 8px; padding: 0 16px; }
        QDialog#settingsDialog QPushButton#verifyConfig,
        QDialog#settingsDialog QPushButton#refreshModels { background: transparent; }
        QDialog#settingsDialog QPushButton#verifyConfig:hover,
        QDialog#settingsDialog QPushButton#refreshModels:hover { background: @hover; }
        QStackedWidget#settingsPages QComboBox, QStackedWidget#settingsPages QLineEdit {
            background: transparent; padding-left: 0; border: none; border-radius: 0;
            border-bottom: 1px solid @strongBorder;
        }
        QStackedWidget#settingsPages QComboBox:hover, QStackedWidget#settingsPages QLineEdit:hover {
            border-bottom-color: @secondary;
        }
        QStackedWidget#settingsPages QComboBox:focus, QStackedWidget#settingsPages QLineEdit:focus {
            border-bottom: 2px solid @focus;
        }
        QStackedWidget#settingsPages QComboBox QLineEdit { border: none; padding: 0; }
        QStackedWidget#settingsPages QPlainTextEdit { background: transparent; padding: 10px; border-radius: 6px; }
        QDialog QPlainTextEdit#adapterDetailsText, QDialog QPlainTextEdit#sessionDetails {
            border: none; padding: 0; background: transparent;
        }
        QPlainTextEdit#adapterDetailsText QScrollBar:vertical, QPlainTextEdit#sessionDetails QScrollBar:vertical {
            width: 14px; margin-left: 8px;
        }
        QComboBox#pagePicker { border-radius: 6px; }
        QDialog#settingsDialog QPushButton#navItem {
            background: transparent; text-align: left; padding-left: 14px;
            border: 1px solid transparent; border-radius: 6px;
        }
        QDialog#settingsDialog QPushButton#navItem:hover { background: @hover; }
        QDialog#settingsDialog QPushButton#navItem:checked {
            background: @selected; border-color: transparent; font-weight: 600;
        }
        QDialog#settingsDialog QPushButton#navItem:focus { border-color: @focus; }
        QDialog#settingsDialog QPushButton#noiseModes, QDialog#settingsDialog QPushButton#otherModes {
            text-align:left; padding:0; background:transparent; border:none; border-top:1px solid @border;
            border-radius:0;
        }
        QDialog#settingsDialog QPushButton#noiseModes:focus, QDialog#settingsDialog QPushButton#otherModes:focus {
            border-top-color:@focus;
        }
        QToolButton#adapterRemove:enabled { color: @danger; }
        QToolButton#adapterInfo { color: @strongAccent; }
        QToolButton#adapterRemove:disabled, QToolButton#adapterReplace:disabled { color: @secondary; }
        QDialog#settingsDialog QPushButton#refreshAdapters { background: transparent; border: 0; padding: 0 8px; }
        QDialog#settingsDialog QPushButton#addAdapter:disabled { background: @subtle; color: @secondary; }
        QDialog#settingsDialog QPushButton#addAdapter, QPushButton#submitAdapter,
        QDialog#settingsDialog QPushButton#settingsDone { background: @primary; color: @onPrimary; }
        QDialog#settingsDialog QPushButton#settingsDone:focus { border: 2px solid @focus; }
        QDialog#settingsDialog QPushButton#inspectSession { background: transparent; border-color: transparent; }
        QDialog#settingsDialog QPushButton#inspectSession:hover { background: @hover; }
        QDialog#settingsDialog QPushButton#inspectSession:focus { border-color: @focus; }
        QTextEdit, QScrollArea { border: 0; background: transparent; padding: 0; }
        QProgressBar { border: 0; background: @border; border-radius: 0; }
        QProgressBar::chunk { background: @strongAccent; }
        QScrollBar:vertical { background: transparent; width: 6px; margin: 0; }
        QScrollBar::handle:vertical { background: @strongBorder; min-height: 24px; border-radius: 3px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
        QLabel#statusDetail { border-left: 1px solid @danger; padding-left: 8px; }
    )");
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    css += QStringLiteral("QDialog#settingsDialog QLineEdit, QDialog#settingsDialog QPlainTextEdit "
                          "{ placeholder-text-color: @secondary; }");
#endif
    const QList<QPair<QString, QString>> values{{"@bg", t.background.name()},
                                                {"@border", t.border.name()},
                                                {"@strongBorder", t.strongBorder.name()},
                                                {"@text", t.text.name()},
                                                {"@secondary", t.secondaryText.name()},
                                                {"@selected", t.selected.name()},
                                                {"@hover", t.hover.name()},
                                                {"@surface", t.surface.name()},
                                                {"@subtle", t.subtle.name()},
                                                {"@focus", t.focus.name()},
                                                {"@onPrimary", t.onPrimaryButton.name()},
                                                {"@primary", t.primaryButton.name()},
                                                {"@strongAccent", t.strongAccent.name()},
                                                {"@danger", t.danger.name()}};
    for (const auto &value : values)
        css.replace(value.first, value.second);
    return css;
}
} // namespace aha
