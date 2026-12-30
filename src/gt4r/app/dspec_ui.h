#pragma once

// GT4 D-Spec 7: GT7-inspired Dark Glass UI theme, embedded hero/logo art, and English/Indonesian localization.
// Stored cleanly in config.ini under [dspec]:
//   menu_style = gt7 | classic   (default: gt7)
//   language   = en  | id        (default: en)

#include "app/ui.h"

#include <string>
#include <string_view>

namespace gt4r {

class App;
class PageRows;

namespace dspec {

namespace pal {
inline constexpr gt3r::Color kBgTop{8, 12, 22, 255};
inline constexpr gt3r::Color kBgBot{4, 7, 14, 255};
inline constexpr gt3r::Color kBarBg{7, 11, 20, 232};
inline constexpr gt3r::Color kGlass{15, 21, 35, 214};
inline constexpr gt3r::Color kGlassSub{10, 15, 26, 198};
inline constexpr gt3r::Color kGlassHi{30, 48, 82, 240};
inline constexpr gt3r::Color kBorder{255, 255, 255, 34};
inline constexpr gt3r::Color kBorderHi{245, 248, 255, 220};
inline constexpr gt3r::Color kSpecLine{255, 255, 255, 24};
inline constexpr gt3r::Color kBlue{48, 144, 255, 255};
inline constexpr gt3r::Color kBlueSoft{48, 144, 255, 68};
inline constexpr gt3r::Color kRed{228, 38, 58, 255};
inline constexpr gt3r::Color kRedSoft{228, 38, 58, 66};
inline constexpr gt3r::Color kGold{255, 204, 64, 255};
inline constexpr gt3r::Color kText{245, 248, 254, 255};
inline constexpr gt3r::Color kDim{154, 166, 188, 255};
inline constexpr gt3r::Color kGood{86, 222, 134, 255};
inline constexpr gt3r::Color kBad{245, 92, 92, 255};
} // namespace pal

// Sync cached settings from App::config() ([dspec] menu_style, language).
void sync(App& app);

bool gt7_theme();
bool is_id();

void set_gt7_theme(App& app, bool on);
void set_language(App& app, bool indonesian);

// Quick inline bilingual selector (English default, Indonesian when language=id).
inline const char* tr(const char* en, const char* id) { return is_id() ? id : en; }

// Dictionary translation for common GT4 D-Spec 7 UI strings (labels, headings, tabs, buttons, footer hints).
std::string t(std::string_view text);

// Adds "Menu style" and "Language" rows (for Settings -> Display).
void add_settings_rows(PageRows& rows, App& app);

// Hardware-accelerated GPU gradients (SDL_RenderGeometry).
void draw_grad_v(SDL_Renderer* r, float x, float y, float w, float h, gt3r::Color top, gt3r::Color bot);
void draw_grad_h(SDL_Renderer* r, float x, float y, float w, float h, gt3r::Color left, gt3r::Color right);

// Draws the embedded GT4 D-Spec 7 icon (square) and the GT7-style dark GT3 hero backdrop.
void draw_icon(App& app, float x, float y, float size);
void draw_backdrop(App& app, gt3r::Ui& ui, bool hero_mode);

// Draws a frosted GT7 Dark Glass card and capsule pill button.
void draw_card(gt3r::Ui& ui, const gt3r::UiRect& r, bool focused = false, gt3r::Color accent = pal::kBlue, float radius = 6.0f);
void draw_pill(gt3r::Ui& ui, const gt3r::UiRect& r, std::string_view label, bool active, bool focused, gt3r::Color accent = pal::kBlue);

// Persistent GT7-style top header bar (optional < Back pill, title, active mods badge, disc, live clock) & bottom footer bar.
void draw_top_bar(App& app, gt3r::Ui& ui, std::string_view title, std::string_view hint, bool with_back, std::string_view back_label = "< Back");
void draw_footer_bar(gt3r::Ui& ui, std::string_view hint);

// Local device clock string "HH:MM".
std::string local_clock_hhmm();

} // namespace dspec

} // namespace gt4r
