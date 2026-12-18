#pragma once
// Registers every page with the registry. Add new pages here (see docs/adding-a-page.md).
void pages_register_all();

// Each page module registers itself (and its bus subscriptions) here.
void page_home_register();
void page_pc_register();
void page_apps_register();
void page_music_register();
void page_printers_register();
void page_actions_register();
