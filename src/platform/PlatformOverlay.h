#pragma once

#include "core/Config.h"
#include <QString>
#include <functional>
#include <memory>

class QWidget;

namespace openchat {

struct OverlayLayout {
  OverlayCorner corner = OverlayCorner::TopLeft;
  int marginX = 0;
  int marginY = 0;
  int widthPercent = 100;
  int heightPercent = 40;

  bool operator==(const OverlayLayout &) const = default;
};

class PlatformOverlay {
public:
  virtual ~PlatformOverlay() = default;
  virtual void configure(QWidget *w, const OverlayLayout &layout) = 0;
  virtual void setVisibleAndPosition(QWidget *w, bool visible, const OverlayLayout &layout) = 0;
  virtual void setInteractive(QWidget *w, bool interactive) = 0;
  virtual void setKeyboardFocus(QWidget *w, bool wantFocus) = 0;
  virtual void setHoverCallback(std::function<void(bool inside)> onHoverChanged) {
    Q_UNUSED(onHoverChanged);
  }
  virtual bool handlesNativeHover() const { return false; }
  virtual bool registerGlobalHotkey(const QString &seq, std::function<void()> onTrigger) {
    Q_UNUSED(seq);
    Q_UNUSED(onTrigger);
    return false;
  }
  virtual void unregisterGlobalHotkey() {}
};

std::unique_ptr<PlatformOverlay> createNoopOverlay();
std::unique_ptr<PlatformOverlay> createPlatformOverlay();
void configureHeadlessApplication();

} // namespace openchat
