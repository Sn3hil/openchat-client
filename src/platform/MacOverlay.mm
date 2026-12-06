#include "MacOverlay.h"

#include "core/Log.h"
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <QGuiApplication>
#include <QKeySequence>
#include <QWidget>
#include <QtMath>
#include <algorithm>
#include <unistd.h>

namespace openchat {

namespace {
std::function<void()> gHotkeyCb;
EventHotKeyRef gHotKeyRef = nullptr;
EventHandlerRef gHandlerRef = nullptr;

pascal OSStatus onCarbonHotKey(EventHandlerCallRef, EventRef theEvent, void *) {
  EventHotKeyID hkID{};
  GetEventParameter(theEvent, kEventParamDirectObject, typeEventHotKeyID, nullptr, sizeof(hkID), nullptr, &hkID);
  if (hkID.signature == 'OCHT' && hkID.id == 1 && gHotkeyCb) {
    auto cb = gHotkeyCb;
    dispatch_async(dispatch_get_main_queue(), ^{
      cb();
    });
  }
  return noErr;
}

bool toCarbonCombo(const QString &seqStr, UInt32 &keyCode, UInt32 &mods) {
  const QStringList parts = seqStr.split(QLatin1Char('+'), Qt::SkipEmptyParts);
  if (parts.isEmpty()) return false;

  mods = 0;
  QString keyToken;
  for (int i = 0; i < parts.size(); ++i) {
    const QString tok = parts[i].trimmed().toLower();
    if (i + 1 < parts.size()) {
      if (tok == QLatin1String("ctrl") || tok == QLatin1String("control")) mods |= controlKey;
      else if (tok == QLatin1String("shift")) mods |= shiftKey;
      else if (tok == QLatin1String("alt") || tok == QLatin1String("opt") || tok == QLatin1String("option")) {
        mods |= optionKey;
      } else if (tok == QLatin1String("cmd") || tok == QLatin1String("command") ||
                 tok == QLatin1String("meta") || tok == QLatin1String("super")) {
        mods |= cmdKey;
      } else {
        return false;
      }
    } else {
      keyToken = tok;
    }
  }

  if (keyToken == QLatin1String("return") || keyToken == QLatin1String("enter")) {
    keyCode = kVK_Return;
    return true;
  }
  if (keyToken == QLatin1String("space")) {
    keyCode = kVK_Space;
    return true;
  }
  if (keyToken == QLatin1String("tab")) {
    keyCode = kVK_Tab;
    return true;
  }
  if (keyToken == QLatin1String("escape") || keyToken == QLatin1String("esc")) {
    keyCode = kVK_Escape;
    return true;
  }
  if (keyToken == QLatin1String("backspace")) {
    keyCode = kVK_Delete;
    return true;
  }
  if (keyToken == QLatin1String("delete") || keyToken == QLatin1String("del")) {
    keyCode = kVK_ForwardDelete;
    return true;
  }
  if (keyToken == QLatin1String("up")) {
    keyCode = kVK_UpArrow;
    return true;
  }
  if (keyToken == QLatin1String("down")) {
    keyCode = kVK_DownArrow;
    return true;
  }
  if (keyToken == QLatin1String("left")) {
    keyCode = kVK_LeftArrow;
    return true;
  }
  if (keyToken == QLatin1String("right")) {
    keyCode = kVK_RightArrow;
    return true;
  }
  if (keyToken.size() == 1) {
    const QChar ch = keyToken[0];
    if (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) {
      static constexpr UInt32 kLetters[26] = {
          kVK_ANSI_A, kVK_ANSI_B, kVK_ANSI_C, kVK_ANSI_D, kVK_ANSI_E, kVK_ANSI_F, kVK_ANSI_G,
          kVK_ANSI_H, kVK_ANSI_I, kVK_ANSI_J, kVK_ANSI_K, kVK_ANSI_L, kVK_ANSI_M, kVK_ANSI_N,
          kVK_ANSI_O, kVK_ANSI_P, kVK_ANSI_Q, kVK_ANSI_R, kVK_ANSI_S, kVK_ANSI_T, kVK_ANSI_U,
          kVK_ANSI_V, kVK_ANSI_W, kVK_ANSI_X, kVK_ANSI_Y, kVK_ANSI_Z};
      keyCode = kLetters[ch.unicode() - 'a'];
      return true;
    }
    if (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) {
      static constexpr UInt32 kDigits[10] = {
          kVK_ANSI_0, kVK_ANSI_1, kVK_ANSI_2, kVK_ANSI_3, kVK_ANSI_4,
          kVK_ANSI_5, kVK_ANSI_6, kVK_ANSI_7, kVK_ANSI_8, kVK_ANSI_9};
      keyCode = kDigits[ch.unicode() - '0'];
      return true;
    }
    switch (ch.unicode()) {
      case '-': keyCode = kVK_ANSI_Minus; return true;
      case '=': keyCode = kVK_ANSI_Equal; return true;
      case '[': keyCode = kVK_ANSI_LeftBracket; return true;
      case ']': keyCode = kVK_ANSI_RightBracket; return true;
      case ';': keyCode = kVK_ANSI_Semicolon; return true;
      case '\'': keyCode = kVK_ANSI_Quote; return true;
      case ',': keyCode = kVK_ANSI_Comma; return true;
      case '.': keyCode = kVK_ANSI_Period; return true;
      case '/': keyCode = kVK_ANSI_Slash; return true;
      case '\\': keyCode = kVK_ANSI_Backslash; return true;
      case '`': keyCode = kVK_ANSI_Grave; return true;
      default: break;
    }
  }
  if (keyToken.startsWith(QLatin1Char('f'))) {
    bool ok = false;
    const int fn = keyToken.mid(1).toInt(&ok);
    static constexpr UInt32 kFKeys[12] = {
        kVK_F1, kVK_F2, kVK_F3, kVK_F4, kVK_F5, kVK_F6,
        kVK_F7, kVK_F8, kVK_F9, kVK_F10, kVK_F11, kVK_F12};
    if (ok && fn >= 1 && fn <= 12) {
      keyCode = kFKeys[fn - 1];
      return true;
    }
  }
  return false;
}

NSPanel *panelFor(QWidget *w) {
  w->winId();
  NSView *view = reinterpret_cast<NSView *>(w->winId());
  NSWindow *win = [view window];
  return [win isKindOfClass:[NSPanel class]] ? static_cast<NSPanel *>(win) : nil;
}

void applyPanelAttributes(NSPanel *p, bool wantFocus) {
  if (!p) return;
  if (wantFocus) {
    p.styleMask &= ~NSWindowStyleMaskNonactivatingPanel;
    p.becomesKeyOnlyIfNeeded = NO;
  } else {
    p.styleMask |= NSWindowStyleMaskNonactivatingPanel;
    p.becomesKeyOnlyIfNeeded = YES;
  }
  p.floatingPanel = YES;
  p.hidesOnDeactivate = NO;
  p.opaque = NO;
  p.backgroundColor = [NSColor clearColor];
  p.hasShadow = NO;
  p.level = NSScreenSaverWindowLevel;
  p.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                         NSWindowCollectionBehaviorFullScreenAuxiliary |
                         NSWindowCollectionBehaviorTransient |
                         NSWindowCollectionBehaviorIgnoresCycle;
}

NSScreen *focusedScreen() {
  if ([NSApp isActive]) {
    if (NSWindow *kw = [NSApp keyWindow]; kw && kw.screen) {
      return kw.screen;
    }
  }
  const NSPoint mouse = [NSEvent mouseLocation];
  for (NSScreen *scr in [NSScreen screens]) {
    if (NSPointInRect(mouse, scr.frame)) {
      return scr;
    }
  }
  if (NSScreen *main = [NSScreen mainScreen]) {
    return main;
  }
  return [[NSScreen screens] firstObject];
}

NSRect frameForLayout(const NSRect f, const OverlayLayout &layout) {
  const CGFloat targetW = (layout.widthPercent >= 100 && layout.marginX > 0)
      ? std::max<CGFloat>(100.0, f.size.width - 2.0 * layout.marginX)
      : f.size.width * (layout.widthPercent / 100.0);
  const CGFloat targetH = f.size.height * (layout.heightPercent / 100.0);

  const bool isRight =
      (layout.corner == OverlayCorner::TopRight || layout.corner == OverlayCorner::BottomRight);
  const bool isBottom =
      (layout.corner == OverlayCorner::BottomLeft || layout.corner == OverlayCorner::BottomRight);

  const CGFloat x = isRight ? (NSMaxX(f) - targetW - layout.marginX) : (f.origin.x + layout.marginX);
  const CGFloat y = isBottom ? (f.origin.y + layout.marginY) : (NSMaxY(f) - targetH - layout.marginY);
  return NSMakeRect(x, y, targetW, targetH);
}
} // namespace

class MacOverlay final : public PlatformOverlay {
public:
  ~MacOverlay() override { unregisterGlobalHotkey(); }

  void configure(QWidget *w, const OverlayLayout &layout) override {
    w->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    w->setAttribute(Qt::WA_TranslucentBackground, true);
    w->setAttribute(Qt::WA_MacAlwaysShowToolWindow, true);
    if (NSScreen *screen = focusedScreen()) {
      const NSRect target = frameForLayout(screen.frame, layout);
      w->resize(qRound(target.size.width), qRound(target.size.height));
    }
    if (NSPanel *p = panelFor(w)) {
      applyPanelAttributes(p, false);
      p.ignoresMouseEvents = YES;
    }
  }

  void setVisibleAndPosition(QWidget *w, bool visible, const OverlayLayout &layout) override {
    NSPanel *p = panelFor(w);
    if (!visible) {
      wantsFocus_ = false;
      if (p) {
        p.ignoresMouseEvents = YES;
        applyPanelAttributes(p, false);
        [p orderOut:nil];
      }
      w->hide();
      restorePrevFrontApp();
      return;
    }
    capturePrevFrontApp();
    NSScreen *screen = focusedScreen();
    NSRect target = NSZeroRect;
    if (screen) {
      target = frameForLayout(screen.frame, layout);
      w->setFixedSize(qRound(target.size.width), qRound(target.size.height));
      if (p) [p setFrame:target display:NO];
    }
    w->show();
    if (p) {
      applyPanelAttributes(p, wantsFocus_);
      if (screen) [p setFrame:target display:YES];
      if (wantsFocus_) {
        [p makeKeyAndOrderFront:nil];
      } else {
        [p orderFrontRegardless];
      }
    }
  }

  void setInteractive(QWidget *w, bool interactive) override {
    if (NSPanel *p = panelFor(w)) p.ignoresMouseEvents = !interactive;
  }

  void setKeyboardFocus(QWidget *w, bool wantFocus) override {
    wantsFocus_ = wantFocus;
    NSPanel *p = panelFor(w);
    if (!p) {
      if (!wantFocus) restorePrevFrontApp();
      return;
    }
    if (wantFocus) {
      capturePrevFrontApp();
      applyPanelAttributes(p, true);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
      [NSApp activateIgnoringOtherApps:YES];
#pragma clang diagnostic pop
      [p makeKeyAndOrderFront:nil];
    } else {
      applyPanelAttributes(p, false);
      if (w->isVisible()) {
        if ([p isKeyWindow]) {
          [p orderOut:nil];
        }
        [p orderFrontRegardless];
      }
      restorePrevFrontApp();
    }
  }

  bool registerGlobalHotkey(const QString &seq, std::function<void()> onTrigger) override {
    unregisterGlobalHotkey();
    UInt32 keyCode = 0, mods = 0;
    if (!toCarbonCombo(seq, keyCode, mods)) {
      logMsg(QStringLiteral("macos"),
             QStringLiteral("unsupported global hotkey sequence: %1").arg(seq));
      return false;
    }
    gHotkeyCb = std::move(onTrigger);
    if (!gHandlerRef) {
      EventTypeSpec spec{kEventClassKeyboard, kEventHotKeyPressed};
      InstallApplicationEventHandler(NewEventHandlerUPP(onCarbonHotKey), 1, &spec, nullptr, &gHandlerRef);
    }
    EventHotKeyID hkID{'OCHT', 1};
    const OSStatus st = RegisterEventHotKey(keyCode, mods, hkID, GetApplicationEventTarget(), 0, &gHotKeyRef);
    if (st != noErr) {
      logMsg(QStringLiteral("macos"),
             QStringLiteral("RegisterEventHotKey(%1) failed with OSStatus %2").arg(seq).arg(st));
      gHotkeyCb = nullptr;
      gHotKeyRef = nullptr;
      return false;
    }
    return true;
  }

  void unregisterGlobalHotkey() override {
    if (gHotKeyRef) {
      UnregisterEventHotKey(gHotKeyRef);
      gHotKeyRef = nullptr;
    }
    gHotkeyCb = nullptr;
  }

private:
  void capturePrevFrontApp() {
    if ([NSApp isActive]) return;
    NSRunningApplication *front = [[NSWorkspace sharedWorkspace] frontmostApplication];
    if (front && front.processIdentifier > 0 && front.processIdentifier != getpid()) {
      prevFrontPid_ = front.processIdentifier;
    }
  }

  void restorePrevFrontApp() {
    const pid_t pid = prevFrontPid_;
    prevFrontPid_ = 0;
    if (pid <= 0 || ![NSApp isActive]) return;
    NSRunningApplication *prev = [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
    if (prev && !prev.terminated) {
      if (@available(macOS 14.0, *)) {
        [NSApp yieldActivationToApplication:prev];
      }
      [prev activateWithOptions:0];
    }
  }

  bool wantsFocus_ = false;
  pid_t prevFrontPid_ = 0;
};

std::unique_ptr<PlatformOverlay> createMacOverlay() {
  return std::make_unique<MacOverlay>();
}

std::unique_ptr<PlatformOverlay> createPlatformOverlay() {
  if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
    return createNoopOverlay();
  }
  return createMacOverlay();
}

void configureHeadlessApplication() {
  if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
    return;
  }
  [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
}

} // namespace openchat
