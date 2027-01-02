#pragma once

// GT4 D-Spec 7: GT7-inspired Dark Glass UI theme, embedded hero/logo art, HiDPI Barlow typography,
// dynamic touch-control safe zones, and English/Indonesian localization.
// Stored cleanly in config.ini under [dspec]:
//   menu_style = gt7 | classic   (default: gt7)
//   language   = en  | id        (default: en)

#include "app/ui.h"

#include <string>
#include <string_view>
#include <vector>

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

// Live horizontal & vertical safe intervals clear of all active virtual touch controls
// (L1/R1, corner or top-center SELECT/START, bottom-left D-Pad, bottom-right face buttons).
struct TouchSafeZone {
    float top_left = 14.0f;          // y in [0, 30): clear of L1
    float top_right = 626.0f;        // y in [0, 30): clear of R1
    float upper_left = 18.0f;        // y in [26, 72): clear of stacked SELECT under L1
    float upper_right = 622.0f;      // y in [26, 72): clear of stacked START under R1
    float lower_left = 28.0f;        // y >= 72: clear of D-Pad / left stick
    float lower_right = 612.0f;      // y >= 72: clear of face buttons / right stick
    bool top_center_blocked = false; // true when SELECT/START sit at top-center
    float top_center_left = 0.0f;
    float top_center_right = 0.0f;
    float top_center_bottom = 0.0f;

    float top_w() const { return top_right > top_left ? (top_right - top_left) : 0.0f; }
    float upper_w() const { return upper_right > upper_left ? (upper_right - upper_left) : 0.0f; }
    float lower_w() const { return lower_right > lower_left ? (lower_right - lower_left) : 0.0f; }
};

TouchSafeZone compute_safe_zone(const App& app, const gt3r::Ui& ui);

// UTF-8 aware uppercase conversion (handles ASCII plus Latin-1 / Latin Extended-A diacritics: ü->Ü, é->É, ë->Ë, etc.).
std::string to_upper_utf8(std::string_view s);

// HiDPI multi-size TrueType typography helpers (BarlowCondensed-SemiBold = Title, BarlowSemiCondensed-Medium = Body).
// Coordinates match Ui::text(): `y` is the top of capital letters; `{Cross}`, `{Triangle}`, etc. expand to PromptFont glyphs.
float font_cap(gt3r::FontFace face, float em);
float font_width(gt3r::FontFace face, float em, std::string_view s);
std::string font_clip(gt3r::FontFace face, float em, std::string_view s, float max_w);
std::vector<std::string> font_wrap(gt3r::FontFace face, float em, std::string_view s, float max_w);
void font_draw(gt3r::Ui& ui, gt3r::FontFace face, float em, float x, float y, std::string_view s, gt3r::Color c, bool shadow = false);
void font_right(gt3r::Ui& ui, gt3r::FontFace face, float em, float right_x, float y, std::string_view s, gt3r::Color c, bool shadow = false);
void font_center_in(gt3r::Ui& ui, gt3r::FontFace face, float em, float x, float w, float y, std::string_view s, gt3r::Color c, bool shadow = false);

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

// SDF 9-slice anti-aliased rounded fill & frame (identical smooth curves to Native HD UI v5).
void draw_aa_fill(SDL_Renderer* r, float x, float y, float w, float h, float radius, gt3r::Color c);
void draw_aa_frame(SDL_Renderer* r, float x, float y, float w, float h, float radius, bool bold, gt3r::Color c);

// Shared embedded HD assets (paddock garage backdrop, horizontal GT4 D-SPEC 7 settings badge, 4x SS icon atlas).
void draw_paddock_backdrop(SDL_Renderer* r, float w, float h, uint8_t vignette_alpha = 148);
float draw_settings_badge(SDL_Renderer* r, float x, float y, float h); // returns drawn width
float draw_settings_badge_right(SDL_Renderer* r, float right_x, float y, float h); // right-aligned, returns drawn width
void draw_atlas_icon(SDL_Renderer* r, int col, int row, const SDL_FRect& dst, gt3r::Color tint = gt3r::Color{255, 255, 255, 255});

// Draws the embedded GT4 D-Spec 7 icon (square) and the GT7-style dark Le Mans Hypercar hero backdrop.
void draw_icon(App& app, float x, float y, float size);
void draw_backdrop(App& app, gt3r::Ui& ui, bool hero_mode);
void draw_editorial_hero_backdrop(SDL_Renderer* r, float w, float h, float rail_right_x);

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
