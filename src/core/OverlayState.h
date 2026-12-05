#pragma once

namespace openchat {

enum class OverlayMode { Hidden, Peeking, Composing };

struct OverlayOutputs {
  bool visible = false;
  bool interactive = false;   // true when visible so scrolling works immediately
  bool wantsKeyboard = false; // true only in Composing
  bool runFadeTimer = false;  // true in Peeking when !hovering
};

class OverlayStateMachine {
public:
  OverlayMode mode() const { return mode_; }
  bool hovering() const { return hovering_; }
  bool hoverSuppressed() const { return suppressHoverUntilExit_; }

  OverlayOutputs outputs() const {
    return {
        .visible = (mode_ != OverlayMode::Hidden),
        .interactive = (mode_ != OverlayMode::Hidden),
        .wantsKeyboard = (mode_ == OverlayMode::Composing),
        .runFadeTimer = (mode_ == OverlayMode::Peeking && !hovering_),
    };
  }

  void onIncomingEvent() {
    suppressHoverUntilExit_ = false;
    if (mode_ == OverlayMode::Hidden) mode_ = OverlayMode::Peeking;
  }

  void onToggleHotkey() {
    suppressHoverUntilExit_ = false;
    mode_ = (mode_ == OverlayMode::Composing) ? OverlayMode::Hidden : OverlayMode::Composing;
  }

  void onShowCommand() {
    suppressHoverUntilExit_ = false;
    if (mode_ == OverlayMode::Hidden) mode_ = OverlayMode::Peeking;
  }

  void onFocusInputClicked() {
    suppressHoverUntilExit_ = false;
    if (mode_ != OverlayMode::Hidden) mode_ = OverlayMode::Composing;
  }

  void onEscape() {
    if (mode_ == OverlayMode::Hidden) return;
    mode_ = OverlayMode::Hidden;
    if (hovering_) suppressHoverUntilExit_ = true;
  }

  void onHoverChanged(bool inside) {
    hovering_ = inside;
    if (!inside) suppressHoverUntilExit_ = false;
  }

  void onFadeTimerExpired() {
    if (mode_ == OverlayMode::Peeking && !hovering_) mode_ = OverlayMode::Hidden;
  }

  void onMessageSent(bool unfocusOnSend) {
    if (mode_ == OverlayMode::Composing && unfocusOnSend) mode_ = OverlayMode::Peeking;
  }

private:
  OverlayMode mode_ = OverlayMode::Hidden;
  bool hovering_ = false;
  bool suppressHoverUntilExit_ = false;
};

} // namespace openchat
