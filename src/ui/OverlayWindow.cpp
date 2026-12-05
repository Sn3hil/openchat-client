#include "OverlayWindow.h"

#include "MessageDelegate.h"
#include "core/Log.h"
#include "core/SessionModel.h"
#include "net/ChatClient.h"
#include <QCursor>
#include <QEnterEvent>
#include <QFontMetrics>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QScreen>
#include <QScrollBar>
#include <QTextCharFormat>
#include <QTextLayout>
#include <QVBoxLayout>
#include <algorithm>

namespace openchat {

class OutlinedLabel final : public QWidget {
public:
  explicit OutlinedLabel(QWidget *parent = nullptr) : QWidget(parent) {
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
  }

  void setText(const QString &text) {
    if (text_ == text) return;
    text_ = text;
    updateGeometry();
    update();
  }

  void setColor(const QColor &color) {
    if (color_ == color) return;
    color_ = color;
    update();
  }

  void setBold(bool bold) {
    QFont f = font();
    f.setBold(bold);
    setFont(f);
  }

  QSize sizeHint() const override {
    const QFontMetrics fm(font());
    return QSize(fm.horizontalAdvance(text_) + 6, fm.height() + 4);
  }

  QSize minimumSizeHint() const override { return sizeHint(); }

protected:
  void paintEvent(QPaintEvent *) override {
    if (text_.isEmpty()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QFont f = font();
    const QFontMetrics fm(f);
    const qreal y = (height() - fm.height()) / 2.0;
    const QPointF origin(2.0, y);

    const QColor stroke = strokeColorFor(color_);
    QTextCharFormat strokeFmt;
    strokeFmt.setForeground(stroke);
    strokeFmt.setTextOutline(QPen(stroke, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    QTextCharFormat fillFmt;
    fillFmt.setForeground(color_);

    auto drawPass = [&](const QTextCharFormat &fmt) {
      QTextLayout layout(text_, f);
      layout.setFormats({{0, static_cast<int>(text_.size()), fmt}});
      layout.beginLayout();
      QTextLine line = layout.createLine();
      if (line.isValid()) {
        line.setPosition(QPointF(0.0, 0.0));
      }
      layout.endLayout();
      layout.draw(&p, origin);
    };

    drawPass(strokeFmt);
    drawPass(fillFmt);
  }

private:
  QString text_;
  QColor color_{0xF8, 0xFA, 0xFC};
};

namespace {
const char *modeName(OverlayMode m) {
  switch (m) {
    case OverlayMode::Hidden: return "Hidden";
    case OverlayMode::Peeking: return "Peeking";
    case OverlayMode::Composing: return "Composing";
  }
  return "Unknown";
}
} // namespace

OverlayWindow::OverlayWindow(SessionModel *model,
                             ChatClient *client,
                             const Config &cfg,
                             QWidget *parent)
    : QWidget(parent),
      model_(model),
      client_(client),
      cfg_(cfg),
      platform_(createPlatformOverlay()) {
  setAttribute(Qt::WA_TranslucentBackground, true);
  setAttribute(Qt::WA_ShowWithoutActivating, true);
  setMouseTracking(true);

  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 8);
  root->setSpacing(4);

  listView_ = new QListView(this);
  delegate_ = new MessageDelegate(cfg_.fontSizePt, this);
  listView_->setModel(model_);
  listView_->setItemDelegate(delegate_);
  listView_->setWordWrap(true);
  listView_->setResizeMode(QListView::Adjust);
  listView_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  listView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  listView_->setSelectionMode(QAbstractItemView::NoSelection);
  listView_->setFocusPolicy(Qt::NoFocus);
  listView_->setFrameShape(QFrame::NoFrame);
  listView_->viewport()->setAutoFillBackground(false);
  listView_->setStyleSheet(QStringLiteral(
      "QListView { background: transparent; border: none; outline: none; }"
      "QScrollBar:vertical { background: transparent; width: 6px; margin: 2px 0; }"
      "QScrollBar::handle:vertical { background: rgba(148, 163, 184, 120); border-radius: 3px; min-height: 20px; }"
      "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"));
  root->addWidget(listView_, 1);

  noticeLabel_ = new QLabel(this);
  noticeLabel_->setTextFormat(Qt::PlainText);
  noticeLabel_->setVisible(false);
  noticeLabel_->setStyleSheet(QStringLiteral(
      "color: #FCA5A5; background: rgba(127, 29, 29, 180); padding: 3px 8px; border-radius: 4px; font-size: 11px;"));
  root->addWidget(noticeLabel_);

  auto *bottomBar = new QHBoxLayout();
  bottomBar->setContentsMargins(12, 0, 12, 0);
  bottomBar->setSpacing(6);

  promptLabel_ = new OutlinedLabel(this);
  promptLabel_->setText(QStringLiteral(">"));
  promptLabel_->setBold(true);
  promptLabel_->setColor(QColor(0x38, 0xBD, 0xF8));
  promptLabel_->setVisible(false);

  inputEdit_ = new QLineEdit(this);
  inputEdit_->setFrame(false);
  inputEdit_->setMaxLength(kMaxBodyCodePoints * 2); // UTF-16 safety cap; UCS-4 check enforced on send
  inputEdit_->setVisible(false);
  auto *inputShadow = new QGraphicsDropShadowEffect(inputEdit_);
  inputShadow->setBlurRadius(4.0);
  inputShadow->setOffset(0.0, 1.0);
  inputShadow->setColor(QColor(0, 0, 0, 240));
  inputEdit_->setGraphicsEffect(inputShadow);

  bottomSpacer_ = new QWidget(this);
  bottomSpacer_->setAttribute(Qt::WA_TranslucentBackground, true);
  bottomSpacer_->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  bottomSpacer_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  bottomSpacer_->setFixedHeight(1);

  statusLabel_ = new OutlinedLabel(this);
  QFont statusFont = statusLabel_->font();
  statusFont.setPointSize(10);
  statusLabel_->setFont(statusFont);
  statusLabel_->setColor(QColor(0xCB, 0xD5, 0xE1));

  bottomBar->addWidget(promptLabel_);
  bottomBar->addWidget(inputEdit_, 1);
  bottomBar->addWidget(bottomSpacer_, 1);
  bottomBar->addWidget(statusLabel_, 0, Qt::AlignRight | Qt::AlignVCenter);
  root->addLayout(bottomBar);

  // Install hover/key event filters across interactive children
  setObjectName(QStringLiteral("OverlayWindow"));
  listView_->setObjectName(QStringLiteral("ListView"));
  listView_->viewport()->setObjectName(QStringLiteral("ListViewport"));
  listView_->verticalScrollBar()->setObjectName(QStringLiteral("ScrollBar"));
  inputEdit_->setObjectName(QStringLiteral("InputEdit"));

  installEventFilter(this);
  listView_->setMouseTracking(true);
  listView_->viewport()->setMouseTracking(true);
  inputEdit_->setMouseTracking(true);
  listView_->installEventFilter(this);
  listView_->viewport()->installEventFilter(this);
  listView_->verticalScrollBar()->installEventFilter(this);
  inputEdit_->installEventFilter(this);

  fadeTimer_.setSingleShot(true);
  noticeTimer_.setSingleShot(true);

  connect(&fadeTimer_, &QTimer::timeout, this, &OverlayWindow::onFadeTimeout);
  connect(&noticeTimer_, &QTimer::timeout, noticeLabel_, &QWidget::hide);
  connect(inputEdit_, &QLineEdit::returnPressed, this, &OverlayWindow::onReturnPressed);

  connect(model_, &QAbstractItemModel::rowsAboutToBeInserted, this, [this]() {
    auto *bar = listView_->verticalScrollBar();
    wasAtBottom_ = (bar->value() >= bar->maximum() - 4);
  });
  connect(model_, &QAbstractItemModel::rowsInserted, this, [this]() {
    if (wasAtBottom_) scrollToBottomDeferred();
    onStatusChanged();
  });
  connect(model_, &QAbstractItemModel::modelReset, this, [this]() {
    scrollToBottomDeferred();
    onStatusChanged();
  });

  connect(client_, &ChatClient::statusChanged, this, &OverlayWindow::onStatusChanged);
  connect(client_, &ChatClient::softErrorReceived, this, &OverlayWindow::onSoftError);
  connect(client_, &ChatClient::fatalErrorReceived, this, &OverlayWindow::onFatalError);

  platform_->configure(this, currentLayout());
  applyConfig(cfg_);
  onStatusChanged();
  syncPlatformState();
}

OverlayWindow::~OverlayWindow() {
  if (platform_) {
    platform_->unregisterGlobalHotkey();
  }
}

void OverlayWindow::applyConfig(const Config &cfg) {
  cfg_ = cfg;
  delegate_->setFontSizePt(cfg_.fontSizePt);
  QFont inputFont = inputEdit_->font();
  inputFont.setPointSize(cfg_.fontSizePt);
  inputEdit_->setFont(inputFont);
  QFont promptFont = promptLabel_->font();
  promptFont.setPointSize(cfg_.fontSizePt);
  promptFont.setBold(true);
  promptLabel_->setFont(promptFont);
  listView_->doItemsLayout();
  onStatusChanged();
  registerHotkey();
  syncPlatformState(false, state_.outputs().visible);
  update();
}

bool OverlayWindow::registerHotkey() {
  return platform_->registerGlobalHotkey(cfg_.hotkey, [this]() { onToggle(); });
}

void OverlayWindow::onIncomingEvent() {
  logMsg(QStringLiteral("overlay"),
         QStringLiteral("onIncomingEvent (before: mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  state_.onIncomingEvent();
  syncPlatformState(true);
}

void OverlayWindow::onToggle() {
  logMsg(QStringLiteral("overlay"),
         QStringLiteral("onToggle (before: mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  state_.onToggleHotkey();
  syncPlatformState();
}

void OverlayWindow::onShow() {
  logMsg(QStringLiteral("overlay"),
         QStringLiteral("onShow (before: mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  state_.onShowCommand();
  syncPlatformState(true);
}

void OverlayWindow::onHide() {
  logMsg(QStringLiteral("overlay"),
         QStringLiteral("onHide (before: mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  state_.onEscape();
  syncPlatformState();
}

OverlayLayout OverlayWindow::currentLayout() const {
  return {
      .corner = parseOverlayCorner(cfg_.corner).value_or(OverlayCorner::TopLeft),
      .marginX = cfg_.marginX,
      .marginY = cfg_.marginY,
      .widthPercent = cfg_.widthPercent,
      .heightPercent = cfg_.heightPercent,
  };
}

void OverlayWindow::paintEvent(QPaintEvent *) {
  const int alpha = qRound(std::clamp(cfg_.bgOpacity, 0.0, 1.0) * 255.0);
  if (alpha <= 0) return;

  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);
  p.fillRect(rect(), QColor(12, 15, 22, alpha));
  p.setPen(QColor(255, 255, 255, qMin(35, alpha)));

  const OverlayLayout layout = currentLayout();
  const bool isRight =
      (layout.corner == OverlayCorner::TopRight || layout.corner == OverlayCorner::BottomRight);
  const bool isBottom =
      (layout.corner == OverlayCorner::BottomLeft || layout.corner == OverlayCorner::BottomRight);

  if (layout.marginY > 0) {
    p.drawLine(0, 0, width() - 1, 0);
    p.drawLine(0, height() - 1, width() - 1, height() - 1);
  } else if (isBottom) {
    p.drawLine(0, 0, width() - 1, 0);
  } else {
    p.drawLine(0, height() - 1, width() - 1, height() - 1);
  }

  if (layout.marginX > 0) {
    p.drawLine(0, 0, 0, height() - 1);
    p.drawLine(width() - 1, 0, width() - 1, height() - 1);
  } else if (layout.widthPercent < 100) {
    const int x = isRight ? 0 : (width() - 1);
    p.drawLine(x, 0, x, height() - 1);
  }
}

void OverlayWindow::keyPressEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Escape) {
    pendingEscapeHide_ = true;
    event->accept();
    return;
  }
  QWidget::keyPressEvent(event);
}

void OverlayWindow::resizeEvent(QResizeEvent *event) {
  QWidget::resizeEvent(event);
  listView_->doItemsLayout();
}

bool OverlayWindow::eventFilter(QObject *watched, QEvent *event) {
  const auto t = event->type();
  if (t == QEvent::Enter) {
    auto *ee = static_cast<QEnterEvent *>(event);
    const auto *w = qobject_cast<QWidget *>(watched);
    const QPoint posInOverlay = w ? w->mapTo(this, ee->position().toPoint()) : ee->position().toPoint();
    const bool inside = rect().contains(posInOverlay);
    logMsg(QStringLiteral("hover"),
           QStringLiteral("Enter on %1 spont=%2 posInOverlay=(%3,%4) rect=%5x%6 inside=%7 mode=%8")
               .arg(watched->objectName())
               .arg(event->spontaneous())
               .arg(posInOverlay.x())
               .arg(posInOverlay.y())
               .arg(width())
               .arg(height())
               .arg(inside)
               .arg(QLatin1String(modeName(state_.mode()))));
    if (inside) {
      state_.onHoverChanged(true);
      syncPlatformState();
    }
  } else if (t == QEvent::MouseMove) {
    auto *me = static_cast<QMouseEvent *>(event);
    const auto *w = qobject_cast<QWidget *>(watched);
    const QPoint posInOverlay = w ? w->mapTo(this, me->position().toPoint()) : me->position().toPoint();
    const bool inside = rect().contains(posInOverlay);
    if (inside != state_.hovering()) {
      logMsg(QStringLiteral("hover"),
             QStringLiteral("MouseMove hover=%1 posInOverlay=(%2,%3) rect=%4x%5")
                 .arg(inside)
                 .arg(posInOverlay.x())
                 .arg(posInOverlay.y())
                 .arg(width())
                 .arg(height()));
      state_.onHoverChanged(inside);
      syncPlatformState();
    }
  } else if (t == QEvent::Leave) {
    const QPoint lpos = mapFromGlobal(QCursor::pos());
    const bool stillInside = (watched != this) && rect().contains(lpos);
    logMsg(QStringLiteral("hover"),
           QStringLiteral("Leave on %1 spont=%2 local=(%3,%4) rect=%5x%6 stillInside=%7 mode=%8")
               .arg(watched->objectName())
               .arg(event->spontaneous())
               .arg(lpos.x())
               .arg(lpos.y())
               .arg(width())
               .arg(height())
               .arg(stillInside)
               .arg(QLatin1String(modeName(state_.mode()))));
    if (!stillInside && (state_.hovering() || state_.hoverSuppressed())) {
      state_.onHoverChanged(false);
      syncPlatformState();
    }
  } else if (t == QEvent::WindowActivate || t == QEvent::WindowDeactivate ||
             t == QEvent::FocusIn || t == QEvent::FocusOut) {
    if (t == QEvent::WindowDeactivate) {
      pendingEscapeHide_ = false;
    }
    logMsg(QStringLiteral("focus"),
           QStringLiteral("event=%1 on %2 mode=%3 hovering=%4")
               .arg(static_cast<int>(t))
               .arg(watched->objectName())
               .arg(QLatin1String(modeName(state_.mode())))
               .arg(state_.hovering()));
  } else if (watched == inputEdit_ && t == QEvent::MouseButtonPress) {
    if (state_.mode() == OverlayMode::Peeking) {
      logMsg(QStringLiteral("overlay"), QStringLiteral("input clicked while Peeking -> Composing"));
      state_.onFocusInputClicked();
      syncPlatformState();
    }
  } else if (t == QEvent::KeyPress) {
    auto *ke = static_cast<QKeyEvent *>(event);
    logMsg(QStringLiteral("input"),
           QStringLiteral("KeyPress key=0x%1 on %2 mode=%3")
               .arg(ke->key(), 0, 16)
               .arg(watched->objectName())
               .arg(QLatin1String(modeName(state_.mode()))));
    if (ke->key() == Qt::Key_Escape) {
      // Wait for Escape release before unmapping so Wayland does not deliver
      // KEY_ESC (via wl_keyboard.enter keys / keyup) to an underlying fullscreen app.
      pendingEscapeHide_ = true;
      return true;
    }
  } else if (t == QEvent::KeyRelease) {
    auto *ke = static_cast<QKeyEvent *>(event);
    if (ke->key() == Qt::Key_Escape) {
      if (!ke->isAutoRepeat() && pendingEscapeHide_) {
        pendingEscapeHide_ = false;
        logMsg(QStringLiteral("overlay"), QStringLiteral("Escape released -> hiding overlay"));
        QTimer::singleShot(0, this, [this]() {
          state_.onEscape();
          syncPlatformState();
        });
      }
      return true;
    }
  }
  return QWidget::eventFilter(watched, event);
}

void OverlayWindow::onReturnPressed() {
  QString localErr;
  const QString text = inputEdit_->text();
  logMsg(QStringLiteral("overlay"),
         QStringLiteral("Enter pressed (len=%1, unfocusOnSend=%2, hovering=%3)")
             .arg(text.size())
             .arg(cfg_.unfocusOnSend)
             .arg(state_.hovering()));
  if (client_->sendChatMessage(text, &localErr)) {
    inputEdit_->clear();
    noticeLabel_->hide();
    state_.onMessageSent(cfg_.unfocusOnSend);
    syncPlatformState(true);
  } else if (!localErr.isEmpty()) {
    logMsg(QStringLiteral("overlay"), QStringLiteral("sendChatMessage failed: %1").arg(localErr));
    showNotice(localErr);
  }
}

void OverlayWindow::onFadeTimeout() {
  logMsg(QStringLiteral("timer"),
         QStringLiteral("FADE TIMER EXPIRED (mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  state_.onFadeTimerExpired();
  syncPlatformState();
}

void OverlayWindow::onStatusChanged() {
  QString prefix;
  switch (client_->status()) {
    case ChatClient::Status::Connected:
      prefix = QStringLiteral("#%1 (%2 online)").arg(cfg_.room).arg(model_->members().size());
      break;
    case ChatClient::Status::Connecting:
      prefix = QStringLiteral("#%1 • Connecting...").arg(cfg_.room);
      break;
    case ChatClient::Status::Reconnecting:
      prefix = QStringLiteral("#%1 • Reconnecting...").arg(cfg_.room);
      break;
    case ChatClient::Status::FatalError:
      prefix = QStringLiteral("#%1 • Error").arg(cfg_.room);
      break;
    case ChatClient::Status::Disconnected:
      prefix = QStringLiteral("#%1 • Disconnected").arg(cfg_.room);
      break;
  }
  statusLabel_->setText(prefix);
}

void OverlayWindow::onSoftError(const QString &message) {
  showNotice(message);
}

void OverlayWindow::onFatalError(const QString &message) {
  showNotice(message);
  onIncomingEvent();
}

void OverlayWindow::syncPlatformState(bool restartFade, bool forceReposition) {
  const OverlayOutputs out = state_.outputs();

  logMsg(QStringLiteral("state"),
         QStringLiteral("sync mode=%1 hovering=%2 suppressed=%3 -> visible=%4 interactive=%5 inputCapture=%6 runTimer=%7 restartFade=%8")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering())
             .arg(state_.hoverSuppressed())
             .arg(out.visible)
             .arg(out.interactive)
             .arg(out.wantsKeyboard)
             .arg(out.runFadeTimer)
             .arg(restartFade));

  const bool visibilityChanged = (out.visible != lastVisible_);
  if (visibilityChanged || (out.visible && forceReposition)) {
    logMsg(QStringLiteral("layer"),
           QStringLiteral("LAYER VISIBLE -> %1 (forceReposition=%2)")
               .arg(out.visible)
               .arg(forceReposition));
    platform_->setVisibleAndPosition(this, out.visible, currentLayout());
    lastVisible_ = out.visible;
    if (out.visible) {
      scrollToBottomDeferred();
    }
  }

  if (out.interactive != lastInteractive_) {
    logMsg(QStringLiteral("layer"), QStringLiteral("INTERACTIVE -> %1").arg(out.interactive));
    lastInteractive_ = out.interactive;
  }
  platform_->setInteractive(this, out.interactive);

  const bool keyboardChanged = (out.wantsKeyboard != lastWantsKeyboard_);
  if (keyboardChanged) {
    logMsg(QStringLiteral("input"),
           QStringLiteral("INPUT CAPTURE -> %1").arg(out.wantsKeyboard ? QStringLiteral("ON (Exclusive)")
                                                                      : QStringLiteral("OFF (None)")));
    lastWantsKeyboard_ = out.wantsKeyboard;
  }

  const bool showInput = out.wantsKeyboard || (out.visible && state_.hovering());
  promptLabel_->setVisible(showInput);
  inputEdit_->setVisible(showInput);
  bottomSpacer_->setVisible(!showInput);

  if (out.wantsKeyboard) {
    if (keyboardChanged || visibilityChanged) {
      platform_->setKeyboardFocus(this, true);
    }
    promptLabel_->setColor(QColor(0x38, 0xBD, 0xF8));
    inputEdit_->setStyleSheet(QStringLiteral(
        "QLineEdit { color: #F8FAFC; background: transparent; border: none; padding: 0px;"
        " selection-background-color: rgba(56, 189, 248, 120); }"));
    if (!inputEdit_->hasFocus()) {
      inputEdit_->setFocus(Qt::OtherFocusReason);
    }
  } else {
    if (inputEdit_->hasFocus()) inputEdit_->clearFocus();
    if (keyboardChanged || visibilityChanged) {
      platform_->setKeyboardFocus(this, false);
    }
    promptLabel_->setColor(QColor(0x94, 0xA3, 0xB8));
    inputEdit_->setStyleSheet(QStringLiteral(
        "QLineEdit { color: rgba(248, 250, 252, 175); background: transparent; border: none; padding: 0px; }"));
  }

  if (out.runFadeTimer) {
    if (!fadeTimer_.isActive() || restartFade) {
      logMsg(QStringLiteral("timer"),
             QStringLiteral("TIMER %1 (%2 ms)")
                 .arg(fadeTimer_.isActive() ? QStringLiteral("RESTART") : QStringLiteral("START"))
                 .arg(cfg_.fadeTimeoutMs));
      fadeTimer_.start(cfg_.fadeTimeoutMs);
    } else {
      logMsg(QStringLiteral("timer"),
             QStringLiteral("TIMER KEEP (remaining=%1 ms)").arg(fadeTimer_.remainingTime()));
    }
  } else {
    if (fadeTimer_.isActive()) {
      logMsg(QStringLiteral("timer"),
             QStringLiteral("TIMER STOP (mode=%1 hovering=%2)")
                 .arg(QLatin1String(modeName(state_.mode())))
                 .arg(state_.hovering()));
    }
    fadeTimer_.stop();
  }
}

void OverlayWindow::showNotice(const QString &text) {
  noticeLabel_->setText(text);
  noticeLabel_->setVisible(true);
  noticeTimer_.start(4000);
}

void OverlayWindow::scrollToBottomDeferred() {
  QMetaObject::invokeMethod(
      listView_, [this]() { listView_->scrollToBottom(); }, Qt::QueuedConnection);
}

} // namespace openchat
