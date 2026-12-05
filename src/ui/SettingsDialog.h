#pragma once

#include "core/Config.h"
#include <QDialog>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QSpinBox;

namespace openchat {

class SettingsDialog final : public QDialog {
  Q_OBJECT
public:
  SettingsDialog(const Config &initialCfg, const QString &configPath, QWidget *parent = nullptr);

  Config currentConfig() const;

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;

private slots:
  void validateInputs();
  void onSaveAndJoin();
  void applyTheme(bool dark);

private:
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
  QSpinBox *fadeSpin_ = nullptr;
  QSpinBox *fontSpin_ = nullptr;
  QSpinBox *maxMsgSpin_ = nullptr;
  QFrame *toggleCard_ = nullptr;
  QCheckBox *unfocusCheck_ = nullptr;

  QLabel *errorLabel_ = nullptr;
  QLabel *pathLabel_ = nullptr;
  QPushButton *joinButton_ = nullptr;
};

} // namespace openchat
