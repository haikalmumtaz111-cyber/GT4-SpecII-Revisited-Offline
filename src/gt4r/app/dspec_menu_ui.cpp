#include "gt4r/app/dspec_menu_ui.h"

#include "gt4r/app/app.h"
#include "gt4r/app/dspec_ui.h"
#include "gt4r/app/menu_image_key.h"
#include "gt4r/app/mod_car_pictures.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/runtime_internal.h"
#include "gt4r/race/sections.h"

#include "formats/gs_memory.h"
#include "formats/png_reader.h"
#include "formats/tex1.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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

constexpr int kAaTexSize = 128;
constexpr float kAaCorner = 48.0f;

SDL_FColor fcol(Color c) {
    return {float(c.r) / 255.0f, float(c.g) / 255.0f, float(c.b) / 255.0f, float(c.a) / 255.0f};
}

std::string to_upper(std::string s) {
    return dspec::to_upper_utf8(s);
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

// Extracts the course label from a CourseRoot SelectBox row (via its crs_mini/crs_logo image_path or script member).
std::string extract_course_label_from_widget(const LiveWidget& w) {
    for (const char* prop : {"code", "crs", "course", "course_code"}) {
        if (const auto v = w.find(prop); v && v->value.kind == script::Kind::String && !v->value.as_string().empty()) {
            return v->value.as_string();
        }
    }
    auto from_path = [](const std::string& path) -> std::string {
        if (path.empty()) return {};
        for (const char* tag : {"crs_mini/", "crs_pict/", "crs_logo/", "crs_map/", "crs_map_l/"}) {
            const size_t pos = path.find(tag);
            if (pos == std::string::npos) continue;
            std::string tail = path.substr(pos + std::strlen(tag));
            const size_t dot = tail.find('.');
            if (dot != std::string::npos) tail.resize(dot);
            if (!tail.empty()) return tail;
        }
        return {};
    };
    if (const std::string p = from_path(w.data.text("image_path")); !p.empty()) return p;
    for (const auto& c : w.children) {
        if (!c) continue;
        if (const std::string p = extract_course_label_from_widget(*c); !p.empty()) return p;
    }
    return {};
}

// Scans a page widget tree for a visible TextFace matching a keyword (e.g. "Best A-Spec").
void collect_text_faces(Runtime& rt, const LiveWidget& page, const LiveWidget& w, std::vector<std::string>& out) {
    if (!w.visible()) return;
    if (w.is("TextFace")) {
        const std::string s = read_widget_text(rt, &page, &w);
        if (!s.empty()) out.push_back(s);
    }
    for (const auto& c : w.children)
        if (c) collect_text_faces(rt, page, *c, out);
}

std::string humanize_course_label(std::string s) {
    while (!s.empty() && s[0] == '_') s.erase(0, 1);
    bool rev = false;
    if (s.rfind("r_", 0) == 0) {
        s = s.substr(2);
        rev = true;
    }
    const std::string low = to_lower(s);
    static const std::pair<const char*, const char*> kKnown[] = {
        {"nurburgring", "Nurburgring Nordschleife"},
        {"laguna", "Laguna Seca Raceway"},
        {"tsukuba", "Tsukuba Circuit"},
        {"tsukuba_wet", "Tsukuba Circuit (Wet)"},
        {"fisco", "Fuji Speedway '80s"},
        {"fisco_old", "Fuji Speedway '90s"},
        {"new_fisco", "Fuji Speedway 2005 F"},
        {"new_fisco_gt", "Fuji Speedway 2005 GT"},
        {"infineon", "Infineon Raceway Sports Car"},
        {"infineon_nascar", "Infineon Raceway Stock Car"},
        {"motegi", "Twin Ring Motegi Road Course"},
        {"motegi_east", "Twin Ring Motegi East"},
        {"motegi_west", "Twin Ring Motegi West"},
        {"motegi_oval", "Twin Ring Motegi Super Speedway"},
        {"suzuka", "Suzuka Circuit"},
        {"suzuka_east", "Suzuka Circuit East"},
        {"suzuka_west", "Suzuka Circuit West"},
        {"sarthe", "Circuit de la Sarthe I"},
        {"sarthe_old", "Circuit de la Sarthe II"},
        {"highspeedring", "High Speed Ring"},
        {"trialmt", "Trial Mountain Circuit"},
        {"grandvalley", "Grand Valley Speedway"},
        {"grandvalley_east", "Grand Valley East"},
        {"apricot", "Apricot Hill Raceway"},
        {"deepforest", "Deep Forest Raceway"},
        {"midfield", "Mid-Field Raceway"},
        {"autumn", "Autumn Ring"},
        {"autumn_mini", "Autumn Ring Mini"},
        {"el_capitan", "El Capitan"},
        {"capri", "Costa di Amalfi"},
        {"monaco", "Cote d'Azur"},
        {"cote", "Cote d'Azur"},
        {"tokyo", "Tokyo Route 246"},
        {"seattle", "Seattle Circuit"},
        {"newyork", "New York"},
        {"hongkong", "Hong Kong"},
        {"opera", "Opera Paris"},
        {"paris_tarmac", "George V Paris"},
        {"seoul", "Seoul Central"},
        {"ssr5", "Special Stage Route 5"},
        {"clubman", "Clubman Stage Route 5"},
        {"testcourse", "Test Course"},
        {"motorland", "Motorland"},
        {"beginner", "Beginner Course"},
        {"gymkhana", "Gymkhana Course"},
        {"tahiti", "Tahiti Maze"},
        {"swiss", "Swiss Alps"},
        {"grandcanyon", "Grand Canyon"},
        {"cathedral", "Cathedral Rocks Trail I"},
        {"cathedral_mini", "Cathedral Rocks Trail II"},
        {"chamonix", "Chamonix"},
        {"icerace", "Ice Arena"},
        {"citta", "Citta di Aria"},
    };
    for (const auto& [k, v] : kKnown) {
        if (low == k) return rev ? (std::string(v) + " Reverse") : std::string(v);
    }
    bool cap = true;
    for (char& ch : s) {
        if (ch == '_') {
            ch = ' ';
            cap = true;
        } else if (cap) {
            ch = char(std::toupper(static_cast<unsigned char>(ch)));
            cap = false;
        }
    }
    if (rev) s += " Reverse";
    return s;
}

std::string format_length_km(float m) {
    if (m <= 1.0f) return "--";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f km", double(m) / 1000.0);
    return buf;
}

std::string format_elev_m(float m) {
    if (m < 0.05f) return "--";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f m", double(m));
    return buf;
}

struct TitleEntryMeta {
    const char* name;
    const char* title_en;
    const char* title_id;
    const char* desc_en;
    const char* desc_id;
};

// Concise, punchy 1-line descriptions sized to fit cleanly inside the 236px left panel without ellipsis.
constexpr TitleEntryMeta kTitleMeta[] = {
    {"ResumeRace", "RESUME RACE", "LANJUT BALAP",
     "Continue your suspended race session.",
     "Lanjutkan balapan yang sempat dijeda."},
    {"Arcade", "ARCADE MODE", "MODE ARCADE",
     "Single Race, Time Trial, 2P, Online & Garage.",
     "Balap Tunggal, Uji Waktu, 2P, Online & Garasi."},
    {"GTmode", "GRAN TURISMO MODE", "MODE GRAN TURISMO",
     "Career racing, tuning & championships.",
     "Karier balap, tuning mobil & kejuaraan."},
    {"Leaderboards", "LEADERBOARDS", "PAPAN SKOR",
     "Fastest lap times & global rankings.",
     "Catatan lap tercepat & peringkat global."},
    {"Replay", "REPLAY THEATER", "TEATER REPLAY",
     "Watch saved race replays & highlights.",
     "Tonton ulang rekaman balapan tersimpan."},
    {"ReplayTheater", "REPLAY THEATER", "TEATER REPLAY",
     "Watch saved race replays & highlights.",
     "Tonton ulang rekaman balapan tersimpan."},
    {"ReplayTheatre", "REPLAY THEATER", "TEATER REPLAY",
     "Watch saved race replays & highlights.",
     "Tonton ulang rekaman balapan tersimpan."},
    {"RspecSettings", "D-SPEC 7 SETTINGS", "PENGATURAN D-SPEC 7",
     "Mods, graphics, controls, AI & language.",
     "Mod, grafik, kontrol, AI & bahasa."},
    {"Option", "OPTIONS", "OPSI GAME",
     "GT4 gameplay, audio & unit settings.",
     "Pengaturan gameplay, audio & satuan GT4."},
    {"Save", "SAVE GAME", "SIMPAN GAME",
     "Save & manage memory card progress.",
     "Simpan & kelola progres kartu memori."},
    {"Credit", "CREDITS", "KREDIT",
     "GT4 & Spec II development credits.",
     "Kreator Gran Turismo 4 & Spec II."},
    {"ModCredit", "MOD CREDITS", "KREDIT MOD",
     "GT4 Spec II & community contributors.",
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
                dspec::tr("Watch saved race replays & highlights.", "Tonton ulang rekaman balapan tersimpan.")};
    }
    std::string raw = read_widget_text(rt, &page, &row);
    if (raw.empty()) raw = row.name;
    return {to_upper(raw), dspec::tr("Open this menu.", "Buka menu ini.")};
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

SDL_Texture* bake_sdf_rounded_tex(SDL_Renderer* r, bool is_ring, float ring_thickness) {
    if (!r) return nullptr;
    std::vector<uint8_t> px(static_cast<std::size_t>(kAaTexSize) * kAaTexSize * 4, 255);
    const float half = float(kAaTexSize) * 0.5f - 0.5f;
    const float inner = half - kAaCorner;
    for (int y = 0; y < kAaTexSize; ++y) {
        for (int x = 0; x < kAaTexSize; ++x) {
            const float dx = std::fabs(float(x) - half) - inner;
            const float dy = std::fabs(float(y) - half) - inner;
            const float sdf = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - kAaCorner;
            float a = 0.0f;
            if (!is_ring) {
                a = std::clamp(0.5f - sdf / 1.6f, 0.0f, 1.0f);
            } else {
                const float d = std::fabs(sdf + ring_thickness * 0.5f) - ring_thickness * 0.5f;
                a = std::clamp(0.5f - d / 1.6f, 0.0f, 1.0f);
            }
            const std::size_t off = (static_cast<std::size_t>(y) * kAaTexSize + static_cast<std::size_t>(x)) * 4;
            px[off + 0] = 255;
            px[off + 1] = 255;
            px[off + 2] = 255;
            px[off + 3] = static_cast<uint8_t>(std::lround(a * 255.0f));
        }
    }
    SDL_Texture* tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, kAaTexSize, kAaTexSize);
    if (tex) {
        SDL_UpdateTexture(tex, nullptr, px.data(), kAaTexSize * 4);
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    }
    return tex;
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
    drop(world_map_bg_);
    drop(brand_icons_);
    drop(paddock_bg_);
    drop(gt4_dspec_badge_);
    if (aa_fill_tex_) SDL_DestroyTexture(aa_fill_tex_), aa_fill_tex_ = nullptr;
    if (aa_ring_thin_tex_) SDL_DestroyTexture(aa_ring_thin_tex_), aa_ring_thin_tex_ = nullptr;
    if (aa_ring_bold_tex_) SDL_DestroyTexture(aa_ring_bold_tex_), aa_ring_bold_tex_ = nullptr;
    for (auto& [k, c] : gt_tex_cache_) {
        if (c.tex) SDL_DestroyTexture(c.tex);
    }
    gt_tex_cache_.clear();
    gt_disk_img_cache_.clear();
    sector_maps_.clear();
    sector_map_lru_.clear();
    renderer_ = nullptr;
}

SDL_Texture* DspecMenuUi::upload_gt_image(const gt3r::Tex1::Image* img, int& out_w, int& out_h) {
    out_w = 0;
    out_h = 0;
    if (!renderer_ || !img || img->width == 0 || img->height == 0 || img->rgba.empty()) return nullptr;
    ++gt_tex_frame_;
    if (gt_tex_cache_.size() > 260) {
        for (auto it = gt_tex_cache_.begin(); it != gt_tex_cache_.end();) {
            if (gt_tex_frame_ > it->second.used + 400) {
                if (it->second.tex) SDL_DestroyTexture(it->second.tex);
                it = gt_tex_cache_.erase(it);
            } else {
                ++it;
            }
        }
    }
    const std::uint64_t key = image_key(*img);
    CachedGtTex& c = gt_tex_cache_[key];
    c.used = gt_tex_frame_;
    if (!c.tex) {
        c.tex = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, int(img->width), int(img->height));
        if (c.tex) {
            SDL_UpdateTexture(c.tex, nullptr, img->rgba.data(), int(img->width * 4));
            SDL_SetTextureBlendMode(c.tex, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(c.tex, SDL_SCALEMODE_LINEAR);
            c.w = int(img->width);
            c.h = int(img->height);
        }
    }
    out_w = c.w;
    out_h = c.h;
    return c.tex;
}

bool DspecMenuUi::draw_widget_image(App& app, Runtime& rt, const LiveWidget& page, const std::string& path, bool from_disk,
                                    const SDL_FRect& dst, bool cover, uint8_t alpha) {
    if (!renderer_ || path.empty() || dst.w <= 0.5f || dst.h <= 0.5f) return false;
    const gt3r::Tex1::Image* img = nullptr;
    menu::Project* proj = rt.project_of(page);
    if (!from_disk && proj) {
        img = proj->image(page.name, path);
        if (!img && page.name != "MakerRoot") img = proj->image("MakerRoot", path);
    }
    if (!img) {
        std::string clean = path;
        while (!clean.empty() && clean.front() == '/') clean.erase(0, 1);
        auto it = gt_disk_img_cache_.find(clean);
        if (it == gt_disk_img_cache_.end()) {
            std::unique_ptr<gt3r::Tex1::Image> loaded;
            auto decode_vfs = [&](const std::string& p) -> std::optional<gt3r::Tex1::Image> {
                if (!app.vfs()) return std::nullopt;
                const std::optional<Bytes> raw = app.vfs()->read(p);
                if (!raw || raw->empty()) return std::nullopt;
                try {
                    if (gt3r::Tex1::is_tex1(*raw)) {
                        const gt3r::Tex1 set = gt3r::Tex1::parse(*raw);
                        gt3r::GsMemory gs;
                        set.upload(*raw, gs);
                        return set.decode(gs, 0);
                    }
                    if (raw->size() >= 8 && (*raw)[0] == 0x89 && (*raw)[1] == 'P' && (*raw)[2] == 'N' && (*raw)[3] == 'G') {
                        const gt3r::PngImage png = gt3r::decode_png(*raw, 2048);
                        if (png.width > 0 && png.height > 0 && !png.rgba.empty()) {
                            gt3r::Tex1::Image out;
                            out.width = u32(png.width);
                            out.height = u32(png.height);
                            out.rgba.resize(size_t(png.width) * size_t(png.height));
                            std::memcpy(out.rgba.data(), png.rgba.data(), out.rgba.size() * 4);
                            return out;
                        }
                    }
                } catch (const std::exception&) {
                }
                return std::nullopt;
            };
            if (auto dec = decode_vfs(clean)) {
                loaded = std::make_unique<gt3r::Tex1::Image>(std::move(*dec));
            } else if (auto mod_pic = mod_car_picture(app, clean, decode_vfs)) {
                loaded = std::make_unique<gt3r::Tex1::Image>(std::move(*mod_pic));
            }
            it = gt_disk_img_cache_.emplace(clean, std::move(loaded)).first;
        }
        img = it->second.get();
    }
    int iw = 0, ih = 0;
    SDL_Texture* tex = upload_gt_image(img, iw, ih);
    if (!tex || iw <= 0 || ih <= 0) return false;
    SDL_SetTextureColorMod(tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex, alpha);
    if (cover) {
        const float tw = float(iw), th = float(ih);
        const float s = std::max(dst.w / tw, dst.h / th);
        const float sw = dst.w / s, sh = dst.h / s;
        const SDL_FRect src{(tw - sw) * 0.5f, (th - sh) * 0.5f, sw, sh};
        SDL_RenderTexture(renderer_, tex, &src, &dst);
    } else {
        const float tw = float(iw), th = float(ih);
        const float s = std::min(dst.w / tw, dst.h / th);
        const float dw = tw * s, dh = th * s;
        const SDL_FRect fit{dst.x + (dst.w - dw) * 0.5f, dst.y + (dst.h - dh) * 0.5f, dw, dh};
        SDL_RenderTexture(renderer_, tex, nullptr, &fit);
    }
    return true;
}

bool DspecMenuUi::draw_car_thumb(App& app, Runtime& rt, const LiveWidget& page, const std::string& car_code,
                                 const std::string& fallback_path, bool from_disk, const SDL_FRect& dst) {
    if (!fallback_path.empty() && draw_widget_image(app, rt, page, fallback_path, from_disk, dst, false, 255)) return true;
    if (!car_code.empty()) {
        if (draw_widget_image(app, rt, page, "piece/car_mini/" + car_code + ".img", true, dst, false, 255)) return true;
        if (draw_widget_image(app, rt, page, "piece/car_img/" + car_code + ".img", true, dst, false, 255)) return true;
    }
    return false;
}

std::string DspecMenuUi::resolve_course_name(App& app, Runtime& rt, const LiveWidget& page, const std::string& label,
                                             const LiveWidget* row_widget) const {
    if (!label.empty()) {
        if (db::SpecDb* db = app.db()) {
            const std::string low = to_lower(label);
            for (const db::CourseEntry& c : db->courses()) {
                if (to_lower(c.label) == low && !c.name.empty() && c.name != label && c.name.find('_') == std::string::npos) {
                    return c.name;
                }
            }
        }
        if (menu::Project* proj = rt.project_of(page)) {
            for (const char* tbl : {"CourseName", "CourseNameTitle", "CourseNameCaption"}) {
                const std::string t = proj->translate(tbl, label);
                if (!t.empty() && t != label && t.find('_') == std::string::npos) return t;
            }
        }
    }
    if (row_widget) {
        const std::string wt = read_widget_text(rt, &page, row_widget);
        if (!wt.empty() && wt.find('_') == std::string::npos) return wt;
    }
    if (!label.empty()) return humanize_course_label(label);
    return {};
}

float DspecMenuUi::resolve_course_length(App& app, Runtime& rt, const std::string& label) {
    if (label.empty()) return 0.0f;
    // Unified source: prefer RNW4 TrackPreview length so Hero & Carousel always match identically.
    float len = track_preview_.length_m(app, label);
    if (len > 1.0f) return len;
    const SectorMap& sm = load_sector_map(app, label);
    if (sm.length_m > 1.0f) return sm.length_m;
    const script::Value cd = rt.vm().attribute(rt.vm().lookup("ArcadeProject::CourseData"), label);
    if (cd.p) {
        const script::Value lv = rt.vm().attribute(cd, "length");
        if (lv.is_number() && lv.as_float() > 1.0f) return lv.as_float();
    }
    return 0.0f;
}

void DspecMenuUi::ensure_renderer(SDL_Renderer* r) {
    if (renderer_ != r) {
        release_textures();
        renderer_ = r;
    }
    ensure_aa_textures();
}

void DspecMenuUi::ensure_aa_textures() {
    if (!renderer_) return;
    if (!aa_fill_tex_) aa_fill_tex_ = bake_sdf_rounded_tex(renderer_, false, 0.0f);
    if (!aa_ring_thin_tex_) aa_ring_thin_tex_ = bake_sdf_rounded_tex(renderer_, true, 12.0f);
    if (!aa_ring_bold_tex_) aa_ring_bold_tex_ = bake_sdf_rounded_tex(renderer_, true, 24.0f);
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

void DspecMenuUi::draw_9slice(SDL_Renderer* r, SDL_Texture* tex, float x, float y, float w, float h, float radius, Color c, bool draw_center) const {
    if (!r || !tex || w <= 0.0f || h <= 0.0f || c.a == 0) return;
    const float rad = std::clamp(radius, 0.5f, std::min(w, h) * 0.5f);
    const float S = float(kAaTexSize);
    const float C = kAaCorner;
    const float M = S - 2.0f * C;

    SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(tex, c.a);

    const float sx[4] = {0.0f, C, S - C, S};
    const float sy[4] = {0.0f, C, S - C, S};
    const float dx[4] = {x, x + rad, x + w - rad, x + w};
    const float dy[4] = {y, y + rad, y + h - rad, y + h};
    (void)M;

    for (int row = 0; row < 3; ++row) {
        const float dh = dy[row + 1] - dy[row];
        if (dh <= 0.01f) continue;
        for (int col = 0; col < 3; ++col) {
            if (!draw_center && row == 1 && col == 1) continue;
            const float dw = dx[col + 1] - dx[col];
            if (dw <= 0.01f) continue;
            const SDL_FRect src{sx[col], sy[row], sx[col + 1] - sx[col], sy[row + 1] - sy[row]};
            const SDL_FRect dst{dx[col], dy[row], dw, dh};
            SDL_RenderTexture(r, tex, &src, &dst);
        }
    }
    SDL_SetTextureColorMod(tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex, 255);
}

void DspecMenuUi::draw_aa_fill(SDL_Renderer* r, float x, float y, float w, float h, float radius, Color c) const {
    if (radius <= 0.5f || !aa_fill_tex_) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
        const SDL_FRect dst{x, y, w, h};
        SDL_RenderFillRect(r, &dst);
        return;
    }
    draw_9slice(r, aa_fill_tex_, x, y, w, h, radius, c, true);
}

void DspecMenuUi::draw_aa_frame(SDL_Renderer* r, float x, float y, float w, float h, float radius, bool bold, Color c) const {
    SDL_Texture* tex = bold ? aa_ring_bold_tex_ : aa_ring_thin_tex_;
    if (!tex) return;
    const float eff_r = std::max(radius, 3.0f);
    draw_9slice(r, tex, x, y, w, h, eff_r, c, false);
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

void DspecMenuUi::draw_thick_line(SDL_Renderer* r, float x0, float y0, float x1, float y1, float thickness, Color c) const {
    if (!r || thickness <= 0.0f) return;
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = std::hypot(dx, dy);
    if (len < 1e-4f) return;
    const float half = thickness * 0.5f;
    const float nx = -dy / len * half;
    const float ny = dx / len * half;
    const SDL_FColor fc = fcol(c);
    const SDL_Vertex verts[4] = {
        {{x0 - nx, y0 - ny}, fc, {0, 0}},
        {{x1 - nx, y1 - ny}, fc, {0, 0}},
        {{x1 + nx, y1 + ny}, fc, {0, 0}},
        {{x0 + nx, y0 + ny}, fc, {0, 0}},
    };
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, nullptr, verts, 4, idx, 6);
}

DspecMenuUi::PageKind DspecMenuUi::classify_single_page(const std::string& proj, const LiveWidget& page) const {
    if (proj == "arcade") {
        if (page.name == "TopRoot") return PageKind::TopRoot;
        if (page.name == "GameRoot") return PageKind::GameRoot;
        if (page.name == "CategoryRoot") return PageKind::CategoryRoot;
        if (page.name == "CourseRoot") return PageKind::CourseRoot;
        if (page.name == "MakerRoot") return PageKind::MakerRoot;
        if (page.name == "CarRoot") return PageKind::CarRoot;
        if (page.name == "SettingPopup") return PageKind::SettingPopup;
        return PageKind::None;
    }
    if (proj == "option") {
        if (page.name == "OptionRoot") return PageKind::OptionRoot;
        return PageKind::None;
    }
    if (proj == "labomode") {
        if (page.name == "ReplayTheaterRoot") return PageKind::ReplayTheaterRoot;
        return PageKind::None;
    }
    if (proj == "lobby") {
        if (page.name == "LobbyRoot") {
            const auto home = page.child("Home");
            const auto choice = page.child("Choice");
            const auto ask = page.child("Ask");
            if (home && home->visible() && (!choice || !choice->visible()) && (!ask || !ask->visible())) {
                return PageKind::LobbyRoot;
            }
        }
        return PageKind::None;
    }
    if (proj == "gtmode") {
        if (page.name == "HomeRoot") return PageKind::HomeRoot;
        return PageKind::None;
    }
    if (proj.rfind("quick", 0) == 0) {
        if (page.name == "QuickTunePopup") return PageKind::QuickTunePopup;
        // Pre-Race Starting Grid (e.g. quick-arcade / quick-single / quick-race) when Grid1..Grid6 table is active.
        if (page.child("Grid1") && page.child("Grid1")->child("GridNumber") && page.child("Grid6")) {
            return PageKind::QuickGrid;
        }
        return PageKind::None;
    }
    return PageKind::None;
}

DspecMenuUi::PageKind DspecMenuUi::page_kind(Runtime* rt, bool player) const {
    if (!player || !dspec::gt7_theme() || !rt || rt->finished() || !rt->project()) return PageKind::None;
    const std::string& proj = rt->project()->name();
    const LiveWidget* page = rt->current_page();
    if (!page) return PageKind::None;

    if (page->name == "ConfirmDialog") {
        if (proj == "dialog") return PageKind::ConfirmDialog;
        const auto& open = rt->open_pages();
        for (int i = int(open.size()) - 2; i >= 0; --i) {
            if (open[static_cast<std::size_t>(i)] && classify_single_page(proj, *open[static_cast<std::size_t>(i)]) != PageKind::None) {
                return PageKind::ConfirmDialog;
            }
        }
        return PageKind::None;
    }

    return classify_single_page(proj, *page);
}

bool DspecMenuUi::active(Runtime* rt, bool player) const {
    return page_kind(rt, player) != PageKind::None;
}

bool DspecMenuUi::needs_3d_cars(Runtime* rt, bool player) const {
    const PageKind k = page_kind(rt, player);
    if (k == PageKind::CarRoot || k == PageKind::SettingPopup) return true;
    if (k == PageKind::ConfirmDialog && rt && rt->project()) {
        const std::string& proj = rt->project()->name();
        const auto& open = rt->open_pages();
        for (int i = int(open.size()) - 2; i >= 0; --i) {
            if (!open[static_cast<std::size_t>(i)]) continue;
            const PageKind uk = classify_single_page(proj, *open[static_cast<std::size_t>(i)]);
            if (uk == PageKind::CarRoot || uk == PageKind::SettingPopup) return true;
        }
    }
    return false;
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

std::shared_ptr<LiveWidget> DspecMenuUi::resolve_course_box(LiveWidget& page) const {
    std::shared_ptr<LiveWidget> best;
    size_t best_count = 0;
    auto walk = [&](auto&& self, const std::shared_ptr<LiveWidget>& w) -> void {
        if (!w) return;
        if (w->is("SelectBox")) {
            const size_t cnt = select_rows_of(*w).size();
            if (cnt > best_count) {
                best = w;
                best_count = cnt;
            }
        }
        for (const auto& c : w->children) self(self, c);
    };
    for (const auto& c : page.children) walk(walk, c);
    return best;
}

std::string DspecMenuUi::resolve_arcade_mode(Runtime& rt, const LiveWidget& page) const {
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
    return mode_raw.empty() ? std::string("SingleRace") : mode_raw;
}

const DspecMenuUi::SectorMap& DspecMenuUi::load_sector_map(App& app, const std::string& label) {
    auto it = sector_maps_.find(label);
    if (it != sector_maps_.end()) return it->second;

    if (sector_map_lru_.size() >= 24) {
        sector_maps_.erase(sector_map_lru_.front());
        sector_map_lru_.pop_front();
    }
    sector_map_lru_.push_back(label);
    SectorMap& sm = sector_maps_[label];
    sm.tried = true;
    if (label.empty() || !app.vfs()) return sm;

    std::optional<Bytes> file = app.vfs()->read("crs/" + label);
    if (!file && label[0] != '_') file = app.vfs()->read("crs/_" + label);
    if (!file && label[0] == '_') file = app.vfs()->read("crs/" + label.substr(1));
    if (!file) return sm;

    try {
        const course::CourseFile cf = course::CourseFile::parse(*file);
        const ByteSpan rnw4 = cf.section(*file, course::kSlotRunway);
        if (!course::Runway::is_runway(rnw4)) return sm;
        const course::Runway road = course::Runway::parse(rnw4);
        if (road.checkpoints.size() < 4 || road.length < 50.0f) return sm;

        sm.length_m = road.length;
        const std::vector<float> splits = race::road_list(rnw4, 0);
        float b1 = road.length / 3.0f;
        float b2 = 2.0f * road.length / 3.0f;
        if (splits.size() >= 2) {
            const float s0 = splits.front(), s1 = splits.back();
            if (s0 > 20.0f && s1 > s0 + 20.0f && s1 < road.length - 20.0f) {
                b1 = s0;
                b2 = s1;
            }
        }

        float minx = 1e30f, maxx = -1e30f, minz = 1e30f, maxz = -1e30f;
        float miny = 1e30f, maxy = -1e30f;
        for (const auto& cp : road.checkpoints) {
            minx = std::min(minx, cp.middle.x);
            maxx = std::max(maxx, cp.middle.x);
            minz = std::min(minz, cp.middle.z);
            maxz = std::max(maxz, cp.middle.z);
            miny = std::min(miny, cp.middle.y);
            maxy = std::max(maxy, cp.middle.y);
        }
        sm.elev_m = std::max(0.0f, maxy - miny);
        const float span_x = std::max(1.0f, maxx - minx);
        const float span_z = std::max(1.0f, maxz - minz);
        const float max_span = std::max(span_x, span_z);
        sm.norm_w = span_x / max_span;
        sm.norm_h = span_z / max_span;

        auto to_norm = [&](float x, float z) -> SDL_FPoint {
            return {(x - minx) / max_span, (z - minz) / max_span};
        };

        const size_t total = road.checkpoints.size();
        const size_t step = std::max<size_t>(1, total / 180);
        sm.pts.reserve(total / step + 2);
        for (size_t i = 0; i < total; i += step) {
            const auto& cp = road.checkpoints[i];
            const SDL_FPoint p = to_norm(cp.middle.x, cp.middle.z);
            const uint8_t sec = cp.v < b1 ? 0 : (cp.v < b2 ? 1 : 2);
            sm.pts.push_back({p.x, p.y, sec});
        }
        // Close loop if start & end are reasonably close (circuit vs point-to-point)
        const auto& first = road.checkpoints.front().middle;
        const auto& last = road.checkpoints.back().middle;
        if (std::hypot(first.x - last.x, first.z - last.z) < max_span * 0.22f) {
            const SDL_FPoint p0 = to_norm(first.x, first.z);
            sm.pts.push_back({p0.x, p0.y, 2});
        }

        auto pick_at = [&](float target_v) -> SDL_FPoint {
            const course::Runway::Checkpoint* best = &road.checkpoints.front();
            float best_d = 1e30f;
            for (const auto& cp : road.checkpoints) {
                const float d = std::fabs(cp.v - target_v);
                if (d < best_d) best_d = d, best = &cp;
            }
            return to_norm(best->middle.x, best->middle.z);
        };
        sm.start_pt = pick_at(0.0f);
        // Place S1/S2/S3 badges near the middle of each sector so each clearly labels its colored segment
        sm.sec_anchor[0] = pick_at(b1 * 0.50f);
        sm.sec_anchor[1] = pick_at((b1 + b2) * 0.50f);
        sm.sec_anchor[2] = pick_at((b2 + road.length) * 0.50f);
        sm.valid = sm.pts.size() >= 3;
    } catch (const std::exception&) {
    }
    return sm;
}

void DspecMenuUi::draw_sector_map(App& app, Ui& ui, const std::string& label, const UiRect& box) {
    SDL_Renderer* r = ui.renderer();
    draw_aa_fill(r, box.x, box.y, box.w, box.h, 4.5f, Color{10, 13, 19, 178});
    draw_aa_frame(r, box.x, box.y, box.w, box.h, 4.5f, false, Color{255, 255, 255, 48});

    const SectorMap& sm = load_sector_map(app, label);
    if (!sm.valid) {
        const SDL_FRect fallback{box.x + 12.0f, box.y + 12.0f, box.w - 24.0f, box.h - 24.0f};
        track_preview_.draw(app, label, fallback);
        return;
    }

    // Reserve clean bottom 18px strip for the subtle S1 / S2 / S3 legend
    constexpr float kLegH = 17.0f;
    const float pad = 16.0f;
    const float avail_w = std::max(20.0f, box.w - pad * 2.0f);
    const float avail_h = std::max(20.0f, box.h - kLegH - pad * 1.8f);
    const float sc = std::min(avail_w / std::max(0.05f, sm.norm_w), avail_h / std::max(0.05f, sm.norm_h));
    const float ox = box.x + (box.w - sm.norm_w * sc) * 0.5f;
    const float oy = box.y + ((box.h - kLegH) - sm.norm_h * sc) * 0.5f;

    auto to_px = [&](float nx, float ny) -> SDL_FPoint {
        return {ox + nx * sc, oy + ny * sc};
    };

    static constexpr Color kSecCol[3] = {
        Color{236, 56, 68, 255},  // S1: Crimson Red
        Color{52, 190, 248, 255}, // S2: Electric Cyan
        Color{248, 198, 54, 255}, // S3: Motorsport Gold
    };

    // Pass 1: Dark outer casing for razor contrast
    for (size_t i = 0; i + 1 < sm.pts.size(); ++i) {
        const SDL_FPoint a = to_px(sm.pts[i].x, sm.pts[i].y);
        const SDL_FPoint b = to_px(sm.pts[i + 1].x, sm.pts[i + 1].y);
        draw_thick_line(r, a.x, a.y, b.x, b.y, 5.2f, Color{0, 0, 0, 185});
    }
    // Pass 2: 3-Sector colored track ribbon
    for (size_t i = 0; i + 1 < sm.pts.size(); ++i) {
        const SDL_FPoint a = to_px(sm.pts[i].x, sm.pts[i].y);
        const SDL_FPoint b = to_px(sm.pts[i + 1].x, sm.pts[i + 1].y);
        draw_thick_line(r, a.x, a.y, b.x, b.y, 2.7f, kSecCol[sm.pts[i].sec % 3]);
    }
    // Pass 3: Start/Finish marker dot
    const SDL_FPoint sf = to_px(sm.start_pt.x, sm.start_pt.y);
    ui.fill_circle(sf.x, sf.y, 3.8f, Color{255, 255, 255, 250});
    ui.fill_circle(sf.x, sf.y, 2.1f, Color{236, 42, 50, 255});

    // Pass 4: Non-overlapping S1 / S2 / S3 pill badges radially offset from each sector midpoint
    const float mid_x = ox + sm.norm_w * sc * 0.5f;
    const float mid_y = oy + sm.norm_h * sc * 0.5f;
    SDL_FPoint badge[3];
    for (int s = 0; s < 3; ++s) {
        const SDL_FPoint pt = to_px(sm.sec_anchor[static_cast<std::size_t>(s)].x, sm.sec_anchor[static_cast<std::size_t>(s)].y);
        float vx = pt.x - mid_x, vy = pt.y - mid_y;
        const float vlen = std::hypot(vx, vy);
        if (vlen > 1.0f) vx /= vlen, vy /= vlen;
        else vx = 0.0f, vy = -1.0f;
        badge[s] = {pt.x + vx * 12.0f, pt.y + vy * 12.0f};
    }
    // Pairwise repulsion so badges never collide with each other OR the Start/Finish dot
    for (int pass = 0; pass < 6; ++pass) {
        for (int a = 0; a < 3; ++a) {
            for (int b = a + 1; b < 3; ++b) {
                const float dx = badge[b].x - badge[a].x;
                const float dy = badge[b].y - badge[a].y;
                const float dist = std::hypot(dx, dy);
                if (dist < 24.0f) {
                    const float nx = dist > 0.1f ? dx / dist : 1.0f;
                    const float ny = dist > 0.1f ? dy / dist : 0.0f;
                    const float push = (24.0f - dist) * 0.5f;
                    badge[a].x -= nx * push, badge[a].y -= ny * push;
                    badge[b].x += nx * push, badge[b].y += ny * push;
                }
            }
        }
        // Keep clear of Start/Finish dot
        for (int s = 0; s < 3; ++s) {
            const float dx = badge[s].x - sf.x;
            const float dy = badge[s].y - sf.y;
            const float dist = std::hypot(dx, dy);
            if (dist < 20.0f) {
                const float nx = dist > 0.1f ? dx / dist : (s == 0 ? -1.0f : 1.0f);
                const float ny = dist > 0.1f ? dy / dist : -1.0f;
                const float push = (20.0f - dist);
                badge[s].x += nx * push;
                badge[s].y += ny * push;
            }
            badge[s].x = std::clamp(badge[s].x, box.x + 14.0f, box.right() - 14.0f);
            badge[s].y = std::clamp(badge[s].y, box.y + 10.0f, box.bottom() - kLegH - 8.0f);
        }
    }

    static constexpr const char* kSecName[3] = {"S1", "S2", "S3"};
    for (int s = 0; s < 3; ++s) {
        const float bw = 19.0f, bh = 11.5f;
        const float bx = badge[s].x - bw * 0.5f;
        const float by = badge[s].y - bh * 0.5f;
        draw_aa_fill(r, bx, by, bw, bh, 3.0f, Color{10, 13, 19, 224});
        draw_aa_frame(r, bx, by, bw, bh, 3.0f, false, kSecCol[s]);
        ui.text_center_in(bx, bw, by + 1.8f, kSecName[s], kSecCol[s]);
    }

    // Subtle legend strip at bottom of map box
    const float ly = box.bottom() - kLegH;
    ui.fill(box.x + 8.0f, ly, box.w - 16.0f, 0.7f, Color{255, 255, 255, 26});
    const float step_w = (box.w - 20.0f) / 3.0f;
    for (int s = 0; s < 3; ++s) {
        const float lx = box.x + 12.0f + float(s) * step_w;
        ui.fill_circle(lx + 4.0f, ly + kLegH * 0.5f, 2.3f, kSecCol[s]);
        ui.text(lx + 10.0f, ly + 4.5f, kSecName[s], Color{220, 226, 236, 232});
    }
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
    home_settle_frames_ = 0;
}

void DspecMenuUi::step_garage_hop(App& app, Runtime& rt) {
    hop_mask_black_ = false;
    if (hop_ == GarageHop::None || rt.finished() || !rt.project()) return;
    ++hop_frames_;
    const std::string proj = rt.project()->name();
    LiveWidget* page = rt.current_page();
    const std::string pname = page ? page->name : std::string();

    auto return_to_arcade = [&]() {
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
        hop_mask_black_ = true;
    };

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
            ++home_settle_frames_;
            if (home_settle_frames_ < 5) return; // Wait a few frames so HomeRoot scripts settle
            if (rt.game().garage_count() > 0) {
                if (auto gar = page->child("Garage")) rt.set_focus(*page, gar);
                rt.key(menu::Key::Accept);
                hop_ = GarageHop::OpeningGarage;
                hop_frames_ = 0;
            } else {
                // Empty garage (0 cars): stay cleanly in HomeRoot and intercept Back -> Arcade Mode
                hop_ = GarageHop::InHomeFromArcade;
                hop_frames_ = 0;
            }
        } else if (proj == "gtmode" && pname == "GarageRoot") {
            hop_ = GarageHop::InGarage;
            hop_frames_ = 0;
        }
    } else if (hop_ == GarageHop::OpeningGarage) {
        if (proj != "gtmode") {
            hop_ = GarageHop::None;
            return;
        }
        if (pname == "GarageRoot") {
            hop_ = GarageHop::InGarage;
            hop_frames_ = 0;
        } else if (pname == "TopRoot") {
            // User backed out of HomeRoot toward World Map -> intercept and return straight to Arcade Mode!
            return_to_arcade();
        } else if (hop_frames_ > 90 && pname == "HomeRoot") {
            // Garage didn't open (e.g. empty or dialog) -> stay in HomeRoot but keep intercepting Back!
            hop_ = GarageHop::InHomeFromArcade;
            hop_frames_ = 0;
        }
    } else if (hop_ == GarageHop::InHomeFromArcade) {
        if (proj != "gtmode") {
            hop_ = GarageHop::None;
            return;
        }
        if (pname == "GarageRoot") {
            hop_ = GarageHop::InGarage;
            hop_frames_ = 0;
        } else if (pname == "TopRoot") {
            // Backed out of HomeRoot -> never dump user onto GT Mode World Map; return straight to Arcade!
            return_to_arcade();
        }
    } else if (hop_ == GarageHop::InGarage) {
        if (proj != "gtmode") {
            hop_ = GarageHop::None;
            return;
        }
        if ((pname == "HomeRoot" && scripts_accepting_input(rt)) || pname == "TopRoot") {
            return_to_arcade();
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
            hop_ = GarageHop::None;
        }
    }
}

void DspecMenuUi::begin_fade_nav(Runtime& rt, int key) {
    if (pending_.active) return;
    pending_.active = true;
    pending_.waiting_change = false;
    pending_.alpha = 0.0f;
    pending_.wait_time = 0.0f;
    pending_.key = key;
    if (!rt.finished() && rt.project() && rt.current_page()) {
        pending_.from_page_key = rt.project()->name() + "::" + rt.current_page()->name;
    } else {
        pending_.from_page_key.clear();
    }
}

void DspecMenuUi::trigger_fade_in() {
    if (dspec::gt7_theme()) {
        fade_in_alpha_ = 1.0f;
    }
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
        if (!pending_.waiting_change) {
            if (rt.finished() || !rt.project() || !rt.current_page()) {
                pending_ = {};
            } else {
                pending_.alpha = std::min(1.0f, pending_.alpha + dt * 10.0f); // ~100ms dip to black
                if (pending_.alpha >= 1.0f) {
                    const auto k = static_cast<menu::Key>(pending_.key);
                    pending_.waiting_change = true;
                    pending_.wait_time = 0.0f;
                    rt.key(k);
                }
            }
        } else {
            // Hold solid black until GT4 ACTUALLY switches pages (or its own transition fade finishes)
            // -> eliminates double-flash on slower transitions like GameRoot -> TopRoot completely!
            pending_.wait_time += dt;
            const bool changed = !page_key.empty() && page_key != pending_.from_page_key;
            const bool gt_still_fading = rt.fade_cover() > 0.05f || !scripts_accepting_input(rt);
            if (changed || rt.finished() || (pending_.wait_time >= 1.25f && !gt_still_fading)) {
                pending_.active = false;
                pending_.waiting_change = false;
                pending_.alpha = 0.0f;
                fade_in_alpha_ = 1.0f;
            }
        }
    } else {
        if (!last_page_key_.empty() && !page_key.empty() && page_key != last_page_key_) {
            const bool is_modal = (page_key.find("::ConfirmDialog") != std::string::npos ||
                                   last_page_key_.find("::ConfirmDialog") != std::string::npos ||
                                   page_key.find("::SettingPopup") != std::string::npos ||
                                   last_page_key_.find("::SettingPopup") != std::string::npos ||
                                   page_key.find("::QuickTunePopup") != std::string::npos ||
                                   last_page_key_.find("::QuickTunePopup") != std::string::npos);
            if (!is_modal && rt.fade_cover() < 0.35f) {
                fade_in_alpha_ = std::max(fade_in_alpha_, 0.96f);
            }
        }
        if (fade_in_alpha_ > 0.0f) {
            if (rt.fade_cover() <= 0.05f) {
                fade_in_alpha_ = std::max(0.0f, fade_in_alpha_ - dt * 4.8f); // ~210ms silky reveal
            }
        }
    }

    if (!page_key.empty()) last_page_key_ = page_key;
}

void DspecMenuUi::render_fade(Ui& ui) const {
    float a = hop_mask_black_ ? 1.0f : (pending_.active ? (pending_.waiting_change ? 1.0f : pending_.alpha) : fade_in_alpha_);
    a = std::clamp(a, 0.0f, 1.0f);
    if (a <= 0.005f) return;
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
            if (prev == PageKind::TopRoot) {
                // Fresh entry from Main Menu: always start consistently on SINGLE RACE (slot 1)
                game_sel_ = 1;
                last_game_sel_ = 1;
            } else {
                // Returning from CategoryRoot / Garage / Online: restore last selected card
                game_sel_ = std::clamp(last_game_sel_, 0, 4);
            }
            if (game_sel_ >= 1 && cards[static_cast<std::size_t>(game_sel_)]) {
                rt.set_focus(*page, cards[static_cast<std::size_t>(game_sel_)]);
            }
        } else if (kind == PageKind::CategoryRoot) {
            const auto wings = resolve_category_wings(*page);
            const auto foc = page->focus.lock();
            cat_sel_ = 0;
            for (int s = 0; s < 4; ++s)
                if (foc && wings[static_cast<std::size_t>(s)] == foc) cat_sel_ = s;
        } else if (kind == PageKind::MakerRoot) {
            maker_auto_focused_ = false;
        } else if (kind == PageKind::QuickTunePopup) {
            qt_focus_slot_ = 0;
        } else if (kind == PageKind::OptionRoot) {
            option_scroll_y_ = 0.0f;
            option_scroll_target_ = 0.0f;
            option_scroll_max_ = 0.0f;
            option_last_cat_ = -1;
            option_last_sel_flat_ = -1;
            option_drag_y_ = -1.0f;
            option_drag_moved_ = false;
        }
    }

    if (pending_.active) return Action::None;

    switch (kind) {
    case PageKind::TopRoot: return update_top(app, rt, *page, m, keys_on);
    case PageKind::GameRoot: return update_game(app, rt, *page, m, keys_on);
    case PageKind::CategoryRoot: return update_category(app, rt, *page, m, keys_on);
    case PageKind::CourseRoot: return update_course(app, rt, *page, m, keys_on);
    case PageKind::MakerRoot: return update_maker(app, rt, *page, m, keys_on);
    case PageKind::CarRoot: return update_car(app, rt, *page, m, keys_on);
    case PageKind::SettingPopup: return update_setting_popup(app, rt, *page, m, keys_on);
    case PageKind::QuickGrid: return update_quick_grid(app, rt, *page, m, keys_on);
    case PageKind::QuickTunePopup: return update_quick_tune(app, rt, *page, m, keys_on);
    case PageKind::OptionRoot: return update_option(app, rt, *page, m, keys_on);
    case PageKind::ReplayTheaterRoot: return update_replay_theater(app, rt, *page, m, keys_on);
    case PageKind::LobbyRoot: return update_lobby(app, rt, *page, m, keys_on);
    case PageKind::HomeRoot: return update_home(app, rt, *page, m, keys_on);
    case PageKind::ConfirmDialog: return update_confirm_dialog(app, rt, *page, m, keys_on);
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
        if (rname == "Arcade" || rname == "Leaderboards") {
            begin_fade_nav(rt, int(menu::Key::Accept));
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
                hop_ = GarageHop::InOnline;
                hop_frames_ = 0;
                rt.key(menu::Key::Accept);
            } else {
                last_arcade_mode_ = slot;
                begin_fade_nav(rt, int(menu::Key::Accept));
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
                begin_fade_nav(rt, int(menu::Key::Cancel));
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
            begin_fade_nav(rt, int(menu::Key::Cancel));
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
        begin_fade_nav(rt, int(menu::Key::Cancel));
    }
    return Action::None;
}

DspecMenuUi::Action DspecMenuUi::update_category(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const auto wings = resolve_category_wings(page);
    const bool ready = keys_on && scripts_accepting_input(rt);

    auto focus_cat = [&](int next, bool play_snd) {
        next = std::clamp(next, 0, 3);
        if (next == cat_sel_) return;
        cat_sel_ = next;
        if (wings[static_cast<std::size_t>(next)]) rt.set_focus(page, wings[static_cast<std::size_t>(next)]);
        if (play_snd) rt.navigate_sound(page);
    };

    auto activate_cat = [&](int idx) {
        if (idx >= 0 && idx < 4 && wings[static_cast<std::size_t>(idx)]) {
            rt.set_focus(page, wings[static_cast<std::size_t>(idx)]);
            begin_fade_nav(rt, int(menu::Key::Accept));
        }
    };

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click && cat_back_btn_.w > 0 && cat_back_btn_.contains(a.x, a.y)) {
            begin_fade_nav(rt, int(menu::Key::Cancel));
            return Action::None;
        }
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (const gt3r::HitArea* h = cat_hits_.at(a.x, a.y)) {
                const int idx = std::clamp(h->id, 0, 3);
                const bool was = (cat_sel_ == idx);
                focus_cat(idx, !was);
                if (a.kind == PointerInput::Action::Kind::Click) {
                    if (!a.finger || was) activate_cat(idx);
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            begin_fade_nav(rt, int(menu::Key::Cancel));
        }
    }

    if (!ready) return Action::None;
    const int dv = m.vertical();
    const int dh = m.horizontal();
    if (dv != 0) {
        focus_cat((cat_sel_ + (dv > 0 ? 1 : 3)) % 4, true);
    } else if (dh != 0) {
        focus_cat((cat_sel_ + (dh > 0 ? 1 : 3)) % 4, true);
    }

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        activate_cat(cat_sel_);
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) {
        begin_fade_nav(rt, int(menu::Key::Cancel));
    }
    return Action::None;
}

DspecMenuUi::Action DspecMenuUi::update_course(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const auto box = resolve_course_box(page);
    const auto rows = box ? select_rows_of(*box) : std::vector<std::shared_ptr<LiveWidget>>{};
    const bool ready = keys_on && scripts_accepting_input(rt);
    const auto foc = page.focus.lock();
    const bool in_dir = foc && box && foc->parent_widget() != box.get();
    course_in_dir_mode_ = in_dir;
    if (in_dir) {
        const std::string fl = to_lower(foc->name + " " + read_widget_text(rt, &page, foc.get()));
        course_dir_reverse_ = (fl.find("rev") != std::string::npos);
    } else {
        course_dir_reverse_ = false;
    }

    auto accept_course_or_dir = [&]() {
        if (in_dir) {
            begin_fade_nav(rt, int(menu::Key::Accept));
        } else if (course_has_reverse_) {
            // Stay on CourseRoot to reveal Normal / Reverse direction pills immediately
            rt.key(menu::Key::Accept);
        } else {
            begin_fade_nav(rt, int(menu::Key::Accept));
        }
    };

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (course_back_btn_.w > 0 && course_back_btn_.contains(a.x, a.y)) {
                if (in_dir) rt.key(menu::Key::Cancel);
                else begin_fade_nav(rt, int(menu::Key::Cancel));
                return Action::None;
            }
            if (course_has_reverse_ && course_normal_btn_.w > 0 && course_normal_btn_.contains(a.x, a.y)) {
                if (!in_dir) {
                    rt.key(menu::Key::Accept);
                } else if (!course_dir_reverse_) {
                    begin_fade_nav(rt, int(menu::Key::Accept));
                } else {
                    rt.key(menu::Key::Left);
                }
                return Action::None;
            }
            if (course_has_reverse_ && course_reverse_btn_.w > 0 && course_reverse_btn_.contains(a.x, a.y)) {
                if (!in_dir) {
                    rt.key(menu::Key::Accept);
                } else if (course_dir_reverse_) {
                    begin_fade_nav(rt, int(menu::Key::Accept));
                } else {
                    rt.key(menu::Key::Right);
                }
                return Action::None;
            }
        }
        if (!in_dir && box && !rows.empty() && (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click)) {
            if (const gt3r::HitArea* h = course_hits_.at(a.x, a.y)) {
                const int idx = std::clamp(h->id, 0, int(rows.size()) - 1);
                const bool was = (box->index() == idx);
                if (!was) {
                    menu::widget_set_index(rt, *box, idx, true);
                    rt.set_focus(page, rows[static_cast<std::size_t>(idx)]);
                }
                if (a.kind == PointerInput::Action::Kind::Click) {
                    if (!a.finger || was) accept_course_or_dir();
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            if (in_dir) rt.key(menu::Key::Cancel);
            else begin_fade_nav(rt, int(menu::Key::Cancel));
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const int dv = m.vertical();
    if (dh < 0) rt.key(menu::Key::Left);
    else if (dh > 0) rt.key(menu::Key::Right);
    else if (!in_dir && dv < 0) rt.key(menu::Key::Left);
    else if (!in_dir && dv > 0) rt.key(menu::Key::Right);

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        accept_course_or_dir();
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) {
        if (in_dir) rt.key(menu::Key::Cancel);
        else begin_fade_nav(rt, int(menu::Key::Cancel));
    }
    return Action::None;
}

namespace {

std::vector<std::shared_ptr<LiveWidget>> confirm_dialog_buttons(const LiveWidget& page) {
    std::vector<menu::FocusCandidate> cands = menu::focus_candidates(const_cast<LiveWidget&>(page), false);
    std::vector<std::shared_ptr<LiveWidget>> btns;
    for (const auto& c : cands) {
        if (c.widget && c.widget->shown() && !c.widget->insensitive()) btns.push_back(c.widget);
    }
    std::stable_sort(btns.begin(), btns.end(), [](const auto& a, const auto& b) {
        return a->screen_rect().x < b->screen_rect().x;
    });
    return btns;
}

} // namespace

DspecMenuUi::Action DspecMenuUi::update_confirm_dialog(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_accepting_input(rt);
    const auto btns = confirm_dialog_buttons(page);

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (const gt3r::HitArea* h = dialog_hits_.at(a.x, a.y)) {
                if (h->id >= 0 && h->id < int(btns.size())) {
                    const auto target = btns[static_cast<std::size_t>(h->id)];
                    const auto cur = page.focus.lock();
                    if (cur != target) {
                        rt.set_focus(page, target);
                        rt.navigate_sound(page);
                    }
                    if (a.kind == PointerInput::Action::Kind::Click) {
                        rt.key(menu::Key::Accept);
                        return Action::None;
                    }
                }
            } else if (a.kind == PointerInput::Action::Kind::Click && dialog_card_rect_.w > 0 && !dialog_card_rect_.contains(a.x, a.y)) {
                rt.key(menu::Key::Cancel);
                return Action::None;
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            rt.key(menu::Key::Cancel);
            return Action::None;
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const int dv = m.vertical();
    if (dh < 0) rt.key(menu::Key::Left);
    else if (dh > 0) rt.key(menu::Key::Right);
    else if (dv < 0) rt.key(menu::Key::Up);
    else if (dv > 0) rt.key(menu::Key::Down);

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        rt.key(menu::Key::Accept);
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) {
        rt.key(menu::Key::Cancel);
    }
    return Action::None;
}

void DspecMenuUi::render_page_kind(PageKind kind, App& app, Runtime& rt, LiveWidget& page, Ui& ui, MenuCars* cars) {
    switch (kind) {
    case PageKind::TopRoot: render_top(app, rt, page, ui); break;
    case PageKind::GameRoot: render_game(app, rt, page, ui); break;
    case PageKind::CategoryRoot: render_category(app, rt, page, ui); break;
    case PageKind::CourseRoot: render_course(app, rt, page, ui); break;
    case PageKind::MakerRoot: render_maker(app, rt, page, ui); break;
    case PageKind::CarRoot: render_car(app, rt, page, ui, cars, false); break;
    case PageKind::SettingPopup: render_setting_popup(app, rt, page, ui, cars); break;
    case PageKind::QuickGrid: render_quick_grid(app, rt, page, ui); break;
    case PageKind::QuickTunePopup: render_quick_tune(app, rt, page, ui); break;
    case PageKind::OptionRoot: render_option(app, rt, page, ui); break;
    case PageKind::ReplayTheaterRoot: render_replay_theater(app, rt, page, ui); break;
    case PageKind::LobbyRoot: render_lobby(app, rt, page, ui); break;
    case PageKind::HomeRoot: render_home(app, rt, page, ui); break;
    case PageKind::ConfirmDialog: render_confirm_dialog(app, rt, page, ui, cars); break;
    default: break;
    }
}

void DspecMenuUi::render(App& app, Runtime& rt, Ui& ui, MenuCars* cars) {
    ensure_renderer(ui.renderer());
    const PageKind kind = page_kind(&rt, true);
    LiveWidget* page = rt.current_page();
    if (kind == PageKind::None || !page) return;
    render_page_kind(kind, app, rt, *page, ui, cars);
}

void DspecMenuUi::render_confirm_dialog(App& app, Runtime& rt, LiveWidget& page, Ui& ui, MenuCars* cars) {
    dialog_hits_.clear();
    dialog_card_rect_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();

    // 1. Render the underlying D-Spec 7 page underneath so there is ZERO flash back to raw PS2 4:3!
    bool drew_under = false;
    if (rt.project()) {
        const std::string& proj = rt.project()->name();
        const auto& open = rt.open_pages();
        for (int i = int(open.size()) - 2; i >= 0; --i) {
            if (!open[static_cast<std::size_t>(i)]) continue;
            const PageKind uk = classify_single_page(proj, *open[static_cast<std::size_t>(i)]);
            if (uk != PageKind::None) {
                if (uk == PageKind::CarRoot) render_car(app, rt, *open[static_cast<std::size_t>(i)], ui, cars, true);
                else render_page_kind(uk, app, rt, *open[static_cast<std::size_t>(i)], ui, cars);
                drew_under = true;
                break;
            }
        }
    }
    if (!drew_under) {
        dspec::draw_backdrop(app, ui, false);
    }

    // 2. Soft obsidian backdrop scrim
    ui.fill(0, 0, W, H, Color{4, 6, 11, 178});

    // 3. Extract title, message & live visible buttons from GT4's ConfirmDialog widget tree
    std::string title;
    std::string message;
    if (const auto dlg = page.child("Dialog")) {
        if (const auto t = dlg->child("Title")) {
            if (const auto te = t->child("titleE"); te && te->visible()) title = read_widget_text(rt, &page, te.get());
            if (title.empty()) {
                if (const auto tj = t->child("title"); tj && tj->visible()) title = read_widget_text(rt, &page, tj.get());
            }
            if (title.empty()) title = read_widget_text(rt, &page, t.get());
        }
        if (const auto msg = dlg->child("Message")) {
            if (const auto mf = msg->child("message")) message = read_widget_text(rt, &page, mf.get());
            if (message.empty()) message = read_widget_text(rt, &page, msg.get());
        }
    }
    if (title.empty()) title = dspec::tr("CONFIRM", "KONFIRMASI");
    const std::string title_up = dspec::to_upper_utf8(dspec::t(title));
    const std::string low_title = to_lower(title);
    const bool is_error = (low_title.find("error") != std::string::npos || low_title.find("caution") != std::string::npos ||
                           low_title.find("warning") != std::string::npos || low_title.find("fail") != std::string::npos);

    const auto btns = confirm_dialog_buttons(page);
    const auto foc = page.focus.lock();

    // 4. Centered GT7 Dark Glass Modal Card (sized cleanly to wrapped Barlow text + safe within touch controls)
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);
    const float max_card_w = std::max(260.0f, std::min(388.0f, sz.lower_w() - 16.0f));
    const float pad_x = 20.0f;
    const auto msg_lines = dspec::font_wrap(gt3r::FontFace::Body, 12.5f, message, max_card_w - pad_x * 2.0f);
    const int vis_lines = std::clamp(int(msg_lines.size()), 1, 7);
    const float line_h = 16.0f;
    const float header_h = 34.0f;
    const float btn_h = 26.0f;
    const float body_h = float(vis_lines) * line_h + 18.0f;
    const float card_h = std::min(H - 64.0f, header_h + body_h + btn_h + 26.0f);
    const float card_w = max_card_w;
    const float cx = (W - card_w) * 0.5f;
    const float cy = (H - card_h) * 0.5f;
    dialog_card_rect_ = {cx, cy, card_w, card_h};

    // Soft drop shadow + Dark Glass surface + crisp border
    draw_aa_fill(r, cx + 2.0f, cy + 5.0f, card_w, card_h, 8.0f, Color{0, 0, 0, 145});
    draw_aa_fill(r, cx, cy, card_w, card_h, 7.0f, Color{12, 15, 22, 246});
    dspec::draw_grad_v(r, cx + 2.0f, cy + 1.0f, card_w - 4.0f, header_h,
                       is_error ? Color{228, 38, 58, 28} : Color{255, 255, 255, 16}, Color{255, 255, 255, 0});
    draw_aa_frame(r, cx, cy, card_w, card_h, 7.0f, false, is_error ? Color{236, 76, 86, 150} : Color{255, 255, 255, 76});

    // Header strip & divider
    if (is_error) {
        ui.fill(cx + pad_x, cy + 11.0f, 3.0f, 13.0f, dspec::pal::kRed);
        dspec::font_draw(ui, gt3r::FontFace::Title, 16.0f, cx + pad_x + 9.0f, cy + 10.5f,
                         dspec::font_clip(gt3r::FontFace::Title, 16.0f, title_up, card_w - pad_x * 2.0f - 10.0f),
                         Color{255, 164, 170, 255});
    } else {
        dspec::font_draw(ui, gt3r::FontFace::Title, 16.0f, cx + pad_x, cy + 10.5f,
                         dspec::font_clip(gt3r::FontFace::Title, 16.0f, title_up, card_w - pad_x * 2.0f),
                         Color{248, 250, 255, 255});
    }
    ui.fill(cx + pad_x, cy + header_h, card_w - pad_x * 2.0f, 0.8f, Color{255, 255, 255, 28});

    // Message body (centered vertically in body band)
    float my = cy + header_h + 12.0f;
    for (int i = 0; i < vis_lines && i < int(msg_lines.size()); ++i) {
        dspec::font_draw(ui, gt3r::FontFace::Body, 12.5f, cx + pad_x, my,
                         msg_lines[static_cast<std::size_t>(i)], Color{216, 224, 236, 244});
        my += line_h;
    }

    // Action buttons row
    const int bn = int(btns.size());
    const float by = cy + card_h - btn_h - 14.0f;
    if (bn > 0) {
        const float gap = 10.0f;
        const float max_row = card_w - pad_x * 2.0f;
        const float bw = (bn == 1) ? std::min(132.0f, max_row) : std::min(132.0f, (max_row - gap * float(bn - 1)) / float(bn));
        const float total_w = bw * float(bn) + gap * float(bn - 1);
        float bx = cx + (card_w - total_w) * 0.5f;
        for (int i = 0; i < bn; ++i) {
            const auto& bwgt = btns[static_cast<std::size_t>(i)];
            const bool is_foc = (foc == bwgt) || (bn == 1);
            std::string blbl = read_widget_text(rt, &page, bwgt.get());
            if (blbl.empty()) blbl = bwgt->name;
            blbl = dspec::to_upper_utf8(dspec::t(blbl));

            const UiRect br{bx, by, bw, btn_h};
            draw_aa_fill(r, br.x, br.y, br.w, br.h, 5.0f,
                         is_foc ? Color{244, 247, 252, 250} : Color{22, 27, 38, 228});
            draw_aa_frame(r, br.x, br.y, br.w, br.h, 5.0f, is_foc,
                          is_foc ? Color{255, 255, 255, 255} : Color{255, 255, 255, 62});
            const float ty = br.y + (br.h - dspec::font_cap(gt3r::FontFace::Title, 13.5f)) * 0.5f;
            dspec::font_center_in(ui, gt3r::FontFace::Title, 13.5f, br.x, br.w, ty,
                                  dspec::font_clip(gt3r::FontFace::Title, 13.5f, blbl, br.w - 14.0f),
                                  is_foc ? Color{10, 14, 22, 255} : Color{226, 232, 244, 242});
            dialog_hits_.add(br, i);
            ui.touch_first(br);
            bx += bw + gap;
        }
    }
}

void DspecMenuUi::render_top(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    top_hits_.clear();
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);

    // 1. Real 24h Spa #32 BMW M4 GT3 full-bleed motorsport backdrop + subtle left atmospheric wash
    const Tex& bg = load_tex(title_bg_, dspec_art::kTitleBgPng, dspec_art::kTitleBgPng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    dspec::draw_grad_h(r, 0, 0, std::min(W * 0.54f, 450.0f), H, Color{8, 10, 15, 168}, Color{8, 10, 15, 0});
    dspec::draw_grad_v(r, 0, 0, W, 42.0f, Color{8, 10, 15, 148}, Color{8, 10, 15, 0});
    dspec::draw_grad_v(r, 0, H - 40.0f, W, 40.0f, Color{8, 10, 14, 0}, Color{8, 10, 14, 198});

    // 2. Clean Top Frosted Bar (dynamically clear of live L1/R1/SELECT/START touch bounds)
    constexpr float kTopH = 22.0f;
    ui.fill(0, 0, W, kTopH, Color{14, 17, 23, 206});
    ui.fill(0, kTopH - 0.8f, W, 0.8f, Color{255, 255, 255, 38});

    const float bar_l = sz.top_left;
    const float bar_r = sz.top_right;
    const std::string hub_lbl = "HUB";
    const float hub_w = 44.0f;
    top_hub_pill_ = {bar_l, 3.0f, hub_w, 16.0f};
    float mx = 0, my = 0;
    const bool hub_hov = app.mouse_at(mx, my) && top_hub_pill_.contains(mx, my);
    draw_aa_fill(r, top_hub_pill_.x, top_hub_pill_.y, top_hub_pill_.w, top_hub_pill_.h, 7.5f,
                 hub_hov ? Color{242, 246, 252, 238} : Color{18, 22, 30, 188});
    draw_aa_frame(r, top_hub_pill_.x, top_hub_pill_.y, top_hub_pill_.w, top_hub_pill_.h, 7.5f, false,
                  hub_hov ? Color{255, 255, 255, 245} : Color{255, 255, 255, 88});
    dspec::font_center_in(ui, gt3r::FontFace::Title, 11.5f, top_hub_pill_.x, top_hub_pill_.w,
                          top_hub_pill_.y + (top_hub_pill_.h - dspec::font_cap(gt3r::FontFace::Title, 11.5f)) * 0.5f,
                          hub_lbl, hub_hov ? Color{12, 14, 18, 255} : Color{242, 246, 252, 248});
    ui.touch_first(top_hub_pill_);

    const std::string main_hdr = dspec::tr("MAIN MENU", "MENU UTAMA");
    const float hdr_y = (kTopH - dspec::font_cap(gt3r::FontFace::Title, 13.0f)) * 0.5f;
    if (sz.top_center_blocked) {
        dspec::font_draw(ui, gt3r::FontFace::Title, 13.0f, top_hub_pill_.right() + 10.0f, hdr_y, main_hdr, Color{246, 248, 252, 245});
    } else {
        dspec::font_center_in(ui, gt3r::FontFace::Title, 13.0f, 0.0f, W, hdr_y, main_hdr, Color{246, 248, 252, 245});
    }

    const menu::GameState& g = rt.game();
    const u32 day = g.today >= menu::GameState::kFirstDay ? (g.today - menu::GameState::kFirstDay + 1) : 1;
    const std::string prof = (dspec::is_id() ? "HARI " : "DAY ") + std::to_string(day) + "  |  CR: " + format_commas(g.money);
    dspec::font_right(ui, gt3r::FontFace::Body, 11.0f, bar_r, (kTopH - dspec::font_cap(gt3r::FontFace::Body, 11.0f)) * 0.5f,
                      prof, Color{226, 232, 244, 238});

    // 3. Asymmetric Left-Side GT7 Glass Menu Panel (100% clear of D-Pad on Z Fold 6!)
    const auto box = title_select_box(page);
    const auto rows = box ? select_rows_of(*box) : std::vector<std::shared_ptr<LiveWidget>>{};
    const int n = int(rows.size());
    const int sel = (box && n > 0) ? std::clamp(box->index(), 0, n - 1) : 0;

    constexpr float kFootH = 18.0f;
    constexpr float kDescGap = 6.0f;
    constexpr float kPadY = 5.0f;

    const float panel_x = touch ? std::max(sz.lower_left, sz.upper_left) : (S.x + 34.0f);
    const float panel_w = std::min(242.0f, std::max(186.0f, S.w * 0.32f));

    std::string active_desc;
    if (sel >= 0 && sel < n) {
        active_desc = title_row_copy(rt, page, *rows[static_cast<std::size_t>(sel)]).second;
    }
    const auto desc_lines = dspec::font_wrap(gt3r::FontFace::Body, 11.0f, active_desc, panel_w - 22.0f);
    const int desc_line_cnt = std::clamp(int(desc_lines.size()), 1, 2);
    const float desc_h = (desc_line_cnt > 1) ? 30.0f : 23.0f;

    const float avail_top = kTopH + 20.0f;
    const float avail_bot = H - kFootH - 10.0f;
    const float max_panel_h = (avail_bot - desc_h - kDescGap) - avail_top;

    const float row_h = (n <= 8) ? 24.5f : std::max(19.5f, std::min(22.5f, (max_panel_h - kPadY * 2.0f) / float(std::max(1, n))));
    const int max_vis = std::max(4, std::min(n, int(std::floor((max_panel_h - kPadY * 2.0f) / row_h))));
    if (n > max_vis) {
        if (sel < top_scroll_) top_scroll_ = sel;
        if (sel >= top_scroll_ + max_vis) top_scroll_ = sel - max_vis + 1;
        top_scroll_ = std::clamp(top_scroll_, 0, std::max(0, n - max_vis));
    } else {
        top_scroll_ = 0;
    }

    const float panel_h = kPadY * 2.0f + float(max_vis) * row_h;
    const float block_h = panel_h + kDescGap + desc_h;
    const float panel_top = std::max(avail_top, avail_top + ((avail_bot - avail_top) - block_h) * 0.40f);

    // 4. Clean Official White GT4 + Barlow "D-SPEC 7" Hero Logo in the upper-right open track area
    const Tex& logo = load_tex(gt4_logo_, dspec_art::kGt4LogoPng, dspec_art::kGt4LogoPng_size);
    const float right_x0 = panel_x + panel_w + 14.0f;
    const float right_x1 = touch ? sz.upper_right : (S.right() - 18.0f);
    const float right_w = std::max(120.0f, right_x1 - right_x0);
    const float logo_h = std::min(118.0f, right_w * 0.45f);
    const float logo_w = (logo.w > 0 && logo.h > 0) ? logo_h * (float(logo.w) / float(logo.h)) : 168.0f;
    const float logo_x = right_x0 + (right_w - logo_w) * 0.5f;
    const float logo_y = 32.0f;
    if (logo.tex) {
        const SDL_FRect dst{logo_x, logo_y, logo_w, logo_h};
        SDL_SetTextureAlphaMod(logo.tex, 255);
        SDL_RenderTexture(r, logo.tex, nullptr, &dst);
    }

    // Draw Left Anti-Aliased Glass Panel
    draw_aa_fill(r, panel_x, panel_top, panel_w, panel_h, 5.0f, Color{12, 15, 22, 214});
    dspec::draw_grad_v(r, panel_x + 2.0f, panel_top + 1.0f, panel_w - 4.0f, panel_h * 0.22f,
                       Color{255, 255, 255, 14}, Color{255, 255, 255, 0});
    draw_aa_frame(r, panel_x, panel_top, panel_w, panel_h, 5.0f, false, Color{255, 255, 255, 58});

    const float title_em = row_h >= 22.0f ? 13.5f : 12.2f;
    const float title_cap = dspec::font_cap(gt3r::FontFace::Title, title_em);
    const float num_cap = dspec::font_cap(gt3r::FontFace::Body, 10.5f);

    float ry = panel_top + kPadY;
    for (int k = 0; k < max_vis; ++k) {
        const int idx = top_scroll_ + k;
        const bool is_sel = (idx == sel);
        const UiRect rr{panel_x + 2.0f, ry, panel_w - 4.0f, row_h};
        const auto [title, _desc] = title_row_copy(rt, page, *rows[static_cast<std::size_t>(idx)]);

        char num[16];
        std::snprintf(num, sizeof(num), "%02d", idx + 1);
        const float ty = rr.y + (row_h - title_cap) * 0.5f;
        const float ny = rr.y + (row_h - num_cap) * 0.5f;

        if (is_sel) {
            const UiRect pr{rr.x + 2.5f, rr.y + 1.0f, rr.w - 5.0f, row_h - 2.0f};
            draw_aa_fill(r, pr.x, pr.y, pr.w, pr.h, 3.5f, Color{244, 247, 252, 250});
            dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, pr.x + 9.0f, ny, num, Color{78, 88, 106, 236});
            dspec::font_draw(ui, gt3r::FontFace::Title, title_em, pr.x + 28.0f, ty,
                             dspec::font_clip(gt3r::FontFace::Title, title_em, title, pr.w - 46.0f),
                             Color{10, 14, 22, 255});
            draw_chevron_right(r, pr.right() - 10.5f, pr.y + pr.h * 0.5f, 3.0f, Color{20, 26, 38, 225});
        } else {
            dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, rr.x + 11.5f, ny, num, Color{144, 154, 170, 188});
            dspec::font_draw(ui, gt3r::FontFace::Title, title_em, rr.x + 30.5f, ty,
                             dspec::font_clip(gt3r::FontFace::Title, title_em, title, rr.w - 42.0f),
                             Color{224, 230, 240, 232});
            if (k + 1 < max_vis && (idx + 1) != sel) {
                ui.fill(rr.x + 10.0f, rr.bottom() - 0.5f, rr.w - 20.0f, 0.5f, Color{255, 255, 255, 22});
            }
        }

        top_hits_.add(rr, idx);
        ui.touch_first(rr);
        ry += row_h;
    }

    // 5. Flush Auto-Wrapping Description Bar right beneath the left panel
    const float desc_y = panel_top + panel_h + kDescGap;
    draw_aa_fill(r, panel_x, desc_y, panel_w, desc_h, 4.5f, Color{12, 15, 21, 224});
    draw_aa_frame(r, panel_x, desc_y, panel_w, desc_h, 4.5f, false, Color{255, 255, 255, 50});
    ui.fill(panel_x + 6.0f, desc_y + 4.5f, 2.0f, desc_h - 9.0f, Color{242, 246, 252, 235});
    const float dcap = dspec::font_cap(gt3r::FontFace::Body, 11.0f);
    if (desc_line_cnt == 1 && !desc_lines.empty()) {
        dspec::font_draw(ui, gt3r::FontFace::Body, 11.0f, panel_x + 13.5f, desc_y + (desc_h - dcap) * 0.5f,
                         desc_lines[0], Color{226, 232, 242, 244});
    } else if (desc_line_cnt >= 2) {
        dspec::font_draw(ui, gt3r::FontFace::Body, 11.0f, panel_x + 13.5f, desc_y + 5.0f,
                         desc_lines[0], Color{226, 232, 242, 244});
        dspec::font_draw(ui, gt3r::FontFace::Body, 11.0f, panel_x + 13.5f, desc_y + 16.5f,
                         dspec::font_clip(gt3r::FontFace::Body, 11.0f, desc_lines[1], panel_w - 22.0f),
                         Color{226, 232, 242, 244});
    }

    // 6. Bottom Frosted Footer Bar
    ui.fill(0, H - kFootH, W, kFootH, Color{10, 12, 16, 222});
    ui.fill(0, H - kFootH, W, 0.8f, Color{255, 255, 255, 34});
    const std::string prompts = dspec::tr("{Cross} ENTER     {Triangle} BACK     {Up/Down} NAVIGATE",
                                          "{Cross} MASUK     {Triangle} KEMBALI     {Up/Down} PILIH");
    const float fy = H - kFootH + (kFootH - dspec::font_cap(gt3r::FontFace::Body, 10.5f)) * 0.5f;
    if (touch) {
        dspec::font_center_in(ui, gt3r::FontFace::Body, 10.5f, 0.0f, W, fy, prompts, Color{236, 240, 248, 240});
    } else {
        dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, S.x + 10.0f, fy,
                         dspec::font_clip(gt3r::FontFace::Body, 10.5f,
                                          "©2006 Sony Computer Entertainment Inc. Developed by Polyphony Digital Inc.",
                                          std::max(80.0f, S.w - 230.0f)),
                         Color{198, 204, 214, 210});
        dspec::font_right(ui, gt3r::FontFace::Body, 10.5f, S.right() - 10.0f, fy, prompts, Color{232, 238, 248, 235});
    }
}

void DspecMenuUi::render_game(App& app, Runtime& rt, LiveWidget& /*page*/, Ui& ui) {
    game_hits_.clear();
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);

    // 1. Background: Blurred Classic Porsche alpine photo + atmospheric dark wash
    const Tex& bg = load_tex(arcade_bg_, dspec_art::kArcadeBgPng, dspec_art::kArcadeBgPng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    dspec::draw_grad_v(r, 0, 0, W, H, Color{10, 12, 16, 108}, Color{6, 8, 12, 178});

    const float safe_w = touch ? sz.lower_w() : (S.w - 36.0f);
    const float grid_w = std::min(safe_w, 558.0f);
    const float gx = touch ? (sz.lower_left + (safe_w - grid_w) * 0.5f) : (S.x + (S.w - grid_w) * 0.5f);

    // 2. Clean Forza Motorsport Top Header (clear of top-center SELECT/START if present)
    const float top_y = sz.top_center_blocked ? std::max(14.0f, sz.top_center_bottom) : 14.0f;
    const float top_h = 23.0f;

    const std::string hdr = dspec::tr("ARCADE MODE", "MODE ARCADE");
    const float hdr_w = std::max(122.0f, dspec::font_width(gt3r::FontFace::Title, 14.0f, hdr) + 38.0f);
    draw_aa_fill(r, gx, top_y, hdr_w, top_h, 3.5f, Color{16, 19, 26, 228});
    draw_aa_frame(r, gx, top_y, hdr_w, top_h, 3.5f, false, Color{255, 255, 255, 42});
    draw_home_icon(r, gx + 10.0f, top_y + 6.5f, 10.0f, Color{236, 242, 252, 242});
    dspec::font_draw(ui, gt3r::FontFace::Title, 14.0f, gx + 25.0f,
                     top_y + (top_h - dspec::font_cap(gt3r::FontFace::Title, 14.0f)) * 0.5f,
                     hdr, Color{248, 250, 255, 255});

    float rx = gx + grid_w;
    float mx = 0, my = 0;
    const bool has_mouse = app.mouse_at(mx, my);

    const float lang_w = 28.0f;
    game_lang_btn_ = {rx - lang_w, top_y, lang_w, top_h};
    const bool lang_hov = has_mouse && game_lang_btn_.contains(mx, my);
    draw_aa_fill(r, game_lang_btn_.x, game_lang_btn_.y, lang_w, top_h, 3.5f,
                 lang_hov ? Color{44, 52, 66, 236} : Color{20, 24, 32, 224});
    draw_aa_frame(r, game_lang_btn_.x, game_lang_btn_.y, lang_w, top_h, 3.5f, false, Color{255, 255, 255, 48});
    dspec::font_center_in(ui, gt3r::FontFace::Title, 12.5f, game_lang_btn_.x, lang_w,
                          top_y + (top_h - dspec::font_cap(gt3r::FontFace::Title, 12.5f)) * 0.5f,
                          dspec::is_id() ? "ID" : "EN", Color{238, 244, 254, 248});
    ui.touch_first(game_lang_btn_);
    rx -= lang_w + 6.0f;

    const std::string mm_lbl = dspec::tr("MAIN MENU", "MENU UTAMA");
    const float mm_w = std::max(106.0f, dspec::font_width(gt3r::FontFace::Title, 13.0f, mm_lbl) + 28.0f);
    game_main_menu_btn_ = {rx - mm_w, top_y, mm_w, top_h};
    const bool mm_hov = has_mouse && game_main_menu_btn_.contains(mx, my);
    draw_aa_fill(r, game_main_menu_btn_.x, game_main_menu_btn_.y, mm_w, top_h, 3.5f,
                 mm_hov ? Color{44, 42, 34, 238} : Color{16, 19, 26, 228});
    draw_aa_frame(r, game_main_menu_btn_.x, game_main_menu_btn_.y, mm_w, top_h, 3.5f, true,
                  mm_hov ? Color{255, 214, 92, 255} : Color{232, 182, 54, 235});
    dspec::font_center_in(ui, gt3r::FontFace::Title, 13.0f, game_main_menu_btn_.x, mm_w,
                          top_y + (top_h - dspec::font_cap(gt3r::FontFace::Title, 13.0f)) * 0.5f,
                          mm_lbl, Color{248, 210, 102, 255});
    ui.touch_first(game_main_menu_btn_);

    // 3. Asymmetric 5-Card Forza Grid
    const float gy = top_y + top_h + 10.0f;
    const float gh = (H - 34.0f) - gy;
    const float gap = 8.0f;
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

        ui.fill(c.x + 2.0f, c.y + 3.0f, c.w, c.h, Color{0, 0, 0, focused ? u8(148) : u8(88)});
        draw_cover(r, *cd.tex, c.x, c.y, c.w, c.h, 255);
        if (!focused) ui.fill(c.x, c.y, c.w, c.h, Color{6, 9, 14, 64});

        const float band_h = cd.tall ? 52.0f : 44.0f;
        const float fade_h = cd.tall ? 48.0f : 30.0f;
        dspec::draw_grad_v(r, c.x, c.bottom() - band_h - fade_h, c.w, fade_h,
                           Color{8, 10, 14, 0}, Color{8, 10, 14, 218});
        ui.fill(c.x, c.bottom() - band_h, c.w, band_h, Color{8, 10, 14, 230});

        const float tx = c.x + 10.0f;
        const float t_em = cd.tall ? 17.5f : 15.5f;
        const float ty = c.bottom() - band_h + (cd.tall ? 11.0f : 8.5f);
        dspec::font_draw(ui, gt3r::FontFace::Title, t_em, tx, ty,
                         dspec::font_clip(gt3r::FontFace::Title, t_em, cd.title, c.w - 18.0f),
                         Color{252, 253, 255, 255}, true);
        dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, tx, ty + dspec::font_cap(gt3r::FontFace::Title, t_em) + 6.0f,
                         dspec::font_clip(gt3r::FontFace::Body, 10.5f, cd.sub, c.w - 18.0f),
                         Color{188, 196, 212, 230});

        if (focused) {
            draw_aa_frame(r, c.x - 1.0f, c.y - 1.0f, c.w + 2.0f, c.h + 2.0f, 3.5f, true, Color{248, 250, 255, 252});
        } else {
            draw_aa_frame(r, c.x, c.y, c.w, c.h, 3.5f, false, Color{255, 255, 255, 44});
        }

        game_hits_.add(c, cd.slot);
        ui.touch_first(c);
    }

    const float foot_y = H - 21.0f;
    dspec::draw_icon(app, gx, foot_y - 2.0f, 14.0f);
    dspec::font_draw(ui, gt3r::FontFace::Title, 12.0f, gx + 19.0f, foot_y + 0.5f,
                     "GRAN TURISMO 4   D-SPEC 7", Color{236, 240, 248, 235});
    dspec::font_right(ui, gt3r::FontFace::Body, 10.5f, gx + grid_w, foot_y + 1.0f,
                      dspec::tr("{Cross} Select    {Triangle} Main Menu",
                                "{Cross} Pilih    {Triangle} Menu Utama"),
                      Color{236, 240, 248, 240});
}

void DspecMenuUi::render_category(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    // Ide 3: Asymmetric Left List + Live Full-Bleed Dynamic Backdrop (zero chrome AI slop!)
    cat_hits_.clear();
    cat_back_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);

    // 1. Live full-bleed backdrop automatically switches per focused category
    const Tex& t_world = load_tex(card_single_, dspec_art::kCardSinglePng, dspec_art::kCardSinglePng_size);
    const Tex& t_orig = load_tex(card_2p_, dspec_art::kCard2PPng, dspec_art::kCard2PPng_size);
    const Tex& t_city = load_tex(category_bg_, dspec_art::kCategoryBgPng, dspec_art::kCategoryBgPng_size);
    const Tex& t_dirt = load_tex(card_timetrial_, dspec_art::kCardTimeTrialPng, dspec_art::kCardTimeTrialPng_size);
    const Tex* bg_tex[4] = {&t_world, &t_orig, &t_city, &t_dirt};
    draw_cover(r, *bg_tex[std::clamp(cat_sel_, 0, 3)], 0, 0, W, H, 255);
    dspec::draw_grad_h(r, 0, 0, std::min(W * 0.62f, 520.0f), H, Color{8, 10, 15, 214}, Color{8, 10, 15, 0});
    dspec::draw_grad_v(r, 0, 0, W, 48.0f, Color{10, 12, 16, 162}, Color{10, 12, 16, 0});
    dspec::draw_grad_v(r, 0, H - 52.0f, W, 52.0f, Color{8, 10, 14, 0}, Color{8, 10, 14, 210});

    // Resolve live mode name & category counts
    const std::string low_mode = to_lower(resolve_arcade_mode(rt, page));
    std::string mode_title = dspec::tr("SINGLE RACE", "BALAP TUNGGAL");
    if (low_mode.find("time") != std::string::npos) {
        mode_title = dspec::tr("TIME TRIAL", "UJI WAKTU");
    } else if (low_mode.find("split") != std::string::npos || low_mode.find("2") != std::string::npos ||
               low_mode.find("two") != std::string::npos || low_mode.find("battle") != std::string::npos) {
        mode_title = dspec::tr("2-PLAYER BATTLE", "DUEL 2 PEMAIN");
    }

    const auto wings = resolve_category_wings(page);
    std::array<std::string, 4> counts{};
    int total_tracks = 0;
    for (int i = 0; i < 4; ++i) {
        std::string cstr;
        if (wings[static_cast<std::size_t>(i)]) {
            if (const auto info = wings[static_cast<std::size_t>(i)]->child("info")) cstr = info->data.text("text");
            if (cstr.empty()) cstr = read_widget_text(rt, &page, wings[static_cast<std::size_t>(i)].get());
        }
        if (const size_t sl = cstr.find('/'); sl != std::string::npos) {
            total_tracks += std::atoi(cstr.substr(0, sl).c_str());
            if (sl == 0 || cstr[sl - 1] != ' ') {
                cstr.insert(sl + 1, " ");
                cstr.insert(sl, " ");
            }
        }
        counts[static_cast<std::size_t>(i)] = cstr;
    }

    // 2. Clean Top Frosted Bar + Touch-Safe < BACK pill
    constexpr float kTopH = 22.0f;
    ui.fill(0, 0, W, kTopH, Color{14, 17, 23, 206});
    ui.fill(0, kTopH - 0.8f, W, 0.8f, Color{255, 255, 255, 38});

    const std::string back_lbl = dspec::tr("< BACK", "< KEMBALI");
    const float bw = std::max(58.0f, dspec::font_width(gt3r::FontFace::Title, 11.5f, back_lbl) + 18.0f);
    cat_back_btn_ = {sz.top_left, 3.0f, bw, 16.0f};
    float mx = 0, my = 0;
    const bool bhov = app.mouse_at(mx, my) && cat_back_btn_.contains(mx, my);
    draw_aa_fill(r, cat_back_btn_.x, cat_back_btn_.y, cat_back_btn_.w, cat_back_btn_.h, 7.5f,
                 bhov ? Color{242, 246, 252, 240} : Color{20, 24, 34, 196});
    draw_aa_frame(r, cat_back_btn_.x, cat_back_btn_.y, cat_back_btn_.w, cat_back_btn_.h, 7.5f, false,
                  bhov ? Color{255, 255, 255, 248} : Color{255, 255, 255, 84});
    dspec::font_center_in(ui, gt3r::FontFace::Title, 11.5f, cat_back_btn_.x, cat_back_btn_.w,
                          cat_back_btn_.y + (cat_back_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 11.5f)) * 0.5f,
                          back_lbl, bhov ? Color{10, 14, 22, 255} : Color{240, 244, 252, 245});
    ui.touch_first(cat_back_btn_);

    const float bar_ty = (kTopH - dspec::font_cap(gt3r::FontFace::Title, 12.5f)) * 0.5f;
    dspec::font_draw(ui, gt3r::FontFace::Title, 12.5f, cat_back_btn_.right() + 10.0f, bar_ty,
                     dspec::tr("ARCADE MODE  /  ", "MODE ARCADE  /  ") + mode_title, Color{238, 242, 250, 242});
    if (total_tracks > 0) {
        dspec::font_right(ui, gt3r::FontFace::Title, 12.0f, sz.top_right,
                          (kTopH - dspec::font_cap(gt3r::FontFace::Title, 12.0f)) * 0.5f,
                          std::to_string(total_tracks) + dspec::tr(" CIRCUITS", " SIRKUIT"),
                          Color{216, 224, 238, 232});
    }

    // 3. Left Asymmetric Category Panel (same clean DNA as Main Menu Opsi B, 100% clear of D-Pad)
    struct CatMeta {
        const char* en;
        const char* id;
        const char* desc_en;
        const char* desc_id;
        const char* feat_en;
        const char* feat_id;
    };
    static constexpr CatMeta kCats[4] = {
        {"WORLD CIRCUITS", "SIRKUIT DUNIA",
         "Real-world FIA & endurance tracks", "Sirkuit balap resmi kelas dunia",
         "Nürburgring, Laguna Seca, Suzuka, Fuji...", "Nürburgring, Laguna Seca, Suzuka, Fuji..."},
        {"ORIGINAL CIRCUITS", "SIRKUIT ORISINAL",
         "Classic Gran Turismo asphalt venues", "Sirkuit aspal klasik khas Gran Turismo",
         "Trial Mountain, Deep Forest, Grand Valley...", "Trial Mountain, Deep Forest, Grand Valley..."},
        {"CITY COURSES", "SIRKUIT KOTA",
         "Urban street circuits & boulevards", "Sirkuit jalan raya kota & malam hari",
         "Tokyo R246, Opera Paris, Monaco, Seoul...", "Tokyo R246, Opera Paris, Monaco, Seoul..."},
        {"DIRT & SNOW", "TANAH & SALJU",
         "Off-road gravel, rally & alpine snow", "Lintasan reli tanah, kerikil & salju",
         "Cathedral Rocks, Swiss Alps, Chamonix...", "Cathedral Rocks, Swiss Alps, Chamonix..."},
    };

    const float lx = touch ? std::max(sz.lower_left, sz.upper_left) : (S.x + 36.0f);
    const float lw = std::min(258.0f, std::max(200.0f, S.w * 0.34f));
    const float head_y = 42.0f;

    dspec::font_draw(ui, gt3r::FontFace::Title, 25.0f, lx, head_y, mode_title, Color{252, 254, 255, 255}, true);
    dspec::font_draw(ui, gt3r::FontFace::Body, 11.0f, lx, head_y + 21.0f,
                     dspec::tr("SELECT TRACK CATEGORY", "PILIH KATEGORI SIRKUIT"), Color{192, 200, 216, 232}, true);

    const float py = head_y + 37.0f;
    constexpr float kRowH = 44.0f;
    constexpr float kPadY = 5.0f;
    const float ph = kPadY * 2.0f + 4.0f * kRowH;

    draw_aa_fill(r, lx, py, lw, ph, 5.0f, Color{12, 15, 22, 214});
    dspec::draw_grad_v(r, lx + 2.0f, py + 1.0f, lw - 4.0f, ph * 0.22f, Color{255, 255, 255, 14}, Color{255, 255, 255, 0});
    draw_aa_frame(r, lx, py, lw, ph, 5.0f, false, Color{255, 255, 255, 56});

    float ry = py + kPadY;
    for (int i = 0; i < 4; ++i) {
        const bool sel = (cat_sel_ == i);
        const UiRect rr{lx + 2.0f, ry, lw - 4.0f, kRowH};
        const std::string title = dspec::is_id() ? kCats[i].id : kCats[i].en;
        const std::string desc = dspec::is_id() ? kCats[i].desc_id : kCats[i].desc_en;
        const std::string& cnt = counts[static_cast<std::size_t>(i)];

        if (sel) {
            const UiRect pr{rr.x + 2.5f, rr.y + 1.5f, rr.w - 5.0f, kRowH - 3.0f};
            draw_aa_fill(r, pr.x, pr.y, pr.w, pr.h, 3.5f, Color{244, 247, 252, 250});
            dspec::font_draw(ui, gt3r::FontFace::Title, 14.5f, pr.x + 10.0f, pr.y + 7.5f,
                             dspec::font_clip(gt3r::FontFace::Title, 14.5f, title, pr.w - 64.0f), Color{10, 14, 22, 255});
            dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, pr.x + 10.0f, pr.y + 23.0f,
                             dspec::font_clip(gt3r::FontFace::Body, 10.5f, desc, pr.w - 22.0f), Color{72, 82, 98, 240});
            if (!cnt.empty()) {
                dspec::font_right(ui, gt3r::FontFace::Title, 12.5f, pr.right() - 10.0f, pr.y + 8.5f, cnt, Color{34, 42, 56, 238});
            }
        } else {
            dspec::font_draw(ui, gt3r::FontFace::Title, 14.5f, rr.x + 12.5f, rr.y + 8.5f,
                             dspec::font_clip(gt3r::FontFace::Title, 14.5f, title, rr.w - 64.0f), Color{226, 232, 244, 236});
            dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, rr.x + 12.5f, rr.y + 24.0f,
                             dspec::font_clip(gt3r::FontFace::Body, 10.5f, desc, rr.w - 26.0f), Color{154, 164, 182, 212});
            if (!cnt.empty()) {
                dspec::font_right(ui, gt3r::FontFace::Title, 12.0f, rr.right() - 12.0f, rr.y + 9.5f, cnt, Color{170, 180, 198, 212});
            }
            if (i < 3 && (i + 1) != cat_sel_) {
                ui.fill(rr.x + 12.0f, rr.bottom() - 0.5f, rr.w - 24.0f, 0.5f, Color{255, 255, 255, 22});
            }
        }

        cat_hits_.add(rr, i);
        ui.touch_first(rr);
        ry += kRowH;
    }

    // 4. Minimal Floating Featured Category Card in upper-right clear of R1/START & face buttons
    const float right_edge = touch ? sz.upper_right : (S.right() - 24.0f);
    const float fw = std::min(226.0f, std::max(160.0f, right_edge - (lx + lw + 30.0f)));
    if (fw >= 155.0f) {
        const float fx = right_edge - fw;
        const float fy = 44.0f;
        const float fh = 64.0f;
        const int si = std::clamp(cat_sel_, 0, 3);
        draw_aa_fill(r, fx, fy, fw, fh, 4.5f, Color{12, 15, 22, 196});
        draw_aa_frame(r, fx, fy, fw, fh, 4.5f, false, Color{255, 255, 255, 50});
        dspec::font_draw(ui, gt3r::FontFace::Body, 10.0f, fx + 12.0f, fy + 9.5f,
                         dspec::tr("FEATURED CATEGORY", "KATEGORI PILIHAN"), Color{174, 184, 202, 225});
        dspec::font_draw(ui, gt3r::FontFace::Title, 15.0f, fx + 12.0f, fy + 23.0f,
                         dspec::font_clip(gt3r::FontFace::Title, 15.0f, dspec::is_id() ? kCats[si].id : kCats[si].en, fw - 24.0f),
                         Color{252, 254, 255, 255});
        dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, fx + 12.0f, fy + 42.5f,
                         dspec::font_clip(gt3r::FontFace::Body, 10.5f, dspec::is_id() ? kCats[si].feat_id : kCats[si].feat_en, fw - 24.0f),
                         Color{210, 218, 232, 234});
    }

    // 5. Clean Bottom Control Bar
    constexpr float kFootH = 18.0f;
    ui.fill(0, H - kFootH, W, kFootH, Color{10, 12, 16, 222});
    ui.fill(0, H - kFootH, W, 0.8f, Color{255, 255, 255, 34});
    const std::string foot = dspec::tr("{Cross} ENTER     {Triangle} BACK     {Up/Down} SELECT CATEGORY",
                                       "{Cross} MASUK     {Triangle} KEMBALI     {Up/Down} PILIH KATEGORI");
    const float fy = H - kFootH + (kFootH - dspec::font_cap(gt3r::FontFace::Body, 10.5f)) * 0.5f;
    if (touch) dspec::font_center_in(ui, gt3r::FontFace::Body, 10.5f, 0.0f, W, fy, foot, Color{238, 242, 250, 242});
    else dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, S.x + 14.0f, fy, foot, Color{238, 242, 250, 242});
}

void DspecMenuUi::render_course(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    // Opsi 1: Gran Turismo 7 World Circuits Hero + Real RNW4 S1/S2/S3 Sector Map + 5-Card Carousel
    course_hits_.clear();
    course_back_btn_ = {};
    course_normal_btn_ = {};
    course_reverse_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);

    const auto box = resolve_course_box(page);
    const auto rows = box ? select_rows_of(*box) : std::vector<std::shared_ptr<LiveWidget>>{};
    const int n = int(rows.size());
    const int sel = (box && n > 0) ? std::clamp(box->index(), 0, n - 1) : 0;

    // Resolve each row's course label
    std::vector<std::string> labels(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        labels[static_cast<std::size_t>(i)] = extract_course_label_from_widget(*rows[static_cast<std::size_t>(i)]);
    }
    std::string cur_label = (sel >= 0 && sel < n) ? labels[static_cast<std::size_t>(sel)] : std::string();
    const script::Value vm_crs = rt.vm().lookup("ArcadeProject::CourseRoot::current_crs");
    if (vm_crs.kind == script::Kind::String && !vm_crs.as_string().empty()) {
        cur_label = vm_crs.as_string();
        if (sel >= 0 && sel < n && labels[static_cast<std::size_t>(sel)].empty()) {
            labels[static_cast<std::size_t>(sel)] = cur_label;
        }
    }

    // Preload neighbour thumbnails smoothly
    for (int off = -2; off <= 2; ++off) {
        const int ni = sel + off;
        if (ni >= 0 && ni < n && !labels[static_cast<std::size_t>(ni)].empty()) {
            track_preview_.preload(app, labels[static_cast<std::size_t>(ni)]);
        }
    }

    // 1. Full-Bleed 22:9 Real Per-Circuit Photo Background
    bool drew_bg = false;
    if (!cur_label.empty()) {
        drew_bg = track_preview_.draw_photo(app, cur_label, SDL_FRect{0, 0, W, H});
    }
    if (!drew_bg) {
        const Tex& fallback_bg = load_tex(category_bg_, dspec_art::kCategoryBgPng, dspec_art::kCategoryBgPng_size);
        draw_cover(r, fallback_bg, 0, 0, W, H, 255);
    }
    dspec::draw_grad_v(r, 0, 0, W, 64.0f, Color{8, 10, 15, 174}, Color{8, 10, 15, 0});
    dspec::draw_grad_h(r, 0, 0, std::min(W * 0.58f, 490.0f), H, Color{8, 10, 16, 188}, Color{8, 10, 16, 0});
    dspec::draw_grad_v(r, 0, H - 158.0f, W, 158.0f, Color{6, 8, 12, 0}, Color{6, 8, 12, 240});

    // 2. Top Frosted Header Bar + Touch-Safe < BACK pill
    constexpr float kTopH = 22.0f;
    ui.fill(0, 0, W, kTopH, Color{14, 17, 23, 206});
    ui.fill(0, kTopH - 0.8f, W, 0.8f, Color{255, 255, 255, 38});

    static constexpr const char* kCatEn[4] = {"WORLD CIRCUITS", "ORIGINAL CIRCUITS", "CITY COURSES", "DIRT & SNOW"};
    static constexpr const char* kCatId[4] = {"SIRKUIT DUNIA", "SIRKUIT ORISINAL", "SIRKUIT KOTA", "TANAH & SALJU"};
    const int ci = std::clamp(cat_sel_, 0, 3);
    const std::string cat_lbl = dspec::is_id() ? kCatId[ci] : kCatEn[ci];

    const std::string low_mode = to_lower(resolve_arcade_mode(rt, page));
    std::string mode_lbl = dspec::tr("SINGLE RACE", "BALAP TUNGGAL");
    if (low_mode.find("time") != std::string::npos) mode_lbl = dspec::tr("TIME TRIAL", "UJI WAKTU");
    else if (low_mode.find("split") != std::string::npos || low_mode.find("2") != std::string::npos ||
             low_mode.find("two") != std::string::npos || low_mode.find("battle") != std::string::npos) {
        mode_lbl = dspec::tr("2-PLAYER BATTLE", "DUEL 2 PEMAIN");
    }

    const std::string back_lbl = dspec::tr("< BACK", "< KEMBALI");
    const float bw = std::max(58.0f, dspec::font_width(gt3r::FontFace::Title, 11.5f, back_lbl) + 18.0f);
    course_back_btn_ = {sz.top_left, 3.0f, bw, 16.0f};
    float mx = 0, my = 0;
    const bool bhov = app.mouse_at(mx, my) && course_back_btn_.contains(mx, my);
    draw_aa_fill(r, course_back_btn_.x, course_back_btn_.y, course_back_btn_.w, course_back_btn_.h, 7.5f,
                 bhov ? Color{242, 246, 252, 240} : Color{20, 24, 34, 196});
    draw_aa_frame(r, course_back_btn_.x, course_back_btn_.y, course_back_btn_.w, course_back_btn_.h, 7.5f, false,
                  bhov ? Color{255, 255, 255, 248} : Color{255, 255, 255, 84});
    dspec::font_center_in(ui, gt3r::FontFace::Title, 11.5f, course_back_btn_.x, course_back_btn_.w,
                          course_back_btn_.y + (course_back_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 11.5f)) * 0.5f,
                          back_lbl, bhov ? Color{10, 14, 22, 255} : Color{240, 244, 252, 245});
    ui.touch_first(course_back_btn_);

    dspec::font_draw(ui, gt3r::FontFace::Title, 12.5f, course_back_btn_.right() + 10.0f,
                     (kTopH - dspec::font_cap(gt3r::FontFace::Title, 12.5f)) * 0.5f,
                     cat_lbl + "   |   " + mode_lbl, Color{244, 248, 255, 245});
    if (n > 0) {
        char idx_buf[32];
        std::snprintf(idx_buf, sizeof(idx_buf), "%02d / %02d", sel + 1, n);
        dspec::font_right(ui, gt3r::FontFace::Title, 12.5f, sz.top_right,
                          (kTopH - dspec::font_cap(gt3r::FontFace::Title, 12.5f)) * 0.5f,
                          idx_buf, Color{216, 224, 236, 236});
    }

    // 3. Resolve live course metadata (Official Name, Unified Length, Elevation, Best A-Spec, Has Reverse)
    const LiveWidget* cur_row = (sel >= 0 && sel < n) ? rows[static_cast<std::size_t>(sel)].get() : nullptr;
    const std::string full_name = resolve_course_name(app, rt, page, cur_label, cur_row);

    float length_m = resolve_course_length(app, rt, cur_label);
    float elev_m = 0.0f;
    bool has_reverse = false;
    if (!cur_label.empty()) {
        const script::Value cd = rt.vm().attribute(rt.vm().lookup("ArcadeProject::CourseData"), cur_label);
        if (cd.p) {
            const script::Value hv = rt.vm().attribute(cd, "height");
            if (hv.is_number() && hv.as_float() > 0.05f) elev_m = hv.as_float();
            has_reverse = rt.vm().attribute(cd, "has_reverse").truthy();
        }
        const SectorMap& sm = load_sector_map(app, cur_label);
        if (elev_m < 0.05f && sm.elev_m > 0.05f) elev_m = sm.elev_m;
    }
    course_has_reverse_ = has_reverse;

    std::string best_aspec = "000";
    {
        std::vector<std::string> texts;
        collect_text_faces(rt, page, page, texts);
        for (const std::string& t : texts) {
            const std::string tl = to_lower(t);
            if (tl.find("a-spec") != std::string::npos || tl.find("best") != std::string::npos) {
                const size_t col = t.find(':');
                if (col != std::string::npos) {
                    std::string val = t.substr(col + 1);
                    while (!val.empty() && val.front() == ' ') val.erase(0, 1);
                    if (!val.empty()) {
                        best_aspec = val;
                        break;
                    }
                }
            }
        }
    }

    // 4. Hero Info Left + Official Circuit Logo + Glass Spec Strip + Normal/Reverse Pills
    const float hx = touch ? std::max(sz.lower_left, sz.upper_left) : (S.x + 34.0f);
    const float map_w = touch ? (S.w > 700.0f ? 196.0f : 158.0f) : 186.0f;
    const float map_h = 152.0f;
    const float map_right = touch ? std::min(sz.lower_right, sz.upper_right) : (S.right() - 34.0f);
    const float map_x = map_right - map_w;
    const float map_y = 40.0f;
    const float hero_max_w = std::max(210.0f, map_x - hx - 16.0f);

    float cat_y = 42.0f;
    float title_y = 55.0f;
    if (!cur_label.empty()) {
        const SDL_FRect logo_dst{hx, 29.0f, 112.0f, 28.0f};
        if (track_preview_.draw_logo(app, cur_label, logo_dst)) {
            cat_y = 61.0f;
            title_y = 74.0f;
        }
    }

    dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, hx, cat_y, cat_lbl, Color{196, 206, 224, 232}, true);
    const std::string hero_title = dspec::to_upper_utf8(full_name);
    float title_em = 24.5f;
    if (dspec::font_width(gt3r::FontFace::Title, title_em, hero_title) > hero_max_w) title_em = 20.5f;
    if (dspec::font_width(gt3r::FontFace::Title, title_em, hero_title) > hero_max_w) title_em = 17.5f;
    dspec::font_draw(ui, gt3r::FontFace::Title, title_em, hx, title_y,
                     dspec::font_clip(gt3r::FontFace::Title, title_em, hero_title, hero_max_w),
                     Color{252, 254, 255, 255}, true);

    // Sleek Anti-Aliased Glass Spec Strip (LENGTH | ELEVATION | BEST A-SPEC)
    const float spec_y = title_y + dspec::font_cap(gt3r::FontFace::Title, title_em) + 10.0f;
    const float spec_w = std::min(342.0f, hero_max_w);
    const float spec_h = 38.0f;
    draw_aa_fill(r, hx, spec_y, spec_w, spec_h, 4.5f, Color{12, 15, 22, 214});
    draw_aa_frame(r, hx, spec_y, spec_w, spec_h, 4.5f, false, Color{255, 255, 255, 52});

    const std::array<std::pair<std::string, std::string>, 3> specs = {{
        {dspec::tr("LENGTH", "PANJANG"), format_length_km(length_m)},
        {dspec::tr("ELEVATION", "ELEVASI"), format_elev_m(elev_m)},
        {dspec::tr("BEST A-SPEC", "SKOR A-SPEC"), best_aspec},
    }};
    const float scw = spec_w / 3.0f;
    for (int i = 0; i < 3; ++i) {
        const float sx = hx + float(i) * scw;
        if (i > 0) ui.fill(sx, spec_y + 7.0f, 0.7f, spec_h - 14.0f, Color{255, 255, 255, 34});
        dspec::font_draw(ui, gt3r::FontFace::Body, 9.5f, sx + 10.0f, spec_y + 6.5f,
                         specs[static_cast<std::size_t>(i)].first, Color{158, 168, 186, 224});
        dspec::font_draw(ui, gt3r::FontFace::Title, 15.0f, sx + 10.0f, spec_y + 18.0f,
                         dspec::font_clip(gt3r::FontFace::Title, 15.0f, specs[static_cast<std::size_t>(i)].second, scw - 16.0f),
                         Color{250, 252, 255, 255});
    }

    // Normal / Reverse Direction Pills directly beneath spec strip
    const float dir_y = spec_y + spec_h + 8.0f;
    if (has_reverse) {
        const bool norm_act = !course_in_dir_mode_ || !course_dir_reverse_;
        const bool rev_act = course_in_dir_mode_ && course_dir_reverse_;
        course_normal_btn_ = {hx, dir_y, 76.0f, 21.0f};
        course_reverse_btn_ = {hx + 82.0f, dir_y, 76.0f, 21.0f};
        const float dcap = dspec::font_cap(gt3r::FontFace::Title, 12.0f);

        draw_aa_fill(r, course_normal_btn_.x, course_normal_btn_.y, course_normal_btn_.w, course_normal_btn_.h, 4.0f,
                     norm_act ? (course_in_dir_mode_ ? Color{244, 247, 252, 252} : Color{224, 230, 240, 228}) : Color{16, 20, 28, 204});
        if (!norm_act) draw_aa_frame(r, course_normal_btn_.x, course_normal_btn_.y, course_normal_btn_.w, course_normal_btn_.h, 4.0f, false, Color{255, 255, 255, 64});
        dspec::font_center_in(ui, gt3r::FontFace::Title, 12.0f, course_normal_btn_.x, course_normal_btn_.w,
                              dir_y + (course_normal_btn_.h - dcap) * 0.5f, "NORMAL",
                              norm_act ? Color{12, 16, 24, 255} : Color{216, 224, 236, 232});

        draw_aa_fill(r, course_reverse_btn_.x, course_reverse_btn_.y, course_reverse_btn_.w, course_reverse_btn_.h, 4.0f,
                     rev_act ? Color{244, 247, 252, 252} : Color{16, 20, 28, 204});
        if (!rev_act) draw_aa_frame(r, course_reverse_btn_.x, course_reverse_btn_.y, course_reverse_btn_.w, course_reverse_btn_.h, 4.0f, false, Color{255, 255, 255, 64});
        dspec::font_center_in(ui, gt3r::FontFace::Title, 12.0f, course_reverse_btn_.x, course_reverse_btn_.w,
                              dir_y + (course_reverse_btn_.h - dcap) * 0.5f, "REVERSE",
                              rev_act ? Color{12, 16, 24, 255} : Color{216, 224, 236, 232});

        ui.touch_first(course_normal_btn_);
        ui.touch_first(course_reverse_btn_);

        if (course_in_dir_mode_) {
            dspec::font_draw(ui, gt3r::FontFace::Title, 12.0f, hx + 166.0f,
                             dir_y + (course_normal_btn_.h - dcap) * 0.5f,
                             dspec::tr("CHOOSE DIRECTION", "PILIH ARAH"), Color{248, 214, 108, 248}, true);
        }
    } else {
        draw_aa_fill(r, hx, dir_y, 92.0f, 20.0f, 4.0f, Color{16, 20, 28, 196});
        draw_aa_frame(r, hx, dir_y, 92.0f, 20.0f, 4.0f, false, Color{255, 255, 255, 50});
        dspec::font_center_in(ui, gt3r::FontFace::Title, 11.5f, hx, 92.0f,
                              dir_y + (20.0f - dspec::font_cap(gt3r::FontFace::Title, 11.5f)) * 0.5f,
                              dspec::tr("NORMAL LAYOUT", "ARAH NORMAL"), Color{218, 226, 238, 235});
    }

    // 5. Right Floating Real RNW4 S1 / S2 / S3 Sector Map Box
    draw_sector_map(app, ui, cur_label, UiRect{map_x, map_y, map_w, map_h});

    // 6. Bottom 5-Card Horizontal Filmstrip Carousel (100% clear between D-Pad & face buttons via TouchSafeZone)
    const float safe_strip_w = touch ? sz.lower_w() : (S.w - 68.0f);
    const int vis_cards = std::min(5, std::max(1, n));
    const float cgap = 7.5f;
    const float cw = std::min(118.0f, (safe_strip_w - cgap * float(std::max(0, vis_cards - 1))) / float(std::max(1, vis_cards)));
    const float ch = 78.0f;
    const float total_strip_w = float(vis_cards) * cw + float(std::max(0, vis_cards - 1)) * cgap;
    const float cx0 = touch ? (sz.lower_left + (safe_strip_w - total_strip_w) * 0.5f) : ((W - total_strip_w) * 0.5f);
    const float cy0 = H - 18.0f - ch - 12.0f;

    int first_idx = 0;
    if (n > vis_cards) {
        first_idx = std::clamp(sel - vis_cards / 2, 0, n - vis_cards);
    }

    for (int k = 0; k < vis_cards && first_idx + k < n; ++k) {
        const int idx = first_idx + k;
        const bool is_sel = (idx == sel);
        const float cx = cx0 + float(k) * (cw + cgap);
        const float lift = is_sel ? 4.0f : 0.0f;
        const UiRect card{cx, cy0 - lift, cw, ch + lift};
        const std::string& cl = labels[static_cast<std::size_t>(idx)];

        ui.fill(card.x + 1.5f, card.y + 2.5f, card.w, card.h, Color{0, 0, 0, is_sel ? u8(148) : u8(88)});
        bool drew_th = false;
        if (!cl.empty()) drew_th = track_preview_.draw_thumb(app, cl, SDL_FRect{card.x, card.y, card.w, card.h});
        if (!drew_th) draw_aa_fill(r, card.x, card.y, card.w, card.h, 3.0f, Color{22, 26, 34, 235});

        if (!is_sel) ui.fill(card.x, card.y, card.w, card.h, Color{8, 10, 15, 76});
        dspec::draw_grad_v(r, card.x, card.bottom() - 36.0f, card.w, 36.0f, Color{6, 8, 12, 0}, Color{6, 8, 12, 240});

        const std::string sname = dspec::to_upper_utf8(resolve_course_name(app, rt, page, cl, rows[static_cast<std::size_t>(idx)].get()));
        const float clen = resolve_course_length(app, rt, cl);
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.5f, card.x + 6.5f, card.bottom() - 22.5f,
                         dspec::font_clip(gt3r::FontFace::Title, 11.5f, sname, card.w - 13.0f),
                         is_sel ? Color{252, 254, 255, 255} : Color{210, 218, 230, 232});
        dspec::font_draw(ui, gt3r::FontFace::Body, 9.5f, card.x + 6.5f, card.bottom() - 10.5f,
                         format_length_km(clen), Color{176, 184, 200, 218});

        if (is_sel) {
            draw_aa_frame(r, card.x - 1.0f, card.y - 1.0f, card.w + 2.0f, card.h + 2.0f, 3.5f, true, Color{250, 252, 255, 252});
        } else {
            draw_aa_frame(r, card.x, card.y, card.w, card.h, 3.5f, false, Color{255, 255, 255, 48});
        }

        course_hits_.add(card, idx);
        ui.touch_first(card);
    }

    // 7. Bottom Frosted Footer Bar
    constexpr float kFootH = 18.0f;
    ui.fill(0, H - kFootH, W, kFootH, Color{10, 12, 16, 222});
    ui.fill(0, H - kFootH, W, 0.8f, Color{255, 255, 255, 34});
    const std::string foot = course_in_dir_mode_
        ? dspec::tr("{Cross} CONFIRM DIRECTION     {Triangle} CANCEL     {Left/Right} NORMAL / REVERSE",
                    "{Cross} KONFIRMASI ARAH     {Triangle} BATAL     {Left/Right} NORMAL / REVERSE")
        : dspec::tr("{Cross} SELECT CIRCUIT     {Triangle} BACK     {Left/Right} BROWSE",
                    "{Cross} PILIH SIRKUIT     {Triangle} KEMBALI     {Left/Right} GESER");
    const float fy = H - kFootH + (kFootH - dspec::font_cap(gt3r::FontFace::Body, 10.5f)) * 0.5f;
    if (touch) dspec::font_center_in(ui, gt3r::FontFace::Body, 10.5f, 0.0f, W, fy, foot, Color{236, 240, 248, 242});
    else dspec::font_draw(ui, gt3r::FontFace::Body, 10.5f, S.x + 14.0f, fy, foot, Color{236, 240, 248, 242});
}

} // namespace gt4r
