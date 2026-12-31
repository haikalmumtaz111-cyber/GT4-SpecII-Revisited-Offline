#include "gt4r/app/dspec_menu_ui.h"

#include "gt4r/app/app.h"
#include "gt4r/app/dspec_ui.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/runtime_internal.h"

#include "formats/png_reader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace gt4r {

namespace icon_data {
extern const unsigned char kHeroBgPng[];
extern const std::size_t kHeroBgPng_size;
} // namespace icon_data

namespace dspec_art {
extern const unsigned char kTitleBgPng[];
extern const std::size_t kTitleBgPng_size;
extern const unsigned char kGt4LogoPng[];
extern const std::size_t kGt4LogoPng_size;
extern const unsigned char kCardGaragePng[];
extern const std::size_t kCardGaragePng_size;
extern const unsigned char kCardSinglePng[];
extern const std::size_t kCardSinglePng_size;
extern const unsigned char kCardTimeTrialPng[];
extern const std::size_t kCardTimeTrialPng_size;
extern const unsigned char kCard2PPng[];
extern const std::size_t kCard2PPng_size;
extern const unsigned char kCardOnlinePng[];
extern const std::size_t kCardOnlinePng_size;
extern const unsigned char kCategoryBasePng[];
extern const std::size_t kCategoryBasePng_size;
} // namespace dspec_art

namespace {

using gt3r::Color;
using gt3r::MenuInput;
using gt3r::PadButton;
using gt3r::PointerInput;
using gt3r::Ui;
using gt3r::UiRect;
using menu::LiveWidget;
using menu::Runtime;

SDL_FColor fcol(Color c) {
    return {float(c.r) / 255.0f, float(c.g) / 255.0f, float(c.b) / 255.0f, float(c.a) / 255.0f};
}

std::string to_upper(std::string s) {
    for (char& ch : s) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

std::string to_lower(std::string s) {
    for (char& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

std::string format_commas(s64 v) {
    const bool neg = v < 0;
    std::string raw = std::to_string(neg ? -v : v);
    std::string out;
    out.reserve(raw.size() + raw.size() / 3 + 1);
    for (size_t i = 0; i < raw.size(); ++i) {
        if (i > 0 && (raw.size() - i) % 3 == 0) out.push_back(',');
        out.push_back(raw[i]);
    }
    return neg ? ("-" + out) : out;
}

std::vector<std::shared_ptr<LiveWidget>> select_rows_of(const LiveWidget& box) {
    std::vector<std::shared_ptr<LiveWidget>> out;
    for (const auto& c : box.children)
        if (c && c->is_composite() && c->visible()) out.push_back(c);
    return out;
}

std::shared_ptr<LiveWidget> title_select_box(const LiveWidget& page) {
    const auto scroll = page.child("StartScroll");
    return scroll ? scroll->child("SelectBox") : nullptr;
}

// Reads text from a widget or its child label/info faces, resolving localized project keys when needed.
std::string read_widget_text(Runtime& rt, const LiveWidget* page, const LiveWidget* w) {
    if (!w) return {};
    auto from_face = [&](const LiveWidget& f) -> std::string {
        if (const std::string s = f.data.text("text"); !s.empty()) return s;
        if (const std::string s = f.data.text("value"); !s.empty()) return s;
        if (const std::string key = f.data.text("key"); !key.empty() && page) {
            if (menu::Project* proj = rt.project_of(*page)) {
                const std::string kp = f.data.text("key_page");
                const std::string page_path = kp.empty() ? page->path() : (proj->module_name() + "::" + kp);
                const std::string res = proj->translate(page_path, key);
                if (!res.empty()) return res;
            }
        }
        return {};
    };
    if (const std::string direct = from_face(*w); !direct.empty()) return direct;
    if (const auto lbl = w->child("label"))
        if (const std::string s = from_face(*lbl); !s.empty()) return s;
    for (const auto& c : w->children)
        if (c && c->is("TextFace"))
            if (const std::string s = from_face(*c); !s.empty()) return s;
    return {};
}

struct TitleEntryMeta {
    const char* name;
    const char* title_en;
    const char* title_id;
    const char* desc_en;
    const char* desc_id;
};

constexpr TitleEntryMeta kTitleMeta[] = {
    {"ResumeRace", "RESUME RACE", "LANJUT BALAP",
     "Continue your saved suspended race right where you left off.",
     "Lanjutkan balapan yang tersimpan tepat di titik terakhir."},
    {"Arcade", "ARCADE MODE", "MODE ARCADE",
     "Jump straight into Single Race, Time Trial, 2-Player Battle, Online, or Garage.",
     "Masuk cepat ke Balap Tunggal, Uji Waktu, Duel 2P, Online, atau Garasi."},
    {"GTmode", "GRAN TURISMO MODE", "MODE GRAN TURISMO",
     "Embark on the ultimate racing career. Buy, tune, and compete in global championships.",
     "Mulai karier balap utama. Beli, tuning mobil, dan taklukkan kejuaraan dunia."},
    {"Leaderboards", "LEADERBOARDS", "PAPAN SKOR",
     "Compare your fastest lap times and global rankings across circuits.",
     "Bandingkan catatan waktu lap tercepat dan peringkat global di tiap sirkuit."},
    {"Replay", "REPLAY THEATER", "TEATER REPLAY",
     "Watch saved race replays and cinematic camera highlights.",
     "Tonton ulang rekaman balapan dan sorotan kamera sinematik Anda."},
    {"RspecSettings", "D-SPEC 7 SETTINGS", "PENGATURAN D-SPEC 7",
     "Open GT4 D-Spec 7 Hub for mods, display, controls, AI tuning, and language.",
     "Buka Hub GT4 D-Spec 7 untuk mod, tampilan, kontrol, AI, dan bahasa."},
    {"Option", "OPTIONS", "OPSI GAME",
     "Configure Gran Turismo 4 gameplay, audio, race rules, and unit preferences.",
     "Atur opsi gameplay Gran Turismo 4, audio, aturan balap, dan satuan."},
    {"Save", "SAVE GAME", "SIMPAN GAME",
     "Save or manage your memory card slots and career progress.",
     "Simpan atau kelola slot kartu memori dan progres karier Anda."},
    {"Credit", "CREDITS", "KREDIT",
     "View the Gran Turismo 4 development team and Spec II contributors.",
     "Lihat tim pengembang Gran Turismo 4 dan kontributor Spec II."},
    {"ModCredit", "MOD CREDITS", "KREDIT MOD",
     "View GT4 Spec II and community mod credits.",
     "Lihat kredit mod GT4 Spec II dan komunitas."},
};

std::pair<std::string, std::string> title_row_copy(Runtime& rt, const LiveWidget& page, const LiveWidget& row) {
    for (const TitleEntryMeta& m : kTitleMeta) {
        if (row.name == m.name) {
            return {dspec::is_id() ? m.title_id : m.title_en, dspec::is_id() ? m.desc_id : m.desc_en};
        }
    }
    std::string raw = read_widget_text(rt, &page, &row);
    if (raw.empty()) raw = row.name;
    return {to_upper(raw), dspec::tr("Select to open this menu.", "Pilih untuk membuka menu ini.")};
}

// Draws crisp shadowed text helper.
void draw_shadow_text(Ui& ui, float x, float y, std::string_view s, Color fg, Color shadow = Color{0, 0, 0, 195}) {
    ui.text(x + 0.9f, y + 0.9f, s, shadow);
    ui.text(x, y, s, fg);
}

void draw_shadow_text_right(Ui& ui, float right, float y, std::string_view s, Color fg, Color shadow = Color{0, 0, 0, 195}) {
    ui.text_right(right + 0.9f, y + 0.9f, s, shadow);
    ui.text_right(right, y, s, fg);
}

void draw_shadow_big(Ui& ui, float x, float y, std::string_view s, int scale, Color fg, Color shadow = Color{0, 0, 0, 210}) {
    ui.text_big(x + 1.2f, y + 1.2f, s, scale, shadow);
    ui.text_big(x, y, s, scale, fg);
}

// Clean vector home glyph for the Forza-style top-left badge.
void draw_home_icon(SDL_Renderer* r, float x, float y, float s, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const float mid = x + s * 0.5f;
    // Roof triangle outline + walls
    SDL_RenderLine(r, x + 1.0f, y + s * 0.48f, mid, y + 1.0f);
    SDL_RenderLine(r, mid, y + 1.0f, x + s - 1.0f, y + s * 0.48f);
    SDL_RenderLine(r, x + 2.5f, y + s * 0.44f, x + 2.5f, y + s - 1.0f);
    SDL_RenderLine(r, x + s - 2.5f, y + s * 0.44f, x + s - 2.5f, y + s - 1.0f);
    SDL_RenderLine(r, x + 2.5f, y + s - 1.0f, x + s - 2.5f, y + s - 1.0f);
}

bool scripts_accepting_input(Runtime& rt) {
    const script::Value mask = rt.vm().attribute(rt.context(), "event_mask");
    if (mask.is_number() && mask.as_float() == 0) return false;
    const int phase = menu::transition_phase(rt.vm().attribute(rt.context(), "transition"));
    if (phase == 0 || phase == 1) return false;
    return rt.fade_cover() <= 0.01f;
}

} // namespace

DspecMenuUi::~DspecMenuUi() { release_textures(); }

void DspecMenuUi::release_textures() {
    auto drop = [](Tex& t) {
        if (t.tex) SDL_DestroyTexture(t.tex);
        t = {};
    };
    drop(title_bg_);
    drop(gt4_logo_);
    drop(hero_bg_);
    drop(card_garage_);
    drop(card_single_);
    drop(card_timetrial_);
    drop(card_2p_);
    drop(card_online_);
    drop(category_base_);
    renderer_ = nullptr;
}

void DspecMenuUi::ensure_renderer(SDL_Renderer* r) {
    if (renderer_ != r) {
        release_textures();
        renderer_ = r;
    }
}

const DspecMenuUi::Tex& DspecMenuUi::load_tex(Tex& slot, const unsigned char* bytes, std::size_t size) {
    if (!slot.tried && renderer_ && bytes && size > 0) {
        slot.tried = true;
        try {
            const gt3r::PngImage img = gt3r::decode_png(gt3r::ByteSpan{bytes, size}, 2048);
            if (img.width > 0 && img.height > 0 && !img.rgba.empty()) {
                SDL_Texture* tex = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                                     int(img.width), int(img.height));
                if (tex) {
                    SDL_UpdateTexture(tex, nullptr, img.rgba.data(), int(img.width) * 4);
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
                    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
                    slot.tex = tex;
                    slot.w = int(img.width);
                    slot.h = int(img.height);
                }
            }
        } catch (const std::exception&) {
        }
    }
    return slot;
}

void DspecMenuUi::draw_cover(SDL_Renderer* r, const Tex& t, float x, float y, float w, float h, uint8_t alpha) const {
    if (!r || !t.tex || t.w <= 0 || t.h <= 0 || w <= 0 || h <= 0) return;
    const float sa = float(t.w) / float(t.h);
    const float da = w / h;
    SDL_FRect src{0, 0, float(t.w), float(t.h)};
    if (sa > da) {
        const float nw = float(t.h) * da;
        src.x = (float(t.w) - nw) * 0.5f;
        src.w = nw;
    } else {
        const float nh = float(t.w) / da;
        src.y = (float(t.h) - nh) * 0.5f;
        src.h = nh;
    }
    const SDL_FRect dst{x, y, w, h};
    SDL_SetTextureAlphaMod(t.tex, alpha);
    SDL_RenderTexture(r, t.tex, &src, &dst);
    SDL_SetTextureAlphaMod(t.tex, 255);
}

void DspecMenuUi::draw_poly_fill(SDL_Renderer* r, const SDL_FPoint* pts, int count, Color c) const {
    if (!r || count < 3) return;
    const SDL_FColor fc = fcol(c);
    std::vector<SDL_Vertex> verts(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) verts[size_t(i)] = {{pts[i].x, pts[i].y}, fc, {0, 0}};
    std::vector<int> idx;
    idx.reserve(size_t(count - 2) * 3);
    for (int i = 1; i + 1 < count; ++i) {
        idx.push_back(0);
        idx.push_back(i);
        idx.push_back(i + 1);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, nullptr, verts.data(), int(verts.size()), idx.data(), int(idx.size()));
}

void DspecMenuUi::draw_poly_outline(SDL_Renderer* r, const SDL_FPoint* pts, int count, float thickness, Color c) const {
    if (!r || count < 3 || thickness <= 0.0f) return;
    const SDL_FColor fc = fcol(c);
    const float half = thickness * 0.5f;
    std::vector<SDL_Vertex> verts;
    std::vector<int> idx;
    verts.reserve(size_t(count) * 4);
    idx.reserve(size_t(count) * 6);
    for (int i = 0; i < count; ++i) {
        const SDL_FPoint a = pts[i];
        const SDL_FPoint b = pts[(i + 1) % count];
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float len = std::hypot(dx, dy);
        if (len < 1e-4f) continue;
        const float nx = -dy / len * half, ny = dx / len * half;
        const int base = int(verts.size());
        verts.push_back({{a.x - nx, a.y - ny}, fc, {0, 0}});
        verts.push_back({{b.x - nx, b.y - ny}, fc, {0, 0}});
        verts.push_back({{b.x + nx, b.y + ny}, fc, {0, 0}});
        verts.push_back({{a.x + nx, a.y + ny}, fc, {0, 0}});
        idx.push_back(base + 0);
        idx.push_back(base + 1);
        idx.push_back(base + 2);
        idx.push_back(base + 0);
        idx.push_back(base + 2);
        idx.push_back(base + 3);
    }
    if (!idx.empty()) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(r, nullptr, verts.data(), int(verts.size()), idx.data(), int(idx.size()));
    }
}

bool DspecMenuUi::point_in_poly(const SDL_FPoint* pts, int count, float px, float py) {
    bool inside = false;
    for (int i = 0, j = count - 1; i < count; j = i++) {
        const float xi = pts[i].x, yi = pts[i].y;
        const float xj = pts[j].x, yj = pts[j].y;
        const bool intersect = ((yi > py) != (yj > py)) &&
                               (px < (xj - xi) * (py - yi) / ((yj - yi) + 1e-6f) + xi);
        if (intersect) inside = !inside;
    }
    return inside;
}

DspecMenuUi::PageKind DspecMenuUi::page_kind(Runtime* rt, bool player) const {
    if (!player || !dspec::gt7_theme() || !rt || rt->finished() || !rt->project()) return PageKind::None;
    if (rt->project()->name() != "arcade") return PageKind::None;
    const LiveWidget* page = rt->current_page();
    if (!page) return PageKind::None;
    if (page->name == "TopRoot") return PageKind::TopRoot;
    if (page->name == "GameRoot") return PageKind::GameRoot;
    if (page->name == "CategoryRoot") return PageKind::CategoryRoot;
    return PageKind::None;
}

bool DspecMenuUi::active(Runtime* rt, bool player) const {
    return page_kind(rt, player) != PageKind::None;
}

std::array<std::shared_ptr<LiveWidget>, 5> DspecMenuUi::resolve_game_cards(LiveWidget& page) const {
    std::array<std::shared_ptr<LiveWidget>, 5> out{};
    // Slot 0 = Garage (custom Forza left card, no native GameRoot widget)
    // Slots 1..4 = SingleRace, TimeTrial, 2-Player Battle, Online Battle (LANBattle)
    const std::vector<menu::FocusCandidate> cands = menu::focus_candidates(page, false);
    auto claim = [&](int slot, const std::shared_ptr<LiveWidget>& w) {
        if (!w || out[size_t(slot)]) return;
        out[size_t(slot)] = w;
    };
    // Direct name match first
    for (const auto& c : cands) {
        if (!c.widget) continue;
        const std::string low = to_lower(c.widget->name);
        if (low.find("single") != std::string::npos || low == "1p") claim(1, c.widget);
        else if (low.find("time") != std::string::npos) claim(2, c.widget);
        else if (low.find("lan") != std::string::npos || low.find("online") != std::string::npos || low.find("net") != std::string::npos) claim(4, c.widget);
        else if (low.find("2p") != std::string::npos || low.find("two") != std::string::npos || low.find("split") != std::string::npos || low.find("battle") != std::string::npos) claim(3, c.widget);
    }
    // Also probe direct children in case LANBattle was hidden/not in candidates yet
    if (!out[1]) claim(1, page.child("SingleRace"));
    if (!out[2]) claim(2, page.child("TimeTrial"));
    if (!out[3]) {
        if (auto w = page.child("SplitBattle")) claim(3, w);
        else if (auto w2 = page.child("Battle2P")) claim(3, w2);
        else if (auto w3 = page.child("2PBattle")) claim(3, w3);
    }
    if (!out[4]) claim(4, page.child("LANBattle"));
    // Assign any remaining unclaimed focus candidates in order
    for (const auto& c : cands) {
        if (!c.widget) continue;
        bool used = false;
        for (int s = 1; s <= 4; ++s)
            if (out[size_t(s)] == c.widget) used = true;
        if (used) continue;
        for (int s = 1; s <= 4; ++s) {
            if (!out[size_t(s)]) {
                out[size_t(s)] = c.widget;
                break;
            }
        }
    }
    return out;
}

std::array<std::shared_ptr<LiveWidget>, 4> DspecMenuUi::resolve_category_wings(LiveWidget& page) const {
    // 0: World (Real), 1: Original (Road), 2: City (City), 3: Dirt & Snow (Dirt)
    std::array<std::shared_ptr<LiveWidget>, 4> out{
        page.child("Real"),
        page.child("Road"),
        page.child("City"),
        page.child("Dirt"),
    };
    const std::vector<menu::FocusCandidate> cands = menu::focus_candidates(page, false);
    for (const auto& c : cands) {
        if (!c.widget) continue;
        const std::string low = to_lower(c.widget->name);
        if (!out[0] && low.find("real") != std::string::npos) out[0] = c.widget;
        else if (!out[1] && (low.find("road") != std::string::npos || low.find("orig") != std::string::npos)) out[1] = c.widget;
        else if (!out[2] && low.find("city") != std::string::npos) out[2] = c.widget;
        else if (!out[3] && (low.find("dirt") != std::string::npos || low.find("snow") != std::string::npos)) out[3] = c.widget;
    }
    return out;
}

void DspecMenuUi::start_garage_hop(App& app, Runtime& rt) {
    if (audio::AppSound* sound = app.sound()) sound->menu().play("ok");
    menu::GameState& g = rt.game();
    g.major_menu_project = "gtmode";
    g.major_menu_page = "HomeRoot";
    g.major_menu_widget.clear();
    g.next_menu_project = "gtmode";
    g.next_menu_arg = "HomeRoot";
    g.next_sequence.clear();
    rt.finish();
    hop_ = GarageHop::ToGtMode;
    hop_frames_ = 0;
}

void DspecMenuUi::step_garage_hop(App& app, Runtime& rt) {
    if (hop_ == GarageHop::None || rt.finished() || !rt.project()) return;
    ++hop_frames_;
    const std::string proj = rt.project()->name();
    LiveWidget* page = rt.current_page();
    const std::string pname = page ? page->name : std::string();

    if (hop_ == GarageHop::ToGtMode) {
        if (hop_frames_ > 360) {
            hop_ = GarageHop::None;
            return;
        }
        if (proj == "gtmode" && pname == "HomeRoot" && scripts_accepting_input(rt)) {
            if (auto gar = page->child("Garage")) rt.set_focus(*page, gar);
            rt.key(menu::Key::Accept);
            hop_ = GarageHop::OpeningGarage;
            hop_frames_ = 0;
        } else if (proj == "gtmode" && pname == "GarageRoot") {
            hop_ = GarageHop::InGarage;
            hop_frames_ = 0;
        }
    } else if (hop_ == GarageHop::OpeningGarage) {
        if (hop_frames_ > 240) {
            hop_ = GarageHop::None;
            return;
        }
        if (proj == "gtmode" && pname == "GarageRoot") {
            hop_ = GarageHop::InGarage;
            hop_frames_ = 0;
        }
    } else if (hop_ == GarageHop::InGarage) {
        if (proj != "gtmode") {
            hop_ = GarageHop::None;
            return;
        }
        // User backed out of GarageRoot back to HomeRoot -> seamlessly bounce back to Arcade Mode Selection!
        if (pname == "HomeRoot" && scripts_accepting_input(rt)) {
            if (audio::AppSound* sound = app.sound()) sound->menu().play("cancel");
            menu::GameState& g = rt.game();
            g.major_menu_project = "arcade";
            g.major_menu_page.clear();
            g.major_menu_widget.clear();
            g.next_menu_project = "arcade";
            g.next_menu_arg.clear();
            g.next_sequence.clear();
            rt.finish();
            hop_ = GarageHop::ReturnArcade;
            hop_frames_ = 0;
        }
    } else if (hop_ == GarageHop::ReturnArcade) {
        if (hop_frames_ > 360) {
            hop_ = GarageHop::None;
            return;
        }
        if (proj == "arcade" && pname == "TopRoot" && scripts_accepting_input(rt)) {
            if (auto box = title_select_box(*page)) {
                const auto rows = select_rows_of(*box);
                for (size_t i = 0; i < rows.size(); ++i) {
                    if (rows[i]->name == "Arcade") {
                        menu::widget_set_index(rt, *box, int(i), true);
                        rt.set_focus(*page, rows[i]);
                        break;
                    }
                }
            }
            rt.key(menu::Key::Accept);
            hop_ = GarageHop::None;
            game_sel_ = 0; // Return focus right onto GARAGE card
        } else if (proj == "arcade" && pname == "GameRoot") {
            hop_ = GarageHop::None;
            game_sel_ = 0;
        }
    }
}

DspecMenuUi::Action DspecMenuUi::update(App& app, Runtime& rt, const MenuInput& m, bool keys_on) {
    const PageKind kind = page_kind(&rt, true);
    if (kind == PageKind::None) {
        last_page_ = PageKind::None;
        return Action::None;
    }
    LiveWidget* page = rt.current_page();
    if (!page) return Action::None;

    if (kind != last_page_) {
        last_page_ = kind;
        if (kind == PageKind::GameRoot) {
            // Sync initial selection from GT4's real focused widget
            const auto cards = resolve_game_cards(*page);
            const auto foc = page->focus.lock();
            game_sel_ = 1;
            for (int s = 1; s <= 4; ++s)
                if (foc && cards[size_t(s)] == foc) game_sel_ = s;
        } else if (kind == PageKind::CategoryRoot) {
            const auto wings = resolve_category_wings(*page);
            const auto foc = page->focus.lock();
            cat_sel_ = 0;
            for (int s = 0; s < 4; ++s)
                if (foc && wings[size_t(s)] == foc) cat_sel_ = s;
        }
    }

    switch (kind) {
    case PageKind::TopRoot: return update_top(app, rt, *page, m, keys_on);
    case PageKind::GameRoot: return update_game(app, rt, *page, m, keys_on);
    case PageKind::CategoryRoot: return update_category(app, rt, *page, m, keys_on);
    default: return Action::None;
    }
}

DspecMenuUi::Action DspecMenuUi::update_top(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const auto box = title_select_box(page);
    const auto rows = box ? select_rows_of(*box) : std::vector<std::shared_ptr<LiveWidget>>{};
    const bool ready = keys_on && scripts_accepting_input(rt);

    for (const PointerInput::Action& a : app.pointer()) {
        if (a.kind == PointerInput::Action::Kind::Click && top_hub_pill_.w > 0 && top_hub_pill_.contains(a.x, a.y)) {
            return Action::LeaveForHub;
        }
        if (!ready || !box || rows.empty()) continue;
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (const gt3r::HitArea* h = top_hits_.at(a.x, a.y)) {
                const int idx = std::clamp(h->id, 0, int(rows.size()) - 1);
                const bool was_selected = (box->index() == idx);
                if (!was_selected) {
                    menu::widget_set_index(rt, *box, idx, true);
                    rt.set_focus(page, rows[size_t(idx)]);
                }
                if (a.kind == PointerInput::Action::Kind::Click) {
                    // Mouse click activates immediately; finger tap activates if already focused (2-tap safe),
                    // or immediately on focused row.
                    if (!a.finger || was_selected) rt.key(menu::Key::Accept);
                }
            }
        }
    }

    if (!ready) return Action::None;
    const int dv = m.vertical();
    if (dv < 0) rt.key(menu::Key::Up);
    else if (dv > 0) rt.key(menu::Key::Down);
    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) rt.key(menu::Key::Accept);
    else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square)) rt.key(menu::Key::Cancel);
    return Action::None;
}

DspecMenuUi::Action DspecMenuUi::update_game(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const auto cards = resolve_game_cards(page);
    const bool ready = keys_on && scripts_accepting_input(rt);

    auto focus_card = [&](int next, bool play_snd) {
        next = std::clamp(next, 0, 4);
        if (next == game_sel_) return;
        game_sel_ = next;
        if (next >= 1 && cards[size_t(next)]) {
            rt.set_focus(page, cards[size_t(next)]);
        }
        if (play_snd) rt.navigate_sound(page);
    };

    auto activate_card = [&](int slot) {
        if (slot == 0) {
            start_garage_hop(app, rt);
            return;
        }
        if (slot >= 1 && slot <= 4 && cards[size_t(slot)]) {
            rt.set_focus(page, cards[size_t(slot)]);
            rt.key(menu::Key::Accept);
        }
    };

    for (const PointerInput::Action& a : app.pointer()) {
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (game_lang_btn_.w > 0 && game_lang_btn_.contains(a.x, a.y)) {
                dspec::set_language(app, !dspec::is_id());
                if (audio::AppSound* s = app.sound()) s->menu().play("cursor");
                return Action::None;
            }
            if (ready && game_main_menu_btn_.w > 0 && game_main_menu_btn_.contains(a.x, a.y)) {
                rt.key(menu::Key::Cancel);
                return Action::None;
            }
        }
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (const gt3r::HitArea* h = game_hits_.at(a.x, a.y)) {
                const int slot = std::clamp(h->id, 0, 4);
                const bool was = (game_sel_ == slot);
                focus_card(slot, !was);
                if (a.kind == PointerInput::Action::Kind::Click) {
                    if (!a.finger || was) activate_card(slot);
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            rt.key(menu::Key::Cancel);
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const int dv = m.vertical();
    // 2D Forza 5-card grid:
    //   [ 0 ] [ 1 ] [ 2 ]
    //   [ 0 ] [ 3 ] [ 4 ]
    if (dh != 0) {
        if (dh > 0) {
            if (game_sel_ == 0) focus_card(1, true);
            else if (game_sel_ == 1) focus_card(2, true);
            else if (game_sel_ == 3) focus_card(4, true);
        } else {
            if (game_sel_ == 1 || game_sel_ == 3) focus_card(0, true);
            else if (game_sel_ == 2) focus_card(1, true);
            else if (game_sel_ == 4) focus_card(3, true);
        }
    }
    if (dv != 0) {
        if (dv > 0) {
            if (game_sel_ == 1) focus_card(3, true);
            else if (game_sel_ == 2) focus_card(4, true);
        } else {
            if (game_sel_ == 3) focus_card(1, true);
            else if (game_sel_ == 4) focus_card(2, true);
        }
    }
    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        activate_card(game_sel_);
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square)) {
        rt.key(menu::Key::Cancel);
    }
    return Action::None;
}

DspecMenuUi::Action DspecMenuUi::update_category(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const auto wings = resolve_category_wings(page);
    const bool ready = keys_on && scripts_accepting_input(rt);

    auto focus_wing = [&](int next, bool play_snd) {
        next = std::clamp(next, 0, 3);
        if (next == cat_sel_) return;
        cat_sel_ = next;
        if (wings[size_t(next)]) rt.set_focus(page, wings[size_t(next)]);
        if (play_snd) rt.navigate_sound(page);
    };

    auto activate_wing = [&](int idx) {
        if (idx >= 0 && idx < 4 && wings[size_t(idx)]) {
            rt.set_focus(page, wings[size_t(idx)]);
            rt.key(menu::Key::Accept);
        }
    };

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click && cat_back_pill_.w > 0 && cat_back_pill_.contains(a.x, a.y)) {
            rt.key(menu::Key::Cancel);
            return Action::None;
        }
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            int hit = -1;
            for (int i = 0; i < 4; ++i) {
                if (cat_poly_counts_[size_t(i)] >= 3 && point_in_poly(cat_polys_[size_t(i)].data(), cat_poly_counts_[size_t(i)], a.x, a.y)) {
                    hit = i;
                    break;
                }
            }
            if (hit >= 0) {
                const bool was = (cat_sel_ == hit);
                focus_wing(hit, !was);
                if (a.kind == PointerInput::Action::Kind::Click) {
                    if (!a.finger || was) activate_wing(hit);
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            rt.key(menu::Key::Cancel);
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const int dv = m.vertical();
    // 2x2 wings: 0(TL) 1(TR) / 2(BL) 3(BR)
    if (dh > 0 && (cat_sel_ == 0 || cat_sel_ == 2)) focus_wing(cat_sel_ + 1, true);
    else if (dh < 0 && (cat_sel_ == 1 || cat_sel_ == 3)) focus_wing(cat_sel_ - 1, true);
    if (dv > 0 && (cat_sel_ == 0 || cat_sel_ == 1)) focus_wing(cat_sel_ + 2, true);
    else if (dv < 0 && (cat_sel_ == 2 || cat_sel_ == 3)) focus_wing(cat_sel_ - 2, true);

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        activate_wing(cat_sel_);
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square)) {
        rt.key(menu::Key::Cancel);
    }
    return Action::None;
}

void DspecMenuUi::render(App& app, Runtime& rt, Ui& ui) {
    ensure_renderer(ui.renderer());
    const PageKind kind = page_kind(&rt, true);
    LiveWidget* page = rt.current_page();
    if (kind == PageKind::None || !page) return;
    switch (kind) {
    case PageKind::TopRoot: render_top(app, rt, *page, ui); break;
    case PageKind::GameRoot: render_game(app, rt, *page, ui); break;
    case PageKind::CategoryRoot: render_category(app, rt, *page, ui); break;
    default: break;
    }
}

void DspecMenuUi::render_top(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    top_hits_.clear();
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();

    // 1. Clean sunset twin white Porsche 911 GT3 RS full-bleed background
    const Tex& bg = load_tex(title_bg_, dspec_art::kTitleBgPng, dspec_art::kTitleBgPng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    dspec::draw_grad_v(r, 0, 0, W, 38.0f, Color{10, 12, 16, 130}, Color{10, 12, 16, 0});
    dspec::draw_grad_v(r, 0, H - 36.0f, W, 36.0f, Color{8, 10, 14, 0}, Color{8, 10, 14, 185});

    // 2. Top Frosted Header Bar ("MAIN MENU // D-SPEC 7" + live Driver Profile & CR)
    constexpr float kTopH = 20.0f;
    ui.fill(0, 0, W, kTopH, Color{34, 34, 38, 188});
    ui.fill(0, kTopH - 1.0f, W, 1.0f, Color{255, 255, 255, 42});

    // Left compact Hub pill (matches Select shortcut cleanly)
    const std::string hub_lbl = dspec::tr("{Select} HUB", "{Select} HUB");
    const float hub_w = std::max(54.0f, Ui::text_width(hub_lbl) + 16.0f);
    top_hub_pill_ = {S.x + 8.0f, 3.0f, hub_w, 14.0f};
    float mx = 0, my = 0;
    const bool hub_hov = app.mouse_at(mx, my) && top_hub_pill_.contains(mx, my);
    ui.fill_round(top_hub_pill_.x, top_hub_pill_.y, top_hub_pill_.w, top_hub_pill_.h, 7.0f,
                  hub_hov ? Color{240, 244, 252, 230} : Color{16, 20, 28, 170});
    ui.frame_round(top_hub_pill_.x, top_hub_pill_.y, top_hub_pill_.w, top_hub_pill_.h, 7.0f, 0.8f,
                   hub_hov ? Color{255, 255, 255, 240} : Color{255, 255, 255, 86});
    ui.text_center_in(top_hub_pill_.x, top_hub_pill_.w, top_hub_pill_.y + 3.0f, hub_lbl,
                      hub_hov ? Color{12, 14, 18, 255} : Color{236, 240, 248, 245});
    ui.touch_first(top_hub_pill_);

    // Center title
    ui.text_center(6.0f, dspec::tr("MAIN MENU  //  D-SPEC 7", "MENU UTAMA  //  D-SPEC 7"), Color{246, 248, 252, 245});

    // Right live profile & credits
    const menu::GameState& g = rt.game();
    const u32 day = g.today >= menu::GameState::kFirstDay ? (g.today - menu::GameState::kFirstDay + 1) : 1;
    const std::string prof = (dspec::is_id() ? "PROFIL  |  HARI " : "DRIVER PROFILE  |  DAY ") +
                             std::to_string(day) + "  |  CR: " + format_commas(g.money);
    ui.text_right(S.right() - 10.0f, 6.0f, prof, Color{232, 236, 244, 232});

    // 3. Center Luminous White GT4 Logo + "─── D-Spec 7 ───"
    const Tex& logo = load_tex(gt4_logo_, dspec_art::kGt4LogoPng, dspec_art::kGt4LogoPng_size);
    const float logo_h = 94.0f;
    const float logo_w = (logo.w > 0 && logo.h > 0) ? logo_h * (float(logo.w) / float(logo.h)) : 155.0f;
    const float logo_x = (W - logo_w) * 0.5f;
    const float logo_y = 26.0f;
    if (logo.tex) {
        const SDL_FRect dst{logo_x, logo_y, logo_w, logo_h};
        SDL_SetTextureAlphaMod(logo.tex, 255);
        SDL_RenderTexture(r, logo.tex, nullptr, &dst);
    }

    const std::string sub = "D-Spec 7";
    const float sub_w = Ui::text_width(sub, 2);
    const float sub_x = (W - sub_w) * 0.5f;
    const float sub_y = logo_y + logo_h + 2.0f;
    const float line_y = sub_y + 7.5f;
    dspec::draw_grad_h(r, sub_x - 56.0f, line_y, 46.0f, 1.0f, Color{255, 255, 255, 0}, Color{255, 255, 255, 190});
    dspec::draw_grad_h(r, sub_x + sub_w + 10.0f, line_y, 46.0f, 1.0f, Color{255, 255, 255, 190}, Color{255, 255, 255, 0});
    draw_shadow_big(ui, sub_x, sub_y, sub, 2, Color{248, 250, 255, 255});

    // 4. Center Translucent Frosted Glass Vertical Menu List (01..09)
    const auto box = title_select_box(page);
    const auto rows = box ? select_rows_of(*box) : std::vector<std::shared_ptr<LiveWidget>>{};
    const int n = int(rows.size());
    const int sel = (box && n > 0) ? std::clamp(box->index(), 0, n - 1) : 0;

    constexpr float kFootH = 18.0f;
    const float panel_w = std::min(190.0f, S.w - 40.0f);
    const float panel_x = (W - panel_w) * 0.5f;
    const float panel_top = sub_y + 22.0f;
    const float max_panel_h = (H - kFootH - 8.0f) - panel_top;

    // Fit up to 9 rows cleanly; scroll gracefully if >9 rows (e.g. ResumeRace active)
    constexpr float kRowH = 16.5f;
    constexpr float kSelH = 34.0f;
    constexpr float kPadY = 5.0f;
    const int max_vis = std::max(4, std::min(n, int(std::floor((max_panel_h - kPadY * 2.0f - (kSelH - kRowH)) / kRowH))));
    if (n > max_vis) {
        if (sel < top_scroll_) top_scroll_ = sel;
        if (sel >= top_scroll_ + max_vis) top_scroll_ = sel - max_vis + 1;
        top_scroll_ = std::clamp(top_scroll_, 0, std::max(0, n - max_vis));
    } else {
        top_scroll_ = 0;
    }

    const float panel_h = std::min(max_panel_h, kPadY * 2.0f + float(std::max(0, max_vis - 1)) * kRowH + (max_vis > 0 ? kSelH : 0.0f));
    ui.fill_round(panel_x, panel_top, panel_w, panel_h, 6.0f, Color{20, 24, 30, 198});
    dspec::draw_grad_v(r, panel_x + 1.0f, panel_top + 1.0f, panel_w - 2.0f, panel_h * 0.35f,
                       Color{255, 255, 255, 18}, Color{255, 255, 255, 0});
    ui.frame_round(panel_x, panel_top, panel_w, panel_h, 6.0f, 0.95f, Color{255, 255, 255, 62});

    float ry = panel_top + kPadY;
    for (int k = 0; k < max_vis; ++k) {
        const int idx = top_scroll_ + k;
        const bool is_sel = (idx == sel);
        const float rh = is_sel ? kSelH : kRowH;
        const UiRect rr{panel_x + 2.0f, ry, panel_w - 4.0f, rh};
        const auto [title, desc] = title_row_copy(rt, page, *rows[size_t(idx)]);
        char num[8];
        std::snprintf(num, sizeof(num), "%02d", idx + 1);

        if (is_sel) {
            ui.fill(rr.x, rr.y, rr.w, rr.h, Color{14, 18, 26, 218});
            dspec::draw_grad_h(r, rr.x, rr.y, rr.w, rr.h, Color{255, 255, 255, 34}, Color{255, 255, 255, 6});
            ui.fill(rr.x, rr.y + 2.0f, 2.0f, rr.h - 4.0f, Color{245, 248, 255, 245});
            ui.fill(rr.x, rr.y, rr.w, 0.8f, Color{255, 255, 255, 76});
            ui.fill(rr.x, rr.bottom() - 0.8f, rr.w, 0.8f, Color{255, 255, 255, 48});

            ui.text(rr.x + 8.0f, rr.y + 4.0f, num, Color{210, 218, 230, 235});
            ui.text(rr.x + 25.0f, rr.y + 4.0f, Ui::clip(title, rr.w - 42.0f), Color{255, 255, 255, 255});
            ui.text_right(rr.right() - 8.0f, rr.y + 4.0f, ">", Color{255, 255, 255, 240});

            const auto lines = Ui::wrap(desc, rr.w - 34.0f);
            float dy = rr.y + 15.0f;
            for (size_t li = 0; li < lines.size() && li < 2; ++li) {
                ui.text(rr.x + 25.0f, dy, Ui::clip(lines[li], rr.w - 34.0f), Color{192, 200, 212, 215});
                dy += 8.5f;
            }
        } else {
            ui.text(rr.x + 8.0f, rr.y + 4.5f, num, Color{150, 158, 170, 180});
            ui.text(rr.x + 25.0f, rr.y + 4.5f, Ui::clip(title, rr.w - 40.0f), Color{198, 204, 214, 215});
            ui.fill_circle(rr.right() - 10.0f, rr.y + rh * 0.5f, 1.0f, Color{175, 182, 195, 140});
            if (k + 1 < max_vis) {
                ui.fill(rr.x + 8.0f, rr.bottom() - 0.5f, rr.w - 16.0f, 0.5f, Color{255, 255, 255, 22});
            }
        }

        top_hits_.add(rr, idx);
        ui.touch_first(rr);
        ry += rh;
    }

    // 5. Bottom Frosted Footer Bar
    ui.fill(0, H - kFootH, W, kFootH, Color{14, 16, 20, 212});
    ui.fill(0, H - kFootH, W, 1.0f, Color{255, 255, 255, 34});
    ui.text(S.x + 10.0f, H - kFootH + 5.0f,
            Ui::elide("©2006 Sony Computer Entertainment Inc. Developed by Polyphony Digital Inc.", std::max(80.0f, S.w - 210.0f)),
            Color{198, 204, 214, 210});
    ui.text_right(S.right() - 10.0f, H - kFootH + 5.0f,
                  dspec::tr("{Cross} ENTER   {Circle} BACK   {Up/Down} NAVIGATE",
                            "{Cross} MASUK   {Circle} KEMBALI   {Up/Down} PILIH"),
                  Color{232, 238, 248, 235});
}

void DspecMenuUi::render_game(App& app, Runtime& rt, LiveWidget& /*page*/, Ui& ui) {
    game_hits_.clear();
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();

    // 1. Background: Blue & Red sports car dark studio (hero_gt7.png) + Forza-style deep atmospheric wash
    const Tex& hero = load_tex(hero_bg_, icon_data::kHeroBgPng, icon_data::kHeroBgPng_size);
    draw_cover(r, hero, 0, 0, W, H, 255);
    dspec::draw_grad_v(r, 0, 0, W, H, Color{10, 14, 22, 148}, Color{6, 9, 15, 192});
    dspec::draw_grad_h(r, 0, 0, W * 0.45f, H, Color{16, 54, 128, 42}, Color{16, 54, 128, 0});
    dspec::draw_grad_h(r, W * 0.55f, 0, W * 0.45f, H, Color{150, 22, 38, 0}, Color{150, 22, 38, 42});

    // Centered Forza container width
    const float grid_w = std::min(S.w - 32.0f, 610.0f);
    const float gx = S.x + (S.w - grid_w) * 0.5f;

    // 2. Forza Motorsport Top Navigation Header
    const float top_y = 14.0f;
    const float top_h = 22.0f;

    // Left dark badge ("⌂ ARCADE MODE")
    const std::string hdr = dspec::tr("ARCADE MODE", "MODE ARCADE");
    const float hdr_w = std::max(118.0f, Ui::text_width(hdr) + 34.0f);
    ui.fill_round(gx, top_y, hdr_w, top_h, 2.0f, Color{20, 24, 32, 232});
    ui.frame_round(gx, top_y, hdr_w, top_h, 2.0f, 0.9f, Color{255, 255, 255, 34});
    draw_home_icon(r, gx + 9.0f, top_y + 6.0f, 10.0f, Color{236, 242, 252, 240});
    ui.text(gx + 24.0f, top_y + 7.0f, hdr, Color{246, 248, 254, 255});

    // Right cluster: [MAIN MENU] (gold-bordered Forza style) + [Mods badge] + [EN/ID]
    float rx = gx + grid_w;
    float mx = 0, my = 0;
    const bool has_mouse = app.mouse_at(mx, my);

    // Language quick button
    const float icon_s = top_h;
    game_lang_btn_ = {rx - icon_s, top_y, icon_s, icon_s};
    const bool lang_hov = has_mouse && game_lang_btn_.contains(mx, my);
    ui.fill_round(game_lang_btn_.x, game_lang_btn_.y, icon_s, icon_s, 2.0f,
                  lang_hov ? Color{44, 52, 68, 240} : Color{28, 33, 42, 224});
    ui.frame_round(game_lang_btn_.x, game_lang_btn_.y, icon_s, icon_s, 2.0f, 0.9f, Color{255, 255, 255, 42});
    ui.text_center_in(game_lang_btn_.x, icon_s, top_y + 7.0f, dspec::is_id() ? "ID" : "EN", Color{236, 242, 252, 245});
    ui.touch_first(game_lang_btn_);
    rx -= icon_s + 5.0f;

    // Mods status icon box with Forza-style red notification badge
    int active_mods = 0;
    if (app.vfs())
        for (const auto& mod : app.vfs()->mods())
            if (mod.active()) ++active_mods;
    const UiRect mod_box{rx - icon_s, top_y, icon_s, icon_s};
    ui.fill_round(mod_box.x, mod_box.y, icon_s, icon_s, 2.0f, Color{28, 33, 42, 224});
    ui.frame_round(mod_box.x, mod_box.y, icon_s, icon_s, 2.0f, 0.9f, Color{255, 255, 255, 42});
    ui.text_center_in(mod_box.x, icon_s, top_y + 7.0f, "M", Color{210, 218, 232, 230});
    if (active_mods > 0) {
        ui.fill_circle(mod_box.right() - 1.5f, mod_box.y + 1.5f, 5.5f, Color{226, 48, 56, 255});
        ui.text_center_in(mod_box.right() - 7.0f, 11.0f, mod_box.y - 2.5f, std::to_string(std::min(active_mods, 99)), Color{255, 255, 255, 255});
    }
    rx -= icon_s + 7.0f;

    // Forza gold-framed MAIN MENU button
    const std::string mm_lbl = dspec::tr("MAIN MENU", "MENU UTAMA");
    const float mm_w = std::max(106.0f, Ui::text_width(mm_lbl) + 28.0f);
    game_main_menu_btn_ = {rx - mm_w, top_y, mm_w, top_h};
    const bool mm_hov = has_mouse && game_main_menu_btn_.contains(mx, my);
    ui.fill_round(game_main_menu_btn_.x, game_main_menu_btn_.y, mm_w, top_h, 2.0f,
                  mm_hov ? Color{44, 42, 34, 240} : Color{22, 25, 32, 228});
    ui.frame_round(game_main_menu_btn_.x, game_main_menu_btn_.y, mm_w, top_h, 2.0f, 1.25f,
                   mm_hov ? Color{255, 214, 92, 255} : Color{232, 182, 54, 235});
    ui.text_center_in(game_main_menu_btn_.x, mm_w, top_y + 7.0f, mm_lbl, Color{248, 210, 102, 255});
    ui.touch_first(game_main_menu_btn_);

    // 3. Asymmetric 5-Card Forza Grid (1 tall portrait LEFT + 2x2 landscape RIGHT)
    const float gy = 48.0f;
    const float gh = (H - 36.0f) - gy;
    const float gap = 8.0f;
    const float col_w = (grid_w - gap * 2.0f) / 3.0f;
    const float row_h = (gh - gap) * 0.5f;

    struct CardDef {
        int slot;
        UiRect rect;
        const Tex* tex;
        const char* title_en;
        const char* title_id;
        const char* sub_en;
        const char* sub_id;
        Color accent;
        bool tall;
        std::string badge_l;
        std::string badge_r;
    };

    const Tex& t_gar = load_tex(card_garage_, dspec_art::kCardGaragePng, dspec_art::kCardGaragePng_size);
    const Tex& t_sng = load_tex(card_single_, dspec_art::kCardSinglePng, dspec_art::kCardSinglePng_size);
    const Tex& t_tt = load_tex(card_timetrial_, dspec_art::kCardTimeTrialPng, dspec_art::kCardTimeTrialPng_size);
    const Tex& t_2p = load_tex(card_2p_, dspec_art::kCard2PPng, dspec_art::kCard2PPng_size);
    const Tex& t_onl = load_tex(card_online_, dspec_art::kCardOnlinePng, dspec_art::kCardOnlinePng_size);

    const int owned_cars = rt.game().garage_count();
    const std::string gar_badge_r = std::to_string(owned_cars) + (dspec::is_id() ? " MOBIL" : " CARS");

    const std::array<CardDef, 5> defs = {{
        {0, {gx, gy, col_w, gh}, &t_gar,
         "GARAGE", "GARASI",
         "View & switch your owned car collection", "Lihat & ganti koleksi mobil Anda",
         dspec::pal::kBlue, true, dspec::tr("COLLECTION", "KOLEKSI"), gar_badge_r},
        {1, {gx + col_w + gap, gy, col_w, row_h}, &t_sng,
         "SINGLE RACE", "BALAP TUNGGAL",
         "Compete against AI rivals on any circuit", "Balapan lawan AI di berbagai sirkuit",
         dspec::pal::kRed, false, dspec::tr("ARCADE", "ARCADE"), dspec::tr("6 CARS", "6 MOBIL")},
        {2, {gx + (col_w + gap) * 2.0f, gy, col_w, row_h}, &t_tt,
         "TIME TRIAL", "UJI WAKTU",
         "Set your fastest lap time on track", "Cetak catatan waktu lap tercepat",
         dspec::pal::kBlue, false, "", ""},
        {3, {gx + col_w + gap, gy + row_h + gap, col_w, row_h}, &t_2p,
         "2-PLAYER BATTLE", "DUEL 2 PEMAIN",
         "Head-to-head split-screen race", "Duel balap layar belah dua pemain",
         dspec::pal::kRed, false, "", ""},
        {4, {gx + (col_w + gap) * 2.0f, gy + row_h + gap, col_w, row_h}, &t_onl,
         "ONLINE BATTLE", "BALAP ONLINE",
         "Compete online or over local network", "Balapan lewat jaringan online / LAN",
         dspec::pal::kBlue, false, "", ""},
    }};

    for (const CardDef& cd : defs) {
        const bool focused = (game_sel_ == cd.slot);
        const UiRect& c = cd.rect;

        // Subtle shadow behind card
        ui.fill(c.x + 2.0f, c.y + 3.0f, c.w, c.h, Color{0, 0, 0, focused ? u8(145) : u8(90)});

        // Full-bleed photograph
        draw_cover(r, *cd.tex, c.x, c.y, c.w, c.h, 255);

        // Dim unfocused cards subtly so focused card pops unmistakably
        if (!focused) {
            ui.fill(c.x, c.y, c.w, c.h, Color{6, 10, 16, 56});
        }

        // Forza-style crisp dark lower caption band + soft fade above
        const float band_h = cd.tall ? 54.0f : 44.0f;
        const float fade_h = cd.tall ? 46.0f : 26.0f;
        dspec::draw_grad_v(r, c.x, c.bottom() - band_h - fade_h, c.w, fade_h,
                           Color{8, 10, 15, 0}, Color{8, 10, 15, 214});
        ui.fill(c.x, c.bottom() - band_h, c.w, band_h, Color{8, 10, 15, 224});

        // Optional Forza top-right ribbon tag (e.g., "ARCADE | 6 CARS")
        if (!cd.badge_l.empty() && !cd.badge_r.empty()) {
            const float bw1 = Ui::text_width(cd.badge_l) + 10.0f;
            const float bw2 = Ui::text_width(cd.badge_r) + 10.0f;
            const float bh = 13.0f;
            const float by = c.y + 6.0f;
            const float bx2 = c.right() - 6.0f - bw2;
            const float bx1 = bx2 - bw1;
            ui.fill(bx1, by, bw1, bh, Color{14, 16, 22, 210});
            ui.fill(bx2, by, bw2, bh, Color{cd.accent.r, cd.accent.g, cd.accent.b, 228});
            ui.text_center_in(bx1, bw1, by + 2.5f, cd.badge_l, Color{236, 240, 248, 245});
            ui.text_center_in(bx2, bw2, by + 2.5f, cd.badge_r, Color{255, 255, 255, 255});
        }

        // Card Title & Subtitle inside lower dark band
        const std::string title = dspec::is_id() ? cd.title_id : cd.title_en;
        const std::string sub = dspec::is_id() ? cd.sub_id : cd.sub_en;
        const float tx = c.x + 10.0f;
        const float ty = c.bottom() - band_h + (cd.tall ? 12.0f : 8.0f);
        draw_shadow_text(ui, tx, ty, Ui::clip(title, c.w - 20.0f), Color{252, 253, 255, 255});
        ui.text(tx, ty + 14.0f, Ui::elide(sub, c.w - 20.0f), Color{186, 194, 208, 228});

        // Racing stripe & luminous border when focused
        if (focused) {
            ui.fill(c.x, c.y, c.w, 2.5f, cd.accent);
            ui.frame_round(c.x - 1.0f, c.y - 1.0f, c.w + 2.0f, c.h + 2.0f, 2.5f, 1.8f, Color{248, 250, 255, 245});
        } else {
            ui.frame_round(c.x, c.y, c.w, c.h, 2.0f, 0.8f, Color{255, 255, 255, 38});
        }

        game_hits_.add(c, cd.slot);
        ui.touch_first(c);
    }

    // 4. Forza-style Bottom Navigation Row (logo bottom-left, prompts bottom-right)
    const float foot_y = H - 22.0f;
    // Left emblem mark + GT4 D-SPEC 7 wordmark
    dspec::draw_icon(app, gx, foot_y - 2.0f, 14.0f);
    ui.text(gx + 19.0f, foot_y + 1.0f, "GRAN TURISMO 4  //  D-SPEC 7", Color{236, 240, 248, 232});

    // Right button prompts
    ui.text_right(gx + grid_w, foot_y + 1.0f,
                  dspec::tr("{Cross} Select    {Circle} Main Menu",
                            "{Cross} Pilih    {Circle} Menu Utama"),
                  Color{236, 240, 248, 240});
}

void DspecMenuUi::render_category(App& /*app*/, Runtime& rt, LiveWidget& page, Ui& ui) {
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();

    const Tex& base = load_tex(category_base_, dspec_art::kCategoryBasePng, dspec_art::kCategoryBasePng_size);

    // Full-bleed atmospheric edge fill for ultra-wide / tall displays, then exact 16:9 centered hero stage
    draw_cover(r, base, 0, 0, W, H, 255);
    ui.fill(0, 0, W, H, Color{6, 10, 16, 110});

    constexpr float kAspect = 16.0f / 9.0f;
    float st_w = W, st_h = H;
    if (W / std::max(1.0f, H) > kAspect) {
        st_h = H;
        st_w = H * kAspect;
    } else {
        st_w = W;
        st_h = W / kAspect;
    }
    const float sx = (W - st_w) * 0.5f;
    const float sy = (H - st_h) * 0.5f;
    if (base.tex) {
        const SDL_FRect dst{sx, sy, st_w, st_h};
        SDL_SetTextureAlphaMod(base.tex, 255);
        SDL_RenderTexture(r, base.tex, nullptr, &dst);
    }

    auto pt = [&](float nx, float ny) -> SDL_FPoint {
        return {sx + nx * st_w, sy + ny * st_h};
    };

    // Exact 4 metallic wing polygons matching category_base.png (1280x720 normalized coords)
    // 0: Top-Left (World Circuits)
    cat_polys_[0] = {pt(0.084f, 0.160f), pt(0.422f, 0.186f), pt(0.464f, 0.304f), pt(0.392f, 0.440f), pt(0.028f, 0.436f), {}};
    cat_poly_counts_[0] = 5;
    // 1: Top-Right (Original Circuits)
    cat_polys_[1] = {pt(0.578f, 0.186f), pt(0.916f, 0.160f), pt(0.972f, 0.436f), pt(0.608f, 0.440f), pt(0.536f, 0.304f), {}};
    cat_poly_counts_[1] = 5;
    // 2: Bottom-Left (City Courses)
    cat_polys_[2] = {pt(0.028f, 0.500f), pt(0.392f, 0.504f), pt(0.462f, 0.658f), pt(0.414f, 0.808f), pt(0.084f, 0.812f), {}};
    cat_poly_counts_[2] = 5;
    // 3: Bottom-Right (Dirt & Snow)
    cat_polys_[3] = {pt(0.608f, 0.504f), pt(0.972f, 0.500f), pt(0.916f, 0.812f), pt(0.586f, 0.808f), pt(0.538f, 0.658f), {}};
    cat_poly_counts_[3] = 5;

    const auto wings = resolve_category_wings(page);

    struct WingCopy {
        const char* en;
        const char* id;
        bool right_align;
        float tx, ty; // normalized text anchor
    };
    constexpr WingCopy kWings[4] = {
        {"WORLD CIRCUITS", "SIRKUIT DUNIA", false, 0.068f, 0.336f},
        {"ORIGINAL CIRCUITS", "SIRKUIT ORISINAL", true, 0.932f, 0.336f},
        {"CITY COURSES", "SIRKUIT KOTA", false, 0.094f, 0.696f},
        {"DIRT & SNOW", "TANAH & SALJU", true, 0.906f, 0.696f},
    };

    for (int i = 0; i < 4; ++i) {
        const bool focused = (cat_sel_ == i);
        const SDL_FPoint* poly = cat_polys_[size_t(i)].data();
        const int cnt = cat_poly_counts_[size_t(i)];

        // Bounding rect for touch_first priority
        float minx = poly[0].x, maxx = poly[0].x, miny = poly[0].y, maxy = poly[0].y;
        for (int k = 1; k < cnt; ++k) {
            minx = std::min(minx, poly[k].x), maxx = std::max(maxx, poly[k].x);
            miny = std::min(miny, poly[k].y), maxy = std::max(maxy, poly[k].y);
        }
        ui.touch_first({minx, miny, maxx - minx, maxy - miny});

        if (focused) {
            // Subtle luminous highlight sheen + crisp metallic glow border around active wing
            draw_poly_fill(r, poly, cnt, Color{255, 255, 255, 16});
            draw_poly_outline(r, poly, cnt, 4.0f, Color{96, 182, 255, 115});
            draw_poly_outline(r, poly, cnt, 1.8f, Color{248, 252, 255, 248});
        } else {
            // Gently dim unfocused wings so selection reads instantly
            draw_poly_fill(r, poly, cnt, Color{6, 10, 16, 74});
        }

        // Read LIVE course count (e.g. "41/41") from GT4's real CategoryRoot wing widget
        std::string count_str;
        if (wings[size_t(i)]) {
            if (const auto info = wings[size_t(i)]->child("info")) count_str = info->data.text("text");
            if (count_str.empty()) count_str = read_widget_text(rt, &page, wings[size_t(i)].get());
        }
        // Format "41/41" -> "41 / 41" for clean visual rhythm
        if (const size_t sl = count_str.find('/'); sl != std::string::npos && (sl == 0 || count_str[sl - 1] != ' ')) {
            count_str.insert(sl + 1, " ");
            count_str.insert(sl, " ");
        }

        const std::string title = dspec::is_id() ? kWings[i].id : kWings[i].en;
        const float px = sx + kWings[i].tx * st_w;
        const float py = sy + kWings[i].ty * st_h;
        const Color tcol = focused ? Color{255, 255, 255, 255} : Color{226, 232, 242, 228};
        const Color ccol = focused ? Color{242, 248, 255, 252} : Color{206, 214, 226, 218};

        // Crisp double drop-shadow (no boxy rectangle) matching the clean 3az00n.png reference
        if (kWings[i].right_align) {
            const float title_w = Ui::text_width(title, 2);
            ui.text_big(px - title_w + 1.8f, py + 1.8f, title, 2, Color{0, 0, 0, 210});
            draw_shadow_big(ui, px - title_w, py, title, 2, tcol);
            if (!count_str.empty()) {
                ui.text_right(px + 1.4f, py + 17.8f, count_str, Color{0, 0, 0, 210});
                draw_shadow_text_right(ui, px, py + 17.0f, count_str, ccol);
            }
        } else {
            ui.text_big(px + 1.8f, py + 1.8f, title, 2, Color{0, 0, 0, 210});
            draw_shadow_big(ui, px, py, title, 2, tcol);
            if (!count_str.empty()) {
                ui.text(px + 1.4f, py + 17.8f, count_str, Color{0, 0, 0, 210});
                draw_shadow_text(ui, px, py + 17.0f, count_str, ccol);
            }
        }
    }

    // Center Carbon-Fiber Circle Mode Title ("SINGLE / RACE", "TIME / TRIAL", "2-PLAYER / BATTLE")
    std::string mode_raw;
    if (const auto gn = page.child("GameName")) mode_raw = read_widget_text(rt, &page, gn.get());
    if (mode_raw.empty())
        if (const auto t = page.child("Title")) mode_raw = read_widget_text(rt, &page, t.get());
    if (mode_raw.empty()) mode_raw = "SINGLE RACE";

    const std::string low_mode = to_lower(mode_raw);
    std::string line1 = "SINGLE", line2 = "RACE";
    if (low_mode.find("time") != std::string::npos) {
        line1 = dspec::tr("TIME", "UJI");
        line2 = dspec::tr("TRIAL", "WAKTU");
    } else if (low_mode.find("2") != std::string::npos || low_mode.find("two") != std::string::npos || low_mode.find("battle") != std::string::npos) {
        line1 = dspec::tr("2-PLAYER", "DUEL");
        line2 = dspec::tr("BATTLE", "2 PEMAIN");
    } else {
        line1 = dspec::tr("SINGLE", "BALAP");
        line2 = dspec::tr("RACE", "TUNGGAL");
    }

    const float cx = sx + st_w * 0.500f;
    const float cy = sy + st_h * 0.486f;
    const float w1 = Ui::text_width(line1, 2);
    const float w2 = Ui::text_width(line2, 2);
    draw_shadow_big(ui, cx - w1 * 0.5f, cy - 16.0f, line1, 2, Color{248, 250, 255, 255});
    draw_shadow_big(ui, cx - w2 * 0.5f, cy + 2.0f, line2, 2, Color{248, 250, 255, 255});

    // Bottom Dark Control Bar ("{Cross} Select   {Circle} Back")
    constexpr float kFootH = 20.0f;
    ui.fill(0, H - kFootH, W, kFootH, Color{8, 10, 14, 218});
    ui.fill(0, H - kFootH, W, 1.0f, Color{255, 255, 255, 36});
    const std::string foot = dspec::tr("{Cross} Select     {Circle} Back", "{Cross} Pilih     {Circle} Kembali");
    ui.text(S.x + 12.0f, H - kFootH + 6.0f, foot, Color{238, 242, 250, 245});

    // Clickable Back region on bottom-left/right for touch convenience
    const std::string back_lbl = dspec::tr("< Back", "< Kembali");
    const float bw = Ui::text_width(back_lbl) + 16.0f;
    cat_back_pill_ = {S.right() - bw - 10.0f, H - kFootH + 3.0f, bw, 14.0f};
    ui.fill_round(cat_back_pill_.x, cat_back_pill_.y, cat_back_pill_.w, cat_back_pill_.h, 7.0f, Color{255, 255, 255, 18});
    ui.frame_round(cat_back_pill_.x, cat_back_pill_.y, cat_back_pill_.w, cat_back_pill_.h, 7.0f, 0.8f, Color{255, 255, 255, 62});
    ui.text_center_in(cat_back_pill_.x, cat_back_pill_.w, cat_back_pill_.y + 3.0f, back_lbl, Color{236, 242, 252, 240});
    ui.touch_first(cat_back_pill_);
}

} // namespace gt4r
