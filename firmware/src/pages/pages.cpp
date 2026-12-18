#include "pages/pages.h"

void pages_register_all() {
  page_home_register();
  page_pc_register();
  page_apps_register();
  page_music_register();
  page_printers_register();
  page_actions_register();
}
