#pragma once

#include "PlatformOverlay.h"

namespace openchat {

std::unique_ptr<PlatformOverlay> createMacOverlay();

} // namespace openchat
