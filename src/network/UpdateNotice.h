#pragma once

#include <GfxRenderer.h>

#include <string>

namespace updatenotice {

void checkBeforeDisconnect(GfxRenderer& renderer);
bool available();
bool shouldAsk();
void markAsked();
void markSeen(const std::string& version);

}  // namespace updatenotice
