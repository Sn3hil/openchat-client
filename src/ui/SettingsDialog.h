#pragma once

#include "core/Config.h"
#include <QDialog>
#include <QPoint>
#include <memory>

class QCheckBox;
class QComboBox;
class QFrame;
class QHideEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;
class QSlider;
class QSpinBox;

namespace openchat {

class OverlayWindow;
class SessionModel;

class SettingsDialog final : public QDialog {
  Q_OBJECT
public:
  SettingsDialog(const Config &initialCfg, const QString &configPath, QWidget *parent = nullptr);
  ~SettingsDialog() override;

  Config currentConfig() const;
  OverlayWindow *previewOverlay() const { return previewOverlay_.get(); }
  SessionModel *previewModel() const { return previewModel_.get(); }
  bool isPreviewEnabled() const { return previewEnabled_; }

public slots:
  void done(int r) override;

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void showEvent(QShowEvent *event) override;
  void hideEvent(QHideEvent *event) override;

private slots:
  void validateInputs();
  void onSaveAndJoin();
  void applyTheme(bool dark);
  void updatePreview();
  void onPreviewToggled(bool enabled);
  void onPickBgColor();

private:
  void populatePreviewModel(const Config &cfg);
  void syncPreviewVisibility();
  void updateColorSwatch();

  QString configPath_;
  bool darkMode_ = true;

  QFrame *windowContainer_ = nullptr;
  QWidget *headerBar_ = nullptr;
  QLabel *badgeIconLabel_ = nullptr;
  QPushButton *darkBtn_ = nullptr;
  QPushButton *lightBtn_ = nullptr;

  QLineEdit *serverUrlEdit_ = nullptr;
  QLineEdit *roomEdit_ = nullptr;
  QLineEdit *nameEdit_ = nullptr;
  QFrame *passwordBox_ = nullptr;
  QLineEdit *passwordEdit_ = nullptr;
  QPushButton *showPasswordBtn_ = nullptr;

  QComboBox *cornerCombo_ = nullptr;
  QFrame *hotkeyBox_ = nullptr;
  QLineEdit *hotkeyEdit_ = nullptr;
  QSpinBox *marginXSpin_ = nullptr;
  QSpinBox *marginYSpin_ = nullptr;
  QSpinBox *widthSpin_ = nullptr;
  QSpinBox *heightSpin_ = nullptr;
  QSlider *opacitySlider_ = nullptr;
  QLabel *opacityValueLabel_ = nullptr;
  QFrame *bgColorBox_ = nullptr;
  QPushButton *bgColorSwatchBtn_ = nullptr;
  QLineEdit *bgColorEdit_ = nullptr;
  QPushButton *bgColorPickBtn_ = nullptr;
  QSpinBox *fadeSpin_ = nullptr;
  QSpinBox *fontSpin_ = nullptr;
  QSpinBox *maxMsgSpin_ = nullptr;
  QFrame *toggleCard_ = nullptr;
  QCheckBox *unfocusCheck_ = nullptr;

  QLabel *errorLabel_ = nullptr;
  QLabel *pathLabel_ = nullptr;
  QPushButton *previewBtn_ = nullptr;
  QPushButton *joinButton_ = nullptr;

  std::unique_ptr<SessionModel> previewModel_;
  std::unique_ptr<OverlayWindow> previewOverlay_;
  bool previewEnabled_ = true;
  bool draggingWindow_ = false;
  QPoint dragOffset_;
  qint64 previewBaseTsMs_ = 0;
  QString lastPreviewRoom_;
  QString lastPreviewName_;
};

} // namespace openchat
