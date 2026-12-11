#include "OverlayWindow.h"

#include "MessageDelegate.h"
#include "core/Log.h"
#include "core/Protocol.h"
#include "core/SessionModel.h"
#include "net/ChatClient.h"
#include <QAction>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDesktopServices>
#include <QFontMetrics>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListView>
#include <QMenu>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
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

  void setBackdrop(const QColor &bgColor, qreal bgOpacity) {
    const QColor nextBg = bgColor.isValid() ? bgColor : QColor(12, 15, 22);
    const qreal nextOpacity = std::clamp(bgOpacity, 0.0, 1.0);
    if (bgColor_ == nextBg && qFuzzyCompare(bgOpacity_, nextOpacity)) return;
    bgColor_ = nextBg;
    bgOpacity_ = nextOpacity;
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
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QFont f = font();
    const QFontMetrics fm(f);
    const qreal y = (height() - fm.height()) / 2.0;
    const QPointF origin(2.0, y);

    const bool lightBackdrop = (bgOpacity_ >= 0.45 && bgColor_.lightness() > 160);
    const qreal transparentFactor = std::clamp((0.35 - bgOpacity_) / 0.35, 0.0, 1.0);
    const qreal strokeWidth = 2.4 * transparentFactor;
    const int strokeAlpha = qRound(235.0 * transparentFactor);

    QTextCharFormat fillFmt;
    fillFmt.setForeground(color_);

    auto drawPass = [&](const QTextCharFormat &fmt, const QPointF &pos) {
      QTextLayout layout(text_, f);
      layout.setFormats({{0, static_cast<int>(text_.size()), fmt}});
      layout.beginLayout();
      QTextLine line = layout.createLine();
      if (line.isValid()) {
        line.setPosition(QPointF(0.0, 0.0));
      }
      layout.endLayout();
      layout.draw(&p, pos);
    };

    if (strokeWidth > 0.05 && strokeAlpha > 0) {
      QColor stroke = strokeColorFor(color_);
      stroke.setAlpha(strokeAlpha);
      QTextCharFormat strokeFmt;
      strokeFmt.setForeground(stroke);
      strokeFmt.setTextOutline(QPen(stroke, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      drawPass(strokeFmt, origin);
    } else if (!lightBackdrop) {
      const int shadowAlpha = qRound(std::clamp(110.0 * (1.0 - bgOpacity_ * 0.75), 24.0, 110.0));
      QTextCharFormat shadowFmt;
      shadowFmt.setForeground(QColor(0, 0, 0, shadowAlpha));
      drawPass(shadowFmt, origin + QPointF(0.0, 1.0));
    }
    drawPass(fillFmt, origin);
  }

private:
  QString text_;
  QColor color_{0xF8, 0xFA, 0xFC};
  QColor bgColor_{12, 15, 22};
  qreal bgOpacity_ = 0.55;
};

class OverlayInputEdit final : public QLineEdit {
public:
  explicit OverlayInputEdit(QWidget *parent = nullptr) : QLineEdit(parent) {
    setFrame(false);
    // Allow >1000 UTF-16 code units through QLineEdit so paste handlers can enforce UCS-4
    // code-point limits cleanly and warn when excess text is truncated.
    setMaxLength(32767);
  }

  std::function<void()> onTruncated;
  std::function<void(bool)> onContextMenuOpenChanged;

  void pasteFromClipboard(QClipboard::Mode mode) {
    const QClipboard *cb = QGuiApplication::clipboard();
    if (!cb) return;
    QString clean = cb->text(mode);
    if (clean.isEmpty()) return;
    clean.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
    clean.replace(QLatin1Char('\r'), QLatin1Char(' '));
    clean.replace(QLatin1Char('\n'), QLatin1Char(' '));

    const int availCp = availableCodePoints();
    bool truncated = false;
    const QString toInsert = truncateToCodePoints(clean, availCp, &truncated);
    if (!toInsert.isEmpty() || selectionLength() > 0) {
      insert(toInsert);
    }
    if (truncated && onTruncated) {
      onTruncated();
    }
  }

protected:
  void keyPressEvent(QKeyEvent *e) override {
    if (e->matches(QKeySequence::Paste)) {
      pasteFromClipboard(QClipboard::Clipboard);
      e->accept();
      return;
    }
    const bool hasShortcutMod =
        (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != 0;
    const QString keyText = e->text();
    const bool isPrintableInsert = !hasShortcutMod && !keyText.isEmpty() &&
        keyText.at(0).unicode() >= 0x20 && keyText.at(0).unicode() != 0x7f;
    if (isPrintableInsert) {
      const int availCp = availableCodePoints();
      if (availCp <= 0 || countCodePoints(keyText) > availCp) {
        e->accept();
        return;
      }
    }
    QLineEdit::keyPressEvent(e);
  }

  void mouseReleaseEvent(QMouseEvent *e) override {
    const QClipboard *cb = QGuiApplication::clipboard();
    if (e->button() == Qt::MiddleButton && cb && cb->supportsSelection()) {
      const int pos = cursorPositionAt(e->position().toPoint());
      if (pos >= 0) {
        setCursorPosition(pos);
      }
      pasteFromClipboard(QClipboard::Selection);
      e->accept();
      return;
    }
    QLineEdit::mouseReleaseEvent(e);
  }

  void contextMenuEvent(QContextMenuEvent *e) override {
    QMenu *menu = createStandardContextMenu();
    if (!menu) return;
    for (QAction *act : menu->actions()) {
      QString label = act->text();
      label.remove(QLatin1Char('&'));
      if (act->shortcuts().contains(QKeySequence::Paste) ||
          label.startsWith(QLatin1String("Paste"), Qt::CaseInsensitive)) {
        act->disconnect();
        connect(act, &QAction::triggered, this, [this]() { pasteFromClipboard(QClipboard::Clipboard); });
      }
    }
    if (onContextMenuOpenChanged) onContextMenuOpenChanged(true);
    menu->exec(e->globalPos());
    delete menu;
    if (onContextMenuOpenChanged) onContextMenuOpenChanged(false);
  }

private:
  int availableCodePoints() const {
    const QString cur = text();
    const int selStart = selectionStart();
    const int selLen = selectionLength();
    const QString nonSelected = (selStart >= 0 && selLen > 0)
        ? cur.left(selStart) + cur.mid(selStart + selLen)
        : cur;
    return std::max(0, kMaxBodyCodePoints - countCodePoints(nonSelected));
  }
};

namespace {
constexpr qreal kOverlayCornerRadius = 12.0;

QPainterPath buildRoundedCornerPath(const QRectF &r, qreal tl, qreal tr, qreal br, qreal bl) {
  QPainterPath path;
  path.moveTo(r.left() + tl, r.top());
  path.lineTo(r.right() - tr, r.top());
  if (tr > 0.0) {
    path.arcTo(QRectF(r.right() - 2.0 * tr, r.top(), 2.0 * tr, 2.0 * tr), 90.0, -90.0);
  }
  path.lineTo(r.right(), r.bottom() - br);
  if (br > 0.0) {
    path.arcTo(QRectF(r.right() - 2.0 * br, r.bottom() - 2.0 * br, 2.0 * br, 2.0 * br), 0.0, -90.0);
  }
  path.lineTo(r.left() + bl, r.bottom());
  if (bl > 0.0) {
    path.arcTo(QRectF(r.left(), r.bottom() - 2.0 * bl, 2.0 * bl, 2.0 * bl), -90.0, -90.0);
  }
  path.lineTo(r.left(), r.top() + tl);
  if (tl > 0.0) {
    path.arcTo(QRectF(r.left(), r.top(), 2.0 * tl, 2.0 * tl), 180.0, -90.0);
  }
  path.closeSubpath();
  return path;
}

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

  linkOpener_ = [](const QUrl &url) {
    if (url.isValid() && (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))) {
      QDesktopServices::openUrl(url);
    }
  };

  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(6, 10, 6, 10);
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
  noticeLabel_->setObjectName(QStringLiteral("NoticeLabel"));
  noticeLabel_->setTextFormat(Qt::PlainText);
  noticeLabel_->setWordWrap(true);
  noticeLabel_->setVisible(false);
  root->addWidget(noticeLabel_);

  inputBar_ = new QWidget(this);
  inputBar_->setAttribute(Qt::WA_TranslucentBackground, true);
  inputBar_->setVisible(false);

  auto *bottomBar = new QHBoxLayout(inputBar_);
  bottomBar->setContentsMargins(14, 6, 14, 2);
  bottomBar->setSpacing(6);

  promptLabel_ = new OutlinedLabel(inputBar_);
  promptLabel_->setText(QStringLiteral(">"));
  promptLabel_->setBold(true);
  promptLabel_->setColor(QColor(0x60, 0xA5, 0xFA));

  inputEdit_ = new OverlayInputEdit(inputBar_);
  inputEdit_->onTruncated = [this]() {
    showNotice(QStringLiteral("Input limited to %1 characters; excess pasted text was truncated")
                   .arg(kMaxBodyCodePoints),
               true);
  };
  inputEdit_->onContextMenuOpenChanged = [this](bool open) {
    contextMenuOpen_ = open;
    syncPlatformState(!open);
  };
  inputShadow_ = new QGraphicsDropShadowEffect(inputEdit_);
  inputShadow_->setBlurRadius(3.0);
  inputShadow_->setOffset(0.0, 1.0);
  inputShadow_->setColor(QColor(0, 0, 0, 220));
  inputEdit_->setGraphicsEffect(inputShadow_);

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
  connect(inputEdit_, &QLineEdit::textEdited, this, [this](const QString &text) {
    refreshFadeTimer();
    if (enforcingInputLimit_) return;
    if (countCodePoints(text) > kMaxBodyCodePoints) {
      enforcingInputLimit_ = true;
      const int cursor = inputEdit_->cursorPosition();
      bool truncated = false;
      const QString clamped = truncateToCodePoints(text, kMaxBodyCodePoints, &truncated);
      inputEdit_->setText(clamped);
      inputEdit_->setCursorPosition(std::min(cursor, static_cast<int>(clamped.size())));
      enforcingInputLimit_ = false;
      if (truncated) {
        showNotice(QStringLiteral("Input limited to %1 characters; excess text was truncated")
                       .arg(kMaxBodyCodePoints),
                   true);
      }
    }
  });

  auto *scrollBar = listView_->verticalScrollBar();
  connect(scrollBar, &QScrollBar::valueChanged, this, [this](int) {
    if (!autoScrolling_) {
      auto *bar = listView_->verticalScrollBar();
      stickToBottom_ = (bar->value() >= bar->maximum() - 4);
    }
    if (lastViewportMousePos_.x() >= 0 && lastViewportMousePos_.y() >= 0) {
      updateListHover(lastViewportMousePos_);
    }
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
  connect(model_, &QAbstractItemModel::rowsRemoved, this, [this](const QModelIndex &, int first, int) {
    if (first == 0 && model_->rowCount() > 0) {
      listView_->doItemsLayout();
    }
    if (lastViewportMousePos_.x() >= 0 && lastViewportMousePos_.y() >= 0) {
      updateListHover(lastViewportMousePos_);
    }
  });
  connect(model_, &QAbstractItemModel::modelReset, this, [this]() {
    clearListHover();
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

void OverlayWindow::setLinkOpener(LinkOpener opener) {
  linkOpener_ = std::move(opener);
}

void OverlayWindow::applyConfig(const Config &cfg) {
  const OverlayLayout oldLayout = currentLayout();
  const int oldFontSizePt = cfg_.fontSizePt;
  cfg_ = cfg;
  const bool layoutChanged = (currentLayout() != oldLayout);
  const bool currentlyVisible = previewMode_ ? previewVisible_ : state_.outputs().visible;

  QColor bgColor(cfg_.bgColor.trimmed());
  if (!bgColor.isValid()) {
    bgColor = QColor(12, 15, 22);
  }
  delegate_->setFontSizePt(cfg_.fontSizePt);
  delegate_->setBackdrop(bgColor, cfg_.bgOpacity);
  promptLabel_->setBackdrop(bgColor, cfg_.bgOpacity);

  QFont listFont = listView_->font();
  listFont.setPointSize(cfg_.fontSizePt);
  listView_->setFont(listFont);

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
  const qreal clampedOpacity = std::clamp(cfg_.bgOpacity, 0.0, 1.0);
  int alpha = qRound(clampedOpacity * 255.0);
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

  const OverlayLayout layout = currentLayout();
  const bool isRight =
      (layout.corner == OverlayCorner::TopRight || layout.corner == OverlayCorner::BottomRight);
  const bool isBottom =
      (layout.corner == OverlayCorner::BottomLeft || layout.corner == OverlayCorner::BottomRight);

  const bool touchTop = (!isBottom && layout.marginY == 0);
  const bool touchBottom = (isBottom && layout.marginY == 0);
  const bool touchLeft = ((!isRight || layout.widthPercent >= 100) && layout.marginX == 0);
  const bool touchRight = ((isRight || layout.widthPercent >= 100) && layout.marginX == 0);

  const qreal maxR = std::min<qreal>(kOverlayCornerRadius, std::min(width(), height()) / 2.0);
  const qreal rTL = (touchTop || touchLeft) ? 0.0 : maxR;
  const qreal rTR = (touchTop || touchRight) ? 0.0 : maxR;
  const qreal rBR = (touchBottom || touchRight) ? 0.0 : maxR;
  const qreal rBL = (touchBottom || touchLeft) ? 0.0 : maxR;

  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);

  const QRectF fullRect(rect());
  const QPainterPath fillPath = buildRoundedCornerPath(fullRect, rTL, rTR, rBR, rBL);

  QColor topBg = (bg.lightness() > 160) ? bg.lighter(104) : bg.lighter(115);
  topBg.setAlpha(alpha);
  QLinearGradient sheen(fullRect.topLeft(), fullRect.bottomLeft());
  sheen.setColorAt(0.0, topBg);
  sheen.setColorAt(0.45, bg);
  sheen.setColorAt(1.0, bg);
  p.fillPath(fillPath, sheen);

  const bool isLight = (bg.lightness() > 160);
  const int borderChannel = isLight ? 0 : 255;
  const int borderAlpha = qMin(isLight ? 36 : 30, qRound((isLight ? 38.0 : 34.0) * clampedOpacity));
  if (borderAlpha <= 0) return;

  p.setPen(QPen(QColor(borderChannel, borderChannel, borderChannel, borderAlpha), 1.0));
  const QRectF br = fullRect.adjusted(0.5, 0.5, -0.5, -0.5);
  if (!touchTop && !touchBottom && !touchLeft && !touchRight) {
    p.drawPath(buildRoundedCornerPath(br, rTL, rTR, rBR, rBL));
    return;
  }

  QPainterPath edgePath;
  if (!touchTop) {
    edgePath.moveTo(br.left() + rTL, br.top());
    edgePath.lineTo(br.right() - rTR, br.top());
  }
  if (rTR > 0.0) {
    edgePath.moveTo(br.right() - rTR, br.top());
    edgePath.arcTo(QRectF(br.right() - 2.0 * rTR, br.top(), 2.0 * rTR, 2.0 * rTR), 90.0, -90.0);
  }
  if (!touchRight) {
    edgePath.moveTo(br.right(), br.top() + rTR);
    edgePath.lineTo(br.right(), br.bottom() - rBR);
  }
  if (rBR > 0.0) {
    edgePath.moveTo(br.right(), br.bottom() - rBR);
    edgePath.arcTo(QRectF(br.right() - 2.0 * rBR, br.bottom() - 2.0 * rBR, 2.0 * rBR, 2.0 * rBR), 0.0, -90.0);
  }
  if (!touchBottom) {
    edgePath.moveTo(br.right() - rBR, br.bottom());
    edgePath.lineTo(br.left() + rBL, br.bottom());
  }
  if (rBL > 0.0) {
    edgePath.moveTo(br.left() + rBL, br.bottom());
    edgePath.arcTo(QRectF(br.left(), br.bottom() - 2.0 * rBL, 2.0 * rBL, 2.0 * rBL), -90.0, -90.0);
  }
  if (!touchLeft) {
    edgePath.moveTo(br.left(), br.bottom() - rBL);
    edgePath.lineTo(br.left(), br.top() + rTL);
  }
  if (rTL > 0.0) {
    edgePath.moveTo(br.left(), br.top() + rTL);
    edgePath.arcTo(QRectF(br.left(), br.top(), 2.0 * rTL, 2.0 * rTL), 180.0, -90.0);
  }
  p.drawPath(edgePath);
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
  if (watched == listView_->viewport()) {
    if (t == QEvent::MouseMove) {
      auto *me = static_cast<QMouseEvent *>(event);
      lastViewportMousePos_ = me->position().toPoint();
      updateListHover(lastViewportMousePos_);
    } else if (t == QEvent::Leave) {
      lastViewportMousePos_ = QPoint(-1, -1);
      clearListHover();
    } else if (t == QEvent::MouseButtonPress) {
      auto *me = static_cast<QMouseEvent *>(event);
      if (me->button() == Qt::LeftButton) {
        const QPoint pos = me->position().toPoint();
        const QModelIndex idx = listView_->indexAt(pos);
        pressedCopyRow_ = QPersistentModelIndex();
        pressedLinkRow_ = QPersistentModelIndex();
        pressedLinkStart_ = -1;
        pressedLinkLength_ = 0;
        pressedLinkUrl_ = QUrl();
        pressPos_ = pos;
        if (idx.isValid()) {
          const QRect itemRect = listView_->visualRect(idx);
          if (!copyTextForIndex(idx).isEmpty() &&
              delegate_->copyButtonRect(idx, itemRect).contains(pos)) {
            pressedCopyRow_ = QPersistentModelIndex(idx);
            return true;
          }
          if (const auto link = delegate_->linkAt(idx, viewOptionForRow(idx), pos)) {
            pressedLinkRow_ = QPersistentModelIndex(idx);
            pressedLinkStart_ = link->start;
            pressedLinkLength_ = link->length;
            pressedLinkUrl_ = link->url;
            return true;
          }
        }
      }
    } else if (t == QEvent::MouseButtonRelease) {
      auto *me = static_cast<QMouseEvent *>(event);
      if (me->button() == Qt::LeftButton) {
        const QPoint pos = me->position().toPoint();
        const bool withinClick = ((pos - pressPos_).manhattanLength() <= 6);
        const QModelIndex idx = listView_->indexAt(pos);

        const QPersistentModelIndex copyRow = pressedCopyRow_;
        const QPersistentModelIndex linkRow = pressedLinkRow_;
        const int linkStart = pressedLinkStart_;
        const int linkLen = pressedLinkLength_;
        const QUrl linkUrl = pressedLinkUrl_;

        pressedCopyRow_ = QPersistentModelIndex();
        pressedLinkRow_ = QPersistentModelIndex();
        pressedLinkStart_ = -1;
        pressedLinkLength_ = 0;
        pressedLinkUrl_ = QUrl();

        if (withinClick && idx.isValid()) {
          if (copyRow.isValid() && idx == copyRow &&
              delegate_->copyButtonRect(idx, listView_->visualRect(idx)).contains(pos)) {
            const QString text = copyTextForIndex(idx);
            if (!text.isEmpty()) {
              copyTextToClipboard(text, QStringLiteral("Message copied"));
            }
            return true;
          }
          if (linkRow.isValid() && idx == linkRow && linkUrl.isValid()) {
            if (const auto hit = delegate_->linkAt(idx, viewOptionForRow(idx), pos)) {
              if (hit->start == linkStart && hit->length == linkLen && hit->url == linkUrl) {
                openLink(linkUrl);
                return true;
              }
            }
          }
        }
      }
    } else if (t == QEvent::ContextMenu) {
      auto *ce = static_cast<QContextMenuEvent *>(event);
      showMessageContextMenu(ce->pos(), ce->globalPos());
      return true;
    }
  }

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
      clearListHover();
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
    showNotice(localErr, true);
  }
}

void OverlayWindow::onFadeTimeout() {
  if (contextMenuOpen_) return;
  logMsg(QStringLiteral("timer"),
         QStringLiteral("FADE TIMER EXPIRED (mode=%1 hovering=%2)")
             .arg(QLatin1String(modeName(state_.mode())))
             .arg(state_.hovering()));
  state_.onFadeTimerExpired();
  syncPlatformState();
}

void OverlayWindow::onSoftError(const QString &message) {
  showNotice(message, true);
}

void OverlayWindow::onFatalError(const QString &message) {
  showNotice(message, true);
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
      lastViewportMousePos_ = QPoint(-1, -1);
      clearListHover();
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

  QColor bg(cfg_.bgColor.trimmed());
  if (!bg.isValid()) {
    bg = QColor(12, 15, 22);
  }
  const bool lightBackdrop = (cfg_.bgOpacity >= 0.45 && bg.lightness() > 160);
  if (inputShadow_) {
    inputShadow_->setEnabled(cfg_.bgOpacity < 0.35);
  }

  if (out.wantsKeyboard) {
    if (keyboardChanged || visibilityChanged || (focusRequested && !isActiveWindow())) {
      platform_->setKeyboardFocus(this, true);
      activateWindow();
    }
    promptLabel_->setColor(lightBackdrop ? QColor(0x25, 0x63, 0xEB) : QColor(0x60, 0xA5, 0xFA));
    inputEdit_->setStyleSheet(lightBackdrop
        ? QStringLiteral(
              "QLineEdit { color: #0F172A; background: transparent; border: none; padding: 0px;"
              " selection-background-color: rgba(37, 99, 235, 90); }")
        : QStringLiteral(
              "QLineEdit { color: #E4E4E7; background: transparent; border: none; padding: 0px;"
              " selection-background-color: rgba(96, 165, 250, 110); }"));
    if ((keyboardChanged || visibilityChanged || focusRequested || isActiveWindow()) &&
        !inputEdit_->hasFocus()) {
      inputEdit_->setFocus(Qt::OtherFocusReason);
    }
  } else {
    if (inputEdit_->hasFocus()) inputEdit_->clearFocus();
    if (keyboardChanged || visibilityChanged) {
      platform_->setKeyboardFocus(this, false);
    }
    promptLabel_->setColor(lightBackdrop ? QColor(0x64, 0x74, 0x8B) : QColor(0x71, 0x71, 0x7A));
    inputEdit_->setStyleSheet(lightBackdrop
        ? QStringLiteral(
              "QLineEdit { color: rgba(15, 23, 42, 185); background: transparent; border: none; padding: 0px; }")
        : QStringLiteral(
              "QLineEdit { color: rgba(228, 228, 231, 175); background: transparent; border: none; padding: 0px; }"));
  }

  if (out.runFadeTimer && !contextMenuOpen_) {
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

void OverlayWindow::showNotice(const QString &text, bool isError) {
  noticeLabel_->setStyleSheet(isError
      ? QStringLiteral(
            "color: #FCA5A5; background: rgba(127, 29, 29, 200); padding: 4px 10px;"
            " border-radius: 6px; font-size: 11px;")
      : QStringLiteral(
            "color: #E2E8F0; background: rgba(30, 41, 59, 215);"
            " border: 1px solid rgba(255, 255, 255, 28);"
            " padding: 4px 10px; border-radius: 6px; font-size: 11px;"));
  noticeLabel_->setText(text);
  noticeLabel_->setVisible(true);
  noticeTimer_.start(isError ? 4000 : 1800);
  if (stickToBottom_) {
    scrollToBottomDeferred();
  }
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
  if (state_.outputs().runFadeTimer && !contextMenuOpen_) {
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
  if (!inside) {
    lastViewportMousePos_ = QPoint(-1, -1);
    clearListHover();
  }
  state_.onHoverChanged(inside);
  syncPlatformState();
}

QStyleOptionViewItem OverlayWindow::viewOptionForRow(const QModelIndex &index) const {
  QStyleOptionViewItem opt;
  opt.font = listView_->font();
  opt.rect = listView_->visualRect(index);
  opt.widget = listView_;
  return opt;
}

void OverlayWindow::updateListHover(const QPoint &viewportPos) {
  if (previewMode_ || !listView_ || viewportPos.x() < 0 || viewportPos.y() < 0) {
    clearListHover();
    return;
  }
  const QModelIndex idx = listView_->indexAt(viewportPos);
  bool overCopy = false;
  QModelIndex linkRow;
  int linkStart = -1;
  int linkLength = 0;

  if (idx.isValid()) {
    const QRect itemRect = listView_->visualRect(idx);
    overCopy = !copyTextForIndex(idx).isEmpty() &&
               delegate_->copyButtonRect(idx, itemRect).contains(viewportPos);
    if (!overCopy) {
      if (const auto link = delegate_->linkAt(idx, viewOptionForRow(idx), viewportPos)) {
        linkRow = idx;
        linkStart = link->start;
        linkLength = link->length;
      }
    }
  }

  const QModelIndex oldRow = delegate_->hoveredRow();
  const QModelIndex oldLinkRow = delegate_->hoveredLinkRow();
  const bool changed = (oldRow != idx ||
                        delegate_->isCopyButtonHovered() != overCopy ||
                        oldLinkRow != linkRow ||
                        delegate_->hoveredLinkStart() != linkStart ||
                        delegate_->hoveredLinkLength() != linkLength);
  if (!changed) return;

  delegate_->setHoverState(idx, overCopy, linkRow, linkStart, linkLength);
  if (overCopy || linkRow.isValid()) {
    listView_->viewport()->setCursor(Qt::PointingHandCursor);
  } else {
    listView_->viewport()->unsetCursor();
  }

  if (oldRow.isValid()) listView_->update(oldRow);
  if (oldLinkRow.isValid() && oldLinkRow != oldRow) listView_->update(oldLinkRow);
  if (idx.isValid() && idx != oldRow && idx != oldLinkRow) listView_->update(idx);
}

void OverlayWindow::clearListHover() {
  if (!delegate_ || !listView_) return;
  const QModelIndex oldRow = delegate_->hoveredRow();
  const QModelIndex oldLinkRow = delegate_->hoveredLinkRow();
  if (!oldRow.isValid() && !oldLinkRow.isValid()) {
    listView_->viewport()->unsetCursor();
    return;
  }
  delegate_->clearHoverState();
  listView_->viewport()->unsetCursor();
  if (oldRow.isValid()) listView_->update(oldRow);
  if (oldLinkRow.isValid() && oldLinkRow != oldRow) listView_->update(oldLinkRow);
}

void OverlayWindow::copyTextToClipboard(const QString &text, const QString &noticeText) {
  if (auto *cb = QGuiApplication::clipboard()) {
    cb->setText(text, QClipboard::Clipboard);
  }
  showNotice(noticeText, false);
}

void OverlayWindow::openLink(const QUrl &url) {
  if (!url.isValid()) return;
  logMsg(QStringLiteral("overlay"), QStringLiteral("opening link: %1").arg(url.toString()));
  emit linkActivated(url);
  if (linkOpener_) {
    linkOpener_(url);
  }
}

void OverlayWindow::showMessageContextMenu(const QPoint &viewportPos, const QPoint &globalPos) {
  if (previewMode_ || !listView_) return;
  const QModelIndex idx = listView_->indexAt(viewportPos);
  if (!idx.isValid()) return;

  const QString msgText = copyTextForIndex(idx);
  if (msgText.isEmpty()) return;

  updateListHover(viewportPos);
  const auto hitLink = delegate_->linkAt(idx, viewOptionForRow(idx), viewportPos);

  QMenu menu(listView_->viewport());
  menu.setStyleSheet(QStringLiteral(
      "QMenu { background-color: #141821; color: #E4E4E7; border: 1px solid rgba(255,255,255,32);"
      " border-radius: 8px; padding: 4px; font-size: 12px; }"
      "QMenu::item { padding: 6px 14px; border-radius: 5px; }"
      "QMenu::item:selected { background-color: rgba(96, 165, 250, 45); color: #F8FAFC; }"
      "QMenu::separator { height: 1px; background: rgba(255,255,255,22); margin: 4px 8px; }"));

  QAction *copyMsgAct = menu.addAction(QStringLiteral("Copy Message"));
  QAction *copyLineAct = nullptr;
  if (idx.data(SessionModel::KindRole).toString() == QLatin1String("msg")) {
    copyLineAct = menu.addAction(QStringLiteral("Copy with Sender"));
  }
  QAction *openLinkAct = nullptr;
  QAction *copyLinkAct = nullptr;
  if (hitLink) {
    menu.addSeparator();
    openLinkAct = menu.addAction(QStringLiteral("Open Link"));
    copyLinkAct = menu.addAction(QStringLiteral("Copy Link"));
  }

  contextMenuOpen_ = true;
  syncPlatformState();
  QAction *chosen = menu.exec(globalPos);
  contextMenuOpen_ = false;
  syncPlatformState(true);

  if (chosen == copyMsgAct) {
    copyTextToClipboard(msgText, QStringLiteral("Message copied"));
  } else if (copyLineAct && chosen == copyLineAct) {
    copyTextToClipboard(copyFullLineForIndex(idx), QStringLiteral("Message line copied"));
  } else if (openLinkAct && chosen == openLinkAct && hitLink) {
    openLink(hitLink->url);
  } else if (copyLinkAct && chosen == copyLinkAct && hitLink) {
    copyTextToClipboard(hitLink->url.toString(), QStringLiteral("Link copied"));
  }
}

} // namespace openchat
