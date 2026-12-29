#pragma once

#include "core/settings.h"
#include <QDialog>
#include <optional>

class QBoxLayout;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSlider;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace aha
{
class RealtimeClient;
class VadEditor;
class AdapterPanel;
struct SettingsControls {
    QComboBox *address, *models;
    QLineEdit *language, *apiKey, *correctionUrl, *cacheDirectory;
    QCheckBox *allowUntrusted, *enableAha, *enableCorrection, *enableCache;
    QSlider *sliceSeconds;
    QLabel *modelsError;
    QToolButton *browse;
};

class SettingsWindow final : public QDialog
{
    Q_OBJECT
  public:
    explicit SettingsWindow(const AppSettings &settings, QWidget *parent = nullptr);
    const SettingsControls &controls() const
    {
        return controls_;
    }
    void applyTheme(const QString &name);
    void fitToContents();
    void verify(const EngineConfig &config);
    void resetVerification();
    bool confirmClose();
    void done(int result) override;
    void markUnloaded(const QString &id);
    void setEffectiveEngine(const EngineConfig &engine);
    void showSaveStatus(QSettings::Status status);
    void setSessionConfiguration(const QJsonObject &requested, const QJsonObject &effective);
  signals:
    void realtimeChanged(const QJsonObject &options, const QJsonObject &draft, const QString &languageMode);
    void themeSelected(const QString &name);
    void alwaysOnTopChanged(bool enabled);
    void retrySave();
    void refreshModels();
    void verifyRequested();
    void windowHidden(QSize size, int page);

  protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

  private:
    void buildShell();
    void updateFrame();
    void toggleMaximized();
    QWidget *shell_, *titleBar_;
    std::optional<QPoint> dragStart_;
    QToolButton *maximize_;
    QList<QWidget *> grips_;
    void buildEngine(const AppSettings &settings);
    void buildRecognition(const EngineConfig &engine);
    void buildPreferences(const AppSettings &settings);
    void rebuildRealtimeOptions();
    void optionEdited(const QString &path);
    void undoAudio();
    bool applyAudio();
    void refreshAudio();
    bool audioDirty() const;
    QJsonObject appliedAudio_;
    VadEditor *vadEditor_ = nullptr;
    QPushButton *done_, *apply_, *undo_;
    QWidget *banner_;
    bool restoring_ = false;
    void updateSoftPrompt();
    void watchScreen(QScreen *screen);
    void updateLayout();
    void showConfiguration();
    void setVerificationMessage(const QString &message);
    void finishVerification(const QString &error);
    RealtimeClient *probe_ = nullptr;
    QPushButton *verify_;
    QLabel *verification_;
    QJsonObject checkRequest_, checkResponse_;
    QString checkError_;
    QJsonObject realtimeDraft_, requested_, effective_;
    SettingsControls controls_{};
    QStackedWidget *pages_;
    QWidget *sidebar_, *header_, *footer_, *softField_;
    QComboBox *pagePicker_;
    QLineEdit *softName_;
    AdapterPanel *adapters_;
    QPushButton *reloadAdapters_, *addAdapter_;
    QCheckBox *softToggle_;
    QLabel *title_, *softHelp_, *saveHint_, *noiseWarning_;
    QPushButton *retry_, *inspect_;
    QBoxLayout *choices_;
    QString runtimeAddress_;
    QSettings::Status saveStatus_ = QSettings::NoError;
    QMetaObject::Connection geometryConnection_, dpiConnection_;
    bool screenConnected_ = false;
};
} // namespace aha
