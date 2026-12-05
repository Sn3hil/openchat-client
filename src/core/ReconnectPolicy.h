#pragma once

#include "Protocol.h"
#include <algorithm>

namespace openchat {

enum class DisconnectAction { Reconnect, StopFatal };

class ReconnectPolicy {
public:
  static constexpr int kBaseMs = 1000;
  static constexpr int kMaxMs = 30'000;
  static constexpr int kRateLimitedMinMs = 60'000;
  static constexpr int kWatchdogMs = 75'000;

  static DisconnectAction classifyClose(int closeCode) {
    if (closeCode == CloseCode::AuthFailed ||
        closeCode == CloseCode::Replaced ||
        closeCode == CloseCode::ProtocolError) {
      return DisconnectAction::StopFatal;
    }
    return DisconnectAction::Reconnect;
  }

  void reset() { attempt_ = 0; }

  int nextDelayMs(bool wasHttp429, double jitter01) {
    const double j = std::clamp(jitter01, 0.0, 1.0);
    if (wasHttp429) {
      attempt_ = std::min(attempt_ + 1, 10);
      return kRateLimitedMinMs + static_cast<int>(j * 10'000.0);
    }
    const int exp = std::min(attempt_, 10);
    const int raw = std::min(kMaxMs, kBaseMs * (1 << exp));
    attempt_++;
    return static_cast<int>(raw * (0.5 + 0.5 * j));
  }

private:
  int attempt_ = 0;
};

} // namespace openchat
