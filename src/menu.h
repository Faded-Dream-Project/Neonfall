// ---------------------------------------------------------------------------
// menu.h — v10: the Settings screen. Opened from the pause menu and from the
// HUD gear button; mouse + keyboard navigation; changes apply live and are
// saved to ~/.config/neonfall/settings.ini on every change.
// ---------------------------------------------------------------------------
#ifndef NF_MENU_H
#define NF_MENU_H

struct App;

void menu_open(void);
void menu_close(void);
bool menu_is_open(void);

// input + live apply (call before hud_update)
void menu_update(struct App *app);
// draw on top of the HUD (call after hud_draw)
void menu_draw(const struct App *app);

// --selftest-mouse-settings rig: drive the real pointer path with synthesized
// screen coordinates against the rects the last menu_draw registered
void menu_test_click(struct App *app, Vector2 mp);
int  menu_test_rect_count(void);
Rectangle menu_test_rect(int i);
int  menu_test_rect_item(int i);
void menu_test_select(int section, int item);

#endif // NF_MENU_H
