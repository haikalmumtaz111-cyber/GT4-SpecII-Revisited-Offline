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

namespace dspec_art {
extern const unsigned char kTitleBgPng[];
extern const std::size_t kTitleBgPng_size;
extern const unsigned char kGt4LogoPng[];
extern const std::size_t kGt4LogoPng_size;
extern const unsigned char kArcadeBgPng[];
extern const std::size_t kArcadeBgPng_size;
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
extern const unsigned char kCategoryBgPng[];
extern const std::size_t kCategoryBgPng_size;
extern const unsigned char kCategoryWingsPng[];
extern const std::size_t kCategoryWingsPng_size;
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

// Concise 1-2 line descriptions engineered to fit cleanly inside the Main Menu glass panel without clipping.
constexpr TitleEntryMeta kTitleMeta[] = {
    {"ResumeRace", "RESUME RACE", "LANJUT BALAP",
     "Continue your suspended race right where you paused.",
     "Lanjutkan balapan yang sempat dijeda."},
    {"Arcade", "ARCADE MODE", "MODE ARCADE",
     "Single Race, Time Trial, 2P Battle, Online & Garage.",
     "Balap Tunggal, Uji Waktu, Duel 2P, Online & Garasi."},
    {"GTmode", "GRAN TURISMO MODE", "MODE GRAN TURISMO",
     "Build your racing career, tune cars & win championships.",
     "Bangun karier balap, tuning mobil & raih kejuaraan."},
    {"Leaderboards", "LEADERBOARDS", "PAPAN SKOR",
     "Compare fastest lap times and global rankings.",
     "Bandingkan catatan lap tercepat & peringkat global."},
    {"Replay", "REPLAY THEATER", "TEATER REPLAY",
     "Watch saved race replays and camera highlights.",
     "Tonton ulang rekaman balapan tersimpan."},
    {"ReplayTheater", "REPLAY THEATER", "TEATER REPLAY",
     "Watch saved race replays and camera highlights.",
     "Tonton ulang rekaman balapan tersimpan."},
    {"ReplayTheatre", "REPLAY THEATER", "TEATER REPLAY",
     "Watch saved race replays and camera highlights.",
     "Tonton ulang rekaman balapan tersimpan."},
    {"RspecSettings", "D-SPEC 7 SETTINGS", "PENGATURAN D-SPEC 7",
     "Mods, graphics, controls, AI pace & language.",
     "Mod, grafik, kontrol, AI & pilihan bahasa."},
    {"Option", "OPTIONS", "OPSI GAME",
     "Gran Turismo 4 gameplay, audio & unit settings.",
     "Pengaturan gameplay, audio & satuan GT4."},
    {"Save", "SAVE GAME", "SIMPAN GAME",
     "Save or manage your memory card progress.",
     "Simpan & kelola progres kartu memori."},
    {"Credit", "CREDITS", "KREDIT",
     "Gran Turismo 4 & Spec II development credits.",
     "Daftar kreator Gran Turismo 4 & Spec II."},
    {"ModCredit", "MOD CREDITS", "KREDIT MOD",
     "GT4 Spec II & community mod contributors.",
     "Kontributor mod GT4 Spec II."},
};

std::pair<std::string, std::string> title_row_copy(Runtime& rt, const LiveWidget& page, const LiveWidget& row) {
    for (const TitleEntryMeta& m : kTitleMeta) {
        if (row.name == m.name) {
            return {dspec::is_id() ? m.title_id : m.title_en, dspec::is_id() ? m.desc_id : m.desc_en};
        }
    }
    const std::string low = to_lower(row.name);
    if (low.find("replay") != std::string::npos) {
        return {dspec::tr("REPLAY THEATER", "TEATER REPLAY"),
                dspec::tr("Watch saved race replays and camera highlights.", "Tonton ulang rekaman balapan tersimpan.")};
    }
    std::string raw = read_widget_text(rt, &page, &row);
    if (raw.empty()) raw = row.name;
    return {to_upper(raw), dspec::tr("Open this menu.", "Buka menu ini.")};
}

void draw_shadow_text(Ui& ui, float x, float y, std::string_view s, Color fg, Color shadow = Color{0, 0, 0, 200}) {
    ui.text(x + 0.9f, y + 0.9f, s, shadow);
    ui.text(x, y, s, fg);
}

void draw_shadow_text_right(Ui& ui, float right, float y, std::string_view s, Color fg, Color shadow = Color{0, 0, 0, 200}) {
    ui.text_right(right + 0.9f, y + 0.9f, s, shadow);
    ui.text_right(right, y, s, fg);
}

void draw_shadow_big(Ui& ui, float x, float y, std::string_view s, int scale, Color fg, Color shadow = Color{0, 0, 0, 215}) {
    ui.text_big(x + 1.2f, y + 1.2f, s, scale, shadow);
    ui.text_big(x, y, s, scale, fg);
}

void draw_home_icon(SDL_Renderer* r, float x, float y, float s, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const float mid = x + s * 0.5f;
    SDL_RenderLine(r, x + 1.0f, y + s * 0.48f, mid, y + 1.0f);
    SDL_RenderLine(r, mid, y + 1.0f, x + s - 1.0f, y + s * 0.48f);
    SDL_RenderLine(r, x + 2.5f, y + s * 0.44f, x + 2.5f, y + s - 1.0f);
    SDL_RenderLine(r, x + s - 2.5f, y + s * 0.44f, x + s - 2.5f, y + s - 1.0f);
    SDL_RenderLine(r, x + 2.5f, y + s - 1.0f, x + s - 2.5f, y + s - 1.0f);
}

void draw_chevron_right(SDL_Renderer* r, float cx, float cy, float sz, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const float x0 = cx - sz * 0.55f;
    const float x1 = cx + sz * 0.45f;
    for (float ox : {0.0f, 0.7f}) {
        SDL_RenderLine(r, x0 + ox, cy - sz, x1 + ox, cy);
        SDL_RenderLine(r, x1 + ox, cy, x0 + ox, cy + sz);
    }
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
    drop(arcade_bg_);
    drop(card_garage_);
    drop(card_single_);
    drop(card_timetrial_);
    drop(card_2p_);
    drop(card_online_);
    drop(category_bg_);
    drop(category_wings_);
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
    for (int i = 0; i < count; ++i) verts[static_cast<std::size_t>(i)] = {{pts[i].x, pts[i].y}, fc, {0, 0}};
    std::vector<int> idx;
    idx.reserve(static_cast<std::size_t>(count - 2) * 3);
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
    verts.reserve(static_cast<std::size_t>(count) * 4);
    idx.reserve(static_cast<std::size_t>(count) * 6);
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
    const std::vector<menu::FocusCandidate> cands = menu::focus_candidates(page, false);
    auto claim = [&](int slot, const std::shared_ptr<LiveWidget>& w) {
        if (!w || out[static_cast<std::size_t>(slot)]) return;
        out[static_cast<std::size_t>(slot)] = w;
    };
    for (const auto& c : cands) {
        if (!c.widget) continue;
        const std::string low = to_lower(c.widget->name);
        if (low.find("single") != std::string::npos || low == "1p") claim(1, c.widget);
        else if (low.find("time") != std::string::npos) claim(2, c.widget);
        else if (low.find("lan") != std::string::npos || low.find("online") != std::string::npos || low.find("net") != std::string::npos) claim(4, c.widget);
        else if (low.find("2p") != std::string::npos || low.find("two") != std::string::npos || low.find("split") != std::string::npos || low.find("battle") != std::string::npos) claim(3, c.widget);
    }
    if (!out[1]) claim(1, page.child("SingleRace"));
    if (!out[2]) claim(2, page.child("TimeTrial"));
    if (!out[3]) {
        if (auto w = page.child("SplitBattle")) claim(3, w);
        else if (auto w2 = page.child("Battle2P")) claim(3, w2);
        else if (auto w3 = page.child("2PBattle")) claim(3, w3);
    }
    if (!out[4]) claim(4, page.child("LANBattle"));
    for (const auto& c : cands) {
        if (!c.widget) continue;
        bool used = false;
        for (int s = 1; s <= 4; ++s)
            if (out[static_cast<std::size_t>(s)] == c.widget) used = true;
        if (used) continue;
        for (int s = 1; s <= 4; ++s) {
            if (!out[static_cast<std::size_t>(s)]) {
                out[static_cast<std::size_t>(s)] = c.widget;
                break;
            }
        }
    }
    return out;
}

std::array<std::shared_ptr<LiveWidget>, 4> DspecMenuUi::resolve_category_wings(LiveWidget& page) const {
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
    hop_mask_black_ = false;
    if (hop_ == GarageHop::None || rt.finished() || !rt.project()) return;
    ++hop_frames_;
    const std::string proj = rt.project()->name();
    LiveWidget* page = rt.current_page();
    const std::string pname = page ? page->name : std::string();

    auto hop_top_to_arcade = [&](int target_slot) {
        hop_mask_black_ = true;
        if (!scripts_accepting_input(rt)) return;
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
        hop_mask_black_ = false;
        game_sel_ = target_slot;
        last_game_sel_ = target_slot;
        fade_in_alpha_ = 1.0f;
    };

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
        if (proj == "arcade" && pname == "TopRoot") {
            hop_top_to_arcade(0);
        } else if (proj == "arcade" && pname == "GameRoot") {
            hop_ = GarageHop::None;
            game_sel_ = 0;
            last_game_sel_ = 0;
        }
    } else if (hop_ == GarageHop::InOnline) {
        if (proj == "arcade" && pname == "TopRoot") {
            hop_top_to_arcade(4);
        } else if (proj == "arcade" && pname == "GameRoot" && hop_frames_ > 120) {
            // Cancelled or failed before leaving GameRoot
            hop_ = GarageHop::None;
        }
    }
}

void DspecMenuUi::begin_fade_nav(int key) {
    if (pending_.active) return;
    pending_.active = true;
    pending_.alpha = 0.0f;
    pending_.key = key;
}

void DspecMenuUi::tick_transition(App& /*app*/, Runtime& rt, float dt, bool player) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    if (!player || !dspec::gt7_theme()) {
        pending_ = {};
        fade_in_alpha_ = 0.0f;
        last_page_key_.clear();
        return;
    }

    std::string page_key;
    if (!rt.finished() && rt.project()) {
        if (const LiveWidget* page = rt.current_page()) {
            page_key = rt.project()->name() + "::" + page->name;
        }
    }

    if (pending_.active) {
        if (rt.finished() || !rt.project() || !rt.current_page()) {
            pending_.active = false;
            pending_.alpha = 0.0f;
        } else {
            pending_.alpha = std::min(1.0f, pending_.alpha + dt * 9.5f); // ~105ms dip to black
            if (pending_.alpha >= 1.0f) {
                const auto k = static_cast<menu::Key>(pending_.key);
                pending_.active = false;
                pending_.alpha = 0.0f;
                fade_in_alpha_ = 1.0f;
                rt.key(k);
            }
        }
    } else {
        if (!last_page_key_.empty() && !page_key.empty() && page_key != last_page_key_) {
            // Trigger automatic smooth fade-in only when GT4's own MColorTransition isn't already covering the screen
            if (rt.fade_cover() < 0.35f) {
                fade_in_alpha_ = std::max(fade_in_alpha_, 0.96f);
            }
        }
        if (fade_in_alpha_ > 0.0f) {
            if (rt.fade_cover() <= 0.05f) {
                fade_in_alpha_ = std::max(0.0f, fade_in_alpha_ - dt * 4.6f); // ~215ms smooth reveal
            }
        }
    }

    if (!page_key.empty()) last_page_key_ = page_key;
}

void DspecMenuUi::render_fade(Ui& ui) const {
    float a = hop_mask_black_ ? 1.0f : (pending_.active ? pending_.alpha : fade_in_alpha_);
    a = std::clamp(a, 0.0f, 1.0f);
    if (a <= 0.005f) return;
    // Smoothstep curve for cinematic fade-out and fade-in
    const float eased = a * a * (3.0f - 2.0f * a);
    ui.fill(0, 0, ui.width(), ui.height(), Color{0, 0, 0, u8(std::clamp(eased, 0.0f, 1.0f) * 255.0f)});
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
        const PageKind prev = last_page_;
        last_page_ = kind;
        if (kind == PageKind::GameRoot) {
            const auto cards = resolve_game_cards(*page);
            if (prev == PageKind::CategoryRoot || prev == PageKind::None) {
                game_sel_ = std::clamp(last_game_sel_, 0, 4);
                if (game_sel_ >= 1 && cards[static_cast<std::size_t>(game_sel_)]) {
                    rt.set_focus(*page, cards[static_cast<std::size_t>(game_sel_)]);
                }
            } else {
                const auto foc = page->focus.lock();
                game_sel_ = 1;
                for (int s = 1; s <= 4; ++s)
                    if (foc && cards[static_cast<std::size_t>(s)] == foc) game_sel_ = s;
                last_game_sel_ = game_sel_;
            }
        } else if (kind == PageKind::CategoryRoot) {
            const auto wings = resolve_category_wings(*page);
            const auto foc = page->focus.lock();
            cat_sel_ = 0;
            for (int s = 0; s < 4; ++s)
                if (foc && wings[static_cast<std::size_t>(s)] == foc) cat_sel_ = s;
        }
    }

    if (pending_.active) return Action::None;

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

    auto accept_selected = [&]() {
        if (!box || rows.empty()) {
            rt.key(menu::Key::Accept);
            return;
        }
        const int idx = std::clamp(box->index(), 0, int(rows.size()) - 1);
        const std::string& rname = rows[static_cast<std::size_t>(idx)]->name;
        // Pages without native MColorTransition get a crisp dip-to-black transition
        if (rname == "Arcade" || rname == "Leaderboards") {
            begin_fade_nav(int(menu::Key::Accept));
        } else {
            rt.key(menu::Key::Accept);
        }
    };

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
                    rt.set_focus(page, rows[static_cast<std::size_t>(idx)]);
                }
                if (a.kind == PointerInput::Action::Kind::Click) {
                    if (!a.finger || was_selected) accept_selected();
                }
            }
        }
    }

    if (!ready) return Action::None;
    const int dv = m.vertical();
    if (dv < 0) rt.key(menu::Key::Up);
    else if (dv > 0) rt.key(menu::Key::Down);
    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) accept_selected();
    else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) rt.key(menu::Key::Cancel);
    return Action::None;
}

DspecMenuUi::Action DspecMenuUi::update_game(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const auto cards = resolve_game_cards(page);
    const bool ready = keys_on && scripts_accepting_input(rt);

    auto focus_card = [&](int next, bool play_snd) {
        next = std::clamp(next, 0, 4);
        if (next == game_sel_) return;
        game_sel_ = next;
        last_game_sel_ = next;
        if (next >= 1 && cards[static_cast<std::size_t>(next)]) {
            rt.set_focus(page, cards[static_cast<std::size_t>(next)]);
        }
        if (play_snd) rt.navigate_sound(page);
    };

    auto activate_card = [&](int slot) {
        last_game_sel_ = slot;
        if (slot == 0) {
            start_garage_hop(app, rt);
            return;
        }
        if (slot >= 1 && slot <= 4 && cards[static_cast<std::size_t>(slot)]) {
            rt.set_focus(page, cards[static_cast<std::size_t>(slot)]);
            if (slot == 4) {
                // Online Battle switches projects with native fade; mark hop so exit returns to Arcade Mode
                hop_ = GarageHop::InOnline;
                hop_frames_ = 0;
                rt.key(menu::Key::Accept);
            } else {
                last_arcade_mode_ = slot; // 1=SingleRace, 2=TimeTrial, 3=SplitBattle
                begin_fade_nav(int(menu::Key::Accept));
            }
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
                begin_fade_nav(int(menu::Key::Cancel));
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
            begin_fade_nav(int(menu::Key::Cancel));
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const int dv = m.vertical();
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
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) {
        begin_fade_nav(int(menu::Key::Cancel));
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
        if (wings[static_cast<std::size_t>(next)]) rt.set_focus(page, wings[static_cast<std::size_t>(next)]);
        if (play_snd) rt.navigate_sound(page);
    };

    auto activate_wing = [&](int idx) {
        if (idx >= 0 && idx < 4 && wings[static_cast<std::size_t>(idx)]) {
            rt.set_focus(page, wings[static_cast<std::size_t>(idx)]);
            begin_fade_nav(int(menu::Key::Accept));
        }
    };

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            int hit = -1;
            for (int i = 0; i < 4; ++i) {
                if (cat_poly_counts_[static_cast<std::size_t>(i)] >= 3 &&
                    point_in_poly(cat_polys_[static_cast<std::size_t>(i)].data(), cat_poly_counts_[static_cast<std::size_t>(i)], a.x, a.y)) {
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
            begin_fade_nav(int(menu::Key::Cancel));
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const int dv = m.vertical();
    if (dh > 0 && (cat_sel_ == 0 || cat_sel_ == 2)) focus_wing(cat_sel_ + 1, true);
    else if (dh < 0 && (cat_sel_ == 1 || cat_sel_ == 3)) focus_wing(cat_sel_ - 1, true);
    if (dv > 0 && (cat_sel_ == 0 || cat_sel_ == 1)) focus_wing(cat_sel_ + 2, true);
    else if (dv < 0 && (cat_sel_ == 2 || cat_sel_ == 3)) focus_wing(cat_sel_ - 2, true);

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        activate_wing(cat_sel_);
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) {
        begin_fade_nav(int(menu::Key::Cancel));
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
    const bool touch = app.touch_ui();

    // 1. Sunset twin white Porsche 911 GT3 RS full-bleed background + subtle left atmospheric wash
    const Tex& bg = load_tex(title_bg_, dspec_art::kTitleBgPng, dspec_art::kTitleBgPng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    dspec::draw_grad_h(r, 0, 0, std::min(W * 0.52f, 430.0f), H, Color{8, 10, 15, 136}, Color{8, 10, 15, 0});
    dspec::draw_grad_v(r, 0, 0, W, 36.0f, Color{10, 12, 16, 122}, Color{10, 12, 16, 0});
    dspec::draw_grad_v(r, 0, H - 38.0f, W, 38.0f, Color{8, 10, 14, 0}, Color{8, 10, 14, 185});

    // 2. Clean Top Frosted Bar (inset horizontally on touch devices to stay clear of L1/R1 buttons)
    constexpr float kTopH = 20.0f;
    ui.fill(0, 0, W, kTopH, Color{20, 22, 27, 192});
    ui.fill(0, kTopH - 1.0f, W, 1.0f, Color{255, 255, 255, 38});

    const float edge_pad = touch ? 74.0f : 12.0f;
    const std::string hub_lbl = "HUB";
    const float hub_w = 40.0f;
    top_hub_pill_ = {S.x + edge_pad, 3.0f, hub_w, 14.0f};
    float mx = 0, my = 0;
    const bool hub_hov = app.mouse_at(mx, my) && top_hub_pill_.contains(mx, my);
    ui.fill_round(top_hub_pill_.x, top_hub_pill_.y, top_hub_pill_.w, top_hub_pill_.h, 7.0f,
                  hub_hov ? Color{240, 244, 252, 232} : Color{16, 20, 28, 172});
    ui.frame_round(top_hub_pill_.x, top_hub_pill_.y, top_hub_pill_.w, top_hub_pill_.h, 7.0f, 0.8f,
                   hub_hov ? Color{255, 255, 255, 240} : Color{255, 255, 255, 82});
    ui.text_center_in(top_hub_pill_.x, top_hub_pill_.w, top_hub_pill_.y + 3.0f, hub_lbl,
                      hub_hov ? Color{12, 14, 18, 255} : Color{238, 242, 248, 245});
    ui.touch_first(top_hub_pill_);

    ui.text_center(6.0f, dspec::tr("MAIN MENU", "MENU UTAMA"), Color{246, 248, 252, 245});

    const menu::GameState& g = rt.game();
    const u32 day = g.today >= menu::GameState::kFirstDay ? (g.today - menu::GameState::kFirstDay + 1) : 1;
    const std::string prof = (dspec::is_id() ? "HARI " : "DAY ") + std::to_string(day) + "  |  CR: " + format_commas(g.money);
    ui.text_right(S.right() - edge_pad, 6.0f, prof, Color{232, 236, 244, 235});

    // 3. Asymmetric Left-Side GT7 Glass Menu Panel (Opsi B v2: clear of D-Pad, uniform rows, right Porsche unobstructed)
    const auto box = title_select_box(page);
    const auto rows = box ? select_rows_of(*box) : std::vector<std::shared_ptr<LiveWidget>>{};
    const int n = int(rows.size());
    const int sel = (box && n > 0) ? std::clamp(box->index(), 0, n - 1) : 0;

    constexpr float kFootH = 18.0f;
    constexpr float kDescH = 22.0f;
    constexpr float kDescGap = 6.5f;
    constexpr float kPadY = 5.0f;

    const float left_inset = touch ? (S.w > 700.0f ? 134.0f : 108.0f) : 34.0f;
    const float panel_w = std::min(224.0f, std::max(178.0f, S.w * 0.31f));
    const float panel_x = S.x + left_inset;

    const float avail_top = kTopH + 26.0f;
    const float avail_bot = H - kFootH - 10.0f;
    const float max_panel_h = (avail_bot - kDescH - kDescGap) - avail_top;

    // Uniform row height (zero accordion jump when scrolling) — fits all 8-9 entries without scroll
    const float row_h = (n <= 8) ? 24.0f : std::max(19.0f, std::min(23.0f, (max_panel_h - kPadY * 2.0f) / float(std::max(1, n))));
    const int max_vis = std::max(4, std::min(n, int(std::floor((max_panel_h - kPadY * 2.0f) / row_h))));
    if (n > max_vis) {
        if (sel < top_scroll_) top_scroll_ = sel;
        if (sel >= top_scroll_ + max_vis) top_scroll_ = sel - max_vis + 1;
        top_scroll_ = std::clamp(top_scroll_, 0, std::max(0, n - max_vis));
    } else {
        top_scroll_ = 0;
    }

    const float panel_h = kPadY * 2.0f + float(max_vis) * row_h;
    const float block_h = panel_h + kDescGap + kDescH;
    const float panel_top = std::max(avail_top, avail_top + ((avail_bot - avail_top) - block_h) * 0.42f);

    // 4. Unified Luminous White GT4 + Matching Italic "D-Spec 7" Hero Logo in the right sunset sky above the hero Porsche
    const Tex& logo = load_tex(gt4_logo_, dspec_art::kGt4LogoPng, dspec_art::kGt4LogoPng_size);
    const float right_x0 = panel_x + panel_w + 16.0f;
    const float right_x1 = S.right() - (touch ? 68.0f : 18.0f);
    const float right_w = std::max(120.0f, right_x1 - right_x0);
    const float logo_h = std::min(118.0f, right_w * 0.46f);
    const float logo_w = (logo.w > 0 && logo.h > 0) ? logo_h * (float(logo.w) / float(logo.h)) : 168.0f;
    const float logo_x = right_x0 + (right_w - logo_w) * 0.5f;
    const float logo_y = 34.0f;
    if (logo.tex) {
        const SDL_FRect dst{logo_x, logo_y, logo_w, logo_h};
        SDL_SetTextureAlphaMod(logo.tex, 255);
        SDL_RenderTexture(r, logo.tex, nullptr, &dst);
    }

    // Draw Left Glass Panel
    ui.fill_round(panel_x, panel_top, panel_w, panel_h, 4.0f, Color{14, 17, 23, 206});
    dspec::draw_grad_v(r, panel_x + 1.0f, panel_top + 1.0f, panel_w - 2.0f, panel_h * 0.24f,
                       Color{255, 255, 255, 16}, Color{255, 255, 255, 0});
    ui.frame_round(panel_x, panel_top, panel_w, panel_h, 4.0f, 0.9f, Color{255, 255, 255, 52});

    std::string active_desc;
    float ry = panel_top + kPadY;
    for (int k = 0; k < max_vis; ++k) {
        const int idx = top_scroll_ + k;
        const bool is_sel = (idx == sel);
        const UiRect rr{panel_x + 2.0f, ry, panel_w - 4.0f, row_h};
        const auto [title, desc] = title_row_copy(rt, page, *rows[static_cast<std::size_t>(idx)]);
        if (is_sel) active_desc = desc;

        char num[8];
        std::snprintf(num, sizeof(num), "%02d", idx + 1);
        const float ty = rr.y + (row_h - 8.0f) * 0.5f;

        if (is_sel) {
            // Crisp GT7 frosted-white elevated selection pill
            const UiRect pr{rr.x + 2.0f, rr.y + 1.0f, rr.w - 4.0f, row_h - 2.0f};
            ui.fill_round(pr.x, pr.y, pr.w, pr.h, 2.5f, Color{242, 245, 252, 246});
            ui.frame_round(pr.x, pr.y, pr.w, pr.h, 2.5f, 0.9f, Color{255, 255, 255, 255});

            ui.text(pr.x + 9.0f, ty, num, Color{84, 94, 110, 232});
            ui.text(pr.x + 27.0f, ty, Ui::clip(title, pr.w - 44.0f), Color{12, 16, 24, 255});
            draw_chevron_right(r, pr.right() - 10.5f, pr.y + pr.h * 0.5f, 3.0f, Color{20, 26, 38, 225});
        } else {
            ui.text(rr.x + 11.0f, ty, num, Color{144, 154, 170, 185});
            ui.text(rr.x + 29.0f, ty, Ui::clip(title, rr.w - 40.0f), Color{220, 226, 236, 228});
            if (k + 1 < max_vis && (idx + 1) != sel) {
                ui.fill(rr.x + 10.0f, rr.bottom() - 0.5f, rr.w - 20.0f, 0.5f, Color{255, 255, 255, 22});
            }
        }

        top_hits_.add(rr, idx);
        ui.touch_first(rr);
        ry += row_h;
    }

    // 5. Flush Single-Line Description Bar right beneath the left menu panel (same exact width, zero overhang)
    const float desc_y = panel_top + panel_h + kDescGap;
    ui.fill_round(panel_x, desc_y, panel_w, kDescH, 3.5f, Color{12, 15, 20, 214});
    ui.frame_round(panel_x, desc_y, panel_w, kDescH, 3.5f, 0.85f, Color{255, 255, 255, 46});
    ui.fill(panel_x + 6.0f, desc_y + 4.5f, 2.0f, kDescH - 9.0f, Color{242, 246, 252, 235});
    if (!active_desc.empty()) {
        ui.text(panel_x + 13.5f, desc_y + (kDescH - 8.0f) * 0.5f,
                Ui::elide(active_desc, panel_w - 20.0f), Color{224, 230, 240, 242});
    }

    // 6. Bottom Frosted Footer Bar (centered prompts on touch devices so D-Pad & face buttons never overlap!)
    ui.fill(0, H - kFootH, W, kFootH, Color{12, 14, 18, 216});
    ui.fill(0, H - kFootH, W, 0.8f, Color{255, 255, 255, 34});
    const std::string prompts = dspec::tr("{Cross} ENTER     {Triangle} BACK     {Up/Down} NAVIGATE",
                                          "{Cross} MASUK     {Triangle} KEMBALI     {Up/Down} PILIH");
    if (touch) {
        ui.text_center(H - kFootH + 5.0f, prompts, Color{236, 240, 248, 240});
    } else {
        ui.text(S.x + 10.0f, H - kFootH + 5.0f,
                Ui::elide("©2006 Sony Computer Entertainment Inc. Developed by Polyphony Digital Inc.", std::max(80.0f, S.w - 230.0f)),
                Color{198, 204, 214, 210});
        ui.text_right(S.right() - 10.0f, H - kFootH + 5.0f, prompts, Color{232, 238, 248, 235});
    }
}

void DspecMenuUi::render_game(App& app, Runtime& rt, LiveWidget& /*page*/, Ui& ui) {
    game_hits_.clear();
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();

    // 1. Background: User's blurred Classic Porsche alpine photo + clean subtle atmospheric dark wash
    const Tex& bg = load_tex(arcade_bg_, dspec_art::kArcadeBgPng, dspec_art::kArcadeBgPng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    dspec::draw_grad_v(r, 0, 0, W, H, Color{10, 12, 16, 98}, Color{6, 8, 12, 168});

    // Generous side margin on touch screens so the 5-card grid clears the D-Pad (left) and face buttons (right) completely
    const float side_guard = touch ? (S.w > 700.0f ? 228.0f : (S.w > 600.0f ? 176.0f : 112.0f)) : 36.0f;
    const float grid_w = std::min(S.w - side_guard, 550.0f);
    const float gx = S.x + (S.w - grid_w) * 0.5f;

    // 2. Clean Forza Motorsport Top Header (no placeholder "M" box)
    const float top_y = 14.0f;
    const float top_h = 22.0f;

    const std::string hdr = dspec::tr("ARCADE MODE", "MODE ARCADE");
    const float hdr_w = std::max(114.0f, Ui::text_width(hdr) + 34.0f);
    ui.fill_round(gx, top_y, hdr_w, top_h, 2.0f, Color{18, 21, 27, 224});
    ui.frame_round(gx, top_y, hdr_w, top_h, 2.0f, 0.85f, Color{255, 255, 255, 34});
    draw_home_icon(r, gx + 9.0f, top_y + 6.0f, 10.0f, Color{236, 242, 252, 240});
    ui.text(gx + 24.0f, top_y + 7.0f, hdr, Color{246, 248, 254, 255});

    float rx = gx + grid_w;
    float mx = 0, my = 0;
    const bool has_mouse = app.mouse_at(mx, my);

    // Compact EN / ID switcher
    const float lang_w = 26.0f;
    game_lang_btn_ = {rx - lang_w, top_y, lang_w, top_h};
    const bool lang_hov = has_mouse && game_lang_btn_.contains(mx, my);
    ui.fill_round(game_lang_btn_.x, game_lang_btn_.y, lang_w, top_h, 2.0f,
                  lang_hov ? Color{44, 52, 66, 236} : Color{22, 26, 33, 218});
    ui.frame_round(game_lang_btn_.x, game_lang_btn_.y, lang_w, top_h, 2.0f, 0.85f, Color{255, 255, 255, 42});
    ui.text_center_in(game_lang_btn_.x, lang_w, top_y + 7.0f, dspec::is_id() ? "ID" : "EN", Color{236, 242, 252, 245});
    ui.touch_first(game_lang_btn_);
    rx -= lang_w + 6.0f;

    // Forza gold-outlined MAIN MENU button
    const std::string mm_lbl = dspec::tr("MAIN MENU", "MENU UTAMA");
    const float mm_w = std::max(102.0f, Ui::text_width(mm_lbl) + 28.0f);
    game_main_menu_btn_ = {rx - mm_w, top_y, mm_w, top_h};
    const bool mm_hov = has_mouse && game_main_menu_btn_.contains(mx, my);
    ui.fill_round(game_main_menu_btn_.x, game_main_menu_btn_.y, mm_w, top_h, 2.0f,
                  mm_hov ? Color{44, 42, 34, 236} : Color{18, 21, 27, 224});
    ui.frame_round(game_main_menu_btn_.x, game_main_menu_btn_.y, mm_w, top_h, 2.0f, 1.2f,
                   mm_hov ? Color{255, 214, 92, 255} : Color{232, 182, 54, 232});
    ui.text_center_in(game_main_menu_btn_.x, mm_w, top_y + 7.0f, mm_lbl, Color{248, 210, 102, 255});
    ui.touch_first(game_main_menu_btn_);

    // 3. Asymmetric 5-Card Forza Grid (1 tall portrait LEFT + 2x2 landscape RIGHT, zero tacky badges/stripes)
    const float gy = 48.0f;
    const float gh = (H - 36.0f) - gy;
    const float gap = 7.5f;
    const float col_w = (grid_w - gap * 2.0f) / 3.0f;
    const float row_h = (gh - gap) * 0.5f;

    const Tex& t_gar = load_tex(card_garage_, dspec_art::kCardGaragePng, dspec_art::kCardGaragePng_size);
    const Tex& t_sng = load_tex(card_single_, dspec_art::kCardSinglePng, dspec_art::kCardSinglePng_size);
    const Tex& t_tt = load_tex(card_timetrial_, dspec_art::kCardTimeTrialPng, dspec_art::kCardTimeTrialPng_size);
    const Tex& t_2p = load_tex(card_2p_, dspec_art::kCard2PPng, dspec_art::kCard2PPng_size);
    const Tex& t_onl = load_tex(card_online_, dspec_art::kCardOnlinePng, dspec_art::kCardOnlinePng_size);

    const int owned_cars = rt.game().garage_count();
    const std::string gar_sub_en = owned_cars > 0 ? (std::to_string(owned_cars) + " cars in your collection") : "View & manage your cars";
    const std::string gar_sub_id = owned_cars > 0 ? (std::to_string(owned_cars) + " mobil dalam koleksi Anda") : "Lihat & kelola koleksi mobil";

    struct CardDef {
        int slot;
        UiRect rect;
        const Tex* tex;
        std::string title;
        std::string sub;
        bool tall;
    };

    const std::array<CardDef, 5> defs = {{
        {0, {gx, gy, col_w, gh}, &t_gar,
         dspec::tr("GARAGE", "GARASI"), dspec::is_id() ? gar_sub_id : gar_sub_en, true},
        {1, {gx + col_w + gap, gy, col_w, row_h}, &t_sng,
         dspec::tr("SINGLE RACE", "BALAP TUNGGAL"),
         dspec::tr("Race against AI on any circuit", "Balapan lawan AI di berbagai sirkuit"), false},
        {2, {gx + (col_w + gap) * 2.0f, gy, col_w, row_h}, &t_tt,
         dspec::tr("TIME TRIAL", "UJI WAKTU"),
         dspec::tr("Set your fastest lap time", "Cetak catatan waktu lap tercepat"), false},
        {3, {gx + col_w + gap, gy + row_h + gap, col_w, row_h}, &t_2p,
         dspec::tr("2-PLAYER BATTLE", "DUEL 2 PEMAIN"),
         dspec::tr("Head-to-head split-screen duel", "Duel layar belah dua pemain"), false},
        {4, {gx + (col_w + gap) * 2.0f, gy + row_h + gap, col_w, row_h}, &t_onl,
         dspec::tr("ONLINE BATTLE", "BALAP ONLINE"),
         dspec::tr("Race online or over local LAN", "Balapan lewat jaringan online / LAN"), false},
    }};

    for (const CardDef& cd : defs) {
        const bool focused = (game_sel_ == cd.slot);
        const UiRect& c = cd.rect;

        ui.fill(c.x + 2.0f, c.y + 3.0f, c.w, c.h, Color{0, 0, 0, focused ? u8(140) : u8(86)});
        draw_cover(r, *cd.tex, c.x, c.y, c.w, c.h, 255);

        if (!focused) {
            ui.fill(c.x, c.y, c.w, c.h, Color{6, 9, 14, 58});
        }

        const float band_h = cd.tall ? 50.0f : 42.0f;
        const float fade_h = cd.tall ? 44.0f : 26.0f;
        dspec::draw_grad_v(r, c.x, c.bottom() - band_h - fade_h, c.w, fade_h,
                           Color{8, 10, 14, 0}, Color{8, 10, 14, 212});
        ui.fill(c.x, c.bottom() - band_h, c.w, band_h, Color{8, 10, 14, 224});

        const float tx = c.x + 10.0f;
        const float ty = c.bottom() - band_h + (cd.tall ? 11.0f : 8.0f);
        draw_shadow_text(ui, tx, ty, Ui::clip(cd.title, c.w - 18.0f), Color{252, 253, 255, 255});
        ui.text(tx, ty + 13.5f, Ui::elide(cd.sub, c.w - 18.0f), Color{186, 194, 208, 224});

        // Authentic Forza focus frame: crisp luminous white border only (zero gaudy colored top bars)
        if (focused) {
            ui.frame_round(c.x - 1.0f, c.y - 1.0f, c.w + 2.0f, c.h + 2.0f, 2.0f, 1.8f, Color{248, 250, 255, 248});
        } else {
            ui.frame_round(c.x, c.y, c.w, c.h, 1.5f, 0.8f, Color{255, 255, 255, 36});
        }

        game_hits_.add(c, cd.slot);
        ui.touch_first(c);
    }

    // 4. Clean Bottom Row (aligned strictly inside grid bounds so it stays clear of touch buttons)
    const float foot_y = H - 22.0f;
    dspec::draw_icon(app, gx, foot_y - 2.0f, 14.0f);
    ui.text(gx + 19.0f, foot_y + 1.0f, "GRAN TURISMO 4   D-SPEC 7", Color{236, 240, 248, 232});
    ui.text_right(gx + grid_w, foot_y + 1.0f,
                  dspec::tr("{Cross} Select    {Triangle} Main Menu",
                            "{Cross} Pilih    {Triangle} Menu Utama"),
                  Color{236, 240, 248, 240});
}

void DspecMenuUi::render_category(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();

    // 1. Full-bleed edge-to-edge Albert Park circuit background (ZERO duplicated wings on ultrawide!)
    const Tex& bg = load_tex(category_bg_, dspec_art::kCategoryBgPng, dspec_art::kCategoryBgPng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    dspec::draw_grad_v(r, 0, 0, W, H, Color{6, 10, 16, 48}, Color{4, 7, 12, 92});

    // 2. Transparent 4-wing chrome & carbon assembly centered cleanly inside touch-safe viewport
    const Tex& wings_tex = load_tex(category_wings_, dspec_art::kCategoryWingsPng, dspec_art::kCategoryWingsPng_size);
    constexpr float kAspect = 16.0f / 9.0f;
    const float max_w = touch ? (S.w > 700.0f ? (S.w - 208.0f) : (S.w > 600.0f ? (S.w - 152.0f) : (S.w - 96.0f))) : W;
    const float max_h = H - 20.0f;
    float st_w = max_w, st_h = max_h;
    if (max_w / std::max(1.0f, max_h) > kAspect) {
        st_h = max_h;
        st_w = st_h * kAspect;
    } else {
        st_w = max_w;
        st_h = st_w / kAspect;
    }
    const float sx = (W - st_w) * 0.5f;
    const float sy = (H - 20.0f - st_h) * 0.5f;
    if (wings_tex.tex) {
        const SDL_FRect dst{sx, sy, st_w, st_h};
        SDL_SetTextureAlphaMod(wings_tex.tex, 255);
        SDL_RenderTexture(r, wings_tex.tex, nullptr, &dst);
    }

    auto pt = [&](float nx, float ny) -> SDL_FPoint {
        return {sx + nx * st_w, sy + ny * st_h};
    };

    // Inner glass pane polygons (strictly inside the chrome bezel, for smooth dim/lift + hit testing)
    cat_polys_[0] = {pt(0.088f, 0.168f), pt(0.418f, 0.194f), pt(0.456f, 0.304f), pt(0.390f, 0.436f), pt(0.036f, 0.432f), {}};
    cat_poly_counts_[0] = 5;
    cat_polys_[1] = {pt(0.582f, 0.194f), pt(0.912f, 0.168f), pt(0.964f, 0.432f), pt(0.610f, 0.436f), pt(0.544f, 0.304f), {}};
    cat_poly_counts_[1] = 5;
    cat_polys_[2] = {pt(0.034f, 0.506f), pt(0.390f, 0.508f), pt(0.456f, 0.656f), pt(0.410f, 0.802f), pt(0.090f, 0.806f), {}};
    cat_poly_counts_[2] = 5;
    cat_polys_[3] = {pt(0.610f, 0.508f), pt(0.966f, 0.506f), pt(0.910f, 0.806f), pt(0.590f, 0.802f), pt(0.544f, 0.656f), {}};
    cat_poly_counts_[3] = 5;

    const auto wings = resolve_category_wings(page);

    struct WingCopy {
        const char* en;
        const char* id;
        bool right_align;
        float tx, ty;
    };
    constexpr WingCopy kWings[4] = {
        {"WORLD CIRCUITS", "SIRKUIT DUNIA", false, 0.068f, 0.332f},
        {"ORIGINAL CIRCUITS", "SIRKUIT ORISINAL", true, 0.932f, 0.332f},
        {"CITY COURSES", "SIRKUIT KOTA", false, 0.094f, 0.692f},
        {"DIRT & SNOW", "TANAH & SALJU", true, 0.906f, 0.692f},
    };

    for (int i = 0; i < 4; ++i) {
        const bool focused = (cat_sel_ == i);
        const SDL_FPoint* poly = cat_polys_[static_cast<std::size_t>(i)].data();
        const int cnt = cat_poly_counts_[static_cast<std::size_t>(i)];

        float minx = poly[0].x, maxx = poly[0].x, miny = poly[0].y, maxy = poly[0].y;
        for (int k = 1; k < cnt; ++k) {
            minx = std::min(minx, poly[k].x), maxx = std::max(maxx, poly[k].x);
            miny = std::min(miny, poly[k].y), maxy = std::max(maxy, poly[k].y);
        }
        ui.touch_first({minx, miny, maxx - minx, maxy - miny});

        // Clean focus contrast without harsh jagged polygon lines clashing against the curved chrome bezel
        if (focused) {
            draw_poly_fill(r, poly, cnt, Color{255, 255, 255, 24});
        } else {
            draw_poly_fill(r, poly, cnt, Color{5, 8, 14, 96});
        }

        std::string count_str;
        if (wings[static_cast<std::size_t>(i)]) {
            if (const auto info = wings[static_cast<std::size_t>(i)]->child("info")) count_str = info->data.text("text");
            if (count_str.empty()) count_str = read_widget_text(rt, &page, wings[static_cast<std::size_t>(i)].get());
        }
        if (const size_t sl = count_str.find('/'); sl != std::string::npos && (sl == 0 || count_str[sl - 1] != ' ')) {
            count_str.insert(sl + 1, " ");
            count_str.insert(sl, " ");
        }

        const std::string title = dspec::is_id() ? kWings[i].id : kWings[i].en;
        const float px = sx + kWings[i].tx * st_w;
        const float py = sy + kWings[i].ty * st_h;
        const Color tcol = focused ? Color{255, 255, 255, 255} : Color{216, 222, 232, 212};
        const Color ccol = focused ? Color{240, 246, 255, 252} : Color{186, 194, 208, 198};

        const float title_w = Ui::text_width(title, 2);
        if (kWings[i].right_align) {
            ui.text_big(px - title_w + 1.8f, py + 1.8f, title, 2, Color{0, 0, 0, 215});
            draw_shadow_big(ui, px - title_w, py, title, 2, tcol);
            if (focused) {
                dspec::draw_grad_h(r, px - title_w, py + 15.5f, title_w, 1.5f, Color{255, 255, 255, 0}, Color{245, 250, 255, 240});
            }
            if (!count_str.empty()) {
                ui.text_right(px + 1.4f, py + 19.5f, count_str, Color{0, 0, 0, 215});
                draw_shadow_text_right(ui, px, py + 18.8f, count_str, ccol);
            }
        } else {
            ui.text_big(px + 1.8f, py + 1.8f, title, 2, Color{0, 0, 0, 215});
            draw_shadow_big(ui, px, py, title, 2, tcol);
            if (focused) {
                dspec::draw_grad_h(r, px, py + 15.5f, title_w, 1.5f, Color{245, 250, 255, 240}, Color{255, 255, 255, 0});
            }
            if (!count_str.empty()) {
                ui.text(px + 1.4f, py + 19.5f, count_str, Color{0, 0, 0, 215});
                draw_shadow_text(ui, px, py + 18.8f, count_str, ccol);
            }
        }
    }

    // Center Carbon-Fiber Circle Mode Title
    // Primary source: GT4's authoritative ArcadeProject::GameRoot::current_game script variable
    std::string mode_raw;
    const script::Value cg = rt.vm().attribute(rt.vm().lookup("ArcadeProject::GameRoot"), "current_game");
    if (cg.kind == script::Kind::String && !cg.as_string().empty()) {
        mode_raw = cg.as_string();
    }
    if (mode_raw.empty()) {
        if (last_arcade_mode_ == 2) mode_raw = "TimeTrial";
        else if (last_arcade_mode_ == 3) mode_raw = "SplitBattle";
        else if (last_arcade_mode_ == 1) mode_raw = "SingleRace";
    }
    if (mode_raw.empty()) {
        if (const auto gn = page.child("GameName")) mode_raw = read_widget_text(rt, &page, gn.get());
        if (mode_raw.empty())
            if (const auto t = page.child("Title")) mode_raw = read_widget_text(rt, &page, t.get());
    }
    if (mode_raw.empty()) mode_raw = "SingleRace";

    const std::string low_mode = to_lower(mode_raw);
    std::string line1 = "SINGLE", line2 = "RACE";
    if (low_mode.find("time") != std::string::npos) {
        line1 = dspec::tr("TIME", "UJI");
        line2 = dspec::tr("TRIAL", "WAKTU");
    } else if (low_mode.find("split") != std::string::npos || low_mode.find("2") != std::string::npos ||
               low_mode.find("two") != std::string::npos || low_mode.find("battle") != std::string::npos) {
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

    // Clean Bottom Control Bar (centered on touch devices to clear D-Pad & face buttons completely)
    constexpr float kFootH = 19.0f;
    ui.fill(0, H - kFootH, W, kFootH, Color{8, 10, 14, 214});
    ui.fill(0, H - kFootH, W, 1.0f, Color{255, 255, 255, 34});
    const std::string foot = dspec::tr("{Cross} Select     {Triangle} Back", "{Cross} Pilih     {Triangle} Kembali");
    if (touch) {
        ui.text_center(H - kFootH + 5.5f, foot, Color{238, 242, 250, 245});
    } else {
        ui.text(S.x + 12.0f, H - kFootH + 5.5f, foot, Color{238, 242, 250, 245});
    }
}

} // namespace gt4r
