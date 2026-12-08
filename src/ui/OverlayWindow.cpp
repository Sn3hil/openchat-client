#include "OverlayWindow.h"

#include "MessageDelegate.h"
#include "core/Log.h"
#include "core/SessionModel.h"
#include "net/ChatClient.h"
#include <QCursor>
#include <QFontMetrics>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListView>
#include <QMetaObject>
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
                             QWidget *parent,
                             bool previewMode)
    : QWidget(parent),
      model_(model),
      client_(client),
      cfg_(cfg),
      platform_(createPlatformOverlay()),
      previewMode_(previewMode) {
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
  listView_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  listView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  listView_->setSelectionMode(QAbstractItemView::NoSelection);
  listView_->setFocusPolicy(Qt::NoFocus);
  listView_->setFrameShape(QFrame::NoFrame);
  listView_->viewport()->setAutoFillBackground(false);
  listView_->setStyleSheet(QStringLiteral(
      "QListView { background: transparent; border: none; outline: none; }"));
  root->addWidget(listView_, 1);

  noticeLabel_ = new QLabel(this);
  noticeLabel_->setTextFormat(Qt::PlainText);
  noticeLabel_->setVisible(false);
  noticeLabel_->setStyleSheet(QStringLiteral(
      "color: #FCA5A5; background: rgba(127, 29, 29, 180); padding: 3px 8px; border-radius: 4px; font-size: 11px;"));
  root->addWidget(noticeLabel_);

  inputBar_ = new QWidget(this);
  inputBar_->setAttribute(Qt::WA_TranslucentBackground, true);
  inputBar_->setVisible(false);

  auto *bottomBar = new QHBoxLayout(inputBar_);
  bottomBar->setContentsMargins(12, 0, 12, 0);
  bottomBar->setSpacing(6);

  promptLabel_ = new OutlinedLabel(inputBar_);
  promptLabel_->setText(QStringLiteral(">"));
  promptLabel_->setBold(true);
  promptLabel_->setColor(QColor(0x38, 0xBD, 0xF8));

  inputEdit_ = new QLineEdit(inputBar_);
  inputEdit_->setFrame(false);
  inputEdit_->setMaxLength(kMaxBodyCodePoints * 2); // UTF-16 safety cap; UCS-4 check enforced on send
  auto *inputShadow = new QGraphicsDropShadowEffect(inputEdit_);
  inputShadow->setBlurRadius(4.0);
  inputShadow->setOffset(0.0, 1.0);
  inputShadow->setColor(QColor(0, 0, 0, 240));
  inputEdit_->setGraphicsEffect(inputShadow);

  bottomBar->addWidget(promptLabel_);
  bottomBar->addWidget(inputEdit_, 1);
  root->addWidget(inputBar_);

  // Install hover/key event filters across interactive children
  setObjectName(QStringLiteral("OverlayWindow"));
  listView_->setObjectName(QStringLiteral("ListView"));
  listView_->viewport()->setObjectName(QStringLiteral("ListViewport"));
  listView_->verticalScrollBar()->setObjectName(QStringLiteral("ScrollBar"));
  inputBar_->setObjectName(QStringLiteral("InputBar"));
  inputEdit_->setObjectName(QStringLiteral("InputEdit"));

  installEventFilter(this);
  listView_->setMouseTracking(true);
  listView_->viewport()->setMouseTracking(true);
  inputBar_->setMouseTracking(true);
  inputEdit_->setMouseTracking(true);
  listView_->installEventFilter(this);
  listView_->viewport()->installEventFilter(this);
  listView_->verticalScrollBar()->installEventFilter(this);
  inputBar_->installEventFilter(this);
  inputEdit_->installEventFilter(this);

  fadeTimer_.setSingleShot(true);
  noticeTimer_.setSingleShot(true);

  connect(&fadeTimer_, &QTimer::timeout, this, &OverlayWindow::onFadeTimeout);
  connect(&noticeTimer_, &QTimer::timeout, noticeLabel_, &QWidget::hide);
  connect(inputEdit_, &QLineEdit::returnPressed, this, &OverlayWindow::onReturnPressed);
  connect(inputEdit_, &QLineEdit::textEdited, this, [this]() { refreshFadeTimer(); });

  auto *scrollBar = listView_->verticalScrollBar();
  connect(scrollBar, &QScrollBar::valueChanged, this, [this](int) {
    if (autoScrolling_) return;
    auto *bar = listView_->verticalScrollBar();
    stickToBottom_ = (bar->value() >= bar->maximum() - 4);
  });
  connect(scrollBar, &QScrollBar::rangeChanged, this, [this](int, int max) {
    if (stickToBottom_ && !autoScrolling_) {
      auto *bar = listView_->verticalScrollBar();
      if (bar->value() != max) {
        autoScrolling_ = true;
        bar->setValue(max);
        autoScrolling_ = false;
      }
    }
  });
  connect(model_, &QAbstractItemModel::rowsInserted, this, [this]() {
    if (stickToBottom_) scrollToBottomDeferred();
  });
  connect(model_, &QAbstractItemModel::modelReset, this, [this]() {
    stickToBottom_ = true;
    scrollToBottomDeferred();
  });

  if (client_) {
    connect(client_, &ChatClient::softErrorReceived, this, &OverlayWindow::onSoftError);
    connect(client_, &ChatClient::fatalErrorReceived, this, &OverlayWindow::onFatalError);
  }

  platform_->setHoverCallback([this](bool inside) { onPlatformHoverChanged(inside); });
  platform_->configure(this, currentLayout());
  applyConfig(cfg_);
  syncPlatformState();
}

OverlayWindow::~OverlayWindow() {
  if (platform_) {
    platform_->unregisterGlobalHotkey();
  }
}

void OverlayWindow::applyConfig(const Config &cfg) {
  const OverlayLayout oldLayout = currentLayout();
  const int oldFontSizePt = cfg_.fontSizePt;
  cfg_ = cfg;
  const bool layoutChanged = (currentLayout() != oldLayout);
  const bool currentlyVisible = previewMode_ ? previewVisible_ : state_.outputs().visible;

  delegate_->setFontSizePt(cfg_.fontSizePt);
  QFont inputFont = inputEdit_->font();
  inputFont.setPointSize(cfg_.fontSizePt);
  inputEdit_->setFont(inputFont);
  QFont promptFont = promptLabel_->font();
  promptFont.setPointSize(cfg_.fontSizePt);
  promptFont.setBold(true);
  promptLabel_->setFont(promptFont);

  listView_->doItemsLayout();
  if (currentlyVisible && cfg_.fontSizePt != oldFontSizePt && stickToBottom_) {
    scrollToBottomDeferred();
  }
  registerHotkey();
  syncPlatformState(false, currentlyVisible && layoutChanged);
  update();
}

bool OverlayWindow::registerHotkey() {
  if (previewMode_) return false;
  return platform_->registerGlobalHotkey(cfg_.hotkey, [this]() { onToggle(); });
}

void OverlayWindow::setPreviewVisible(bool visible) {
  if (!previewMode_ || previewVisible_ == visible) return;
  previewVisible_ = visible;
  syncPlatformState(false, false);
}

void OverlayWindow::onIncomingEvent() {
  if (previewMode_) return;
  logMsg(QStringLiteral("overlay"),
         QStringLiteral("onIncomingEvent (before: mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  stickToBottom_ = true;
  state_.onIncomingEvent();
  syncPlatformState(true, false, false);
  scrollToBottomDeferred();
}

void OverlayWindow::onToggle() {
  if (previewMode_) return;
  logMsg(QStringLiteral("overlay"),
         QStringLiteral("onToggle (before: mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  state_.onToggleHotkey();
  syncPlatformState(true, false, state_.outputs().wantsKeyboard);
}

void OverlayWindow::onShow() {
  if (previewMode_) return;
  logMsg(QStringLiteral("overlay"),
         QStringLiteral("onShow (before: mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  state_.onShowCommand();
  syncPlatformState(true, false, true);
}

void OverlayWindow::onHide() {
  if (previewMode_) return;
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
  if (awaitingFirstPaint_) {
    awaitingFirstPaint_ = false;
    showTimer_.restart();
  }
  int alpha = qRound(std::clamp(cfg_.bgOpacity, 0.0, 1.0) * 255.0);
#ifdef Q_OS_MACOS
  if (alpha <= 0 && !previewMode_) {
    alpha = 1;
  }
#endif
  if (alpha <= 0) return;

  QColor bg(cfg_.bgColor.trimmed());
  if (!bg.isValid()) {
    bg = QColor(12, 15, 22);
  }
  bg.setAlpha(alpha);

  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);
  p.fillRect(rect(), bg);
  const int borderChannel = (bg.lightness() > 160) ? 0 : 255;
  p.setPen(QColor(borderChannel, borderChannel, borderChannel, qMin(35, alpha)));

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
  if (previewMode_) {
    return QWidget::eventFilter(watched, event);
  }
  const auto t = event->type();
  if (t == QEvent::Enter) {
    if (watched == this && !platform_->handlesNativeHover()) {
      if (ignoreHoverUntilLeave_) {
        logMsg(QStringLiteral("hover"),
               QStringLiteral("ignoring Enter (cursor was already over overlay on appear)"));
        return QWidget::eventFilter(watched, event);
      }
      if (QGuiApplication::platformName().contains(QLatin1String("wayland")) &&
          mapGraceActive_ &&
          (awaitingFirstPaint_ || (showTimer_.isValid() && showTimer_.elapsed() < 100))) {
        ignoreHoverUntilLeave_ = true;
        mapGraceActive_ = false;
        logMsg(QStringLiteral("hover"),
               QStringLiteral("ignoring initial Wayland Enter on surface map"));
        return QWidget::eventFilter(watched, event);
      }
      mapGraceActive_ = false;
      logMsg(QStringLiteral("hover"),
             QStringLiteral("Enter on OverlayWindow spont=%1 mode=%2")
                 .arg(event->spontaneous())
                 .arg(QLatin1String(modeName(state_.mode()))));
      state_.onHoverChanged(true);
      syncPlatformState();
    }
  } else if (watched == listView_ && t == QEvent::Resize) {
    if (stickToBottom_) scrollToBottomDeferred();
  } else if (t == QEvent::Wheel) {
    refreshFadeTimer();
  } else if (t == QEvent::Leave) {
    if (watched == this && !platform_->handlesNativeHover()) {
      logMsg(QStringLiteral("hover"),
             QStringLiteral("Leave on OverlayWindow spont=%1 mode=%2")
                 .arg(event->spontaneous())
                 .arg(QLatin1String(modeName(state_.mode()))));
      ignoreHoverUntilLeave_ = false;
      mapGraceActive_ = false;
      if (state_.hovering() || state_.hoverSuppressed()) {
        state_.onHoverChanged(false);
        syncPlatformState();
      }
    }
  } else if (t == QEvent::WindowActivate || t == QEvent::WindowDeactivate ||
             t == QEvent::FocusIn || t == QEvent::FocusOut) {
    if (t == QEvent::WindowDeactivate) {
      pendingEscapeHide_ = false;
    } else if (t == QEvent::WindowActivate && state_.outputs().wantsKeyboard && !inputEdit_->hasFocus()) {
      inputEdit_->setFocus(Qt::OtherFocusReason);
    } else if (t == QEvent::FocusIn && watched == inputEdit_ && !state_.outputs().wantsKeyboard) {
      inputEdit_->clearFocus();
    }
    logMsg(QStringLiteral("focus"),
           QStringLiteral("event=%1 on %2 mode=%3 hovering=%4")
               .arg(static_cast<int>(t))
               .arg(watched->objectName())
               .arg(QLatin1String(modeName(state_.mode())))
               .arg(state_.hovering()));
  } else if ((watched == inputEdit_ || watched == inputBar_) && t == QEvent::MouseButtonPress) {
    if (state_.mode() == OverlayMode::Peeking) {
      logMsg(QStringLiteral("overlay"), QStringLiteral("input clicked while Peeking -> Composing"));
      state_.onFocusInputClicked();
      syncPlatformState(false, false, true);
    } else if (state_.mode() == OverlayMode::Composing && !isActiveWindow()) {
      syncPlatformState(false, false, true);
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
    refreshFadeTimer();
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
  if (!client_) return;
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
    stickToBottom_ = true;
    state_.onMessageSent(cfg_.unfocusOnSend);
    syncPlatformState(true);
    scrollToBottomDeferred();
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

void OverlayWindow::onSoftError(const QString &message) {
  showNotice(message);
}

void OverlayWindow::onFatalError(const QString &message) {
  showNotice(message);
  onIncomingEvent();
}

void OverlayWindow::syncPlatformState(bool restartFade, bool forceReposition, bool focusRequested) {
  OverlayOutputs out = state_.outputs();
  if (previewMode_) {
    out.visible = previewVisible_;
    out.interactive = false;
    out.wantsKeyboard = false;
    out.runFadeTimer = false;
  }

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

  const bool isWayland = QGuiApplication::platformName().contains(QLatin1String("wayland"));
  const bool usesQtHover = !platform_->handlesNativeHover();
  const bool visibilityChanged = (out.visible != lastVisible_);
  if (visibilityChanged) {
    if (out.visible) {
      if (usesQtHover) {
        // On X11/offscreen, ignore any synchronous Enter dispatched inside setVisibleAndPosition
        // while mapping; on Wayland, wait for the map-grace window after first paint rather than
        // querying QCursor::pos() (which is stale / (0, 0) on Wayland).
        ignoreHoverUntilLeave_ = !isWayland;
        awaitingFirstPaint_ = isWayland;
        mapGraceActive_ = isWayland;
        showTimer_.start();
      }
    } else {
      ignoreHoverUntilLeave_ = false;
      awaitingFirstPaint_ = false;
      mapGraceActive_ = false;
      showTimer_.invalidate();
    }
  }
  setAttribute(Qt::WA_ShowWithoutActivating, !out.wantsKeyboard);

  const bool showInput = !previewMode_ && (out.wantsKeyboard || (out.visible && state_.hovering()));
  const bool inputVisibilityChanged = (inputBar_->isVisible() != showInput);
  if (out.visible && inputVisibilityChanged) {
    inputBar_->setVisible(showInput);
  }

  auto applyInteractive = [&]() {
    if (out.interactive != lastInteractive_) {
      logMsg(QStringLiteral("layer"), QStringLiteral("INTERACTIVE -> %1").arg(out.interactive));
      lastInteractive_ = out.interactive;
    }
    platform_->setInteractive(this, out.interactive);
  };

  if (out.visible) {
    applyInteractive();
  }

  if (visibilityChanged || (out.visible && forceReposition)) {
    logMsg(QStringLiteral("layer"),
           QStringLiteral("LAYER VISIBLE -> %1 (forceReposition=%2)")
               .arg(out.visible)
               .arg(forceReposition));
    platform_->setVisibleAndPosition(this, out.visible, currentLayout());
    lastVisible_ = out.visible;
    if (out.visible && usesQtHover) {
      if (!isWayland) {
        if (visibilityChanged || !state_.hovering()) {
          ignoreHoverUntilLeave_ = rect().contains(mapFromGlobal(QCursor::pos()));
        }
      } else if (!visibilityChanged && forceReposition && !state_.hovering()) {
        mapGraceActive_ = true;
        showTimer_.restart();
      }
    }
  }

  if (!out.visible) {
    applyInteractive();
  }

  const bool keyboardChanged = (out.wantsKeyboard != lastWantsKeyboard_);
  if (keyboardChanged) {
    logMsg(QStringLiteral("input"),
           QStringLiteral("INPUT CAPTURE -> %1").arg(out.wantsKeyboard ? QStringLiteral("ON (Exclusive)")
                                                                      : QStringLiteral("OFF (None)")));
    lastWantsKeyboard_ = out.wantsKeyboard;
  }

  if (!out.visible && inputVisibilityChanged) {
    inputBar_->setVisible(false);
  }
  if (out.visible && (visibilityChanged || forceReposition || inputVisibilityChanged) && stickToBottom_) {
    scrollToBottomDeferred();
  }

  if (out.wantsKeyboard) {
    if (keyboardChanged || visibilityChanged || (focusRequested && !isActiveWindow())) {
      platform_->setKeyboardFocus(this, true);
      activateWindow();
    }
    promptLabel_->setColor(QColor(0x38, 0xBD, 0xF8));
    inputEdit_->setStyleSheet(QStringLiteral(
        "QLineEdit { color: #F8FAFC; background: transparent; border: none; padding: 0px;"
        " selection-background-color: rgba(56, 189, 248, 120); }"));
    if ((keyboardChanged || visibilityChanged || focusRequested || isActiveWindow()) &&
        !inputEdit_->hasFocus()) {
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

void OverlayWindow::scrollToBottomNow() {
  if (autoScrolling_) return;
  autoScrolling_ = true;
  listView_->scrollToBottom();
  autoScrolling_ = false;
}

void OverlayWindow::scrollToBottomDeferred() {
  QMetaObject::invokeMethod(
      listView_,
      [this]() {
        if (!stickToBottom_) return;
        if (layout()) layout()->activate();
        listView_->doItemsLayout();
        scrollToBottomNow();
      },
      Qt::QueuedConnection);
}

void OverlayWindow::refreshFadeTimer() {
  if (previewMode_) return;
  if (state_.outputs().runFadeTimer) {
    fadeTimer_.start(cfg_.fadeTimeoutMs);
  }
}

void OverlayWindow::onPlatformHoverChanged(bool inside) {
  if (previewMode_ || !state_.outputs().visible) return;
  if (state_.hovering() == inside && !(!inside && state_.hoverSuppressed())) {
    return;
  }
  logMsg(QStringLiteral("hover"),
         QStringLiteral("platform hover -> %1 mode=%2")
             .arg(inside)
             .arg(QLatin1String(modeName(state_.mode()))));
  state_.onHoverChanged(inside);
  syncPlatformState();
}

} // namespace openchat
