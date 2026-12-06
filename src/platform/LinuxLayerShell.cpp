#include "PlatformOverlay.h"

#include "core/Log.h"
#include <LayerShellQt/Window>
#include <QEvent>
#include <QGuiApplication>
#include <QMargins>
#include <QRegion>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <algorithm>
#include <memory>

namespace openchat {

namespace {
class FocusReleaseHelper final : public QWidget {
public:
  explicit FocusReleaseHelper(QWidget *owner) : QWidget(nullptr) {
    setObjectName(QStringLiteral("FocusReleaseHelper"));
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFixedSize(1, 1);
    setMask(QRegion());
    createWinId();
    if (auto *ls = LayerShellQt::Window::get(windowHandle())) {
      ls->setScope(QStringLiteral("openchat-focus-release"));
      ls->setLayer(LayerShellQt::Window::LayerOverlay);
      LayerShellQt::Window::Anchors anchors = LayerShellQt::Window::AnchorTop;
      anchors |= LayerShellQt::Window::AnchorLeft;
      ls->setAnchors(anchors);
      ls->setExclusiveZone(-1);
      ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
#ifdef OPENCHAT_HAS_LAYERSHELL_ACTIVE_SCREEN
      ls->setWantsToBeOnActiveScreen(true);
#else
      ls->setScreenConfiguration(LayerShellQt::Window::ScreenFromCompositor);
#endif
    }
    fallbackTimer_.setSingleShot(true);
    QObject::connect(&fallbackTimer_, &QTimer::timeout, this, [this]() {
      logMsg(QStringLiteral("wayland"), QStringLiteral("FocusReleaseHelper fallback timeout -> hide"));
      hide();
    });
    Q_UNUSED(owner);
  }

  void triggerRelease() {
    if (auto *ls = LayerShellQt::Window::get(windowHandle())) {
      ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
    }
    show();
    fallbackTimer_.start(60);
  }

protected:
  bool event(QEvent *e) override {
    if (e->type() == QEvent::WindowActivate) {
      fallbackTimer_.stop();
      logMsg(QStringLiteral("wayland"), QStringLiteral("FocusReleaseHelper activated -> hiding immediately"));
      QTimer::singleShot(0, this, &QWidget::hide);
    }
    return QWidget::event(e);
  }

private:
  QTimer fallbackTimer_;
};
} // namespace

class LinuxLayerShellOverlay final : public PlatformOverlay {
public:
  void configure(QWidget *w, const OverlayLayout &layout) override {
    lastLayout_ = layout;
    w->setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    w->setAttribute(Qt::WA_TranslucentBackground, true);
    w->createWinId();
    focusHelper_ = std::make_unique<FocusReleaseHelper>(w);
    if (QWindow *wh = w->windowHandle()) {
      if (auto *ls = LayerShellQt::Window::get(wh)) {
        ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
      }
      QObject::connect(wh, &QWindow::screenChanged, w, [this, w](QScreen *) {
        if (w->isVisible()) {
          applyLayerProps(w, lastLayout_);
        }
      });
    }
    applyLayerProps(w, layout);
  }

  void setVisibleAndPosition(QWidget *w, bool visible, const OverlayLayout &layout) override {
    lastLayout_ = layout;
    if (!visible) {
      logMsg(QStringLiteral("wayland"),
             QStringLiteral("setVisibleAndPosition(false) windowHandle=%1")
                 .arg(w->windowHandle() != nullptr));
      if (focusHelper_) focusHelper_->hide();
      w->hide();
      return;
    }
    applyLayerProps(w, layout);
    logMsg(QStringLiteral("wayland"),
           QStringLiteral("setVisibleAndPosition(true) size=%1x%2 windowHandle=%3")
               .arg(w->width())
               .arg(w->height())
               .arg(w->windowHandle() != nullptr));
    w->show();
  }

  void setInteractive(QWidget *w, bool interactive) override {
    if (interactive) {
      w->clearMask();
    } else {
      w->setMask(QRegion()); // empty wl_surface input region -> click-through
    }
  }

  void setKeyboardFocus(QWidget *w, bool wantFocus) override {
    auto *ls = LayerShellQt::Window::get(w->windowHandle());
    if (!ls) {
      logMsg(QStringLiteral("wayland"), QStringLiteral("setKeyboardFocus: LayerShellQt::Window::get is NULL"));
      return;
    }
    const auto target = wantFocus ? LayerShellQt::Window::KeyboardInteractivityExclusive
                                  : LayerShellQt::Window::KeyboardInteractivityNone;
    const bool wasExclusive =
        (ls->keyboardInteractivity() == LayerShellQt::Window::KeyboardInteractivityExclusive);

    if (ls->keyboardInteractivity() != target) {
      logMsg(QStringLiteral("wayland"),
             QStringLiteral("LayerShell keyboardInteractivity %1 -> %2 (visible=%3)")
                 .arg(static_cast<int>(ls->keyboardInteractivity()))
                 .arg(static_cast<int>(target))
                 .arg(w->isVisible()));
    }
    if (wantFocus && focusHelper_) {
      focusHelper_->hide();
    }
    ls->setKeyboardInteractivity(target);
    if (wantFocus) {
      w->activateWindow();
    }

    // Keep the visible overlay mapped (zero flicker) while briefly pulsing a 1x1 transparent
    // helper surface so Hyprland runs CLayerSurface::unmap() -> refocus() on the underlying app.
    if (wasExclusive && !wantFocus && w->isVisible() && focusHelper_) {
      logMsg(QStringLiteral("wayland"),
             QStringLiteral("pulsing 1x1 transparent focus helper to release Exclusive focus without flicker"));
      focusHelper_->triggerRelease();
    }
  }

private:
  void applyLayerProps(QWidget *w, const OverlayLayout &layout) {
    QScreen *scr = (w->windowHandle() && w->windowHandle()->screen())
        ? w->windowHandle()->screen()
        : QGuiApplication::primaryScreen();
    const QSize sz = scr ? scr->size() : QSize(1920, 1080);
    const int targetW = (layout.widthPercent >= 100 && layout.marginX > 0)
        ? std::max(100, sz.width() - 2 * layout.marginX)
        : sz.width() * layout.widthPercent / 100;
    const int targetH = sz.height() * layout.heightPercent / 100;

    w->setFixedHeight(targetH);
    if (layout.widthPercent < 100) {
      w->setFixedWidth(targetW);
    } else {
      w->setMinimumWidth(0);
      w->setMaximumWidth(QWIDGETSIZE_MAX);
      w->resize(targetW, targetH);
    }

    if (auto *ls = LayerShellQt::Window::get(w->windowHandle())) {
      ls->setScope(QStringLiteral("openchat-overlay"));
      ls->setLayer(LayerShellQt::Window::LayerOverlay);

      const bool isRight =
          (layout.corner == OverlayCorner::TopRight || layout.corner == OverlayCorner::BottomRight);
      const bool isBottom =
          (layout.corner == OverlayCorner::BottomLeft || layout.corner == OverlayCorner::BottomRight);

      LayerShellQt::Window::Anchors anchors =
          isBottom ? LayerShellQt::Window::AnchorBottom : LayerShellQt::Window::AnchorTop;
      anchors |= isRight ? LayerShellQt::Window::AnchorRight : LayerShellQt::Window::AnchorLeft;
      if (layout.widthPercent >= 100) {
        anchors |= isRight ? LayerShellQt::Window::AnchorLeft : LayerShellQt::Window::AnchorRight;
      }
      ls->setAnchors(anchors);

      const int leftM = (!isRight || layout.widthPercent >= 100) ? layout.marginX : 0;
      const int rightM = (isRight || layout.widthPercent >= 100) ? layout.marginX : 0;
      const int topM = isBottom ? 0 : layout.marginY;
      const int bottomM = isBottom ? layout.marginY : 0;
      ls->setMargins(QMargins(leftM, topM, rightM, bottomM));

      ls->setExclusiveZone(-1);
#ifdef OPENCHAT_HAS_LAYERSHELL_ACTIVE_SCREEN
      ls->setWantsToBeOnActiveScreen(true);
#else
      ls->setScreenConfiguration(LayerShellQt::Window::ScreenFromCompositor);
#endif
    }
  }

  OverlayLayout lastLayout_;
  std::unique_ptr<FocusReleaseHelper> focusHelper_;
};

std::unique_ptr<PlatformOverlay> createPlatformOverlay() {
  if (!QGuiApplication::platformName().contains(QLatin1String("wayland"))) {
    return createNoopOverlay();
  }
  return std::make_unique<LinuxLayerShellOverlay>();
}

} // namespace openchat
