// Writes the firmware's web pages to files so they can be previewed in a browser:
// the Deck's own pages and the shared ones from src/webui (esp-webui-core).
#include <cstdio>
#include <string>
#ifndef FW_VERSION
#define FW_VERSION "preview"
#endif
#include "board.h"
#include "app_config.h"
#include "src/webui/webui_config.h"
#include "src/webui/styles.h"
#include "web_styles.h"
#include "web_pages.h"
static void put(const char *name, const char *s) {
  std::string path = std::string("out/") + name;
  FILE *f = fopen(path.c_str(), "w"); fputs(s, f); fclose(f);
}
int main() {
  put("touch.css", TOUCH_CSS); put("deck.css", DECK_CSS); put("faders.js", FADERS_JS);
  put("webui.js", WEBUI_JS); put("nav.js", WEBUI_NAV_JS); put("restore.js", WEBUI_RESTORE_JS);
  put("network.html", WEBUI_NETWORK_PAGE); put("firmware.html", WEBUI_FIRMWARE_PAGE);
  put("setup.html", WEBUI_SETUP_PAGE); put("login.html", WEBUI_LOGIN_PAGE); put("users.html", USERS_PAGE);
  put("dmx.html", DMX_PAGE); put("settings.html", SETTINGS_PAGE); put("presets.html", PRESETS_PAGE);
}
