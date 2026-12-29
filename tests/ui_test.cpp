#include "ui/main_window.h"
#include "ui/settings_window.h"
#include "ui/theme.h"
#include "ui/widgets.h"
#include <QAbstractItemView>
#include <QStyleOptionSlider>
#include <QCheckBox>
#include <QAbstractTextDocumentLayout>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGlyphRun>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QPainter>
#include <QProgressBar>
#include <QRawFont>
#include <QScopeGuard>
#include <QScrollBar>
#include <QScrollArea>
#include <QScreen>
#include <QLayout>
#include <QSignalSpy>
#include <QSlider>
#include <QTemporaryDir>
#include <QTest>
#include <QTcpSocket>
#include <QTcpServer>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include <QToolButton>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextLayout>
#include <QComboBox>
#include <QTextEdit>
#include <QTimer>
#include <QSet>
#include <QEventLoop>
#include <QWindow>
#include <QWebSocketServer>
#include <QWebSocket>

class UiTest final : public QObject
{
    Q_OBJECT
  private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName("aha-flow-tests");
        QCoreApplication::setApplicationName("ui-tests");
        QCoreApplication::setApplicationVersion("0.3.3");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory_.path());
        QApplication::setFont(aha::uiFont());
    }
    void settingsWindowFrame()
    {
        aha::SettingsWindow dialog(aha::AppSettings{});
        dialog.show();
        auto *bar = dialog.findChild<QWidget *>("settingsTitleBar");
        auto *maximize = dialog.findChild<QToolButton *>("settingsMaximize");
        auto *minimize = dialog.findChild<QToolButton *>("settingsMinimize");
        auto *close = dialog.findChild<QToolButton *>("settingsClose");
        QVERIFY(bar && maximize && minimize && close);
        for (bool dark : {true, false}) {
            dialog.applyTheme(dark ? "abyssus" : "vallum");
            verifyWindowFrame(dialog, dark);
        }
        const auto corner = Qt::BottomEdge | Qt::RightEdge;
        auto *grip = dialog.childAt(dialog.rect().bottomRight());
        QVERIFY(grip);
        QCOMPARE(grip->property("resizeEdge").toInt(), int(corner));
        maximize->click();
        QTRY_VERIFY(dialog.isMaximized());
        QVERIFY(!grip->isVisible());
        QCOMPARE(dialog.grab().toImage().pixelColor(0, 0), aha::theme(false).background);
        QCOMPARE(maximize->accessibleName(), QString("还原"));
        QTest::mouseDClick(bar, Qt::LeftButton);
        QTRY_VERIFY(!dialog.isMaximized());
        QVERIFY(grip->isVisible());
        QCOMPARE(dialog.grab().toImage().pixelColor(0, 0).alpha(), 0);
        QCOMPARE(maximize->accessibleName(), QString("最大化"));
        minimize->click();
        QTRY_VERIFY(dialog.isMinimized());
        dialog.showNormal();
        close->click();
        QTRY_VERIFY(!dialog.isVisible());
    }

    void alwaysOnTopAppliesAndPersists()
    {
        aha::AppSettings settings;
        aha::MainWindow window(settings, false);
        window.show();
        window.toggleCompact();
        window.showSettings(true);
        auto *dialog = window.settingsWindow();
        auto *toggle = dialog->findChild<QCheckBox *>("alwaysOnTop");
        QVERIFY(toggle);
        QVERIFY(toggle->isChecked());
        QVERIFY(window.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        const auto geometry = window.geometry();
        const QString captures = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
        if (!captures.isEmpty()) {
            QDir().mkpath(captures);
            auto *tabs = dialog->findChild<QStackedWidget *>("settingsPages");
            tabs->setCurrentIndex(tabs->count() - 1);
            for (const QString &theme : {QStringLiteral("vallum"), QStringLiteral("abyssus")}) {
                dialog->findChild<QPushButton *>(theme == "vallum" ? "themeVallum" : "themeAbyssus")->click();
                QCoreApplication::processEvents();
                dialog->grab().save(QDir(captures).filePath(QString("appearance-%1.png").arg(theme)));
            }
        }
        toggle->setChecked(false);
        QVERIFY(window.isVisible());
        QVERIFY(dialog->isVisible());
        QCOMPARE(window.geometry(), geometry);
        QVERIFY(!window.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        QVERIFY(!dialog->windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        QSettings store;
        const auto saved = aha::AppSettings::load(store);
        QVERIFY(!saved.alwaysOnTop);
        aha::MainWindow restored(saved, false);
        QVERIFY(!restored.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        QVERIFY(!restored.settingsWindow()->windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        window.hide();
        toggle->setChecked(true);
        QVERIFY(!window.isVisible());
        QVERIFY(dialog->isVisible());
        QCOMPARE(window.geometry(), geometry);
        QVERIFY(window.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        QVERIFY(!dialog->windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        QVERIFY(aha::AppSettings::load(store).alwaysOnTop);
        window.showMinimized();
        toggle->setChecked(false);
        QVERIFY(window.isMinimized());
        QVERIFY(window.isVisible());
    }
    void modelPopupStaysBoundedDuringRefresh()
    {
        for (const auto &theme : {"vallum", "abyssus"}) {
            aha::AppSettings settings;
            settings.theme = theme;
            aha::SettingsWindow dialog(settings, nullptr);
            dialog.show();
            auto *combo = qobject_cast<QComboBox *>(dialog.findChild<QComboBox *>("model"));
            auto *models = static_cast<aha::IconComboBox *>(combo);
            QStringList items;
            for (int i = 0; i < 200; ++i)
                items.append(QString("model-%1").arg(i));
            models->replaceItems(items, "model-0");
            QTest::mouseClick(models, Qt::LeftButton);
            QCoreApplication::processEvents();
            QVERIFY(models->view()->isVisible());
            QVERIFY(models->view()->height() <= models->view()->sizeHintForRow(0) * 8 + 4);
            QVERIFY(models->view()->verticalScrollBar()->maximum() > 0);
            auto refreshed = items;
            refreshed.append("new-model");
            models->replaceItems(refreshed, "model-0");
            dialog.fitToContents();
            QTest::qWait(30);
            QVERIFY(models->view()->isVisible());
            QCOMPARE(models->count(), 200);
            models->setCurrentIndex(7);
            models->hidePopup();
            QCoreApplication::processEvents();
            QCOMPARE(models->count(), 201);
            QCOMPARE(models->currentText(), QString("model-7"));
            models->showPopup();
            QCoreApplication::processEvents();
            QTest::keyClick(models->view(), Qt::Key_Down);
            QTest::keyClick(models->view(), Qt::Key_Return);
            QTRY_VERIFY(!models->view()->isVisible());
            QCOMPARE(models->currentText(), QString("model-8"));
            models->showPopup();
            models->replaceItems({"whisper-1", "gpt-live-transcribe"}, "whisper-1", false);
            models->hidePopup();
            QCoreApplication::processEvents();
            QCOMPARE(models->count(), 2);
            QCOMPARE(models->currentText(), QString("whisper-1"));
        }
    }
    void steppedSlidersPreserveProtocolValues()
    {
        for (const auto &theme : {"vallum", "abyssus"}) {
            aha::AppSettings settings;
            settings.theme = theme;
            aha::SettingsWindow dialog(settings, nullptr);
            QSignalSpy changed(&dialog, &aha::SettingsWindow::realtimeChanged);
            auto *vad = dialog.findChild<QComboBox *>("__vad");
            vad->setCurrentIndex(vad->findData("semantic_vad"));
            for (const auto &path : {QString("turn_detection/eagerness"), QString("transcription/delay")}) {
                auto *slider = dialog.findChild<QSlider *>(path);
                QVERIFY(slider);
                auto *toggle = dialog.findChild<QCheckBox *>(path + "/send");
                QVERIFY(toggle);
                toggle->setChecked(true);
                const auto values = path.endsWith("eagerness")
                                        ? QStringList{"low", "medium", "high", "auto"}
                                        : QStringList{"minimal", "low", "medium", "high", "xhigh"};
                const auto parts = path.split('/');
                for (int i = 0; i < values.size(); ++i) {
                    slider->setValue(i);
                    if (path.endsWith("eagerness"))
                        dialog.findChild<QPushButton *>("applyAudio")->click();
                    QCOMPARE(changed.last()[0].toJsonObject().value(parts[0]).toObject().value(parts[1]).toString(),
                             values[i]);
                }
                toggle->setChecked(false);
                if (path.endsWith("eagerness"))
                    dialog.findChild<QPushButton *>("applyAudio")->click();
                QVERIFY(!changed.last()[0].toJsonObject().value(parts[0]).toObject().contains(parts[1]));
                settings.engine.realtimeDraft = changed.last()[1].toJsonObject();
                settings.engine.realtimeOptions = changed.last()[0].toJsonObject();
            }
            aha::SettingsWindow restored(settings, nullptr);
            QCOMPARE(restored.findChild<QSlider *>("transcription/delay")->value(), 4);
            QVERIFY(!restored.findChild<QSlider *>("transcription/delay")->isEnabled());
            dialog.show();
            auto *slider = dialog.findChild<QSlider *>("transcription/delay");
            QStyleOptionSlider option;
            option.initFrom(slider);
            option.orientation = Qt::Horizontal;
            option.minimum = slider->minimum();
            option.maximum = slider->maximum();
            option.sliderPosition = slider->value();
            const auto handle =
                slider->style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, slider);
            QCOMPARE(handle.width(), handle.height());
            const auto captures = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
            if (!captures.isEmpty()) {
                QDir().mkpath(captures);
                dialog.findChild<QStackedWidget *>("settingsPages")->setCurrentIndex(4);
                auto *eagerness = dialog.findChild<QSlider *>("turn_detection/eagerness");
                dialog.findChild<QCheckBox *>("turn_detection/eagerness/send")->setChecked(true);
                auto *scroll =
                    qobject_cast<QScrollArea *>(dialog.findChild<QStackedWidget *>("settingsPages")->widget(4));
                QCoreApplication::processEvents();
                scroll->ensureWidgetVisible(eagerness);
                QCoreApplication::processEvents();
                dialog.grab().save(QDir(captures).filePath(QString("stepped-%1.png").arg(theme)));
            }
        }
    }
    void realtimeSlidersAndOmission()
    {
        for (const auto &theme : {"vallum", "abyssus"}) {
            aha::AppSettings settings;
            settings.theme = theme;
            aha::SettingsWindow dialog(settings, nullptr);
            dialog.show();
            auto *mode = dialog.findChild<QComboBox *>("__vad");
            QVERIFY(mode);
            QSignalSpy changed(&dialog, &aha::SettingsWindow::realtimeChanged);
            mode->setCurrentIndex(mode->findData("server_vad"));
            auto *slider = dialog.findChild<QSlider *>("turn_detection/threshold");
            QVERIFY(slider);
            auto *toggle = dialog.findChild<QCheckBox *>("turn_detection/threshold/send");
            QVERIFY(toggle);
            QVERIFY(!slider->isEnabled());
            toggle->setChecked(true);
            slider->setValue(70);
            QVERIFY(changed.isEmpty());
            auto *apply = dialog.findChild<QPushButton *>("applyAudio");
            apply->click();
            auto options = changed.last()[0].toJsonObject();
            QCOMPARE(options.value("turn_detection").toObject().value("threshold").toDouble(), 0.7);
            QTest::keyClick(slider, Qt::Key_Home);
            QCOMPARE(slider->value(), 0);
            apply->click();
            QVERIFY(changed.last()[0].toJsonObject().value("turn_detection").toObject().contains("threshold"));
            QCOMPARE(changed.last()[0].toJsonObject().value("turn_detection").toObject().value("threshold").toDouble(),
                     0.0);
            QTest::keyClick(slider, Qt::Key_End);
            QCOMPARE(slider->value(), 100);
            QTest::keyClick(slider, Qt::Key_Left);
            QCOMPARE(slider->value(), 99);
            toggle->setChecked(false);
            apply->click();
            options = changed.last()[0].toJsonObject();
            QVERIFY(!options.value("turn_detection").toObject().contains("threshold"));
            QCOMPARE(slider->value(), 99);
            settings.engine.realtimeOptions = options;
            settings.engine.realtimeDraft = changed.last()[1].toJsonObject();
            aha::SettingsWindow restored(settings, nullptr);
            QCOMPARE(restored.findChild<QSlider *>("turn_detection/threshold")->value(), 99);
            QVERIFY(!restored.findChild<QSlider *>("turn_detection/threshold")->isEnabled());
            mode->setCurrentIndex(mode->findData("off"));
            apply->click();
            QVERIFY(changed.last()[0].toJsonObject().value("turn_detection").isNull());
            mode->setCurrentIndex(mode->findData("omit"));
            apply->click();
            QVERIFY(!changed.last()[0].toJsonObject().contains("turn_detection"));
            verifySettingsGeometry(&dialog);
            const QString captures = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
            if (!captures.isEmpty()) {
                QDir().mkpath(captures);
                mode->setCurrentIndex(mode->findData("server_vad"));
                dialog.findChild<QStackedWidget *>("settingsPages")->setCurrentIndex(4);
                auto *scroll =
                    qobject_cast<QScrollArea *>(dialog.findChild<QStackedWidget *>("settingsPages")->widget(4));
                QCoreApplication::processEvents();
                scroll->ensureWidgetVisible(slider);
                QCoreApplication::processEvents();
                dialog.grab().save(QDir(captures).filePath(QString("realtime-%1.png").arg(theme)));
            }
        }
    }
    void audioPreviewIsolation()
    {
        for (auto name : {"vallum", "abyssus"}) {
            aha::AppSettings cfg;
            cfg.theme = name;
            cfg.settingsPage = 4;
            aha::SettingsWindow d(cfg);
            d.show();
            QSignalSpy spy(&d, &aha::SettingsWindow::realtimeChanged);
            auto *pages = d.findChild<QStackedWidget *>("settingsPages");
            auto *toggle = d.findChild<QCheckBox *>("vadCustom");
            auto *apply = d.findChild<QPushButton *>("applyAudio");
            auto *silence = d.findChild<QSlider *>("vad/min_silence_frame");
            auto *maximum = d.findChild<QSlider *>("vad/max_speech_frame");
            QVERIFY(toggle && apply && silence && maximum);
            toggle->click();
            silence->setValue(40);
            maximum->setValue(7);
            QVERIFY(!apply->isEnabled());
            maximum->setValue(2000);
            QVERIFY(apply->isEnabled());
            QVERIFY(spy.isEmpty());
            auto *noise = d.findChild<QComboBox *>("__noise");
            noise->setCurrentIndex(noise->findData("near_field"));
            QVERIFY(!apply->isEnabled());
            QVERIFY(d.findChild<QLabel *>("noiseWarning")->isVisible());
            noise->setCurrentIndex(noise->findData("off"));
            QVERIFY(apply->isEnabled());
            pages->setCurrentIndex(1);
            d.findChild<QCheckBox *>("logprobs/send")->click();
            QCOMPARE(spy.size(), 1);
            QVERIFY(!spy.last()[0].toJsonObject().contains("turn_detection"));
            QVERIFY(!spy.last()[0].toJsonObject().contains("noise_reduction"));
            pages->setCurrentIndex(4);
            QCOMPARE(silence->value(), 40);
            auto dir = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
            for (int w : {1040, 420}) {
                d.resize(w, 720);
                QCoreApplication::processEvents();
                if (!dir.isEmpty())
                    captureDesktop(&d, dir + QString("/vad-%1-%2.png").arg(name).arg(w));
            }
            QTimer::singleShot(0, [dir, name] {
                auto *zoom = QApplication::activeModalWidget();
                QVERIFY(zoom);
                QVERIFY(zoom->windowFlags().testFlag(Qt::FramelessWindowHint));
                auto *slider = zoom->findChild<QSlider *>("vad/min_silence_frame");
                QCOMPARE(slider->value(), 40);
                slider->setValue(30);
                auto *chart = zoom->findChild<QWidget *>("vadChart");
                auto *legend = zoom->findChild<QWidget *>("vadLegend");
                auto *play = zoom->findChild<QPushButton *>("vadPlay");
                QVERIFY(chart && legend && play);
                if (chart->width() >= 730)
                    QVERIFY(legend->isVisible());
                const auto before = chart->grab().toImage();
                play->click();
                QTRY_VERIFY(chart->grab().toImage() != before);
                play->click();
                QCOMPARE(chart->grab().toImage(), before);
                if (!dir.isEmpty())
                    zoom->grab().save(dir + QString("/zoom-%1.png").arg(name));
                zoom->close();
            });
            d.findChild<QPushButton *>("vadZoom")->click();
            QCOMPARE(silence->value(), 30);
            QCOMPARE(spy.size(), 1);
            silence->setValue(40);
            apply->click();
            QCOMPARE(spy.size(), 2);
            const auto wire = spy.last()[0].toJsonObject();
            QCOMPARE(wire["turn_detection"].toObject()["post_processing"].toObject()["min_silence_frame"].toInt(), 40);
            QVERIFY(wire["noise_reduction"].isNull());
            QVERIFY(!apply->isEnabled());
            silence->setValue(50);
            d.findChild<QPushButton *>("undoAudio")->click();
            QCOMPARE(silence->value(), 40);
            silence->setValue(25);
            auto answer = [](QString s) {
                QTimer::singleShot(0, [s] {
                    auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                    QVERIFY(box);
                    for (auto *b : box->buttons())
                        if (b->text() == s) {
                            b->click();
                            return;
                        }
                    box->reject();
                });
            };
            answer("取消");
            QVERIFY(!d.close());
            QVERIFY(d.isVisible());
            answer("放弃");
            QVERIFY(d.close());
            QCOMPARE(silence->value(), 40);
            d.show();
            silence->setValue(35);
            answer("应用");
            QVERIFY(d.close());
            QCOMPARE(spy.size(), 3);
            QCOMPARE(spy.last()[0]
                         .toJsonObject()["turn_detection"]
                         .toObject()["post_processing"]
                         .toObject()["min_silence_frame"]
                         .toInt(),
                     35);
        }
    }
    void fontsSurviveStylingAndDpi()
    {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != QStringLiteral("windows"))
            QSKIP("Windows glyph diagnostics require the native windows font backend.");
#endif
        qInfo("Checking native font selection and widget styling");
        aha::AppSettings settings;
        settings.theme = QStringLiteral("vallum");
        settings.engine.baseUrl = QStringLiteral("http://127.0.0.1:1");
        aha::MainWindow window(settings, false);
        window.show();
        window.showSettings(true);
        const QFont expected = aha::uiFont();
        const auto face = QRawFont::fromFont(expected);
        qInfo("UI family: %s; physical face: %s", qPrintable(expected.family()), qPrintable(face.familyName()));
        const bool hasChinese = face.supportsCharacter(QChar(0x4E2D)) && face.supportsCharacter(QChar(0x6587));
        QCOMPARE(QApplication::font().family(), expected.family());
        QCOMPARE(expected.hintingPreference(), QFont::PreferDefaultHinting);
#ifdef Q_OS_WIN
        const auto installed = QFontDatabase::families();
        if (!installed.contains(QStringLiteral("Noto Sans SC"), Qt::CaseInsensitive) &&
            !installed.contains(QStringLiteral("Noto Sans CJK SC"), Qt::CaseInsensitive) &&
            !installed.contains(QStringLiteral("Source Han Sans SC"), Qt::CaseInsensitive) &&
            installed.contains(QStringLiteral("Microsoft YaHei UI"), Qt::CaseInsensitive))
            QCOMPARE(expected.family().toLower(), QStringLiteral("microsoft yahei ui"));
        if (!installed.contains(QStringLiteral("Inter"), Qt::CaseInsensitive) &&
            installed.contains(QStringLiteral("Segoe UI"), Qt::CaseInsensitive))
            QCOMPARE(aha::uiFont(12, false, true).family().toLower(), QStringLiteral("segoe ui"));
#endif
        if (!hasChinese)
            qWarning("This test host has no preferred CJK font; inspect glyph fallbacks in fonts.json.");
        auto *dialog = window.settingsWindow();
        auto *transcript = window.findChild<QTextEdit *>("transcript");
        window.session()->transcriptChanged({"font", "中文转写设置录音", true, false, false, {}});
        QJsonArray report;
        for (const QString &theme : {QStringLiteral("vallum"), QStringLiteral("abyssus")}) {
            window.settingsWindow()
                ->findChild<QPushButton *>(theme == "vallum" ? "themeVallum" : "themeAbyssus")
                ->click();
            QTest::qWait(30);
            QList<QWidget *> controls{dialog,
                                      transcript,
                                      window.findChild<QLabel *>("recognitionStatus"),
                                      window.findChild<QToolButton *>("recordButton"),
                                      window.settingsWindow()->findChild<QComboBox *>("engineAddress"),
                                      window.settingsWindow()->findChild<QComboBox *>("engineAddress")->lineEdit(),
                                      window.settingsWindow()->findChild<QComboBox *>("model"),
                                      window.settingsWindow()->findChild<QStackedWidget *>("settingsPages")};
            for (auto *label : dialog->findChildren<QLabel *>())
                controls.append(label);
            for (auto *edit : dialog->findChildren<QLineEdit *>())
                controls.append(edit);
            for (auto *button : dialog->findChildren<QPushButton *>())
                controls.append(button);
            for (auto *control : controls) {
                QVERIFY(control);
                const QFont font = control->font();
                qInfo("Checking %s/%s, font %s", control->metaObject()->className(), qPrintable(control->objectName()),
                      qPrintable(font.family()));
                QCOMPARE(font.family(), expected.family());
                QCOMPARE(font.hintingPreference(), QFont::PreferDefaultHinting);
                QTextLayout layout(QStringLiteral("中文转写设置录音"), font);
                layout.beginLayout();
                auto line = layout.createLine();
                QVERIFY(line.isValid());
                line.setLineWidth(1000);
                layout.endLayout();
                QJsonArray glyphFamilies;
                const auto runs = layout.glyphRuns();
                QVERIFY(!runs.isEmpty());
                for (const auto &run : runs) {
                    glyphFamilies.append(run.rawFont().familyName());
                    if (hasChinese) {
                        QCOMPARE(run.rawFont().familyName(), face.familyName());
                        for (const auto glyph : run.glyphIndexes())
                            QVERIFY(glyph != 0);
                    }
                }
                report.append(QJsonObject{{"theme", theme},
                                          {"widget", control->metaObject()->className()},
                                          {"name", control->objectName()},
                                          {"family", font.family()},
                                          {"resolvedFamily", QFontInfo(font).family()},
                                          {"pixelSize", font.pixelSize()},
                                          {"chineseGlyphFamilies", glyphFamilies}});
            }
            QCOMPARE(transcript->document()->defaultFont().family(), expected.family());
            QCOMPARE(transcript->document()->firstBlock().begin().fragment().charFormat().font().family(),
                     expected.family());
        }
        const auto screenshot = window.grab();
        QCOMPARE(window.size(), QSize(360, 300));
        verifySettingsGeometry(dialog);
        QCOMPARE(screenshot.size(),
                 QSize(qRound(360 * screenshot.devicePixelRatio()), qRound(300 * screenshot.devicePixelRatio())));
        const QString screenshots = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
        if (!screenshots.isEmpty()) {
            QVERIFY(QDir().mkpath(screenshots));
            QFile output(QDir(screenshots).filePath("fonts.json"));
            QVERIFY(output.open(QIODevice::WriteOnly));
            const QJsonDocument document(QJsonObject{{"platform", QGuiApplication::platformName()},
                                                     {"devicePixelRatio", screenshot.devicePixelRatio()},
                                                     {"preferredChineseAvailable", hasChinese},
                                                     {"controls", report}});
            QCOMPARE(output.write(document.toJson()), qint64(document.toJson().size()));
        }
    }
    void compactHeightSurvivesPendingLayoutChanges()
    {
        for (const QString &theme : {QStringLiteral("vallum"), QStringLiteral("abyssus")}) {
            aha::AppSettings settings;
            settings.theme = theme;
            aha::MainWindow window(settings, false);
            window.show();
            QTest::qWait(30);
            window.resize(430, 360);
            for (int i = 0; i < 4; ++i) {
                const QRect expanded = window.geometry();
                // Collapse before queued layout requests from new content are processed.
                window.session()->transcriptChanged(
                    {QString::number(i), QString(200, QChar('W')), true, false, false, {}});
                window.findChild<QToolButton *>("compactButton")->click();
                QCOMPARE(window.height(), 44);
                QCOMPARE(window.minimumHeight(), 44);
                QCOMPARE(window.maximumHeight(), 44);
                QTest::qWait(30);
                QCOMPARE(window.height(), 44);
                QCOMPARE(window.windowHandle()->size().height(), 44);
                QCOMPARE(window.geometry().right(), expanded.right());
                QCOMPARE(window.y(), expanded.y());
                window.hide();
                window.restoreWindow();
                QTest::qWait(30);
                QCOMPARE(window.height(), 44);
                window.findChild<QToolButton *>("compactButton")->click();
                QTest::qWait(30);
                QCOMPARE(window.size(), expanded.size());
                QCOMPARE(window.geometry().topRight(), expanded.topRight());
            }
        }
    }
    void compactSettingsAndTranscript()
    {
        aha::AppSettings settings;
        settings.cache.rootDirectory = settingsDirectory_.path();
        settings.engine.baseUrl = QStringLiteral("http://127.0.0.1:1");
        aha::MainWindow window(settings, false);
        window.show();
        QTest::qWait(30);
        QCOMPARE(window.size(), QSize(360, 232));
        const QString capture = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
        if (!capture.isEmpty()) {
            QDir().mkpath(capture);
            window.session()->started();
            window.grab().save(QDir(capture).filePath("waiting.png"));
        }
        window.resize(410, 350);
        window.toggleCompact();
        QCOMPARE(window.size(), QSize(360, 44));
        window.toggleCompact();
        QCOMPARE(window.size(), QSize(410, 350));
        window.showSettings(true);
        auto *dialog = window.settingsWindow();
        QVERIFY(dialog->isWindow());
        QVERIFY(dialog->isVisible());
        verifySettingsGeometry(dialog);
        QCOMPARE(window.size(), QSize(410, 350));
        window.settingsWindow()->findChild<QStackedWidget *>("settingsPages")->setCurrentIndex(6);
        window.settingsWindow()->findChild<QCheckBox *>("cacheEnabled")->setChecked(false);
        window.settingsWindow()
            ->findChild<QLineEdit *>("cacheDirectory")
            ->setText(settingsDirectory_.filePath("recordings"));
        window.settingsWindow()->findChild<QSlider *>("cacheSliceSeconds")->setValue(42);
        QSettings store;
        const auto loaded = aha::AppSettings::load(store);
        QVERIFY(!loaded.cache.enabled);
        QCOMPARE(loaded.cache.rawSliceSeconds, 42);
        window.showSettings(false);
        window.session()->transcriptChanged({"one", "临时文字", false, true, false, {}});
        window.session()->transcriptChanged({"one", "正式文字", true, false, false, {}});
        QCOMPARE(window.findChild<QTextEdit *>("transcript")->toPlainText(), QStringLiteral("正式文字"));
        window.session()->transcriptChanged({"two", "第二轮", true, false, false, {}});
        window.session()->transcriptChanged({"one", "纠正文字", true, false, false, {}});
        QCOMPARE(window.findChild<QTextEdit *>("transcript")->toPlainText(), QStringLiteral("纠正文字\n第二轮"));
        window.session()->transcriptChanged({"one", "第一行\n第二行", true, false, false, {}});
        window.session()->transcriptChanged({"two", "第二轮更新", true, false, false, {}});
        QCOMPARE(window.findChild<QTextEdit *>("transcript")->toPlainText(),
                 QStringLiteral("第一行\n第二行\n第二轮更新"));
        window.session()->statusChanged(QStringLiteral("语义轮次未结束"), {});
        QCOMPARE(window.findChild<QLabel *>("recognitionStatus")->text(), QStringLiteral("等待续说"));
        const QString screenshots = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
        if (!screenshots.isEmpty()) {
            QDir().mkpath(screenshots);
            window.resize(360, 300);
            window.session()->transcriptChanged(
                {"one", "今天先确认两个调整方向。\n缓存目录可以在设置里调整。", true, false, false, {}});
            window.session()->transcriptChanged(
                {"two", "原始录音按 300 秒切片，\nVAD 分段与原始文字一并保存。", false, true, false, {}});
            window.session()->started();
            window.session()->statusChanged(QStringLiteral("聆听中"), {});
            window.session()->levelChanged(0.37f);
            QTest::qWait(30);
            window.grab().save(QDir(screenshots).filePath("expanded.png"));
            window.toggleCompact();
            QTest::qWait(30);
            window.grab().save(QDir(screenshots).filePath("compact.png"));
            window.toggleCompact();
            window.showSettings(true);
            window.settingsWindow()->findChild<QStackedWidget *>("settingsPages")->setCurrentIndex(0);
            QTest::qWait(30);
            dialog->grab().save(QDir(screenshots).filePath("settings.png"));
            for (int tab = 1; tab < 8; ++tab) {
                window.settingsWindow()->findChild<QStackedWidget *>("settingsPages")->setCurrentIndex(tab);
                QTest::qWait(30);
                dialog->grab().save(QDir(screenshots).filePath(QStringLiteral("settings-%1.png").arg(tab)));
            }
            window.settingsWindow()->findChild<QPushButton *>("themeAbyssus")->click();
            QTest::qWait(30);
            window.grab().save(QDir(screenshots).filePath("expanded-dark.png"));
            dialog->grab().save(QDir(screenshots).filePath("settings-dark.png"));
            window.showSettings(false);
            window.toggleCompact();
            QTest::qWait(30);
            window.grab().save(QDir(screenshots).filePath("compact-dark.png"));
        }
        QSignalSpy closed(window.session(), &aha::SessionController::shutdownReady);
        window.close();
        QTRY_COMPARE(closed.size(), 1);
    }
    void naturalParagraphsAndThemePersistence()
    {
        aha::AppSettings settings;
        settings.cache.rootDirectory = settingsDirectory_.path();
        aha::MainWindow window(settings, false);
        window.show();
        auto *text = window.findChild<QTextEdit *>("transcript");
        window.session()->transcriptChanged({"a", "第一段第一行\n第一段第二行", true, false, false, {}});
        window.session()->transcriptChanged({"b", "第二段", true, false, false, {}});
        QCOMPARE(text->toPlainText(), QStringLiteral("第一段第一行\n第一段第二行\n第二段"));
        auto *document = text->document();
        QCOMPARE(document->blockCount(), 2);
        const auto first = document->firstBlock();
        const auto second = first.next();
        QCOMPARE(first.blockFormat().topMargin(), 0.0);
        QCOMPARE(first.blockFormat().bottomMargin(), 6.0);
        QCOMPARE(first.blockFormat().lineHeight(), 22.0);
        QCOMPARE(first.blockFormat().lineHeightType(), int(QTextBlockFormat::FixedHeight));
        const QRectF firstBounds = document->documentLayout()->blockBoundingRect(first);
        const QRectF secondBounds = document->documentLayout()->blockBoundingRect(second);
        const auto firstLine = first.layout()->lineAt(0);
        const auto lastLine = first.layout()->lineAt(1);
        const auto nextLine = second.layout()->lineAt(0);
        QCOMPARE(lastLine.y() - firstLine.y(), 22.0);
        const qreal lastBaseline = firstBounds.top() + lastLine.y() + lastLine.ascent();
        const qreal nextBaseline = secondBounds.top() + nextLine.y() + nextLine.ascent();
        QCOMPARE(nextBaseline - lastBaseline, 28.0);
        QTextCursor selection(document);
        selection.setPosition(0);
        selection.setPosition(3, QTextCursor::KeepAnchor);
        text->setTextCursor(selection);
        window.settingsWindow()->findChild<QPushButton *>("themeAbyssus")->click();
        QCOMPARE(text->toPlainText(), QStringLiteral("第一段第一行\n第一段第二行\n第二段"));
        QCOMPARE(text->textCursor().selectedText(), QStringLiteral("第一段"));
        QCOMPARE(first.begin().fragment().charFormat().foreground().color(), QColor("#E7EEF4"));
        QSettings store;
        QCOMPARE(aha::AppSettings::load(store).theme, QStringLiteral("abyssus"));
        aha::MainWindow restored(aha::AppSettings::load(store), false);
        QCOMPARE(restored.property("theme").toString(), QStringLiteral("abyssus"));
        window.session()->transcriptChanged({"b", "正在修订", true, false, true, {}});
        QVERIFY(text->toPlainText().contains(QStringLiteral("正在纠错")));
        window.session()->transcriptChanged({"b", "保留原文", true, false, false, "请求超时"});
        QVERIFY(text->toPlainText().contains(QStringLiteral("纠错失败，已保留原文：请求超时")));
        QVERIFY(!text->toPlainText().contains(QStringLiteral("正在纠错")));
        window.session()->transcriptChanged({"b", "最终文字", true, false, false, {}});
        QCOMPARE(text->toPlainText(), QStringLiteral("第一段第一行\n第一段第二行\n最终文字"));
        window.session()->transcriptChanged({"b", "\r\n最终文字\r\n\r\n", true, false, false, {}});
        QCOMPARE(text->toPlainText(), QStringLiteral("第一段第一行\n第一段第二行\n最终文字"));
        for (int i = 0; i < 30; ++i)
            window.session()->transcriptChanged({QString::number(i), "长记录也保持普通行距。", true, false, false, {}});
        QTest::qWait(20);
        auto *scroll = text->verticalScrollBar();
        QVERIFY(scroll->maximum() > 44);
        scroll->setValue(44);
        window.settingsWindow()->findChild<QPushButton *>("themeVallum")->click();
        QCOMPARE(scroll->value(), 44);
    }
    void verifyConfigurationWithoutAudio()
    {
        QWebSocketServer server("probe", QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        int requests = 0;
        bool skipReply = false, echo = true, hasAudio = false;
        connect(&server, &QWebSocketServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QWebSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QWebSocket::textMessageReceived, socket, [&, socket](const QString &message) {
                const auto event = QJsonDocument::fromJson(message.toUtf8()).object();
                if (event["type"] != "session.update") {
                    hasAudio = true;
                    return;
                }
                ++requests;
                if (skipReply)
                    return;
                auto session = event["session"].toObject();
                const auto name =
                    session["audio"].toObject()["input"].toObject()["transcription"].toObject().value("soft_prompt");
                QJsonObject response;
                if (name == "missing")
                    response = {{"type", "error"},
                                {"error", QJsonObject{{"param", "session.audio.input.transcription.soft_prompt"},
                                                      {"message", "Unknown soft prompt, secret-key sk-leaked"}}}};
                else {
                    if (!echo)
                        session.remove("audio");
                    session.insert("client_secret", "secret-key");
                    response = {{"type", "session.updated"}, {"session", session}};
                }
                socket->sendTextMessage(QString::fromUtf8(QJsonDocument(response).toJson()));
            });
            socket->sendTextMessage(R"({"type":"session.created"})");
        });
        aha::AppSettings settings;
        settings.engine.baseUrl = QString("http://127.0.0.1:%1").arg(server.serverPort());
        settings.engine.apiKey = "secret-key";
        settings.settingsPage = 2;
        aha::MainWindow window(settings, false);
        auto *dialog = window.settingsWindow();
        dialog->show();
        auto *button = dialog->findChild<QPushButton *>("verifyConfig");
        auto *result = dialog->findChild<QLabel *>("verificationResult");
        auto *help = dialog->findChild<QLabel *>("softPromptHelp");
        auto *name = dialog->findChild<QLineEdit *>("transcription/soft_prompt");
        dialog->findChild<QCheckBox *>("transcription/soft_prompt/send")->click();
        name->setText("names");
        dialog->setSessionConfiguration({{"request", "keep-active"}}, {});
        button->click();
        QTRY_VERIFY(result->text().contains("已回显软提示词 names"));
        dialog->findChild<QToolButton *>("dismissVerification")->click();
        QVERIFY(!result->isVisible());
        name->setText("missing");
        QVERIFY(!result->isVisible());
        button->click();
        QTRY_VERIFY(result->text().contains("验证失败"));
        QVERIFY(help->text().contains("未找到"));
        dialog->findChild<QPushButton *>("inspectSession")->click();
        auto *details = dialog->findChild<QPlainTextEdit *>("sessionDetails");
        QVERIFY(details->window()->windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(details->toPlainText().contains("keep-active"));
        QVERIFY(details->toPlainText().contains("Unknown soft prompt"));
        QVERIFY(!details->toPlainText().contains("secret-key"));
        QVERIFY(!details->toPlainText().contains("sk-leaked"));
        details->window()->close();
        name->setText("names");
        echo = false;
        button->click();
        QTRY_VERIFY(result->text().contains("无法确认"));
        skipReply = true;
        button->click();
        QTRY_COMPARE(requests, 4);
        button->click();
        QVERIFY(!result->isVisible());
        button->click();
        QTRY_COMPARE(requests, 5);
        name->setText("bad name");
        QVERIFY(!result->isVisible());
        button->click();
        QTRY_VERIFY(result->text().contains("不能包含"));
        QCOMPARE(requests, 5);
        QVERIFY(!hasAudio);
        QVERIFY(!window.session()->active());
    }
    void migrateSettingsTab()
    {
        QSettings store(settingsDirectory_.filePath("old.ini"), QSettings::IniFormat);
        store.setValue("ui/settingsPage", 3);
        auto config = aha::AppSettings::load(store);
        QCOMPARE(config.settingsPage, 4);
        config.save(store);
        QCOMPARE(aha::AppSettings::load(store).settingsPage, 4);
    }
    void adapterLibrary()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        int requests = 0, status = 200, deleted = 0;
        QJsonArray data;
        auto add = [&](QString id, QString description, QString details, int tokens) {
            data.append(QJsonObject{{"id", id},
                                    {"model", "qwen3-asr"},
                                    {"object", "adapter"},
                                    {"type", "prompt_tuning"},
                                    {"description", description},
                                    {"details", details},
                                    {"config", QJsonObject{{"num_virtual_tokens", tokens}}}});
        };
        add("names", "人名识别增强", "改善中文人名、同音姓名和生僻字的识别。", 64);
        add("h60-p064", "深度学习术语",
            "用于音频机器学习、语音转写及相关工程术语的识别。适用于技术分享、课程录音和学术讨论。\n\n"
            "音频与信号处理\n"
            "音频采样、特征提取、语音识别、声学模型、语音合成、语音活动检测、断句、降噪、分帧、采样率、"
            "声道、混响、回声消除、端点检测、信噪比、频谱图、滤波器、傅里叶变换。\n\n"
            "模型训练与部署\n"
            "预训练、微调、推理、编码器、解码器、注意力机制、梯度下降、模型蒸馏、量化、学习率、"
            "批处理、损失函数、超参数、数据增强、评测集、训练集、验证集、词错误率、字错误率。\n\n"
            "常用工具\n"
            "NumPy、SciPy、PyTorch、ONNX、LoRA、VAD、ASR、CUDA、TensorRT、FFmpeg、GStreamer。",
            64);
        add("medical", "医学专业术语", "识别常见疾病名称、药品名和医学缩写。", 128);
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto req = socket->readAll();
                if (req.startsWith("GET /v1/models")) {
                    socket->disconnectFromHost();
                    return;
                }
                int code = status;
                if (req.startsWith("DELETE /v1/audio/transcriptions/adapters/names ")) {
                    ++deleted;
                    if (code == 200) {
                        data.removeFirst();
                        code = 204;
                    }
                }
                ++requests;
                const auto body = code == 200 ? QJsonDocument(QJsonObject{{"object", "list"}, {"data", data}}).toJson()
                                              : QByteArray{};
                socket->write("HTTP/1.1 " + QByteArray::number(code) +
                              " Result\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) +
                              "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        aha::AppSettings settings;
        settings.engine.model = "qwen3-asr";
        settings.engine.baseUrl = QString("http://127.0.0.1:%1").arg(server.serverPort());
        aha::MainWindow window(settings, false);
        auto *dialog = window.settingsWindow();
        dialog->show();
        auto *pages = dialog->findChild<QStackedWidget *>("settingsPages");
        QCOMPARE(requests, 0);
        pages->setCurrentIndex(2);
        auto cards = [&] {
            auto result = dialog->findChildren<QPushButton *>("adapterCard");
            result.removeIf([](QPushButton *b) { return !b->isVisible(); });
            return result;
        };
        QTRY_COMPARE(cards().size(), 3);
        cards()[0]->click();
        QSettings store;
        auto saved = [&] { return aha::AppSettings::load(store).engine; };
        QCOMPARE(saved().realtimeOptions["transcription"].toObject()["soft_prompt"].toString(), "names");
        auto *refresh = dialog->findChild<QPushButton *>("refreshAdapters");
        auto *create = dialog->findChild<QPushButton *>("addAdapter");
        QVERIFY(refresh->isEnabled() && create->isEnabled());
        auto dir = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
        for (auto theme : {"vallum", "abyssus"}) {
            dialog->applyTheme(theme);
            dialog->resize(1040, 720);
            QTRY_COMPARE(cards().size(), 3);
            QTimer::singleShot(20, [theme, dir] {
                auto *details = QApplication::activeModalWidget();
                QVERIFY(details);
                const auto cleanup = qScopeGuard([details] { details->close(); });
                QCOMPARE(details->windowTitle(), QString("软提示词详情"));
                const bool dark = QString(theme) == "abyssus";
                verifyWindowFrame(*details, dark);
                auto *text = details->findChild<QPlainTextEdit *>("adapterDetailsText");
                QVERIFY(text && text->isReadOnly());
                QVERIFY(text->toPlainText().startsWith("h60-p064"));
                QCOMPARE(text->frameWidth(), 0);
                auto *close = details->findChild<QToolButton *>("dialogClose");
                QVERIFY(close && close->isVisible());
                if (!dir.isEmpty())
                    captureDesktop(details, dir + QString("/details-%1.png").arg(theme));
                // Smaller fonts can fit the entire example in the initial window.
                details->resize(details->width(), 220);
                QTRY_VERIFY(text->verticalScrollBar()->maximum() > 0);
                QTest::keyClick(text, Qt::Key_PageDown);
                QVERIFY(text->verticalScrollBar()->value() > 0);
                text->selectAll();
                QVERIFY(text->textCursor().hasSelection());
                if (dark)
                    close->click();
                else
                    QTest::keyClick(details, Qt::Key_Escape);
                QVERIFY(!details->isVisible());
            });
            cards()[1]->findChild<QToolButton *>("adapterInfo")->click();
            QVERIFY(dialog->isVisible());
            for (int w : {1040, 420}) {
                dialog->resize(w, 720);
                QTest::qWait(30);
                QCOMPARE(cards().size(), 3);
                auto list = cards();
                QVERIFY(list[0]->property("chosen").toBool());
                QCOMPARE(list[0]->height(), 160);
                QVERIFY(qAbs(list[0]->width() - list[2]->width()) <= 1);
                QCOMPARE(list[1]->y(), list[0]->y());
                QCOMPARE(list[2]->y() == list[0]->y(), w > 500);
                QCOMPARE(qobject_cast<QScrollArea *>(pages->currentWidget())->horizontalScrollBar()->maximum(), 0);
                if (!dir.isEmpty())
                    captureDesktop(dialog, dir + QString("/cards-%1-%2.png").arg(theme).arg(w));
            }
        }
        dialog->resize(1040, 720);
        QTest::qWait(30);
        QTimer::singleShot(0, [dir] {
            auto *editor = QApplication::activeModalWidget();
            QVERIFY(editor);
            const auto cleanup = qScopeGuard([editor] { editor->close(); });
            QVERIFY(editor->windowFlags().testFlag(Qt::FramelessWindowHint));
            auto *id = editor->findChild<QLineEdit *>("adapterId");
            QVERIFY(id->isReadOnly());
            QCOMPARE(id->text(), "names");
            if (!dir.isEmpty())
                captureDesktop(editor, dir + "/adapter-replace.png");
        });
        cards()[0]->findChild<QToolButton *>("adapterReplace")->click();
        auto unload = [&](bool confirm) {
            QTimer::singleShot(0, [confirm] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                for (auto *button : box->buttons())
                    if (button->text() == (confirm ? "卸载" : "取消")) {
                        button->click();
                        return;
                    }
                box->reject();
            });
            cards()[0]->findChild<QToolButton *>("adapterRemove")->click();
        };
        auto first = data.first();
        unload(false);
        QCOMPARE(deleted, 0);
        unload(true);
        QTRY_COMPARE(cards().size(), 2);
        QCOMPARE(deleted, 1);
        QVERIFY(saved().validationError().contains("卸载"));
        data.prepend(first);
        refresh->click();
        QTRY_COMPARE(cards().size(), 3);
        QVERIFY(saved().validationError().contains("卸载"));
        cards()[0]->click();
        QVERIFY(saved().validationError().isEmpty());
        window.session()->softPromptUnloaded(settings.engine.modelsUrl(), "medical");
        QVERIFY(saved().validationError().isEmpty());
        window.session()->softPromptUnloaded(settings.engine.modelsUrl(), "names");
        QVERIFY(saved().validationError().contains("卸载"));
        cards()[0]->click();
        status = 405;
        unload(true);
        QTRY_VERIFY(refresh->isEnabled());
        QVERIFY(!create->isEnabled());
        status = 404;
        refresh->click();
        auto *manual = dialog->findChild<QLineEdit *>("transcription/soft_prompt");
        QTRY_VERIFY(manual->isVisible());
        QCOMPARE(manual->text(), "names");
        status = 403;
        refresh->click();
        QTRY_VERIFY(!manual->isVisible());
        const auto before = requests;
        window.setRuntimeOverrides("https://api.openai.com", {}, false, false);
        QVERIFY(!refresh->isEnabled() && !create->isEnabled());
        QCOMPARE(requests, before);
    }
    void liveAhaSoftPrompt()
    {
        const auto address = qEnvironmentVariable("AHA_FLOW_LIVE_AHA");
        if (address.isEmpty())
            QSKIP("Set AHA_FLOW_LIVE_AHA to a Qwen3-ASR service with the names soft prompt.");
        aha::AppSettings settings;
        settings.engine.baseUrl = address;
        settings.engine.model = "qwen3-asr";
        settings.settingsPage = 2;
        aha::MainWindow window(settings, false);
        auto *dialog = window.settingsWindow();
        dialog->resize(1040, 720);
        dialog->show();
        auto *name = dialog->findChild<QLineEdit *>("transcription/soft_prompt");
        auto *toggle = dialog->findChild<QCheckBox *>("transcription/soft_prompt/send");
        auto *button = dialog->findChild<QPushButton *>("verifyConfig");
        auto *result = dialog->findChild<QLabel *>("verificationResult");
        const auto captures = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
        auto verify = [&](const QString &expected, const QString &state) {
            QTest::mouseClick(button, Qt::LeftButton);
            QTRY_COMPARE_WITH_TIMEOUT(button->text(), QStringLiteral("验证配置"), 12000);
            QVERIFY2(result->text().contains(expected), qPrintable(result->text()));
            QVERIFY(!window.session()->active());
            if (!captures.isEmpty()) {
                QDir().mkpath(captures);
                dialog->grab().save(QDir(captures).filePath(state + ".png"));
            }
        };
        toggle->click();
        name->setText("names");
        verify("已回显软提示词 names", "names");
        name->setText("unknown");
        verify("未找到", "unknown");
        name->setText("names");
        verify("已回显软提示词 names", "retry");
        toggle->click();
        verify("服务端已接受配置。", "disabled");
    }
    void independentSettingsAndSoftPrompt()
    {
        aha::AppSettings settings;
        settings.engine.baseUrl = "http://127.0.0.1:1";
        aha::MainWindow window(settings, false);
        window.show();
        window.showSettings(true);
        auto *dialog = window.settingsWindow();
        window.toggleCompact();
        QVERIFY(dialog->isVisible());
        QVERIFY(!dialog->windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        auto *pages = dialog->findChild<QStackedWidget *>("settingsPages");
        QCOMPARE(pages->count(), 8);
        auto *picker = dialog->findChild<QComboBox *>("pagePicker");
        dialog->resize(520, 480);
        QTRY_VERIFY(picker->isVisible());
        picker->setCurrentIndex(2);
        QCOMPARE(pages->currentIndex(), 2);
        auto *toggle = dialog->findChild<QCheckBox *>("transcription/soft_prompt/send");
        auto *name = dialog->findChild<QLineEdit *>("transcription/soft_prompt");
        QVERIFY(!toggle->isChecked());
        QVERIFY(!name->isEnabled());
        QVERIFY(!name->isVisible());
        QVERIFY(name->text().isEmpty());
        toggle->click();
        QVERIFY(name->isEnabled());
        QVERIFY(!name->isVisible());
        name->setText("team");
        QSettings store;
        auto load = [&] { return aha::AppSettings::load(store); };
        QCOMPARE(load().engine.realtimeOptions["transcription"].toObject()["soft_prompt"].toString(), "team");
        dialog->controls().enableAha->click();
        QVERIFY(!toggle->isEnabled());
        QVERIFY(!name->isEnabled());
        QVERIFY(!name->isVisible());
        QVERIFY(dialog->findChild<QLabel *>("softPromptHelp")->isVisible());
        dialog->controls().enableAha->click();
        window.setRuntimeOverrides("https://api.openai.com", {}, false, false);
        QVERIFY(!name->isEnabled());
        window.setRuntimeOverrides({}, {}, false, false);
        QVERIFY(name->isEnabled());
        name->setText("invalid name");
        QVERIFY(!load().validate().isEmpty());
        name->setText("team");
        toggle->click();
        QVERIFY(!load().engine.realtimeOptions.contains("transcription"));
        dialog->close();
        const auto saved = load();
        QCOMPARE(saved.settingsPage, 2);
        QCOMPARE(saved.settingsSize, QSize(520, 480));
        aha::SettingsWindow restored(saved);
        QCOMPARE(restored.findChild<QStackedWidget *>("settingsPages")->currentIndex(), 2);
        QCOMPARE(restored.findChild<QLineEdit *>("transcription/soft_prompt")->text(), "team");
    }
    void promptEditorsCollapseWithoutLosingDrafts()
    {
        aha::AppSettings settings;
        settings.settingsPage = 3;
        aha::SettingsWindow dialog(settings);
        QSignalSpy changes(&dialog, &aha::SettingsWindow::realtimeChanged);
        dialog.show();
        dialog.resize(420, 520);
        for (const QString &field : {QString("prompt"), QString("keywords")}) {
            const auto path = "transcription/" + field;
            auto *editor = dialog.findChild<QPlainTextEdit *>(path);
            auto *toggle = dialog.findChild<QCheckBox *>(path + "/send");
            QVERIFY(editor && toggle);
            QVERIFY(!editor->isVisible());
            toggle->click();
            QVERIFY(editor->isVisible());
            editor->setPlainText("语音识别\nQt");
            const auto sent = changes.last()[0].toJsonObject().value("transcription").toObject().value(field);
            QVERIFY(!sent.isUndefined());
            toggle->click();
            QVERIFY(!editor->isVisible());
            QVERIFY(!changes.last()[0].toJsonObject().value("transcription").toObject().contains(field));
            QCOMPARE(changes.last()[1].toJsonObject().value(path).toObject().value("value"), sent);
            toggle->click();
            QCOMPARE(editor->toPlainText(), QStringLiteral("语音识别\nQt"));
            QCOMPARE(changes.last()[0].toJsonObject().value("transcription").toObject().value(field), sent);
        }
        auto *pages = dialog.findChild<QStackedWidget *>("settingsPages");
        auto *scroll = qobject_cast<QScrollArea *>(pages->currentWidget());
        QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        auto *keywords = dialog.findChild<QPlainTextEdit *>("transcription/keywords");
        QTRY_VERIFY(scroll->viewport()->rect().contains(
            QRect(keywords->mapTo(scroll->viewport(), QPoint()), keywords->size())));
    }
    void settingsSaveFailure()
    {
        aha::SettingsWindow dialog(aha::AppSettings{});
        dialog.resize(400, 400);
        dialog.show();
        auto *retry = dialog.findChild<QPushButton *>("retrySave");
        auto *hint = dialog.findChild<QLabel *>("saveStatus");
        QVERIFY(!retry->isVisible());
        QSignalSpy attempts(&dialog, &aha::SettingsWindow::retrySave);
        for (const auto error : {QSettings::AccessError, QSettings::FormatError}) {
            dialog.showSaveStatus(error);
            QTRY_VERIFY(retry->isVisible());
            QCoreApplication::processEvents();
            QCOMPARE(dialog.width(), 400);
            QVERIFY(hint->text().contains("保存失败"));
            QVERIFY(hint->height() >= hint->heightForWidth(hint->width()));
            retry->click();
            dialog.showSaveStatus(QSettings::NoError);
            QVERIFY(!retry->isVisible());
            QVERIFY(hint->text().contains("自动保存"));
        }
        QCOMPARE(attempts.count(), 2);
    }
    void settingsNavigationSelectionStaysStableOnClick()
    {
        aha::AppSettings settings;
        settings.settingsSize = QSize(1040, 720);
        aha::SettingsWindow dialog(settings);
        dialog.show();
        dialog.resize(1040, 720);
        dialog.activateWindow();
        auto *pages = dialog.findChild<QStackedWidget *>("settingsPages");
        auto *minimize = dialog.findChild<QToolButton *>("settingsMinimize");
        const auto items = dialog.findChildren<QPushButton *>("navItem");
        QVERIFY(pages && minimize);
        QVERIFY(items.size() > 1);
        auto *item = items[1];
        QTRY_VERIFY(item->isVisible());
        for (const bool dark : {false, true}) {
            dialog.applyTheme(dark ? "abyssus" : "vallum");
            pages->setCurrentIndex(1);
            minimize->setFocus(Qt::TabFocusReason);
            QTRY_VERIFY(minimize->hasFocus());
            QTest::mouseMove(minimize, minimize->rect().center());
            QVERIFY(item->isChecked());
            const QImage selected = item->grab().toImage();
            const QPoint selectedEdge(1, selected.height() / 2);
            QCOMPARE(selected.pixelColor(selectedEdge), aha::theme(dark).selected);

            const QPoint center = item->rect().center();
            QTest::mouseMove(item, center);
            QVERIFY(item->grab().toImage() == selected);
            QTest::mousePress(item, Qt::LeftButton, Qt::NoModifier, center);
            QVERIFY(item->grab().toImage() == selected);
            QTest::mouseRelease(item, Qt::LeftButton, Qt::NoModifier, center);
            QVERIFY(item->grab().toImage() == selected);
            QCOMPARE(pages->currentIndex(), 1);
            QVERIFY(!item->hasFocus());

            item->setFocus(Qt::TabFocusReason);
            QVERIFY(item->hasFocus());
            const QImage focused = item->grab().toImage();
            QCOMPARE(focused.pixelColor(focused.width() / 2, 0), aha::theme(dark).focus);
        }
    }
    void settingsPageLayouts()
    {
        const auto captures = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
        if (!captures.isEmpty())
            QDir().mkpath(captures);
        aha::AppSettings settings;
        settings.engine.model = "qwen3-asr";
        settings.engine.baseUrl = "http://127.0.0.1:54782";
        settings.engine.language = "zh";
        settings.cache.rootDirectory = "/home/user/aha-flow/recordings";
        aha::SettingsWindow dialog(settings);
        auto *pages = dialog.findChild<QStackedWidget *>("settingsPages");
        dialog.findChild<QCheckBox *>("transcription/soft_prompt/send")->click();
        dialog.show();
        for (auto theme : {"vallum", "abyssus"}) {
            dialog.applyTheme(theme);
            for (auto w : {1040, 768, 420}) {
                dialog.resize(w, w == 420 ? 520 : 720);
                for (int i = 0; i < pages->count(); ++i) {
                    pages->setCurrentIndex(i);
                    QCoreApplication::processEvents();
                    auto *scroll = qobject_cast<QScrollArea *>(pages->currentWidget());
                    auto overflow = [&] {
                        return QString("%1 %2 width=%3 viewport=%4 content=%5 overflow=%6")
                            .arg(theme, scroll->accessibleName())
                            .arg(w)
                            .arg(scroll->viewport()->width())
                            .arg(scroll->widget()->width())
                            .arg(scroll->horizontalScrollBar()->maximum());
                    };
                    QTRY_VERIFY2_WITH_TIMEOUT(scroll->horizontalScrollBar()->maximum() == 0, qPrintable(overflow()),
                                              600);
                    QCOMPARE(dialog.width(), w);
                    QCOMPARE(dialog.findChild<QComboBox *>("pagePicker")->isVisible(), w < 880);
                    if (!captures.isEmpty())
                        dialog.grab().save(QDir(captures).filePath(QString("%1-%2-%3.png").arg(theme).arg(w).arg(i)));
                }
            }
        }
    }
    void keyboardSettingsAndLongFields()
    {
        aha::AppSettings settings;
        settings.engine.baseUrl = QStringLiteral("http://127.0.0.1:1");
        settings.engine.model = QString(300, QLatin1Char('m'));
        settings.cache.rootDirectory = settingsDirectory_.path();
        aha::MainWindow window(settings, false);
        window.show();
        window.showSettings(true);
        auto *dialog = window.settingsWindow();
        QTest::qWait(20);
        verifySettingsGeometry(dialog);
        auto *model = window.settingsWindow()->findChild<QComboBox *>("model");
        QVERIFY(model->width() < window.settingsWindow()->findChild<QComboBox *>("engineAddress")->width());
        auto *enginePage = qobject_cast<QScrollArea *>(
            window.settingsWindow()->findChild<QStackedWidget *>("settingsPages")->currentWidget());
        enginePage->ensureWidgetVisible(model);
        QVERIFY(enginePage->viewport()->rect().contains(
            QRect(model->mapTo(enginePage->viewport(), QPoint()), model->size())));
        window.settingsWindow()->findChild<QStackedWidget *>("settingsPages")->setCurrentIndex(6);
        auto *toggle = window.settingsWindow()->findChild<QCheckBox *>("cacheEnabled");
        toggle->setFocus();
        QTest::keyClick(toggle, Qt::Key_Space);
        QVERIFY(!toggle->isChecked());
        QSettings store;
        QVERIFY(!aha::AppSettings::load(store).cache.enabled);
        auto *directory = window.settingsWindow()->findChild<QLineEdit *>("cacheDirectory");
        QTest::qWait(20);
        const QSize cacheSize = dialog->size();
        const QString path = settingsDirectory_.path() + "/" + QString(300, QLatin1Char('a'));
        directory->setText(path);
        QCOMPARE(directory->toolTip(), path);
        QTest::qWait(20);
        QCOMPARE(dialog->size(), cacheSize);
        verifySettingsGeometry(dialog);
        QTest::keyClick(dialog, Qt::Key_Escape);
        QVERIFY(!dialog->isVisible());
        QVERIFY(window.isVisible());
    }
    void settingsFollowContentAndKeepFooterVisible()
    {
        aha::initializeUiResources();
        for (const QString &theme : {QStringLiteral("vallum"), QStringLiteral("abyssus")}) {
            aha::AppSettings settings;
            settings.theme = theme;
            aha::SettingsWindow dialog(settings, nullptr);
            dialog.show();
            QTest::qWait(30);
            verifySettingsGeometry(&dialog);
            const int engineHeight = dialog.height();
            QVERIFY(engineHeight >= qMin(720, dialog.screen()->availableSize().height() - 56));
            auto *tabs = dialog.findChild<QStackedWidget *>("settingsPages");
            for (int tab : {1, 2, 3, 4, 5, 6, 7, 0}) {
                tabs->setCurrentIndex(tab);
                QTest::qWait(20);
                QCOMPARE(dialog.height(), engineHeight);
                verifySettingsGeometry(&dialog);
            }
            auto *error = dialog.controls().modelsError;
            error->setText(QStringLiteral("无法获取模型列表，请检查服务地址。\n").repeated(100));
            error->show();
            auto *enginePage = qobject_cast<QScrollArea *>(tabs->currentWidget());
            QTRY_VERIFY(enginePage->verticalScrollBar()->maximum() > 0);
            QTRY_COMPARE(dialog.height(), engineHeight);
            verifySettingsGeometry(&dialog);
            enginePage->ensureWidgetVisible(dialog.controls().enableAha);
            const QRect toggleBounds(dialog.controls().enableAha->mapTo(enginePage->viewport(), QPoint()),
                                     dialog.controls().enableAha->size());
            QVERIFY(enginePage->viewport()->rect().contains(toggleBounds));
            error->hide();
            QTRY_COMPARE(dialog.height(), engineHeight);
            verifySettingsGeometry(&dialog);
            // Reopening a short tab must not retain the previous engine page's height.
            tabs->setCurrentIndex(1);
            QTest::qWait(20);
            const QSize shortSize = dialog.size();
            dialog.hide();
            dialog.show();
            QTest::qWait(20);
            QCOMPARE(dialog.size(), shortSize);
        }
    }
    void stableChromeAndEdgeResize()
    {
        aha::AppSettings settings;
        settings.engine.baseUrl = QStringLiteral("http://127.0.0.1:1");
        aha::MainWindow window(settings, false);
        window.show();
        QTest::qWait(30);
        QCOMPARE(window.size(), QSize(360, 232));
        auto *clock = window.findChild<QLabel *>("sessionTime");
        auto *record = window.findChild<QToolButton *>("recordButton");
        QCOMPARE(clock->width(), 36);
        QCOMPARE(record->size(), QSize(104, 36));
        const QRect clockBounds = clock->geometry();
        const QRect actionsBounds(record->mapTo(&window, QPoint()), record->size());
        for (const QString &state :
             {QStringLiteral("连接中"), QStringLiteral("等待中"), QStringLiteral("语义轮次未结束"),
              QStringLiteral("错误"), QStringLiteral("待机")}) {
            window.session()->statusChanged(state,
                                            state == QStringLiteral("错误") ? QStringLiteral("服务不可达") : QString());
            QTest::qWait(5);
            QCOMPARE(window.size(), QSize(360, 232));
            QCOMPARE(clock->geometry(), clockBounds);
            QCOMPARE(QRect(record->mapTo(&window, QPoint()), record->size()), actionsBounds);
        }
        window.session()->transcriptChanged({"first", "实时内容", false, true, false, {}});
        QCOMPARE(window.size(), QSize(360, 300));
        for (int i = 0; i < 40; ++i)
            window.session()->transcriptChanged(
                {QString::number(i), "转写正文持续增长但窗口不跳高。", true, false, false, {}});
        QCOMPARE(window.size(), QSize(360, 300));
        auto *transcript = window.findChild<QTextEdit *>("transcript");
        QTest::qWait(20);
        QVERIFY(transcript->verticalScrollBar()->maximum() > 0);
        if (QGuiApplication::platformName() == QStringLiteral("offscreen")) {
            const auto drag = [&window](const char *name, const QPoint &delta) {
                auto *handle = window.findChild<QWidget *>(name);
                QVERIFY(handle && handle->isVisible());
                const QPoint local = handle->rect().center();
                const QPoint global = handle->mapToGlobal(local);
                QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::LeftButton, Qt::LeftButton,
                                  Qt::NoModifier);
                QApplication::sendEvent(handle, &press);
                QMouseEvent move(QEvent::MouseMove, local + delta, global + delta, Qt::NoButton, Qt::LeftButton,
                                 Qt::NoModifier);
                QApplication::sendEvent(handle, &move);
                QMouseEvent release(QEvent::MouseButtonRelease, local + delta, global + delta, Qt::LeftButton,
                                    Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(handle, &release);
            };
            const int right = window.geometry().right();
            drag("resizeLeft", QPoint(-40, 0));
            QCOMPARE(window.width(), 400);
            QCOMPARE(window.geometry().right(), right);
            const int left = window.x();
            drag("resizeRight", QPoint(30, 0));
            QCOMPARE(window.width(), 430);
            QCOMPARE(window.x(), left);
            drag("resizeBottom", QPoint(0, 40));
            QCOMPARE(window.height(), 340);
            drag("resizeBottom", QPoint(0, -1000));
            QCOMPARE(window.height(), 220);
        }
        const QSize manual = window.size();
        window.toggleCompact();
        QCOMPARE(window.size(), QSize(360, 44));
        window.toggleCompact();
        QCOMPARE(window.size(), manual);
        window.session()->transcriptChanged({"more", "继续转写", true, false, false, {}});
        QCOMPARE(window.size(), manual);
    }
    void inputLevelChangesAreVisible()
    {
        for (const bool dark : {false, true}) {
            aha::AppSettings settings;
            settings.theme = dark ? "abyssus" : "vallum";
            settings.engine.model = "uxspeech-flow";
            aha::MainWindow window(settings, false);
            window.show();
            window.session()->started();
            QTest::qWait(20);
            auto *meter = window.findChild<QProgressBar *>("inputLevel");
            QVERIFY(meter);
            QVERIFY(meter->width() >= 180);
            for (auto *label : window.findChildren<QLabel *>())
                QVERIFY(label->text() != QStringLiteral("uxspeech-flow"));
            int previousFilled = -1;
            float currentLevel = 0;
            QTimer input;
            input.setInterval(25);
            connect(&input, &QTimer::timeout, &window, [&] { window.session()->levelChanged(currentLevel); });
            input.start();
            for (const float level : {0.0f, 0.006f, 0.14f, 0.63f, 0.0f}) {
                currentLevel = level;
                window.session()->levelChanged(level);
                const QColor fill = aha::theme(dark).strongAccent;
                const auto countFilled = [&] {
                    const QImage pixels = meter->grab().toImage();
                    int count = 0;
                    for (int x = 0; x < pixels.width(); ++x)
                        count += pixels.pixelColor(x, pixels.height() / 2) == fill;
                    return count;
                };
                const int expected = qRound(meter->width() * meter->value() / qreal(meter->maximum()));
                QTRY_VERIFY_WITH_TIMEOUT(
                    expected == 0
                        ? countFilled() == 0
                        : countFilled() > 0 && qAbs(countFilled() - qRound(expected * meter->devicePixelRatioF())) <= 1,
                    1500);
                const int filled = countFilled();
                QVERIFY(filled != previousFilled);
                previousFilled = filled;
                const QString captures = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
                if (!captures.isEmpty()) {
                    QDir().mkpath(captures);
                    window.grab().save(QDir(captures).filePath(
                        QStringLiteral("meter-%1-%2.png").arg(dark ? "dark" : "light").arg(meter->value())));
                }
            }
            input.stop();
            window.session()->levelChanged(0.8f);
            window.session()->statusChanged(QStringLiteral("错误"), QStringLiteral("服务不可达"));
            QCOMPARE(meter->value(), 0);
        }
    }
    void inputLevelMotionIsContinuous()
    {
        for (const bool dark : {false, true}) {
            aha::AppSettings settings;
            settings.theme = dark ? "abyssus" : "vallum";
            aha::MainWindow window(settings, false);
            window.show();
            window.session()->started();
            auto *meter = window.findChild<QProgressBar *>("inputLevel");
            QTest::qWait(20);
            QSet<int> lengths;
            const auto filledPixels = [&] {
                const QImage pixels = meter->grab().toImage();
                int count = 0;
                for (int x = 0; x < pixels.width(); ++x)
                    count += pixels.pixelColor(x, pixels.height() / 2) == aha::theme(dark).strongAccent;
                return count;
            };
            // Sparse, abrupt audio samples must produce intermediate rendered frames.
            bool high = true;
            QTimer samples;
            samples.setInterval(120);
            connect(&samples, &QTimer::timeout, &window, [&] {
                high = !high;
                window.session()->levelChanged(high ? 0.85f : 0.05f);
            });
            window.session()->levelChanged(0.85f);
            samples.start();
            QElapsedTimer elapsed;
            elapsed.start();
            int frames = 0;
            bool overshot = false;
            QJsonArray positions;
            QTimer capture;
            capture.setTimerType(Qt::PreciseTimer);
            capture.setInterval(16);
            connect(&capture, &QTimer::timeout, &window, [&] {
                const int filled = filledPixels();
                lengths.insert(filled);
                overshot |= filled > qCeil(meter->width() * 0.85 * meter->devicePixelRatioF());
                positions.append(
                    QJsonObject{{"ms", elapsed.elapsed()}, {"pixels", filled}, {"target", meter->value()}});
                const QString captures = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
                if (!captures.isEmpty() && qEnvironmentVariableIsSet("AHA_FLOW_MOTION_CAPTURE")) {
                    const QString path = QDir(captures).filePath(dark ? "motion-dark" : "motion-light");
                    QDir().mkpath(path);
                    window.grab().save(
                        QDir(path).filePath(QStringLiteral("%1.png").arg(frames, 3, 10, QLatin1Char('0'))), "PNG", 100);
                }
                ++frames;
            });
            capture.start();
            QEventLoop loop;
            QTimer::singleShot(1000, &loop, &QEventLoop::quit);
            loop.exec();
            capture.stop();
            samples.stop();
            QVERIFY(!overshot);
            QVERIFY2(lengths.size() >= 12, "The meter must render intermediate positions between input samples.");
            qInfo("Meter motion: %d frames, %lld distinct positions", frames, qlonglong(lengths.size()));
            const QString captures = qEnvironmentVariable("AHA_FLOW_SCREENSHOT_DIR");
            if (!captures.isEmpty()) {
                QFile evidence(QDir(captures).filePath(dark ? "motion-dark.json" : "motion-light.json"));
                QVERIFY(evidence.open(QIODevice::WriteOnly));
                evidence.write(QJsonDocument(positions).toJson());
            }
            QTest::qWait(800);
            QCOMPARE(filledPixels(), 0); // Lost audio callbacks must not leave a frozen bar.
            window.session()->levelChanged(0.8f);
            QTest::qWait(40);
            QVERIFY(filledPixels() > 0);
            window.session()->statusChanged(QStringLiteral("待机"), {});
            QCOMPARE(filledPixels(), 0); // Stopping clears immediately instead of animating a fake signal.
        }
    }
    void finalizedTextHasNoStageLabelSpace()
    {
        aha::AppSettings settings;
        aha::MainWindow window(settings, false);
        auto *text = window.findChild<QTextEdit *>("transcript");
        window.session()->transcriptChanged({"one", "实时预览", false, true, false, {}});
        QCOMPARE(text->document()->firstBlock().blockFormat().topMargin(), 18.0);
        window.session()->transcriptChanged({"one", "这是已确认的文字。", true, false, false, {}});
        QCOMPARE(text->document()->firstBlock().blockFormat().topMargin(), 0.0);
        QCOMPARE(text->document()->toPlainText(), QStringLiteral("这是已确认的文字。"));
    }
    void toggleTracksHaveRoundEnds()
    {
        aha::initializeUiResources();
        aha::ToggleSwitch toggle("测试开关", nullptr);
        QCOMPARE(toggle.size(), QSize(40, 32));
        for (bool dark : {false, true}) {
            toggle.setProperty("dark", dark);
            for (bool on : {false, true}) {
                toggle.setChecked(on);
                QImage image(toggle.size(), QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                toggle.render(&image, {}, {}, QWidget::DrawChildren);
                // The 32 × 16 track is inset by 4 × 8 inside the click target.
                for (int x : {5, 34}) {
                    QCOMPARE(qAlpha(image.pixel(x, 9)), 0);
                    QCOMPARE(qAlpha(image.pixel(x, 22)), 0);
                    QCOMPARE(qAlpha(image.pixel(x, 16)), 255);
                }
            }
        }
    }
    void bundledIconsRenderWithoutOptionalPlugins()
    {
        aha::initializeUiResources();
        for (const bool dark : {false, true})
            for (const QString &name :
                 QStringList{"mic", "stop", "settings", "close", "collapse", "expand", "folder", "chevron"}) {
                const QImage image = aha::uiIcon(name, dark).pixmap(20, 20).toImage();
                QVERIFY2(!image.isNull(), qPrintable(name));
                bool visible = false;
                for (int y = 0; y < image.height(); ++y)
                    for (int x = 0; x < image.width(); ++x)
                        visible |= qAlpha(image.pixel(x, y)) != 0;
                QVERIFY2(visible, qPrintable(name));
            }
    }

  private:
    static void verifyWindowFrame(QWidget &dialog, bool dark)
    {
        QVERIFY(dialog.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(dialog.testAttribute(Qt::WA_TranslucentBackground));
        if (QApplication::platformName() == "xcb")
            QTRY_COMPARE(dialog.windowHandle()->frameMargins(), QMargins());
        const auto image = dialog.grab().toImage();
        for (auto point : {image.rect().topLeft(), image.rect().topRight(), image.rect().bottomLeft(),
                           image.rect().bottomRight()})
            QCOMPARE(image.pixelColor(point).alpha(), 0);
        const int x = image.width() / 2;
        const auto dpr = image.devicePixelRatio();
        const auto shadow = image.pixelColor(x, qRound(5 * dpr));
        QVERIFY(shadow.alpha() > 0 && shadow.alpha() < 50);
        QCOMPARE(shadow.lightness() > 128, dark);
        QCOMPARE(image.pixelColor(x, qRound(7 * dpr)), aha::theme(dark).border);
        QCOMPARE(image.pixelColor(x, qRound(11 * dpr)), aha::theme(dark).background);
    }

    static void captureDesktop(QWidget *window, const QString &path)
    {
        const auto dpr = window->devicePixelRatioF();
        QPixmap canvas((window->size() + QSize(42, 42)) * dpr);
        canvas.setDevicePixelRatio(dpr);
        canvas.fill(window->property("theme") == "abyssus" ? QColor("#282F35") : QColor("#F1F0EB"));
        QPainter p(&canvas);
        p.drawPixmap(21, 21, window->grab());
        p.end();
        canvas.save(path);
    }
    static void verifySettingsGeometry(QDialog *dialog)
    {
        QVERIFY(dialog->width() >= qMin(1040, dialog->screen()->availableSize().width() - 16));
        QVERIFY(dialog->width() <= dialog->screen()->availableSize().width());
        QVERIFY(dialog->height() <= dialog->screen()->availableSize().height());
        auto *footer = dialog->findChild<QWidget *>("settingsFooter");
        QVERIFY(footer);
        QVERIFY(footer->isVisible());
        const QRect bounds(footer->mapTo(dialog, QPoint()), footer->size());
        QVERIFY(dialog->rect().contains(bounds));
    }
    QTemporaryDir settingsDirectory_;
};
QTEST_MAIN(UiTest)
#include "ui_test.moc"
