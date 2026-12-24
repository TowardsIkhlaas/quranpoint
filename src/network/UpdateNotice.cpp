#include "UpdateNotice.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include "CrossPointState.h"
#include "HttpDownloader.h"
#include "OtaUpdater.h"
#include "OtaVersion.h"
#include "SilentRestart.h"
#include "activities/reader/MushafMarks.h"
#include "components/UITheme.h"

namespace updatenotice {
namespace {
constexpr int CHECK_TIMEOUT_MS = 5000;
constexpr uint32_t CHECK_TOTAL_MS = 8000;
}  // namespace

void checkBeforeDisconnect(GfxRenderer& renderer) {
  if (WiFi.status() != WL_CONNECTED || sleepInProgress()) return;
  const uint16_t today = MushafMarks::today();
  if (today == 0 || APP_STATE.updateCheckDay == today) return;
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    LOG_INF("OTA", "Not enough memory for the update check");
    return;
  }
  auto updater = makeUniqueNoThrow<OtaUpdater>();
  if (!updater) return;
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  const auto result = updater->checkForUpdate(CHECK_TIMEOUT_MS, CHECK_TOTAL_MS);
  APP_STATE.updateCheckDay = today;
  if (result == OtaUpdater::OK || result == OtaUpdater::NO_UPDATE) {
    APP_STATE.updateVersion = updater->isUpdateNewer() ? updater->getLatestVersion() : "";
  }
  APP_STATE.saveToFile();
}

bool available() { return ota_version::isNewerThan(APP_STATE.updateVersion.c_str(), CROSSPOINT_VERSION); }

bool shouldAsk() { return available() && APP_STATE.updateAsked != APP_STATE.updateVersion; }

void markSeen(const std::string& version) {
  APP_STATE.updateVersion = version;
  markAsked();
}

void markAsked() {
  APP_STATE.updateAsked = APP_STATE.updateVersion;
  APP_STATE.saveToFile();
}

}  // namespace updatenotice
