#include "PlatformOverlay.h"

#include <QCursor>
#include <QGuiApplication>
#include <QRegion>
#include <QScreen>
#include <QWidget>
#include <QWindow>
#include <algorithm>

namespace openchat {

class NoopOverlay final : public PlatformOverlay {
public:
  void configure(QWidget *w, const OverlayLayout &layout) override {
    w->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    w->setAttribute(Qt::WA_TranslucentBackground, true);
    w->setAttribute(Qt::WA_X11DoNotAcceptFocus, true);
    applyGeometry(w, layout);
  }

  void setVisibleAndPosition(QWidget *w, bool visible, const OverlayLayout &layout) override {
    if (!visible) {
      w->hide();
      return;
    }
    applyGeometry(w, layout);
    w->show();
    applyGeometry(w, layout);
  }

  void setInteractive(QWidget *w, bool interactive) override {
    if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
      if (interactive) w->clearMask();
      else w->setMask(QRegion());
      return;
    }
    w->setAttribute(Qt::WA_TransparentForMouseEvents, !interactive);
    if (QWindow *wh = w->windowHandle()) {
      wh->setFlag(Qt::WindowTransparentForInput, !interactive);
    }
  }

  void setKeyboardFocus(QWidget *w, bool wantFocus) override {
    w->setAttribute(Qt::WA_X11DoNotAcceptFocus, !wantFocus);
    if (wantFocus) {
      w->raise();
      w->activateWindow();
    }
  }

private:
  static void applyGeometry(QWidget *w, const OverlayLayout &layout) {
    QScreen *scr = QGuiApplication::screenAt(QCursor::pos());
    if (!scr && w->windowHandle()) {
      scr = w->windowHandle()->screen();
    }
    if (!scr) {
      scr = QGuiApplication::primaryScreen();
    }
    const QRect avail = scr ? scr->geometry() : QRect(0, 0, 1920, 1080);
    const int targetW = (layout.widthPercent >= 100 && layout.marginX > 0)
        ? std::max(100, avail.width() - 2 * layout.marginX)
        : avail.width() * layout.widthPercent / 100;
    const int targetH = avail.height() * layout.heightPercent / 100;

    const bool isRight =
        (layout.corner == OverlayCorner::TopRight || layout.corner == OverlayCorner::BottomRight);
    const bool isBottom =
        (layout.corner == OverlayCorner::BottomLeft || layout.corner == OverlayCorner::BottomRight);

    const int x = isRight ? (avail.x() + avail.width() - targetW - layout.marginX)
                          : (avail.x() + layout.marginX);
    const int y = isBottom ? (avail.y() + avail.height() - targetH - layout.marginY)
                           : (avail.y() + layout.marginY);
    w->setGeometry(x, y, targetW, targetH);
  }
};

std::unique_ptr<PlatformOverlay> createNoopOverlay() {
  return std::make_unique<NoopOverlay>();
}

#if !defined(Q_OS_MACOS) && !defined(OPENCHAT_HAS_LAYERSHELL)
std::unique_ptr<PlatformOverlay> createPlatformOverlay() {
  return createNoopOverlay();
}
#endif

#if !defined(Q_OS_MACOS)
void configureHeadlessApplication() {}
#endif

} // namespace openchat
