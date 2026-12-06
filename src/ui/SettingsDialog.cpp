#include "SettingsDialog.h"

#include "OverlayWindow.h"
#include "core/SessionModel.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QSlider>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>

namespace openchat {

namespace {

class PillSwitch final : public QCheckBox {
public:
  explicit PillSwitch(QWidget *parent = nullptr) : QCheckBox(parent) {
    setFixedSize(44, 24);
    setCursor(Qt::PointingHandCursor);
  }

  void setThemeColors(const QColor &trackOff,
                      const QColor &borderOff,
                      const QColor &trackOn,
                      const QColor &thumbOff,
                      const QColor &thumbOn) {
    trackOff_ = trackOff;
    borderOff_ = borderOff;
    trackOn_ = trackOn;
    thumbOff_ = thumbOff;
    thumbOn_ = thumbOn;
    update();
  }

protected:
  QSize sizeHint() const override { return QSize(44, 24); }
  bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }

  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const bool on = isChecked();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = r.height() / 2.0;

    p.setPen(on ? QPen(trackOn_, 1.0) : QPen(borderOff_, 1.0));
    p.setBrush(on ? trackOn_ : trackOff_);
    p.drawRoundedRect(r, radius, radius);

    const qreal thumbDiam = 18.0;
    const qreal thumbY = (height() - thumbDiam) / 2.0;
    const qreal thumbX = on ? (width() - thumbDiam - 3.0) : 3.0;
    p.setPen(Qt::NoPen);
    p.setBrush(on ? thumbOn_ : thumbOff_);
    p.drawEllipse(QRectF(thumbX, thumbY, thumbDiam, thumbDiam));
  }

private:
  QColor trackOff_{0x18, 0x18, 0x1B};
  QColor borderOff_{0x27, 0x27, 0x2A};
  QColor trackOn_{0xFA, 0xFA, 0xFA};
  QColor thumbOff_{0xA1, 0xA1, 0xAA};
  QColor thumbOn_{0x00, 0x00, 0x00};
};

QFont uiMonoFont(int pointSize = 10) {
  QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  f.setPointSize(pointSize);
  return f;
}

QWidget *makeField(const QString &labelText, QWidget *editor, QWidget *parent, QWidget *topRightWidget = nullptr) {
  auto *box = new QWidget(parent);
  auto *lay = new QVBoxLayout(box);
  lay->setContentsMargins(0, 0, 0, 0);
  lay->setSpacing(6);

  auto *topRow = new QHBoxLayout();
  topRow->setContentsMargins(0, 0, 0, 0);
  topRow->setSpacing(6);
  auto *lbl = new QLabel(labelText, box);
  lbl->setObjectName(QStringLiteral("fieldLabel"));
  lbl->setTextFormat(Qt::PlainText);
  topRow->addWidget(lbl);
  topRow->addStretch(1);
  if (topRightWidget) {
    topRow->addWidget(topRightWidget);
  }

  lay->addLayout(topRow);
  lay->addWidget(editor);
  return box;
}

QWidget *makeHotkeyLabelField(const QString &mainLabel, const QString &hintLabel, QWidget *editor, QWidget *parent) {
  auto *box = new QWidget(parent);
  auto *lay = new QVBoxLayout(box);
  lay->setContentsMargins(0, 0, 0, 0);
  lay->setSpacing(6);

  auto *topRow = new QHBoxLayout();
  topRow->setContentsMargins(0, 0, 0, 0);
  topRow->setSpacing(5);
  auto *lbl = new QLabel(mainLabel, box);
  lbl->setObjectName(QStringLiteral("fieldLabel"));
  lbl->setTextFormat(Qt::PlainText);
  auto *hint = new QLabel(hintLabel, box);
  hint->setObjectName(QStringLiteral("fieldHint"));
  hint->setTextFormat(Qt::PlainText);
  topRow->addWidget(lbl);
  topRow->addWidget(hint);
  topRow->addStretch(1);

  lay->addLayout(topRow);
  lay->addWidget(editor);
  return box;
}

QFrame *makeSectionCard(const QString &sectionTitle,
                        const QString &dotColorHex,
                        QWidget *parent,
                        QVBoxLayout **outBodyLayout) {
  auto *card = new QFrame(parent);
  card->setProperty("class", QStringLiteral("SectionCard"));
  auto *lay = new QVBoxLayout(card);
  lay->setContentsMargins(24, 20, 24, 22);
  lay->setSpacing(16);

  auto *headerRow = new QHBoxLayout();
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(8);

  auto *dot = new QLabel(card);
  dot->setFixedSize(8, 8);
  dot->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 4px; border: none;").arg(dotColorHex));

  auto *title = new QLabel(sectionTitle, card);
  title->setObjectName(QStringLiteral("sectionTitle"));
  title->setTextFormat(Qt::PlainText);

  headerRow->addWidget(dot);
  headerRow->addWidget(title);
  headerRow->addStretch(1);
  lay->addLayout(headerRow);

  *outBodyLayout = lay;
  return card;
}

} // namespace

SettingsDialog::SettingsDialog(const Config &initialCfg, const QString &configPath, QWidget *parent)
    : QDialog(parent),
      configPath_(configPath),
      darkMode_(initialCfg.theme.trimmed().toLower() != QLatin1String("light")) {
  setWindowTitle(QStringLiteral("OpenChat Settings"));
  setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
  setAttribute(Qt::WA_TranslucentBackground, true);

  const QScreen *scr = QGuiApplication::primaryScreen();
  const QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);
  constexpr int kShadowPad = 18;
  const int innerW = std::clamp(avail.width() - 64, 580, 740);
  const int innerH = std::min(760, static_cast<int>(avail.height() * 0.88));
  setFixedSize(innerW + 2 * kShadowPad, innerH + 2 * kShadowPad);

  auto *outerLayout = new QVBoxLayout(this);
  outerLayout->setContentsMargins(kShadowPad, kShadowPad, kShadowPad, kShadowPad);
  outerLayout->setSpacing(0);

  windowContainer_ = new QFrame(this);
  windowContainer_->setObjectName(QStringLiteral("WindowContainer"));
  auto *shadow = new QGraphicsDropShadowEffect(windowContainer_);
  shadow->setBlurRadius(36.0);
  shadow->setOffset(0.0, 10.0);
  shadow->setColor(QColor(0, 0, 0, 85));
  windowContainer_->setGraphicsEffect(shadow);
  outerLayout->addWidget(windowContainer_);

  auto *containerLayout = new QVBoxLayout(windowContainer_);
  containerLayout->setContentsMargins(0, 0, 0, 0);
  containerLayout->setSpacing(0);

  // Sticky Header Bar (draggable on Wayland/macOS/X11)
  headerBar_ = new QWidget(windowContainer_);
  headerBar_->setObjectName(QStringLiteral("HeaderBar"));
  headerBar_->installEventFilter(this);
  auto *headerLay = new QHBoxLayout(headerBar_);
  headerLay->setContentsMargins(28, 22, 28, 18);
  headerLay->setSpacing(14);

  auto *badgeFrame = new QFrame(headerBar_);
  badgeFrame->setObjectName(QStringLiteral("AppBadge"));
  badgeFrame->setFixedSize(42, 42);
  auto *badgeLay = new QVBoxLayout(badgeFrame);
  badgeLay->setContentsMargins(0, 0, 0, 0);
  badgeLay->setAlignment(Qt::AlignCenter);
  badgeIconLabel_ = new QLabel(badgeFrame);
  badgeIconLabel_->setFixedSize(20, 20);
  badgeIconLabel_->setScaledContents(true);
  badgeLay->addWidget(badgeIconLabel_);

  auto *titleCol = new QVBoxLayout();
  titleCol->setContentsMargins(0, 0, 0, 0);
  titleCol->setSpacing(2);
  auto *titleLabel = new QLabel(QStringLiteral("OpenChat"), headerBar_);
  titleLabel->setObjectName(QStringLiteral("dialogTitle"));
  titleLabel->setTextFormat(Qt::PlainText);
  auto *subLabel = new QLabel(QStringLiteral("Room connection & overlay preferences"), headerBar_);
  subLabel->setObjectName(QStringLiteral("dialogSubtitle"));
  subLabel->setTextFormat(Qt::PlainText);
  titleCol->addWidget(titleLabel);
  titleCol->addWidget(subLabel);

  auto *themePill = new QFrame(headerBar_);
  themePill->setObjectName(QStringLiteral("ThemeToggle"));
  auto *themeLay = new QHBoxLayout(themePill);
  themeLay->setContentsMargins(4, 4, 4, 4);
  themeLay->setSpacing(4);

  darkBtn_ = new QPushButton(QStringLiteral("Dark"), themePill);
  darkBtn_->setObjectName(QStringLiteral("themeSegBtn"));
  darkBtn_->setIcon(QIcon(QStringLiteral(":/assets/icon-moon.svg")));
  darkBtn_->setIconSize(QSize(14, 14));
  darkBtn_->setCheckable(true);
  darkBtn_->setAutoDefault(false);
  darkBtn_->setCursor(Qt::PointingHandCursor);

  lightBtn_ = new QPushButton(QStringLiteral("Light"), themePill);
  lightBtn_->setObjectName(QStringLiteral("themeSegBtn"));
  lightBtn_->setIcon(QIcon(QStringLiteral(":/assets/icon-sun.svg")));
  lightBtn_->setIconSize(QSize(14, 14));
  lightBtn_->setCheckable(true);
  lightBtn_->setAutoDefault(false);
  lightBtn_->setCursor(Qt::PointingHandCursor);

  auto *themeGroup = new QButtonGroup(this);
  themeGroup->setExclusive(true);
  themeGroup->addButton(darkBtn_);
  themeGroup->addButton(lightBtn_);
  darkBtn_->setChecked(darkMode_);
  lightBtn_->setChecked(!darkMode_);

  themeLay->addWidget(darkBtn_);
  themeLay->addWidget(lightBtn_);

  headerLay->addWidget(badgeFrame);
  headerLay->addLayout(titleCol, 1);
  headerLay->addWidget(themePill, 0, Qt::AlignVCenter);
  containerLayout->addWidget(headerBar_);

  auto *topDivider = new QFrame(windowContainer_);
  topDivider->setObjectName(QStringLiteral("Divider"));
  topDivider->setFixedHeight(1);
  containerLayout->addWidget(topDivider);

  // Scrollable Body
  auto *scrollArea = new QScrollArea(windowContainer_);
  scrollArea->setObjectName(QStringLiteral("BodyScroll"));
  scrollArea->setWidgetResizable(true);
  scrollArea->setFrameShape(QFrame::NoFrame);
  scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

  auto *bodyWidget = new QWidget(scrollArea);
  bodyWidget->setObjectName(QStringLiteral("BodyWidget"));
  auto *bodyLayout = new QVBoxLayout(bodyWidget);
  bodyLayout->setContentsMargins(28, 22, 28, 22);
  bodyLayout->setSpacing(18);

  // Section 1: Connection Card
  QVBoxLayout *connCardLay = nullptr;
  auto *connCard = makeSectionCard(QStringLiteral("CONNECTION"), QStringLiteral("#10B981"), bodyWidget, &connCardLay);
  auto *connGrid = new QGridLayout();
  connGrid->setHorizontalSpacing(16);
  connGrid->setVerticalSpacing(14);
  connGrid->setColumnStretch(0, 1);
  connGrid->setColumnStretch(1, 1);

  serverUrlEdit_ = new QLineEdit(initialCfg.serverUrl, connCard);
  serverUrlEdit_->setFont(uiMonoFont(10));
  serverUrlEdit_->setPlaceholderText(QStringLiteral("ws://127.0.0.1:3000/ws"));
  serverUrlEdit_->setFixedHeight(42);

  roomEdit_ = new QLineEdit(initialCfg.room, connCard);
  roomEdit_->setObjectName(QStringLiteral("roomEdit"));
  roomEdit_->setFixedHeight(42);

  nameEdit_ = new QLineEdit(initialCfg.name, connCard);
  nameEdit_->setObjectName(QStringLiteral("nameEdit"));
  nameEdit_->setFixedHeight(42);

  passwordBox_ = new QFrame(connCard);
  passwordBox_->setObjectName(QStringLiteral("CompositeField"));
  passwordBox_->setProperty("focused", false);
  passwordBox_->setFixedHeight(42);
  auto *pwLay = new QHBoxLayout(passwordBox_);
  pwLay->setContentsMargins(12, 0, 6, 0);
  pwLay->setSpacing(8);

  passwordEdit_ = new QLineEdit(initialCfg.password, passwordBox_);
  passwordEdit_->setObjectName(QStringLiteral("InnerLineEdit"));
  passwordEdit_->setEchoMode(QLineEdit::Password);
  passwordEdit_->setPlaceholderText(QStringLiteral("Enter room password"));
  passwordEdit_->installEventFilter(this);

  showPasswordBtn_ = new QPushButton(QStringLiteral("Show"), passwordBox_);
  showPasswordBtn_->setObjectName(QStringLiteral("InlineShowBtn"));
  showPasswordBtn_->setIcon(QIcon(QStringLiteral(":/assets/icon-eye.svg")));
  showPasswordBtn_->setIconSize(QSize(14, 14));
  showPasswordBtn_->setCheckable(true);
  showPasswordBtn_->setAutoDefault(false);
  showPasswordBtn_->setCursor(Qt::PointingHandCursor);
  showPasswordBtn_->setFixedHeight(30);

  pwLay->addWidget(passwordEdit_, 1);
  pwLay->addWidget(showPasswordBtn_);

  connGrid->addWidget(makeField(QStringLiteral("Server URL"), serverUrlEdit_, connCard), 0, 0, 1, 2);
  connGrid->addWidget(makeField(QStringLiteral("Room"), roomEdit_, connCard), 1, 0);
  connGrid->addWidget(makeField(QStringLiteral("Nickname"), nameEdit_, connCard), 1, 1);
  connGrid->addWidget(makeField(QStringLiteral("Room Password"), passwordBox_, connCard), 2, 0, 1, 2);
  connCardLay->addLayout(connGrid);
  bodyLayout->addWidget(connCard);

  // Section 2: Overlay & Behavior Card
  QVBoxLayout *uiCardLay = nullptr;
  auto *uiCard = makeSectionCard(QStringLiteral("OVERLAY & BEHAVIOR"), QStringLiteral("#6366F1"), bodyWidget, &uiCardLay);
  auto *uiGrid = new QGridLayout();
  uiGrid->setHorizontalSpacing(16);
  uiGrid->setVerticalSpacing(14);
  uiGrid->setColumnStretch(0, 1);
  uiGrid->setColumnStretch(1, 1);

  cornerCombo_ = new QComboBox(uiCard);
  cornerCombo_->setObjectName(QStringLiteral("cornerCombo"));
  cornerCombo_->addItem(QStringLiteral("Top Left"), QStringLiteral("top-left"));
  cornerCombo_->addItem(QStringLiteral("Top Right"), QStringLiteral("top-right"));
  cornerCombo_->addItem(QStringLiteral("Bottom Left"), QStringLiteral("bottom-left"));
  cornerCombo_->addItem(QStringLiteral("Bottom Right"), QStringLiteral("bottom-right"));
  const int cornerIdx = cornerCombo_->findData(
      cornerToString(parseOverlayCorner(initialCfg.corner).value_or(OverlayCorner::TopLeft)));
  cornerCombo_->setCurrentIndex(cornerIdx >= 0 ? cornerIdx : 0);
  cornerCombo_->setFixedHeight(42);

  hotkeyBox_ = new QFrame(uiCard);
  hotkeyBox_->setObjectName(QStringLiteral("CompositeField"));
  hotkeyBox_->setProperty("focused", false);
  hotkeyBox_->setFixedHeight(42);
  auto *hkLay = new QHBoxLayout(hotkeyBox_);
  hkLay->setContentsMargins(12, 0, 8, 0);
  hkLay->setSpacing(8);

  hotkeyEdit_ = new QLineEdit(initialCfg.hotkey, hotkeyBox_);
  hotkeyEdit_->setObjectName(QStringLiteral("InnerLineEdit"));
  hotkeyEdit_->setFont(uiMonoFont(10));
  hotkeyEdit_->setPlaceholderText(QStringLiteral("Ctrl+Shift+Return"));
  hotkeyEdit_->installEventFilter(this);

  auto *keyBadge = new QLabel(QStringLiteral("KEY"), hotkeyBox_);
  keyBadge->setObjectName(QStringLiteral("KeyBadge"));
  keyBadge->setFont(uiMonoFont(8));
  keyBadge->setAlignment(Qt::AlignCenter);
  keyBadge->setFixedHeight(22);

  hkLay->addWidget(hotkeyEdit_, 1);
  hkLay->addWidget(keyBadge);

  marginXSpin_ = new QSpinBox(uiCard);
  marginXSpin_->setObjectName(QStringLiteral("marginXSpin"));
  marginXSpin_->setFont(uiMonoFont(10));
  marginXSpin_->setRange(0, 500);
  marginXSpin_->setSuffix(QStringLiteral(" px"));
  marginXSpin_->setValue(initialCfg.marginX);
  marginXSpin_->setFixedHeight(42);

  marginYSpin_ = new QSpinBox(uiCard);
  marginYSpin_->setObjectName(QStringLiteral("marginYSpin"));
  marginYSpin_->setFont(uiMonoFont(10));
  marginYSpin_->setRange(0, 500);
  marginYSpin_->setSuffix(QStringLiteral(" px"));
  marginYSpin_->setValue(initialCfg.marginY);
  marginYSpin_->setFixedHeight(42);

  widthSpin_ = new QSpinBox(uiCard);
  widthSpin_->setObjectName(QStringLiteral("widthSpin"));
  widthSpin_->setFont(uiMonoFont(10));
  widthSpin_->setRange(20, 100);
  widthSpin_->setSuffix(QStringLiteral(" %"));
  widthSpin_->setValue(initialCfg.widthPercent);
  widthSpin_->setFixedHeight(42);

  heightSpin_ = new QSpinBox(uiCard);
  heightSpin_->setObjectName(QStringLiteral("heightSpin"));
  heightSpin_->setFont(uiMonoFont(10));
  heightSpin_->setRange(10, 80);
  heightSpin_->setSuffix(QStringLiteral(" %"));
  heightSpin_->setValue(initialCfg.heightPercent);
  heightSpin_->setFixedHeight(42);

  const int initOpacityPct = qRound(std::clamp(initialCfg.bgOpacity, 0.0, 1.0) * 100.0);
  opacityValueLabel_ = new QLabel(QString::number(initOpacityPct / 100.0, 'f', 2), uiCard);
  opacityValueLabel_->setObjectName(QStringLiteral("ValuePill"));
  opacityValueLabel_->setFont(uiMonoFont(9));

  auto *sliderBox = new QFrame(uiCard);
  sliderBox->setObjectName(QStringLiteral("SliderBox"));
  sliderBox->setFixedHeight(42);
  auto *sliderLay = new QHBoxLayout(sliderBox);
  sliderLay->setContentsMargins(14, 0, 14, 0);
  opacitySlider_ = new QSlider(Qt::Horizontal, sliderBox);
  opacitySlider_->setObjectName(QStringLiteral("opacitySlider"));
  opacitySlider_->setRange(0, 100);
  opacitySlider_->setValue(initOpacityPct);
  opacitySlider_->setCursor(Qt::PointingHandCursor);
  sliderLay->addWidget(opacitySlider_);

  bgColorBox_ = new QFrame(uiCard);
  bgColorBox_->setObjectName(QStringLiteral("CompositeField"));
  bgColorBox_->setProperty("focused", false);
  bgColorBox_->setFixedHeight(42);
  auto *bgColorLay = new QHBoxLayout(bgColorBox_);
  bgColorLay->setContentsMargins(10, 0, 6, 0);
  bgColorLay->setSpacing(8);

  bgColorSwatchBtn_ = new QPushButton(bgColorBox_);
  bgColorSwatchBtn_->setFixedSize(22, 22);
  bgColorSwatchBtn_->setAutoDefault(false);
  bgColorSwatchBtn_->setCursor(Qt::PointingHandCursor);
  bgColorSwatchBtn_->setToolTip(QStringLiteral("Choose overlay background color"));

  bgColorEdit_ = new QLineEdit(initialCfg.bgColor, bgColorBox_);
  bgColorEdit_->setObjectName(QStringLiteral("bgColorEdit"));
  bgColorEdit_->setFont(uiMonoFont(10));
  bgColorEdit_->setMaxLength(7);
  bgColorEdit_->setPlaceholderText(QStringLiteral("#0c0f16"));
  bgColorEdit_->installEventFilter(this);

  bgColorPickBtn_ = new QPushButton(QStringLiteral("Pick"), bgColorBox_);
  bgColorPickBtn_->setObjectName(QStringLiteral("InlineShowBtn"));
  bgColorPickBtn_->setAutoDefault(false);
  bgColorPickBtn_->setCursor(Qt::PointingHandCursor);
  bgColorPickBtn_->setFixedHeight(30);

  bgColorLay->addWidget(bgColorSwatchBtn_);
  bgColorLay->addWidget(bgColorEdit_, 1);
  bgColorLay->addWidget(bgColorPickBtn_);

  fadeSpin_ = new QSpinBox(uiCard);
  fadeSpin_->setFont(uiMonoFont(10));
  fadeSpin_->setRange(1000, 60000);
  fadeSpin_->setSingleStep(500);
  fadeSpin_->setSuffix(QStringLiteral(" ms"));
  fadeSpin_->setValue(initialCfg.fadeTimeoutMs);
  fadeSpin_->setFixedHeight(42);

  fontSpin_ = new QSpinBox(uiCard);
  fontSpin_->setObjectName(QStringLiteral("fontSpin"));
  fontSpin_->setFont(uiMonoFont(10));
  fontSpin_->setRange(8, 32);
  fontSpin_->setSuffix(QStringLiteral(" pt"));
  fontSpin_->setValue(initialCfg.fontSizePt);
  fontSpin_->setFixedHeight(42);

  maxMsgSpin_ = new QSpinBox(uiCard);
  maxMsgSpin_->setFont(uiMonoFont(10));
  maxMsgSpin_->setRange(50, 2000);
  maxMsgSpin_->setSingleStep(50);
  maxMsgSpin_->setSuffix(QStringLiteral(" msgs"));
  maxMsgSpin_->setValue(initialCfg.maxLocalMessages);
  maxMsgSpin_->setFixedHeight(42);

  toggleCard_ = new QFrame(uiCard);
  toggleCard_->setObjectName(QStringLiteral("ToggleCard"));
  toggleCard_->setCursor(Qt::PointingHandCursor);
  toggleCard_->installEventFilter(this);
  auto *toggleLay = new QHBoxLayout(toggleCard_);
  toggleLay->setContentsMargins(16, 12, 16, 12);
  toggleLay->setSpacing(14);

  auto *toggleTextCol = new QVBoxLayout();
  toggleTextCol->setContentsMargins(0, 0, 0, 0);
  toggleTextCol->setSpacing(2);
  auto *toggleTitle = new QLabel(QStringLiteral("Unfocus overlay after sending a message"), toggleCard_);
  toggleTitle->setObjectName(QStringLiteral("toggleTitle"));
  toggleTitle->setTextFormat(Qt::PlainText);
  auto *toggleCaption = new QLabel(
      QStringLiteral("Automatically return keyboard focus to your active window once sent"),
      toggleCard_);
  toggleCaption->setObjectName(QStringLiteral("toggleCaption"));
  toggleCaption->setTextFormat(Qt::PlainText);
  toggleCaption->setWordWrap(true);
  toggleTextCol->addWidget(toggleTitle);
  toggleTextCol->addWidget(toggleCaption);

  auto *pillSwitch = new PillSwitch(toggleCard_);
  pillSwitch->setChecked(initialCfg.unfocusOnSend);
  unfocusCheck_ = pillSwitch;

  toggleLay->addLayout(toggleTextCol, 1);
  toggleLay->addWidget(unfocusCheck_, 0, Qt::AlignVCenter);

  uiGrid->addWidget(makeField(QStringLiteral("Corner"), cornerCombo_, uiCard), 0, 0);
  uiGrid->addWidget(makeHotkeyLabelField(QStringLiteral("Hotkey"), QStringLiteral("(macOS / hint)"), hotkeyBox_, uiCard), 0, 1);
  uiGrid->addWidget(makeField(QStringLiteral("Horizontal Margin"), marginXSpin_, uiCard), 1, 0);
  uiGrid->addWidget(makeField(QStringLiteral("Vertical Margin"), marginYSpin_, uiCard), 1, 1);
  uiGrid->addWidget(makeField(QStringLiteral("Width"), widthSpin_, uiCard), 2, 0);
  uiGrid->addWidget(makeField(QStringLiteral("Height"), heightSpin_, uiCard), 2, 1);
  uiGrid->addWidget(makeField(QStringLiteral("Background Opacity"), sliderBox, uiCard, opacityValueLabel_), 3, 0);
  uiGrid->addWidget(makeField(QStringLiteral("Background Color"), bgColorBox_, uiCard), 3, 1);
  uiGrid->addWidget(makeField(QStringLiteral("Auto-fade Delay"), fadeSpin_, uiCard), 4, 0);
  uiGrid->addWidget(makeField(QStringLiteral("Font Size"), fontSpin_, uiCard), 4, 1);
  uiGrid->addWidget(makeField(QStringLiteral("Local History Cap"), maxMsgSpin_, uiCard), 5, 0, 1, 2);
  uiGrid->addWidget(toggleCard_, 6, 0, 1, 2);

  uiCardLay->addLayout(uiGrid);
  bodyLayout->addWidget(uiCard);

  errorLabel_ = new QLabel(bodyWidget);
  errorLabel_->setObjectName(QStringLiteral("errorBanner"));
  errorLabel_->setTextFormat(Qt::PlainText);
  errorLabel_->setWordWrap(true);
  errorLabel_->setVisible(false);
  bodyLayout->addWidget(errorLabel_);

  bodyLayout->addStretch(1);
  scrollArea->setWidget(bodyWidget);
  containerLayout->addWidget(scrollArea, 1);

  auto *bottomDivider = new QFrame(windowContainer_);
  bottomDivider->setObjectName(QStringLiteral("Divider"));
  bottomDivider->setFixedHeight(1);
  containerLayout->addWidget(bottomDivider);

  // Sticky Footer Bar
  auto *footerBar = new QWidget(windowContainer_);
  footerBar->setObjectName(QStringLiteral("FooterBar"));
  auto *footerLay = new QHBoxLayout(footerBar);
  footerLay->setContentsMargins(28, 14, 28, 14);
  footerLay->setSpacing(10);

  auto *docIcon = new QLabel(footerBar);
  docIcon->setPixmap(QIcon(QStringLiteral(":/assets/icon-doc.svg")).pixmap(14, 14));
  docIcon->setFixedSize(14, 14);

  pathLabel_ = new QLabel(footerBar);
  pathLabel_->setObjectName(QStringLiteral("pathLabel"));
  pathLabel_->setFont(uiMonoFont(9));
  pathLabel_->setTextFormat(Qt::PlainText);
  pathLabel_->setMinimumWidth(0);
  pathLabel_->setToolTip(configPath_);
  const QString elidedPath = QFontMetrics(pathLabel_->font()).elidedText(configPath_, Qt::ElideMiddle, 220);
  pathLabel_->setText(elidedPath);

  previewBtn_ = new QPushButton(QStringLiteral("Preview"), footerBar);
  previewBtn_->setObjectName(QStringLiteral("PreviewToggleBtn"));
  previewBtn_->setIcon(QIcon(QStringLiteral(":/assets/icon-eye.svg")));
  previewBtn_->setIconSize(QSize(14, 14));
  previewBtn_->setCheckable(true);
  previewBtn_->setChecked(true);
  previewBtn_->setAutoDefault(false);
  previewBtn_->setCursor(Qt::PointingHandCursor);
  previewBtn_->setFixedHeight(40);
  const QKeySequence previewShortcut(Qt::CTRL | Qt::Key_P);
  previewBtn_->setShortcut(previewShortcut);
  previewBtn_->setToolTip(
      QStringLiteral("Toggle live on-screen overlay preview (%1)")
          .arg(previewShortcut.toString(QKeySequence::NativeText)));

  auto *cancelBtn = new QPushButton(QStringLiteral("Cancel"), footerBar);
  cancelBtn->setObjectName(QStringLiteral("CancelButton"));
  cancelBtn->setAutoDefault(false);
  cancelBtn->setCursor(Qt::PointingHandCursor);
  cancelBtn->setFixedHeight(40);

  joinButton_ = new QPushButton(QStringLiteral("Save && Join  \u2192"), footerBar);
  joinButton_->setObjectName(QStringLiteral("SaveJoinButton"));
  joinButton_->setDefault(true);
  joinButton_->setCursor(Qt::PointingHandCursor);
  joinButton_->setFixedHeight(40);

  footerLay->addWidget(docIcon);
  footerLay->addWidget(pathLabel_, 1);
  footerLay->addWidget(previewBtn_);
  footerLay->addWidget(cancelBtn);
  footerLay->addWidget(joinButton_);
  containerLayout->addWidget(footerBar);

  // Logical Tab order top-to-bottom, left-to-right
  setTabOrder(serverUrlEdit_, roomEdit_);
  setTabOrder(roomEdit_, nameEdit_);
  setTabOrder(nameEdit_, passwordEdit_);
  setTabOrder(passwordEdit_, showPasswordBtn_);
  setTabOrder(showPasswordBtn_, cornerCombo_);
  setTabOrder(cornerCombo_, hotkeyEdit_);
  setTabOrder(hotkeyEdit_, marginXSpin_);
  setTabOrder(marginXSpin_, marginYSpin_);
  setTabOrder(marginYSpin_, widthSpin_);
  setTabOrder(widthSpin_, heightSpin_);
  setTabOrder(heightSpin_, opacitySlider_);
  setTabOrder(opacitySlider_, bgColorEdit_);
  setTabOrder(bgColorEdit_, bgColorPickBtn_);
  setTabOrder(bgColorPickBtn_, fadeSpin_);
  setTabOrder(fadeSpin_, fontSpin_);
  setTabOrder(fontSpin_, maxMsgSpin_);
  setTabOrder(maxMsgSpin_, unfocusCheck_);
  setTabOrder(unfocusCheck_, previewBtn_);
  setTabOrder(previewBtn_, cancelBtn);
  setTabOrder(cancelBtn, joinButton_);

  previewBaseTsMs_ = QDateTime::currentMSecsSinceEpoch();
  previewModel_ = std::make_unique<SessionModel>(initialCfg.maxLocalMessages);
  populatePreviewModel(initialCfg);
  previewOverlay_ = std::make_unique<OverlayWindow>(previewModel_.get(), nullptr, initialCfg, nullptr, true);

  connect(darkBtn_, &QPushButton::clicked, this, [this]() { applyTheme(true); });
  connect(lightBtn_, &QPushButton::clicked, this, [this]() { applyTheme(false); });
  connect(showPasswordBtn_, &QPushButton::toggled, this, [this](bool checked) {
    passwordEdit_->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
    showPasswordBtn_->setText(checked ? QStringLiteral("Hide") : QStringLiteral("Show"));
  });
  connect(opacitySlider_, &QSlider::valueChanged, this, [this](int v) {
    opacityValueLabel_->setText(QString::number(v / 100.0, 'f', 2));
    updatePreview();
  });
  connect(serverUrlEdit_, &QLineEdit::textChanged, this, &SettingsDialog::validateInputs);
  connect(roomEdit_, &QLineEdit::textChanged, this, &SettingsDialog::validateInputs);
  connect(passwordEdit_, &QLineEdit::textChanged, this, &SettingsDialog::validateInputs);
  connect(bgColorEdit_, &QLineEdit::textChanged, this, [this]() {
    updateColorSwatch();
    validateInputs();
    updatePreview();
  });
  connect(bgColorSwatchBtn_, &QPushButton::clicked, this, &SettingsDialog::onPickBgColor);
  connect(bgColorPickBtn_, &QPushButton::clicked, this, &SettingsDialog::onPickBgColor);

  connect(roomEdit_, &QLineEdit::textChanged, this, &SettingsDialog::updatePreview);
  connect(nameEdit_, &QLineEdit::textChanged, this, &SettingsDialog::updatePreview);
  connect(hotkeyEdit_, &QLineEdit::textChanged, this, &SettingsDialog::updatePreview);
  connect(cornerCombo_, &QComboBox::currentIndexChanged, this, &SettingsDialog::updatePreview);
  connect(marginXSpin_, &QSpinBox::valueChanged, this, &SettingsDialog::updatePreview);
  connect(marginYSpin_, &QSpinBox::valueChanged, this, &SettingsDialog::updatePreview);
  connect(widthSpin_, &QSpinBox::valueChanged, this, &SettingsDialog::updatePreview);
  connect(heightSpin_, &QSpinBox::valueChanged, this, &SettingsDialog::updatePreview);
  connect(fadeSpin_, &QSpinBox::valueChanged, this, &SettingsDialog::updatePreview);
  connect(fontSpin_, &QSpinBox::valueChanged, this, &SettingsDialog::updatePreview);
  connect(maxMsgSpin_, &QSpinBox::valueChanged, this, &SettingsDialog::updatePreview);
  connect(unfocusCheck_, &QCheckBox::toggled, this, &SettingsDialog::updatePreview);
  connect(previewBtn_, &QPushButton::toggled, this, &SettingsDialog::onPreviewToggled);

  connect(joinButton_, &QPushButton::clicked, this, &SettingsDialog::onSaveAndJoin);
  connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

  updateColorSwatch();
  applyTheme(darkMode_);
  validateInputs();
}

SettingsDialog::~SettingsDialog() {
  if (previewOverlay_) {
    previewOverlay_->setPreviewVisible(false);
  }
}

void SettingsDialog::done(int r) {
  if (previewOverlay_) {
    previewOverlay_->setPreviewVisible(false);
  }
  QDialog::done(r);
}

void SettingsDialog::showEvent(QShowEvent *event) {
  QDialog::showEvent(event);
  syncPreviewVisibility();
}

void SettingsDialog::hideEvent(QHideEvent *event) {
  if (previewOverlay_) {
    previewOverlay_->setPreviewVisible(false);
  }
  QDialog::hideEvent(event);
}

bool SettingsDialog::eventFilter(QObject *watched, QEvent *event) {
  if (watched == headerBar_) {
    if (event->type() == QEvent::MouseButtonPress) {
      auto *me = static_cast<QMouseEvent *>(event);
      if (me->button() == Qt::LeftButton) {
        QWindow *wh = windowHandle();
        if (!wh || !wh->startSystemMove()) {
          draggingWindow_ = true;
          dragOffset_ = me->globalPosition().toPoint() - frameGeometry().topLeft();
        }
        return true;
      }
    } else if (event->type() == QEvent::MouseMove && draggingWindow_) {
      auto *me = static_cast<QMouseEvent *>(event);
      if (me->buttons() & Qt::LeftButton) {
        move(me->globalPosition().toPoint() - dragOffset_);
        return true;
      }
    } else if (event->type() == QEvent::MouseButtonRelease && draggingWindow_) {
      draggingWindow_ = false;
      return true;
    }
  } else if (watched == toggleCard_ && event->type() == QEvent::MouseButtonRelease) {
    auto *me = static_cast<QMouseEvent *>(event);
    if (me->button() == Qt::LeftButton && unfocusCheck_) {
      unfocusCheck_->toggle();
      return true;
    }
  } else if (watched == passwordEdit_ && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
    if (passwordBox_) {
      passwordBox_->setProperty("focused", event->type() == QEvent::FocusIn);
      passwordBox_->style()->unpolish(passwordBox_);
      passwordBox_->style()->polish(passwordBox_);
    }
  } else if (watched == hotkeyEdit_ && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
    if (hotkeyBox_) {
      hotkeyBox_->setProperty("focused", event->type() == QEvent::FocusIn);
      hotkeyBox_->style()->unpolish(hotkeyBox_);
      hotkeyBox_->style()->polish(hotkeyBox_);
    }
  } else if (watched == bgColorEdit_ && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
    if (bgColorBox_) {
      bgColorBox_->setProperty("focused", event->type() == QEvent::FocusIn);
      bgColorBox_->style()->unpolish(bgColorBox_);
      bgColorBox_->style()->polish(bgColorBox_);
    }
  }
  return QDialog::eventFilter(watched, event);
}

void SettingsDialog::keyPressEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Escape) {
    reject();
    event->accept();
    return;
  }
  if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && joinButton_->isEnabled()) {
    onSaveAndJoin();
    event->accept();
    return;
  }
  QDialog::keyPressEvent(event);
}

void SettingsDialog::applyTheme(bool dark) {
  darkMode_ = dark;

  // Pure AMOLED #000000 for dark mode; spec tokens for light mode.
  const QString winBg = dark ? QStringLiteral("#000000") : QStringLiteral("#FFFFFF");
  const QString footerBg = dark ? QStringLiteral("#000000") : QStringLiteral("#FAFAFA");
  const QString cardBg = dark ? QStringLiteral("#09090B") : QStringLiteral("#F8FAFC");
  const QString divider = dark ? QStringLiteral("#1C1C20") : QStringLiteral("#E4E4E7");
  const QString inputBg = dark ? QStringLiteral("#000000") : QStringLiteral("#FFFFFF");
  const QString inputBorder = dark ? QStringLiteral("#26262C") : QStringLiteral("#D4D4D8");
  const QString inputFocus = dark ? QStringLiteral("#FAFAFA") : QStringLiteral("#18181B");
  const QString fg = dark ? QStringLiteral("#FAFAFA") : QStringLiteral("#18181B");
  const QString labelFg = dark ? QStringLiteral("#E4E4E7") : QStringLiteral("#3F3F46");
  const QString muted = dark ? QStringLiteral("#71717A") : QStringLiteral("#71717A");
  const QString badgeBg = dark ? QStringLiteral("#FAFAFA") : QStringLiteral("#18181B");
  const QString pillBg = dark ? QStringLiteral("#0A0A0C") : QStringLiteral("#F4F4F5");
  const QString segActiveBg = dark ? QStringLiteral("#1A1A1F") : QStringLiteral("#FFFFFF");
  const QString keyBadgeBg = dark ? QStringLiteral("#121216") : QStringLiteral("#F4F4F5");
  const QString primaryBg = dark ? QStringLiteral("#FAFAFA") : QStringLiteral("#18181B");
  const QString primaryFg = dark ? QStringLiteral("#000000") : QStringLiteral("#FFFFFF");
  const QString primaryHover = dark ? QStringLiteral("#E4E4E7") : QStringLiteral("#27272A");
  const QString cancelBg = dark ? QStringLiteral("#09090B") : QStringLiteral("#FFFFFF");
  const QString cancelHover = dark ? QStringLiteral("#16161A") : QStringLiteral("#F4F4F5");
  const QString disabledBg = dark ? QStringLiteral("#141418") : QStringLiteral("#E4E4E7");
  const QString disabledFg = dark ? QStringLiteral("#52525B") : QStringLiteral("#A1A1AA");
  const QString errBg = dark ? QStringLiteral("#1A0808") : QStringLiteral("#FEF2F2");
  const QString errBorder = dark ? QStringLiteral("#5C1919") : QStringLiteral("#FECACA");
  const QString errFg = dark ? QStringLiteral("#FCA5A5") : QStringLiteral("#DC2626");
  const QString grooveBg = dark ? QStringLiteral("#27272A") : QStringLiteral("#E4E4E7");
  const QString suffix = dark ? QStringLiteral("dark") : QStringLiteral("light");

  badgeIconLabel_->setPixmap(
      QPixmap(QStringLiteral(":/assets/badge-chat-%1.svg").arg(suffix)));

  if (auto *sw = dynamic_cast<PillSwitch *>(unfocusCheck_)) {
    if (dark) {
      sw->setThemeColors(QColor(0x16, 0x16, 0x1A), QColor(0x2E, 0x2E, 0x35),
                         QColor(0xFA, 0xFA, 0xFA), QColor(0xA1, 0xA1, 0xAA), QColor(0x00, 0x00, 0x00));
    } else {
      sw->setThemeColors(QColor(0xE4, 0xE4, 0xE7), QColor(0xD4, 0xD4, 0xD8),
                         QColor(0x18, 0x18, 0x1B), QColor(0xFF, 0xFF, 0xFF), QColor(0xFF, 0xFF, 0xFF));
    }
  }

  QPalette pal = palette();
  pal.setColor(QPalette::Window, QColor(winBg));
  pal.setColor(QPalette::WindowText, QColor(fg));
  pal.setColor(QPalette::Base, QColor(inputBg));
  pal.setColor(QPalette::Text, QColor(fg));
  pal.setColor(QPalette::Button, QColor(cardBg));
  pal.setColor(QPalette::ButtonText, QColor(fg));
  setPalette(pal);

  const QString css = QStringLiteral(R"(
    QDialog {
      background: transparent;
    }
    QFrame#WindowContainer {
      background-color: %1;
      border: 1px solid %4;
      border-radius: 16px;
    }
    QWidget#HeaderBar {
      background-color: %1;
      border-top-left-radius: 16px;
      border-top-right-radius: 16px;
    }
    QWidget#FooterBar {
      background-color: %2;
      border-bottom-left-radius: 16px;
      border-bottom-right-radius: 16px;
    }
    QFrame#Divider {
      background-color: %4;
      border: none;
    }
    QScrollArea#BodyScroll, QWidget#BodyWidget {
      background-color: %1;
      border: none;
    }
    QScrollBar:vertical {
      background: transparent;
      width: 6px;
      margin: 8px 4px 8px 0px;
    }
    QScrollBar::handle:vertical {
      background: %6;
      border-radius: 3px;
      min-height: 28px;
    }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
      height: 0px;
    }
    QFrame#AppBadge {
      background-color: %11;
      border-radius: 10px;
      border: none;
    }
    QLabel#dialogTitle {
      color: %8;
      font-size: 20px;
      font-weight: 700;
    }
    QLabel#dialogSubtitle {
      color: %10;
      font-size: 13px;
    }
    QFrame#ThemeToggle {
      background-color: %12;
      border: 1px solid %4;
      border-radius: 10px;
    }
    QPushButton#themeSegBtn {
      background-color: transparent;
      color: %10;
      border: 1px solid transparent;
      border-radius: 7px;
      padding: 5px 12px;
      font-size: 12px;
      font-weight: 500;
    }
    QPushButton#themeSegBtn:checked {
      background-color: %13;
      color: %8;
      border: 1px solid %4;
      font-weight: 600;
    }
    QFrame[class="SectionCard"] {
      background-color: %3;
      border: 1px solid %4;
      border-radius: 14px;
    }
    QLabel#sectionTitle {
      color: %10;
      font-size: 11px;
      font-weight: 700;
      letter-spacing: 1px;
    }
    QLabel#fieldLabel {
      color: %9;
      font-size: 13px;
      font-weight: 500;
    }
    QLabel#fieldHint {
      color: %10;
      font-size: 12px;
    }
    QLineEdit, QComboBox, QSpinBox {
      background-color: %5;
      color: %8;
      border: 1px solid %6;
      border-radius: 10px;
      padding: 0px 12px;
      font-size: 14px;
      selection-background-color: %4;
    }
    QComboBox {
      padding-right: 28px;
    }
    QSpinBox {
      padding-right: 28px;
    }
    QLineEdit:focus, QComboBox:focus, QSpinBox:focus {
      border: 1.5px solid %7;
    }
    QFrame#CompositeField, QFrame#SliderBox {
      background-color: %5;
      border: 1px solid %6;
      border-radius: 10px;
    }
    QFrame#CompositeField[focused="true"] {
      border: 1.5px solid %7;
    }
    QLineEdit#InnerLineEdit, QLineEdit#bgColorEdit {
      background: transparent;
      border: none;
      padding: 0px;
      font-size: 14px;
      color: %8;
    }
    QPushButton#InlineShowBtn {
      background-color: %14;
      color: %9;
      border: 1px solid %4;
      border-radius: 7px;
      padding: 0px 10px;
      font-size: 12px;
      font-weight: 500;
    }
    QPushButton#InlineShowBtn:hover, QPushButton#InlineShowBtn:checked {
      background-color: %19;
      color: %8;
    }
    QLabel#KeyBadge {
      background-color: %14;
      color: %10;
      border: 1px solid %4;
      border-radius: 5px;
      padding: 0px 7px;
      font-weight: 600;
    }
    QLabel#ValuePill {
      background-color: %14;
      color: %8;
      border: 1px solid %4;
      border-radius: 6px;
      padding: 2px 8px;
    }
    QComboBox::drop-down {
      subcontrol-origin: padding;
      subcontrol-position: top right;
      width: 26px;
      border: none;
    }
    QComboBox::down-arrow {
      image: url(:/assets/chevron-down-%25.svg);
      width: 12px;
      height: 12px;
    }
    QComboBox QAbstractItemView {
      background-color: %3;
      color: %8;
      border: 1px solid %6;
      selection-background-color: %19;
      selection-color: %8;
      outline: none;
      padding: 4px;
    }
    QSpinBox::up-button {
      subcontrol-origin: border;
      subcontrol-position: top right;
      width: 22px;
      border: none;
      background: transparent;
      margin-top: 3px;
      margin-right: 3px;
    }
    QSpinBox::down-button {
      subcontrol-origin: border;
      subcontrol-position: bottom right;
      width: 22px;
      border: none;
      background: transparent;
      margin-bottom: 3px;
      margin-right: 3px;
    }
    QSpinBox::up-button:hover, QSpinBox::down-button:hover {
      background-color: %19;
      border-radius: 4px;
    }
    QSpinBox::up-arrow {
      image: url(:/assets/chevron-up-%25.svg);
      width: 10px;
      height: 10px;
    }
    QSpinBox::down-arrow {
      image: url(:/assets/chevron-down-%25.svg);
      width: 10px;
      height: 10px;
    }
    QSlider::groove:horizontal {
      height: 5px;
      background: %24;
      border-radius: 2px;
    }
    QSlider::sub-page:horizontal {
      height: 5px;
      background: %15;
      border-radius: 2px;
    }
    QSlider::handle:horizontal {
      background: %15;
      border: 2px solid %1;
      width: 15px;
      height: 15px;
      margin: -6px 0;
      border-radius: 8px;
    }
    QFrame#ToggleCard {
      background-color: %5;
      border: 1px solid %6;
      border-radius: 10px;
    }
    QLabel#toggleTitle {
      color: %8;
      font-size: 13.5px;
      font-weight: 500;
    }
    QLabel#toggleCaption {
      color: %10;
      font-size: 12px;
    }
    QLabel#errorBanner {
      background-color: %21;
      border: 1px solid %22;
      border-radius: 10px;
      color: %23;
      padding: 8px 12px;
      font-size: 12px;
      font-weight: 500;
    }
    QLabel#pathLabel {
      color: %10;
      font-size: 12px;
    }
    QPushButton#PreviewToggleBtn {
      background-color: %18;
      color: %9;
      border: 1px solid %6;
      border-radius: 10px;
      padding: 0px 14px;
      font-size: 13px;
      font-weight: 500;
    }
    QPushButton#PreviewToggleBtn:hover {
      background-color: %19;
      color: %8;
    }
    QPushButton#PreviewToggleBtn:checked {
      background-color: %13;
      color: %8;
      border: 1px solid %7;
      font-weight: 600;
    }
    QPushButton#CancelButton {
      background-color: %18;
      color: %9;
      border: 1px solid %6;
      border-radius: 10px;
      padding: 0px 18px;
      font-size: 13.5px;
      font-weight: 500;
    }
    QPushButton#CancelButton:hover {
      background-color: %19;
      color: %8;
    }
    QPushButton#SaveJoinButton {
      background-color: %15;
      color: %16;
      border: none;
      border-radius: 10px;
      padding: 0px 20px;
      font-size: 13.5px;
      font-weight: 600;
    }
    QPushButton#SaveJoinButton:hover {
      background-color: %17;
    }
    QPushButton#SaveJoinButton:disabled {
      background-color: %20;
      color: %10;
    }
  )")
                          .arg(winBg)         // %1
                          .arg(footerBg)      // %2
                          .arg(cardBg)        // %3
                          .arg(divider)       // %4
                          .arg(inputBg)       // %5
                          .arg(inputBorder)   // %6
                          .arg(inputFocus)    // %7
                          .arg(fg)            // %8
                          .arg(labelFg)       // %9
                          .arg(muted)         // %10
                          .arg(badgeBg)       // %11
                          .arg(pillBg)        // %12
                          .arg(segActiveBg)   // %13
                          .arg(keyBadgeBg)    // %14
                          .arg(primaryBg)     // %15
                          .arg(primaryFg)     // %16
                          .arg(primaryHover)  // %17
                          .arg(cancelBg)      // %18
                          .arg(cancelHover)   // %19
                          .arg(disabledBg)    // %20
                          .arg(errBg)         // %21
                          .arg(errBorder)     // %22
                          .arg(errFg)         // %23
                          .arg(grooveBg)      // %24
                          .arg(suffix);       // %25

  Q_UNUSED(disabledFg);
  setStyleSheet(css);
}

Config SettingsDialog::currentConfig() const {
  Config cfg;
  cfg.serverUrl = serverUrlEdit_->text().trimmed();
  cfg.room = roomEdit_->text().trimmed();
  cfg.name = nameEdit_->text().trimmed();
  cfg.password = passwordEdit_->text();
  cfg.hotkey = hotkeyEdit_->text().trimmed();
  if (cfg.hotkey.isEmpty()) cfg.hotkey = QStringLiteral("Ctrl+Shift+Return");
  cfg.corner = cornerCombo_->currentData().toString();
  cfg.theme = darkMode_ ? QStringLiteral("dark") : QStringLiteral("light");
  cfg.marginX = marginXSpin_->value();
  cfg.marginY = marginYSpin_->value();
  cfg.widthPercent = widthSpin_->value();
  cfg.heightPercent = heightSpin_->value();
  cfg.fadeTimeoutMs = fadeSpin_->value();
  cfg.bgOpacity = opacitySlider_->value() / 100.0;
  const QString rawColor = bgColorEdit_->text().trimmed();
  const QColor parsedColor(rawColor);
  cfg.bgColor = (rawColor.startsWith(QLatin1Char('#')) && parsedColor.isValid())
      ? parsedColor.name(QColor::HexRgb)
      : rawColor;
  cfg.fontSizePt = fontSpin_->value();
  cfg.unfocusOnSend = unfocusCheck_->isChecked();
  cfg.maxLocalMessages = maxMsgSpin_->value();
  return cfg;
}

void SettingsDialog::validateInputs() {
  const auto err = validateConfig(currentConfig(), true);
  if (err) {
    errorLabel_->setText(*err);
    errorLabel_->setVisible(true);
    joinButton_->setEnabled(false);
  } else {
    errorLabel_->setVisible(false);
    joinButton_->setEnabled(true);
  }
}

void SettingsDialog::onSaveAndJoin() {
  const Config cfg = currentConfig();
  if (const auto err = validateConfig(cfg, true)) {
    errorLabel_->setText(*err);
    errorLabel_->setVisible(true);
    return;
  }
  QString saveErr;
  if (!saveConfigFile(configPath_, cfg, &saveErr)) {
    QMessageBox::critical(this, QStringLiteral("OpenChat"),
                          QStringLiteral("Failed to save config:\n%1").arg(saveErr));
    return;
  }
  accept();
}

void SettingsDialog::populatePreviewModel(const Config &cfg) {
  if (!previewModel_) return;
  const QString room = cfg.room.trimmed().isEmpty() ? QStringLiteral("room") : cfg.room.trimmed();
  const QString you = cfg.name.trimmed().isEmpty() ? QStringLiteral("user") : cfg.name.trimmed();
  if (room == lastPreviewRoom_ && you == lastPreviewName_ && previewModel_->rowCount() > 0) {
    return;
  }
  lastPreviewRoom_ = room;
  lastPreviewName_ = you;

  const QString peer1 = (you == QLatin1String("alex")) ? QStringLiteral("kai") : QStringLiteral("alex");
  const QString peer2 = (you == QLatin1String("mira")) ? QStringLiteral("sam") : QStringLiteral("mira");

  WelcomeFrame w;
  w.you = you;
  w.created = false;
  w.members = {peer1, peer2, you};
  w.log = {
      {1, previewBaseTsMs_ - 180'000, QStringLiteral("join"), peer2, {}},
      {2, previewBaseTsMs_ - 120'000, QStringLiteral("msg"), peer1,
       QStringLiteral("hey everyone, starting in a minute?")},
      {3, previewBaseTsMs_ - 75'000, QStringLiteral("msg"), peer2,
       QStringLiteral("yep! overlay stays right on top without interrupting what you're doing")},
      {4, previewBaseTsMs_ - 25'000, QStringLiteral("msg"), you,
       QStringLiteral("nice, previewing my overlay settings right now")},
  };
  previewModel_->setMaxMessages(cfg.maxLocalMessages);
  previewModel_->applyWelcome(room, w, previewBaseTsMs_);
}

void SettingsDialog::updatePreview() {
  const Config cfg = currentConfig();
  if (previewModel_) {
    previewModel_->setMaxMessages(cfg.maxLocalMessages);
    populatePreviewModel(cfg);
  }
  if (previewOverlay_) {
    previewOverlay_->applyConfig(cfg);
  }
}

void SettingsDialog::onPreviewToggled(bool enabled) {
  previewEnabled_ = enabled;
  syncPreviewVisibility();
}

void SettingsDialog::syncPreviewVisibility() {
  if (!previewOverlay_) return;
  const bool shouldShow = previewEnabled_ && isVisible();
  if (shouldShow) {
    updatePreview();
  }
  previewOverlay_->setPreviewVisible(shouldShow);
}

void SettingsDialog::onPickBgColor() {
  const QString prevText = bgColorEdit_->text();
  const QColor current(prevText.trimmed());
  const QColor initial = current.isValid() ? current : QColor(12, 15, 22);

  QColorDialog dlg(initial, this);
  dlg.setWindowTitle(QStringLiteral("Overlay Background Color"));
  dlg.setOption(QColorDialog::DontUseNativeDialog, true);
  connect(&dlg, &QColorDialog::currentColorChanged, this, [this](const QColor &c) {
    if (c.isValid()) {
      bgColorEdit_->setText(c.name(QColor::HexRgb));
    }
  });
  if (dlg.exec() == QDialog::Accepted && dlg.selectedColor().isValid()) {
    bgColorEdit_->setText(dlg.selectedColor().name(QColor::HexRgb));
  } else {
    bgColorEdit_->setText(prevText);
  }
}

void SettingsDialog::updateColorSwatch() {
  if (!bgColorSwatchBtn_ || !bgColorEdit_) return;
  const QString raw = bgColorEdit_->text().trimmed();
  QColor c(raw);
  if (!raw.startsWith(QLatin1Char('#')) || !c.isValid()) {
    c = QColor(12, 15, 22);
  }
  const QString border = (c.lightness() > 160) ? QStringLiteral("rgba(0,0,0,70)")
                                               : QStringLiteral("rgba(255,255,255,60)");
  bgColorSwatchBtn_->setStyleSheet(
      QStringLiteral("QPushButton { background-color: %1; border: 1px solid %2; border-radius: 6px; padding: 0px; }")
          .arg(c.name(QColor::HexRgb), border));
}

} // namespace openchat
