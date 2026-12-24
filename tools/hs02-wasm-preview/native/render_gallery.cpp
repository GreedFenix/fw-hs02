// Renders every HS-02 colour screen, including the menu pages, dialogs and faults that the
// README leaves out. Used by tools/hs02-wasm-preview/render_gallery.sh.
//
// render_docs.cpp supplies the host, dump() and the README frames; only its main() is renamed.
// Menu rows are listed by hand with the default setting values: keep them in step with
// ModernMenu.cpp and configuration.h.
#define main readme_main
#include "render_docs.cpp"
#undef main
#include <string>
#include <vector>
#include <functional>
struct It { std::string l, v; int f; };
static void menu(const char *file, const char *title, std::vector<It> items, int cur, bool edit=false) {
  int n = items.size(), first = (n <= 3 || cur == 0) ? 0 : (cur >= n - 1 ? n - 3 : cur - 1);  // as ModernMenu.cpp
  Hs02MenuRow rows[3]; int c = 0;
  for (int i = first; i < n && c < 3; i++, c++) rows[c] = {items[i].l.c_str(), items[i].v.c_str(), (uint8_t)items[i].f};
  Display::clearColor(); ui_draw_menu(title, cur, n, rows, c, cur - first, edit); dump(file);
}
static void home(const char *f, int tip, int target, int w, int v, int fault, int mode) {
  hs02_ui_set_state(tip, target, 420, w, v, 0, fault); hs02_ui_render(mode); dump(f);
}
static void scr(const char *f, std::function<void()> d) { Display::clearColor(); d(); dump(f); }
int main(int argc, char **argv) {
  using namespace Hs02UiText; using S = std::string;
  readme_main(argc, argv);
  home("boost", 402, 330, 910, 200, 0, 2);
  home("shorted", 0, 330, 0, 200, 2, 0);
  home("lowvolt", 27, 330, 0, 50, 0, 0);
  scr("warn_accel", []{ ui_draw_warning(HS02_WARN_NO_ACCEL); });
  scr("warn_pd", []{ ui_draw_warning(HS02_WARN_NO_PD); });
  scr("reset", []{ ui_draw_menu_confirm(kResetTitle(), kResetLine1(), kResetLine2(), kConfirmHint(), true); });
  scr("calreset", []{ ui_draw_menu_confirm(kCalTitle(), kCalReset1(), kCalReset2(), kConfirmHint(), true); });
  scr("cal_done", []{ ui_draw_alert(kCalTitle(), kCalDone1(), kCalDone2(), kExitHint(), 0x30D158); });
  scr("cal_fail", []{ ui_draw_alert(kCalTitle(), kCalFail1(), kCalFail2(), kExitHint(), 0xFF453A); });
  S mn = S(" ") + kValMin(), P = S(kItemPreset()) + " ";
  std::vector<It> root = {{kMenuSleep(),"",1},{kMenuTip(),"",1},{kMenuSystem(),"",1},{kMenuAdvanced(),"",1},{kMenuExit(),"",0}};
  std::vector<It> sleep = {{kItemSleepTime(),"5"+mn,0},{kItemSleepTemp(),"150°",0},{kItemShutdown(),"10"+mn,0},{kItemMotion(),"7",0}};
  std::vector<It> tip = {{P+"1","300°",0},{P+"2","330°",0},{P+"3","360°",0},{kItemStep(),"5°",0},{kItemPower(),S("60 ")+kWatt(),0},{kItemVoltage(),S("20 ")+kVolt(),0},{kItemCalib(),"",1},{kItemCalReset(),"",0}};
  std::vector<It> sys = {{kItemSound(),"5",0},{kItemBright(),"9",0},{kItemHand(),kValAuto(),0},{kItemButtons(),kValNormal(),0},{kItemLanguage(),kValLangAuto(),0},{kItemUpdate(),"",0},{kItemReset(),"",0},{kItemVersion(),BUILD_VERSION,0}};
  std::vector<It> adv = {{kItemIronOS(),"",0},{kItemDiag(),"",0}};
  menu("root0", kMenuTitle(), root, 0); menu("root4", kMenuTitle(), root, 4);
  menu("sleep0", kMenuSleep(), sleep, 0); menu("sleep3", kMenuSleep(), sleep, 3);
  menu("tip0", kMenuTip(), tip, 0); menu("tip1e", kMenuTip(), tip, 1, true); menu("tip4", kMenuTip(), tip, 4); menu("tip7", kMenuTip(), tip, 7);
  menu("sys0", kMenuSystem(), sys, 0); menu("sys4", kMenuSystem(), sys, 4); menu("sys7", kMenuSystem(), sys, 7);
  menu("adv0", kMenuAdvanced(), adv, 0);
}
