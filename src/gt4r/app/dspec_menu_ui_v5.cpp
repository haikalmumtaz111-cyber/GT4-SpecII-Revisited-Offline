#include "gt4r/app/dspec_menu_ui.h"

#include "gt4r/app/app.h"
#include "gt4r/app/dspec_ui.h"
#include "gt4r/app/menu_cars.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/formats/db/car_parts.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/faces_frame.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/race_natives.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/runtime_internal.h"
#include "gt4r/menu/wide_page.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <sstream>

namespace gt4r {

namespace dspec_art {
extern const unsigned char kTitleBgPng[];
extern const std::size_t kTitleBgPng_size;
extern const unsigned char kArcadeBgPng[];
extern const std::size_t kArcadeBgPng_size;
extern const unsigned char kCardGaragePng[];
extern const std::size_t kCardGaragePng_size;
extern const unsigned char kCardSinglePng[];
extern const std::size_t kCardSinglePng_size;
extern const unsigned char kCard2PPng[];
extern const std::size_t kCard2PPng_size;
extern const unsigned char kWorldMapBgPng[];
extern const std::size_t kWorldMapBgPng_size;
extern const unsigned char kBrandCentralIconsPng[];
extern const std::size_t kBrandCentralIconsPng_size;
extern const unsigned char kPaddockGarageBgPng[];
extern const std::size_t kPaddockGarageBgPng_size;
extern const unsigned char kGt4DspecBadgePng[];
extern const std::size_t kGt4DspecBadgePng_size;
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

std::string to_upper_v5(std::string s) {
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char b = static_cast<unsigned char>(s[i]);
        if (b < 0x80) {
            s[i] = char(std::toupper(b));
        } else if (b == 0xC3 && i + 1 < s.size()) {
            const unsigned char b2 = static_cast<unsigned char>(s[i + 1]);
            if (b2 >= 0xA0 && b2 <= 0xBE && b2 != 0xB7) {
                s[i + 1] = char(b2 - 0x20);
            }
            ++i;
        }
    }
    return s;
}

std::string to_lower_v5(std::string s) {
    for (char& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

std::string trim_v5(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(0, 1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string format_commas_v5(s64 v) {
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

bool scripts_ready_v5(Runtime& rt) {
    const script::Value mask = rt.vm().attribute(rt.context(), "event_mask");
    if (mask.is_number() && mask.as_float() == 0) return false;
    const int phase = menu::transition_phase(rt.vm().attribute(rt.context(), "transition"));
    if (phase == 0 || phase == 1) return false;
    return rt.fade_cover() <= 0.01f;
}

std::string widget_text_v5(Runtime& rt, const LiveWidget* page, const LiveWidget* w) {
    if (!w) return {};
    auto from_face = [&](const LiveWidget& f) -> std::string {
        if (const std::string s = f.data.text("text"); !s.empty()) return s;
        if (const std::string s = f.data.text("value"); !s.empty()) return s;
        if (const std::string key = f.data.text("key"); !key.empty() && page) {
            if (menu::Project* proj = rt.project_of(*page)) {
                const std::string kp = f.data.text("key_page");
                const std::string page_path = kp.empty() ? page->path() : (proj->module_name() + "::" + kp);
                const std::string tr = proj->translate(page_path, key);
                if (!tr.empty() && tr != key) return tr;
            }
        }
        return {};
    };
    if (w->is("TextFace") || w->is("ToolTipFace") || w->is("TextBoxFace")) return from_face(*w);
    for (const char* nm : {"label", "labelf", "Name", "name", "title", "TextFace", "tip", "value"}) {
        if (const auto c = w->child(nm)) {
            if (const std::string s = widget_text_v5(rt, page, c.get()); !s.empty()) return s;
        }
    }
    for (const auto& c : w->children) {
        if (!c || !c->visible()) continue;
        if (c->is("TextFace") || c->is("ToolTipFace")) {
            if (const std::string s = from_face(*c); !s.empty()) return s;
        }
    }
    for (const auto& c : w->children) {
        if (!c || !c->visible()) continue;
        if (const std::string s = widget_text_v5(rt, page, c.get()); !s.empty()) return s;
    }
    return {};
}

std::string tooltip_of(Runtime& rt, const LiveWidget& page) {
    if (const auto tt = page.child("ToolTip")) {
        if (const auto tip = tt->child("tip")) {
            return trim_v5(widget_text_v5(rt, &page, tip.get()));
        }
        return trim_v5(widget_text_v5(rt, &page, tt.get()));
    }
    return {};
}

bool find_image_face(const LiveWidget& w, std::string& out_path, bool& out_disk) {
    if (w.is("ImageFace")) {
        const std::string p = w.data.text("image_path");
        if (!p.empty()) {
            out_path = p;
            out_disk = w.data.number("from_disk") != 0;
            return true;
        }
    }
    for (const char* nm : {"bg", "image", "ImageFace", "icon", "Icon", "thumb", "logo"}) {
        if (const auto c = w.child(nm)) {
            if (c->is("ImageFace")) {
                const std::string p = c->data.text("image_path");
                if (!p.empty()) {
                    out_path = p;
                    out_disk = c->data.number("from_disk") != 0;
                    return true;
                }
            }
        }
    }
    for (const auto& c : w.children) {
        if (c && c->visible() && find_image_face(*c, out_path, out_disk)) return true;
    }
    return false;
}

const LiveWidget* find_first_type(const LiveWidget& w, const char* type_name) {
    if (w.is(type_name)) return &w;
    for (const auto& c : w.children) {
        if (!c) continue;
        if (const LiveWidget* found = find_first_type(*c, type_name)) return found;
    }
    return nullptr;
}

void draw_shadow_big_v5(Ui& ui, float x, float y, const std::string& s, int scale, Color fg) {
    ui.text_big(x + 1.0f, y + 1.2f, s, scale, Color{0, 0, 0, 175});
    ui.text_big(x, y, s, scale, fg);
}

void draw_chevron_r(SDL_Renderer* r, float cx, float cy, float sz, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const float x0 = cx - sz * 0.5f, x1 = cx + sz * 0.45f;
    for (float ox : {0.0f, 0.7f}) {
        SDL_RenderLine(r, x0 + ox, cy - sz, x1 + ox, cy);
        SDL_RenderLine(r, x1 + ox, cy, x0 + ox, cy + sz);
    }
}

void draw_chevron_l(SDL_Renderer* r, float cx, float cy, float sz, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const float x0 = cx + sz * 0.5f, x1 = cx - sz * 0.45f;
    for (float ox : {0.0f, 0.7f}) {
        SDL_RenderLine(r, x0 + ox, cy - sz, x1 + ox, cy);
        SDL_RenderLine(r, x1 + ox, cy, x0 + ox, cy + sz);
    }
}

// Draw a GT4 4-word color chip natively as a clean pill / bar
void draw_chip_words(Ui& ui, const std::array<u32, 4>& word, const UiRect& dst) {
    int n = 0;
    for (const u32 v : word) n += (v >> 24) & 1;
    if (n <= 0) {
        ui.fill(dst.x, dst.y, dst.w, dst.h, Color{140, 148, 162, 255});
        return;
    }
    const bool reversed = ((word[0] >> 27) & 1) != 0;
    static const float ends[4][4] = {{1, 1, 1, 1}, {0.5f, 1, 1, 1}, {0.5f, 0.75f, 1, 1}, {0.5f, 0.75f, 0.875f, 1}};
    float from = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float to = ends[n - 1][i];
        const float y0 = reversed ? 1.0f - to : from;
        const float y1 = reversed ? 1.0f - from : to;
        const u32 v = word[static_cast<std::size_t>(i)];
        const Color col{u8(v & 0xFF), u8((v >> 8) & 0xFF), u8((v >> 16) & 0xFF), 255};
        ui.fill(dst.x, dst.y + dst.h * y0, dst.w, std::max(1.0f, dst.h * (y1 - y0)), col);
        from = to;
    }
    // Subtle top specular sheen
    ui.fill(dst.x, dst.y, dst.w, dst.h * 0.28f, Color{255, 255, 255, 42});
}

void draw_gt_color_chip(Ui& ui, const LiveWidget& chip_widget, const UiRect& dst) {
    draw_chip_words(ui, menu::chip_words(chip_widget.data), dst);
}

struct SpecDbPaint {
    std::string name;
    std::array<u32, 4> chip{};
};

// Reads a car's genuine factory paint swatches & names directly from GT4 SpecDb
// (matching game_natives.cpp + save_editor_cars.cpp getColorNum rules).
std::vector<SpecDbPaint> collect_specdb_paints(db::SpecDb* db, const std::string& car_code) {
    std::vector<SpecDbPaint> out;
    if (!db || car_code.empty()) return out;

    const db::Labels* cars_lbl = db->labels("GENERIC_CAR");
    const std::optional<u32> car_id = cars_lbl ? cars_lbl->id(car_code) : std::nullopt;
    if (!car_id) return out;

    auto rd32 = [](ByteSpan b, size_t o) -> u32 {
        if (o + 4 > b.size()) return 0;
        return u32(b[o]) | (u32(b[o + 1]) << 8) | (u32(b[o + 2]) << 16) | (u32(b[o + 3]) << 24);
    };

    const db::Table* car_paints = nullptr;
    const db::Table* paints = nullptr;
    std::string chosen_lang;
    const std::array<std::string, 4> try_langs = {{db->language(), "american", "british", "japanese"}};
    for (const std::string& lang : try_langs) {
        if (lang.empty()) continue;
        const db::Table* cp = db->table("CAR_VARIATION_" + lang);
        const db::Table* pt = db->table("VARIATION" + lang);
        if (cp && pt) {
            car_paints = cp;
            paints = pt;
            chosen_lang = lang;
            break;
        }
    }
    if (!car_paints || !paints) return out;

    const db::Strings* names_pool = db->strings(db->prologue() ? "UnistrDB" : (chosen_lang + "_StrDB"));
    const ByteSpan crow = car_paints->row(*car_id);
    if (crow.size() < 4) return out;

    size_t first = 0;
    const size_t n = paints->rows(rd32(crow, 0), first);
    if (n == 0) return out;

    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const ByteSpan r = paints->row_at(first + i);
        const u32 at = rd32(r, 0x04);
        SpecDbPaint& dst = out[(at >= 1 && at <= n) ? (at - 1) : i];
        if (names_pool && r.size() >= 0x10) {
            dst.name = trim_v5(names_pool->at(rd32(r, 0x0C)));
        }
        if (r.size() >= 0x34) {
            for (int k = 0; k < 4; ++k) dst.chip[static_cast<std::size_t>(k)] = rd32(r, 0x24 + size_t(k) * 4);
        } else if (r.size() >= 0x27) {
            dst.chip[0] = u32(r[0x24]) | (u32(r[0x25]) << 8) | (u32(r[0x26]) << 16) | 0x1000000u;
        }
        if (!(dst.chip[0] & 0x1000000u) && r.size() >= 0x27) {
            dst.chip[0] = u32(r[0x24]) | (u32(r[0x25]) << 8) | (u32(r[0x26]) << 16) | 0x1000000u;
        }
    }

    // Respect GT4's hidden final paint flag (GENERIC_CAR row[0x12] & 2 -> last paint hidden in showroom)
    if (out.size() > 1) {
        if (const db::Table* gc = db->table("GENERIC_CAR")) {
            const ByteSpan gcr = gc->row(*car_id);
            if (gcr.size() > 0x12 && (gcr[0x12] & 2)) out.pop_back();
        }
    }
    return out;
}

// Real telemetry stats & engine dyno curves pulled from GT4 SpecDB (ENGINE/CHASSIS/DRIVETRAIN/GEAR) + tooltip fallback
struct ParsedCarStats {
    std::string drivetrain = "--";
    std::string power = "--";
    std::string torque = "--";
    std::string weight = "--";
    std::string maker_key;
    float power_num = 0.0f;         // HP / PS
    float torque_num = 0.0f;        // Nm
    float weight_num = 0.0f;        // KG
    int front_weight_pct = 50;      // CHASSIS front weight distribution %
    int gears = 0;                  // GEAR forward gears
    int rev_limit_rpm = 0;          // ENGINE rev limit RPM
    int power_rpm = 0;              // Peak power RPM
    int torque_rpm = 0;             // Peak torque RPM
    int grip_score = 1000;          // Average front/rear tire grip per mille
    int category_id = -1;           // GENERIC_CAR category (0=Production, 1=Race, 2=Tuned, 3=Concept)
    std::array<float, 12> power_bars{};  // Normalized 0..1 power curve equalizer bars
    std::array<float, 14> torque_pts{};  // Normalized 0..1 torque curve points
    bool has_curve = false;
};

ParsedCarStats parse_car_stats(const std::string& tip, db::SpecDb* db, const std::string& car_code) {
    ParsedCarStats s;
    // Default smooth baseline curve if engine points aren't present
    for (int i = 0; i < 12; ++i) {
        const float t = float(i) / 11.0f;
        s.power_bars[static_cast<std::size_t>(i)] = std::clamp(0.18f + 0.82f * std::pow(t, 0.85f) * (1.0f - 0.14f * std::max(0.0f, t - 0.82f) * 5.0f), 0.12f, 1.0f);
    }
    for (int i = 0; i < 14; ++i) {
        const float t = float(i) / 13.0f;
        const float bell = std::exp(-std::pow((t - 0.62f) / 0.38f, 2.0f));
        s.torque_pts[static_cast<std::size_t>(i)] = std::clamp(0.24f + 0.72f * bell, 0.15f, 1.0f);
    }

    auto extract_after = [&](const char* key) -> std::string {
        const std::string low = to_lower_v5(tip);
        const std::string k = to_lower_v5(key);
        const size_t pos = low.find(k);
        if (pos == std::string::npos) return {};
        size_t start = pos + k.size();
        while (start < tip.size() && (tip[start] == ' ' || tip[start] == ':')) ++start;
        size_t end = tip.size();
        for (const char* stop : {"Power:", "Torque:", "Weight:", "Type:", "Drivetrain:", "  "}) {
            if (to_lower_v5(stop) == k) continue;
            const size_t p = low.find(to_lower_v5(stop), start);
            if (p != std::string::npos && p < end) end = p;
        }
        return trim_v5(tip.substr(start, end - start));
    };
    auto first_float = [](const std::string& str) -> float {
        const char* p = str.c_str();
        while (*p && !std::isdigit(static_cast<unsigned char>(*p))) ++p;
        if (!*p) return 0.0f;
        return float(std::atof(p));
    };
    auto short_val = [](const std::string& v) -> std::string {
        const size_t sl = v.find('/');
        if (sl != std::string::npos) return trim_v5(v.substr(0, sl));
        return v;
    };

    if (const std::string dt = extract_after("Type:"); !dt.empty()) s.drivetrain = dt;
    const std::string tip_pw = short_val(extract_after("Power:"));
    const std::string tip_tq = short_val(extract_after("Torque:"));
    const std::string tip_wt = short_val(extract_after("Weight:"));
    if (const float v = first_float(tip_pw); v > 1.0f) s.power_num = v, s.power = tip_pw;
    if (const float v = first_float(tip_tq); v > 1.0f) s.torque_num = v, s.torque = tip_tq;
    if (const float v = first_float(tip_wt); v > 100.0f) s.weight_num = v, s.weight = tip_wt;

    // Authoritative GT4 SpecDB lookup via db::car_parts (fixes missing/blank "----" tooltip stats!)
    if (db && !car_code.empty()) {
        if (const std::optional<db::CarParts> cp = db::car_parts(*db, car_code)) {
            if (cp->car_row.size() > 0x10) {
                const int mid = int(cp->car_row[0x0F]);
                if (const auto it = db->makers().find(mid); it != db->makers().end()) {
                    s.maker_key = it->second;
                }
                s.category_id = int(cp->car_row[0x10]) & 0x03;
            }

            if (const auto eng = db::Engine::read(db::part_row(*db, cp->part(db::PartTable::Engine)))) {
                const db::Engine::Peak pk = eng->peak();
                const float ps = (pk.ps > 1.0f) ? pk.ps : float(eng->catalog_ps);
                const float kgfm = (pk.kgfm > 0.1f) ? pk.kgfm : (float(eng->catalog_torque) * 0.01f);
                const float nm = kgfm * 9.80665f;
                if (ps > 1.0f) {
                    s.power_num = ps;
                    s.power = std::to_string(int(std::lround(ps))) + " HP";
                }
                if (nm > 1.0f) {
                    s.torque_num = nm;
                    s.torque = std::to_string(int(std::lround(nm))) + " Nm";
                }
                s.power_rpm = pk.power_rpm;
                s.torque_rpm = pk.torque_rpm;
                s.rev_limit_rpm = int(eng->rev_limit) * 100;

                // Sample real engine power & torque curve for AC EVO dyno visualizations
                if (eng->points >= 3) {
                    const int n = std::min(eng->points, 24);
                    float max_p = 1.0f, max_t = 1.0f;
                    std::array<float, 24> p_raw{}, t_raw{};
                    for (int i = 0; i < n; ++i) {
                        const float rpm = float(eng->rpm[static_cast<std::size_t>(i)]) * 100.0f;
                        const float tq = float(eng->torque[static_cast<std::size_t>(i)]) * 0.01f;
                        const float pw = tq * rpm / 716.2f;
                        t_raw[static_cast<std::size_t>(i)] = tq;
                        p_raw[static_cast<std::size_t>(i)] = pw;
                        max_t = std::max(max_t, tq);
                        max_p = std::max(max_p, pw);
                    }
                    auto sample_arr = [&](const std::array<float, 24>& arr, float norm, float u) -> float {
                        const float f = std::clamp(u, 0.0f, 1.0f) * float(n - 1);
                        const int i0 = std::clamp(int(f), 0, n - 1);
                        const int i1 = std::min(n - 1, i0 + 1);
                        const float a = f - float(i0);
                        return std::clamp((arr[static_cast<std::size_t>(i0)] * (1.0f - a) + arr[static_cast<std::size_t>(i1)] * a) / norm, 0.08f, 1.0f);
                    };
                    for (int i = 0; i < 12; ++i) {
                        s.power_bars[static_cast<std::size_t>(i)] = sample_arr(p_raw, max_p, float(i) / 11.0f);
                    }
                    for (int i = 0; i < 14; ++i) {
                        s.torque_pts[static_cast<std::size_t>(i)] = sample_arr(t_raw, max_t, float(i) / 13.0f);
                    }
                    s.has_curve = true;
                }
            }

            if (const auto ch = db::Chassis::read(db::part_row(*db, cp->part(db::PartTable::Chassis)))) {
                if (ch->weight_kg >= 200 && ch->weight_kg <= 5000) {
                    s.weight_num = float(ch->weight_kg);
                    s.weight = std::to_string(ch->weight_kg) + " KG";
                }
                if (ch->front_weight_pct >= 20 && ch->front_weight_pct <= 80) {
                    s.front_weight_pct = int(ch->front_weight_pct);
                }
                if (ch->grip_front > 0 || ch->grip_rear > 0) {
                    s.grip_score = int(ch->grip_front + ch->grip_rear) / 2;
                }
            }

            if (const auto dt = db::Drivetrain::read(db::part_row(*db, cp->part(db::PartTable::Drivetrain)))) {
                if (const char* lay = dt->layout(); lay && lay[0] != '\0') {
                    s.drivetrain = lay;
                }
            }

            if (const auto gr = db::Gear::read(db::part_row(*db, cp->part(db::PartTable::Gear)))) {
                s.gears = gr->gears;
            }
        }
    }
    return s;
}

// ============================================================================
// MakerRoot data collection & Brand Central helpers (GT7 Brand Central — Opsi 1)
// ============================================================================
struct MakerItem {
    std::shared_ptr<LiveWidget> widget;
    std::string key;
    std::string image_path;
    bool from_disk = false;
    float orig_x = 0.0f;
    float orig_y = 0.0f;
    int country_idx = 0;
    int car_count = -1;
};

struct MakerCountry {
    std::string code;
    std::string flag_path;
    bool flag_disk = false;
    float orig_y = 0.0f;
};

struct MakerPageData {
    std::vector<std::shared_ptr<LiveWidget>> tabs;
    std::vector<MakerCountry> countries;
    std::vector<MakerItem> makers;
};

std::string normalize_country_code(const std::string& raw) {
    const std::string low = to_lower_v5(raw);
    if (low == "all" || low.empty()) return {};
    if (low == "us" || low == "usa" || low.find("america") != std::string::npos || low.find("usa") != std::string::npos) return "USA";
    if (low == "jp" || low == "jpn" || low.find("japan") != std::string::npos) return "JPN";
    if (low == "it" || low == "ita" || low.find("italy") != std::string::npos) return "ITA";
    if (low == "de" || low == "ger" || low.find("germany") != std::string::npos || low.find("ger") != std::string::npos) return "GER";
    if (low == "gb" || low == "uk" || low == "gbr" || low.find("britain") != std::string::npos || low.find("england") != std::string::npos) return "GBR";
    if (low == "fr" || low == "fra" || low.find("france") != std::string::npos) return "FRA";
    if (low == "au" || low == "aus" || low.find("australia") != std::string::npos) return "AUS";
    if (low == "kr" || low == "kor" || low.find("korea") != std::string::npos) return "KOR";
    if (low == "se" || low == "swe" || low.find("sweden") != std::string::npos) return "SWE";
    if (low == "es" || low == "esp" || low.find("spain") != std::string::npos) return "ESP";
    if (low == "nl" || low == "ned" || low.find("hol") != std::string::npos || low.find("nether") != std::string::npos) return "NED";
    if (low == "be" || low == "bel" || low.find("belg") != std::string::npos) return "BEL";
    if (low == "ch" || low == "che" || low.find("switz") != std::string::npos) return "CHE";
    if (low == "at" || low == "aut" || low.find("austria") != std::string::npos) return "AUT";
    if (low == "ca" || low == "can" || low.find("canada") != std::string::npos) return "CAN";
    return {};
}

std::string country_code_from_flag(const std::string& path, int fallback_idx) {
    if (const std::string c = normalize_country_code(path); !c.empty()) return c;
    static const char* kFallback[8] = {"USA", "JPN", "ITA", "GER", "GBR", "FRA", "AUS", "KOR"};
    return kFallback[fallback_idx % 8];
}

// Known GT4 / Spec II manufacturer -> country fallback when MakerData or flag widgets are unavailable
std::string known_country_for_maker(const std::string& key) {
    const std::string k = to_lower_v5(key);
    static const std::pair<const char*, const char*> kMap[] = {
        // USA
        {"ford", "USA"}, {"chevrolet", "USA"}, {"dodge", "USA"}, {"chrysler", "USA"},
        {"pontiac", "USA"}, {"buick", "USA"}, {"cadillac", "USA"}, {"shelby", "USA"},
        {"plymouth", "USA"}, {"saleen", "USA"}, {"panoz", "USA"}, {"callaway", "USA"},
        {"chaparral", "USA"}, {"dmc", "USA"}, {"eagle", "USA"}, {"mercury", "USA"},
        {"acura", "USA"}, {"infiniti", "USA"}, {"lexus", "USA"}, {"scion", "USA"},
        {"jay_leno", "USA"}, {"nike", "USA"}, {"tesla", "USA"}, {"hennessey", "USA"},
        {"delorean", "USA"}, {"oldsmobile", "USA"}, {"saturn", "USA"}, {"gmc", "USA"},
        // Japan
        {"toyota", "JPN"}, {"honda", "JPN"}, {"nissan", "JPN"}, {"mazda", "JPN"},
        {"subaru", "JPN"}, {"mitsubishi", "JPN"}, {"suzuki", "JPN"}, {"daihatsu", "JPN"},
        {"isuzu", "JPN"}, {"mugen", "JPN"}, {"nismo", "JPN"}, {"spoon", "JPN"},
        {"mines", "JPN"}, {"mine", "JPN"}, {"tommykaira", "JPN"}, {"amuse", "JPN"},
        {"opera", "JPN"}, {"blitz", "JPN"}, {"trial", "JPN"}, {"dome", "JPN"},
        {"asl", "JPN"}, {"autobacs", "JPN"}, {"hks", "JPN"}, {"re_amemiya", "JPN"},
        {"trd", "JPN"}, {"toms", "JPN"}, {"mazdaspeed", "JPN"}, {"polyphony", "JPN"},
        {"gt", "JPN"}, {"mitsuoka", "JPN"},
        // Italy
        {"ferrari", "ITA"}, {"lamborghini", "ITA"}, {"alfa_romeo", "ITA"}, {"alfaromeo", "ITA"},
        {"fiat", "ITA"}, {"lancia", "ITA"}, {"pagani", "ITA"}, {"autobianchi", "ITA"},
        {"cizeta", "ITA"}, {"maserati", "ITA"}, {"abarth", "ITA"}, {"dallara", "ITA"},
        // Germany
        {"bmw", "GER"}, {"mercedes", "GER"}, {"mercedes_benz", "GER"}, {"audi", "GER"},
        {"volkswagen", "GER"}, {"vw", "GER"}, {"porsche", "GER"}, {"ruf", "GER"},
        {"opel", "GER"}, {"amg", "GER"}, {"auto_union", "GER"}, {"daimler", "GER"},
        {"benz", "GER"}, {"gumpert", "GER"},
        // UK
        {"aston_martin", "GBR"}, {"astonmartin", "GBR"}, {"jaguar", "GBR"}, {"lotus", "GBR"},
        {"tvr", "GBR"}, {"mg", "GBR"}, {"mini", "GBR"}, {"triumph", "GBR"},
        {"vauxhall", "GBR"}, {"bentley", "GBR"}, {"jensen", "GBR"}, {"land_rover", "GBR"},
        {"landrover", "GBR"}, {"lister", "GBR"}, {"marcos", "GBR"}, {"ginetta", "GBR"},
        {"ac", "GBR"}, {"caterham", "GBR"}, {"mclaren", "GBR"}, {"ariel", "GBR"},
        {"noble", "GBR"}, {"morgan", "GBR"}, {"rolls_royce", "GBR"},
        // France
        {"peugeot", "FRA"}, {"renault", "FRA"}, {"citroen", "FRA"}, {"alpine", "FRA"},
        {"bugatti", "FRA"}, {"hommell", "FRA"}, {"pescarolo", "FRA"}, {"venturi", "FRA"},
        {"matra", "FRA"},
        // Australia / Korea / Sweden / Spain / Netherlands / Belgium / Canada
        {"holden", "AUS"}, {"fpv", "AUS"}, {"ford_au", "AUS"}, {"ford_australia", "AUS"},
        {"hyundai", "KOR"}, {"proto", "KOR"}, {"proto_motors", "KOR"}, {"kia", "KOR"}, {"oulim", "KOR"},
        {"volvo", "SWE"}, {"koenigsegg", "SWE"}, {"saab", "SWE"},
        {"seat", "ESP"}, {"spania", "ESP"},
        {"spyker", "NED"}, {"donkervoort", "NED"},
        {"gillet", "BEL"},
        {"hpa", "CAN"}, {"hpa_motorsports", "CAN"},
    };
    for (const auto& [mk, cc] : kMap) {
        if (k == mk) return cc;
    }
    if (k.find("ford_au") != std::string::npos) return "AUS";
    if (k.find("mercedes") != std::string::npos) return "GER";
    if (k.find("alfa") != std::string::npos) return "ITA";
    if (k.find("aston") != std::string::npos) return "GBR";
    if (k.find("land_rover") != std::string::npos) return "GBR";
    if (k.find("toyota") != std::string::npos || k.find("nissan") != std::string::npos || k.find("honda") != std::string::npos) return "JPN";
    return {};
}

int brand_flag_col(const std::string& code) {
    static const char* kFlags[16] = {
        "ALL", "USA", "JPN", "ITA", "GER", "GBR", "FRA", "AUS",
        "KOR", "SWE", "ESP", "NED", "BEL", "CHE", "AUT", "CAN",
    };
    for (int i = 0; i < 16; ++i) {
        if (code == kFlags[i]) return i;
    }
    return 0; // ALL globe fallback
}

int country_sort_rank(const std::string& code) {
    static const char* kOrder[16] = {
        "USA", "JPN", "ITA", "GER", "GBR", "FRA", "AUS", "KOR",
        "SWE", "ESP", "NED", "BEL", "CHE", "AUT", "CAN", "ALL",
    };
    for (int i = 0; i < 16; ++i) {
        if (code == kOrder[i]) return i;
    }
    return 99;
}

std::string country_full_name(const std::string& code) {
    if (code == "USA") return dspec::tr("USA", "AMERIKA");
    if (code == "JPN") return dspec::tr("JAPAN", "JEPANG");
    if (code == "ITA") return dspec::tr("ITALY", "ITALIA");
    if (code == "GER") return dspec::tr("GERMANY", "JERMAN");
    if (code == "GBR") return dspec::tr("UK", "INGGRIS");
    if (code == "FRA") return dspec::tr("FRANCE", "PRANCIS");
    if (code == "AUS") return dspec::tr("AUSTRALIA", "AUSTRALIA");
    if (code == "KOR") return dspec::tr("KOREA", "KOREA");
    if (code == "SWE") return dspec::tr("SWEDEN", "SWEDIA");
    if (code == "ESP") return dspec::tr("SPAIN", "SPANYOL");
    if (code == "NED") return dspec::tr("NETHERLANDS", "BELANDA");
    if (code == "BEL") return dspec::tr("BELGIUM", "BELGIA");
    if (code == "CHE") return dspec::tr("SWITZERLAND", "SWISS");
    if (code == "AUT") return dspec::tr("AUSTRIA", "AUSTRIA");
    if (code == "CAN") return dspec::tr("CANADA", "KANADA");
    return code;
}

// Clean Title Case brand label for Brand Central cards (matching GT7 preview: "Ford", "Toyota", "Mercedes-Benz", "BMW")
std::string maker_brand_title(const std::string& key) {
    const std::string k = to_lower_v5(key);
    static const std::pair<const char*, const char*> kExact[] = {
        {"bmw", "BMW"},
        {"dmc", "DMC"},
        {"tvr", "TVR"},
        {"ruf", "RUF"},
        {"mg", "MG"},
        {"ac", "AC"},
        {"asl", "ASL"},
        {"hpa", "HPA"},
        {"hpa_motorsports", "HPA Motorsports"},
        {"hks", "HKS"},
        {"fpv", "FPV"},
        {"trd", "TRD"},
        {"amg", "AMG"},
        {"vw", "Volkswagen"},
        {"seat", "SEAT"},
        {"mercedes", "Mercedes-Benz"},
        {"mercedes_benz", "Mercedes-Benz"},
        {"alfa_romeo", "Alfa Romeo"},
        {"alfaromeo", "Alfa Romeo"},
        {"aston_martin", "Aston Martin"},
        {"astonmartin", "Aston Martin"},
        {"land_rover", "Land Rover"},
        {"landrover", "Land Rover"},
        {"re_amemiya", "RE Amemiya"},
        {"proto_motors", "Proto Motors"},
        {"ford_au", "Ford Australia"},
        {"ford_australia", "Ford Australia"},
        {"ford_usa", "Ford"},
        {"jay_leno", "Jay Leno"},
        {"auto_union", "Auto Union"},
        {"mines", "Mine's"},
        {"mine", "Mine's"},
        {"toms", "TOM'S"},
        {"tommykaira", "Tommykaira"},
        {"opera", "Opera Performance"},
        {"polyphony", "Polyphony Digital"},
        {"mclaren", "McLaren"},
        {"rolls_royce", "Rolls-Royce"},
        {"citroen", "Citroen"},
    };
    for (const auto& [mk, pretty] : kExact) {
        if (k == mk) return pretty;
    }
    std::string out = k;
    bool cap = true;
    for (char& ch : out) {
        if (ch == '_' || ch == '-') {
            ch = ' ';
            cap = true;
        } else if (cap) {
            ch = char(std::toupper(static_cast<unsigned char>(ch)));
            cap = false;
        }
    }
    return out;
}

void draw_brand_icon(SDL_Renderer* r, SDL_Texture* atlas, int col, int row, const SDL_FRect& dst, uint8_t alpha = 255) {
    if (!r || !atlas || dst.w <= 0.5f || dst.h <= 0.5f) return;
    SDL_SetTextureColorMod(atlas, 255, 255, 255);
    SDL_SetTextureAlphaMod(atlas, alpha);
    const SDL_FRect src{float(col * 64), float(row * 64), 64.0f, 64.0f};
    SDL_RenderTexture(r, atlas, &src, &dst);
}

void draw_brand_icon_tinted(SDL_Renderer* r, SDL_Texture* atlas, int col, int row, const SDL_FRect& dst, Color tint) {
    if (!r || !atlas || dst.w <= 0.5f || dst.h <= 0.5f) return;
    SDL_SetTextureColorMod(atlas, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(atlas, tint.a);
    const SDL_FRect src{float(col * 64), float(row * 64), 64.0f, 64.0f};
    SDL_RenderTexture(r, atlas, &src, &dst);
    SDL_SetTextureColorMod(atlas, 255, 255, 255);
}

void draw_corner_brackets(SDL_Renderer* r, const UiRect& box, float offset, float arm, float thick, Color c) {
    if (!r) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const float x0 = box.x - offset;
    const float y0 = box.y - offset;
    const float x1 = box.right() + offset;
    const float y1 = box.bottom() + offset;
    auto rect = [&](float x, float y, float w, float h) {
        const SDL_FRect fr{x, y, w, h};
        SDL_RenderFillRect(r, &fr);
    };
    // Top-left
    rect(x0, y0, arm, thick);
    rect(x0, y0, thick, arm);
    // Top-right
    rect(x1 - arm, y0, arm, thick);
    rect(x1 - thick, y0, thick, arm);
    // Bottom-left
    rect(x0, y1 - thick, arm, thick);
    rect(x0, y1 - arm, thick, arm);
    // Bottom-right
    rect(x1 - arm, y1 - thick, arm, thick);
    rect(x1 - thick, y1 - arm, thick, arm);
}

int lookup_maker_car_count(Runtime& rt, const std::string& key) {
    if (key.empty()) return -1;
    const auto car_data = rt.vm().lookup("ArcadeProject::CarData").as<script::Module>();
    if (!car_data) return -1;
    if (const auto v = car_data->find(key + "_carnum"); v && v->value.is_number()) {
        return int(std::lround(v->value.as_float()));
    }
    if (const auto v = car_data->find(key + "_carlist"); v && v->value.items()) {
        return int(v->value.items()->size());
    }
    return -1;
}

MakerPageData collect_maker_data(Runtime& rt, LiveWidget& page) {
    MakerPageData out;
    const auto scroll = page.child("ScrollWindow");
    const auto clip = scroll ? scroll->child("clip") : nullptr;
    const auto space = clip ? clip->child("space") : nullptr;

    // 1. Collect top tabs (focusable widgets outside ScrollWindow, e.g. By Make / By Era / Favorites)
    const auto cands = menu::focus_candidates(page, false);
    for (const auto& c : cands) {
        if (!c.widget || !c.widget->visible()) continue;
        bool in_scroll = false;
        for (const LiveWidget* up = c.widget.get(); up; up = up->parent_widget()) {
            if (up == scroll.get() || up == space.get()) {
                in_scroll = true;
                break;
            }
        }
        if (!in_scroll) {
            out.tabs.push_back(c.widget);
        }
    }

    // 2. Build authoritative maker_key -> country code map from ArcadeProject::MakerData (<nation>_makers)
    std::map<std::string, std::string> vm_maker_country;
    if (const auto md = rt.vm().lookup("ArcadeProject::MakerData").as<script::Module>()) {
        for (const auto& [mname, var] : md->members) {
            if (!var || !var->value.items()) continue;
            if (mname.size() <= 7 || mname.compare(mname.size() - 7, 7, "_makers") != 0) continue;
            const std::string nation = mname.substr(0, mname.size() - 7);
            const std::string cc = normalize_country_code(nation);
            if (cc.empty()) continue;
            for (const script::Value& elem : *var->value.items()) {
                const std::string mk = to_lower_v5(elem.to_string());
                if (!mk.empty()) vm_maker_country[mk] = cc;
            }
        }
    }

    // 3. Collect makers & optional flag widgets from ScrollWindow::clip::space
    std::vector<MakerCountry> row_flags;
    if (space) {
        for (const auto& w : space->children) {
            if (!w || !w->visible()) continue;
            const auto g = w->data.rect("geometry");
            const float gx = g ? g->x : 0.0f;
            const float gy = g ? g->y : 0.0f;
            std::string img_p;
            bool img_d = false;
            find_image_face(*w, img_p, img_d);
            if (w->can_focus()) {
                MakerItem mi;
                mi.widget = w;
                mi.key = w->name;
                mi.image_path = img_p;
                mi.from_disk = img_d;
                mi.orig_x = gx;
                mi.orig_y = gy;
                mi.car_count = lookup_maker_car_count(rt, w->name);
                out.makers.push_back(std::move(mi));
            } else if (!img_p.empty() && gx < 140.0f) {
                MakerCountry mc;
                mc.flag_path = img_p;
                mc.flag_disk = img_d;
                mc.orig_y = gy;
                mc.code = country_code_from_flag(img_p, int(row_flags.size()));
                row_flags.push_back(std::move(mc));
            }
        }
    }

    // 4. Resolve each maker's exact country code (VM MakerData -> known GT4 table -> row flag -> fallback)
    std::vector<std::string> maker_codes(out.makers.size());
    std::map<std::string, MakerCountry> country_map;
    for (size_t i = 0; i < out.makers.size(); ++i) {
        const auto& mi = out.makers[i];
        std::string cc;
        if (const auto it = vm_maker_country.find(to_lower_v5(mi.key)); it != vm_maker_country.end()) {
            cc = it->second;
        }
        if (cc.empty()) cc = known_country_for_maker(mi.key);
        if (cc.empty() && !row_flags.empty()) {
            float best_d = 1e9f;
            for (const auto& rf : row_flags) {
                const float d = std::fabs(mi.orig_y - rf.orig_y);
                if (d < best_d) best_d = d, cc = rf.code;
            }
        }
        if (cc.empty()) cc = "USA";
        maker_codes[i] = cc;
        if (country_map.find(cc) == country_map.end()) {
            MakerCountry mc;
            mc.code = cc;
            mc.orig_y = mi.orig_y;
            country_map.emplace(cc, std::move(mc));
        }
    }

    // 5. Build canonical Brand Central ordered country rail list (USA, JPN, ITA, GER, GBR, FRA, ...)
    for (auto& [code, mc] : country_map) {
        out.countries.push_back(std::move(mc));
    }
    std::sort(out.countries.begin(), out.countries.end(), [](const MakerCountry& a, const MakerCountry& b) {
        const int ra = country_sort_rank(a.code);
        const int rb = country_sort_rank(b.code);
        if (ra != rb) return ra < rb;
        return a.code < b.code;
    });

    std::map<std::string, int> code_to_idx;
    for (size_t i = 0; i < out.countries.size(); ++i) {
        code_to_idx[out.countries[i].code] = int(i);
    }
    for (size_t i = 0; i < out.makers.size(); ++i) {
        const auto it = code_to_idx.find(maker_codes[i]);
        out.makers[i].country_idx = (it != code_to_idx.end()) ? it->second : 0;
    }

    // Keep makers neatly ordered by original GT4 page layout (row then column)
    std::sort(out.makers.begin(), out.makers.end(), [](const MakerItem& a, const MakerItem& b) {
        if (std::fabs(a.orig_y - b.orig_y) > 12.0f) return a.orig_y < b.orig_y;
        return a.orig_x < b.orig_x;
    });

    return out;
}

std::string maker_display_name(std::string s) {
    for (char& ch : s) {
        if (ch == '_') ch = ' ';
    }
    return to_upper_v5(s);
}

// ============================================================================
// CarRoot data collection & AC EVO Telemetry helpers (Opsi 3)
// ============================================================================
struct CarThumbItem {
    std::shared_ptr<LiveWidget> widget;
    std::string car_code;
    std::string image_path;
    bool from_disk = false;
    std::string name;
};

struct CarPageData {
    std::shared_ptr<LiveWidget> car_face;
    std::shared_ptr<LiveWidget> car_box;   // SelectBox or ListBox
    std::shared_ptr<LiveWidget> col_box;   // ColScroll::SelectBox
    std::vector<CarThumbItem> cars;
    std::vector<std::shared_ptr<LiveWidget>> colors;
    std::vector<SpecDbPaint> spec_paints;
    int car_sel = 0;
    int col_sel = 0;
    int active_car_color = 0;
    bool in_color_mode = false;
    std::string current_car_code;
    std::string current_car_name;
    std::string current_col_name;
    std::string category_label; // RACING // LMP, RACING // GT, PRODUCTION, etc.
    std::string maker_key;
    std::string maker_logo_path;
    bool maker_logo_disk = false;
    std::string car_logo_path;
    bool car_logo_disk = false;
};

void draw_power_bars_ac(SDL_Renderer* r, const UiRect& box, const std::array<float, 12>& bars) {
    if (!r || box.w <= 4.0f || box.h <= 4.0f) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    constexpr int N = 12;
    const float gap = 1.6f;
    const float bw = std::max(1.5f, (box.w - gap * float(N - 1)) / float(N));
    int peak_idx = 0;
    float peak_val = -1.0f;
    for (int i = 0; i < N; ++i) {
        if (bars[static_cast<std::size_t>(i)] > peak_val) {
            peak_val = bars[static_cast<std::size_t>(i)];
            peak_idx = i;
        }
    }
    // Subtle baseline
    SDL_SetRenderDrawColor(r, 255, 255, 255, 42);
    const SDL_FRect base{box.x, box.bottom() - 0.8f, box.w, 0.8f};
    SDL_RenderFillRect(r, &base);

    for (int i = 0; i < N; ++i) {
        const float v = std::clamp(bars[static_cast<std::size_t>(i)], 0.10f, 1.0f);
        const float bh = std::max(2.0f, (box.h - 2.0f) * v);
        const float bx = box.x + float(i) * (bw + gap);
        const float by = box.bottom() - 1.5f - bh;
        if (i == peak_idx) {
            SDL_SetRenderDrawColor(r, 234, 62, 70, 240);
        } else {
            const uint8_t a = uint8_t(120 + int(115.0f * v));
            SDL_SetRenderDrawColor(r, 210, 220, 236, a);
        }
        const SDL_FRect fr{bx, by, bw, bh};
        SDL_RenderFillRect(r, &fr);
    }
}

void draw_torque_curve_ac(SDL_Renderer* r, const UiRect& box, const std::array<float, 14>& pts) {
    if (!r || box.w <= 4.0f || box.h <= 4.0f) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    // Subtle horizontal guide lines
    SDL_SetRenderDrawColor(r, 255, 255, 255, 26);
    SDL_RenderLine(r, box.x, box.bottom() - 0.5f, box.right(), box.bottom() - 0.5f);
    SDL_RenderLine(r, box.x, box.y + box.h * 0.5f, box.right(), box.y + box.h * 0.5f);

    // Subtle shaded area under curve
    constexpr int N = 14;
    std::array<SDL_FPoint, N> p{};
    for (int i = 0; i < N; ++i) {
        const float t = float(i) / float(N - 1);
        const float v = std::clamp(pts[static_cast<std::size_t>(i)], 0.08f, 1.0f);
        p[static_cast<std::size_t>(i)] = {box.x + t * box.w, box.bottom() - 1.5f - v * (box.h - 3.0f)};
    }
    for (int i = 0; i < N - 1; ++i) {
        const auto& a = p[static_cast<std::size_t>(i)];
        const auto& b = p[static_cast<std::size_t>(i + 1)];
        SDL_Vertex verts[4]{};
        const SDL_FColor top_c{0.82f, 0.87f, 0.96f, 0.16f};
        const SDL_FColor bot_c{0.82f, 0.87f, 0.96f, 0.02f};
        verts[0].position = {a.x, a.y}, verts[0].color = top_c;
        verts[1].position = {b.x, b.y}, verts[1].color = top_c;
        verts[2].position = {b.x, box.bottom() - 1.0f}, verts[2].color = bot_c;
        verts[3].position = {a.x, box.bottom() - 1.0f}, verts[3].color = bot_c;
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r, nullptr, verts, 4, idx, 6);
    }
    // Crisp bright curve polyline (double-stroked for visibility)
    SDL_SetRenderDrawColor(r, 236, 242, 252, 238);
    for (int i = 0; i < N - 1; ++i) {
        const auto& a = p[static_cast<std::size_t>(i)];
        const auto& b = p[static_cast<std::size_t>(i + 1)];
        SDL_RenderLine(r, a.x, a.y, b.x, b.y);
        SDL_RenderLine(r, a.x, a.y + 0.7f, b.x, b.y + 0.7f);
    }
}

void draw_weight_schematic_ac(Ui& ui, const UiRect& box, int front_pct) {
    SDL_Renderer* r = ui.renderer();
    if (!r || box.w <= 8.0f || box.h <= 8.0f) return;
    const float cy = box.bottom() - 3.5f;
    // Horizontal axle balance bar
    ui.fill(box.x + 2.0f, cy, box.w - 4.0f, 1.4f, Color{255, 255, 255, 76});
    // Left & right wheel balance pips
    ui.fill_circle(box.x + 4.0f, cy + 0.7f, 2.2f, Color{186, 198, 218, 210});
    ui.fill_circle(box.right() - 4.0f, cy + 0.7f, 2.2f, Color{186, 198, 218, 210});

    // Kettlebell / KG weight icon positioned along front/rear weight distribution
    const float u = std::clamp(float(front_pct) / 100.0f, 0.30f, 0.70f);
    const float wx = box.x + 6.0f + (box.w - 12.0f) * u;
    const float kw = 14.0f, kh = 10.5f;
    const float kx = wx - kw * 0.5f;
    const float ky = cy - kh - 2.0f;
    // Handle ring
    ui.frame(wx - 3.0f, ky - 2.6f, 6.0f, 3.2f, Color{216, 224, 238, 220});
    // Trapezoid / rounded weight body
    ui.fill(kx, ky, kw, kh, Color{216, 224, 238, 228});
    dspec::font_center_in(ui, gt3r::FontFace::Title, 6.4f, kx, kw, ky + (kh - dspec::font_cap(gt3r::FontFace::Title, 6.4f)) * 0.5f,
                          "KG", Color{14, 18, 26, 255});
}

void draw_drivetrain_diagram_ac(Ui& ui, const UiRect& box, const std::string& layout) {
    SDL_Renderer* r = ui.renderer();
    if (!r || box.w <= 10.0f || box.h <= 10.0f) return;
    const std::string dt = to_upper_v5(layout);
    const bool front_driven = (dt == "FF" || dt == "4WD" || dt == "AWD");
    const bool rear_driven = (dt != "FF"); // FR, MR, RR, 4WD, AWD
    const bool mid_eng = (dt == "MR");
    const bool rear_eng = (dt == "RR");

    const float cx = box.x + box.w * 0.5f;
    const float cy = box.y + box.h * 0.5f;
    const float ax_half_w = std::min(12.5f, box.w * 0.34f);
    const float ax_half_h = std::min(6.5f, box.h * 0.34f);
    const float lx = cx - ax_half_w;
    const float rx = cx + ax_half_w;
    const float ty = cy - ax_half_h;
    const float by = cy + ax_half_h;

    const Color axle_dim{136, 148, 168, 165};
    const Color axle_hi{244, 248, 255, 245};
    const Color eng_col{230, 52, 62, 240};

    // Longitudinal driveshaft / chassis spine
    ui.fill(lx, cy - 1.0f, rx - lx, 2.0f, (front_driven && rear_driven) ? axle_hi : axle_dim);
    // Front axle (left side) & Rear axle (right side)
    ui.fill(lx - 1.0f, ty, 2.0f, by - ty, front_driven ? axle_hi : axle_dim);
    ui.fill(rx - 1.0f, ty, 2.0f, by - ty, rear_driven ? axle_hi : axle_dim);

    // 4 wheels (horizontal tire capsules)
    const float ww = 6.5f, wh = 3.2f;
    const Color fw_col = front_driven ? axle_hi : Color{112, 124, 144, 185};
    const Color rw_col = rear_driven ? axle_hi : Color{112, 124, 144, 185};
    ui.fill(lx - ww * 0.5f, ty - wh * 0.5f, ww, wh, fw_col);
    ui.fill(lx - ww * 0.5f, by - wh * 0.5f, ww, wh, fw_col);
    ui.fill(rx - ww * 0.5f, ty - wh * 0.5f, ww, wh, rw_col);
    ui.fill(rx - ww * 0.5f, by - wh * 0.5f, ww, wh, rw_col);

    // Engine block indicator (left = front engine, center-right = mid engine, right = rear engine)
    const float ex = rear_eng ? (rx - 2.0f) : (mid_eng ? (cx + 2.5f) : (lx + 3.5f));
    ui.fill(ex - 2.5f, cy - 2.5f, 5.0f, 5.0f, eng_col);
}

void draw_perf_radar_and_sliders(SDL_Renderer* r, Ui& ui, const UiRect& box, const ParsedCarStats& st, bool is_racing) {
    if (!r || box.w <= 20.0f || box.h <= 18.0f) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    // Left: 6-axis Hexagon Radar Chart
    const float rad = std::min(13.5f, box.h * 0.44f);
    const float cx = box.x + rad + 2.0f;
    const float cy = box.y + box.h * 0.5f;

    const float p_norm = std::clamp(st.power_num / 900.0f, 0.18f, 1.0f);
    const float t_norm = std::clamp(st.torque_num / 820.0f, 0.18f, 1.0f);
    const float w_norm = st.weight_num > 100.0f ? std::clamp(1.0f - (st.weight_num - 650.0f) / 1450.0f, 0.18f, 1.0f) : 0.52f;
    const float pwr_norm = (st.power_num > 1.0f && st.weight_num > 100.0f) ? std::clamp((st.power_num / st.weight_num) / 0.90f, 0.18f, 1.0f) : p_norm;
    const float grip_norm = std::clamp((float(st.grip_score) - 850.0f) / 450.0f + (is_racing ? 0.25f : 0.0f), 0.25f, 1.0f);
    const float trac_norm = (st.drivetrain == "4WD" || st.drivetrain == "MR") ? 0.86f : (st.drivetrain == "FR" ? 0.72f : 0.62f);
    const std::array<float, 6> vals = {p_norm, pwr_norm, grip_norm, w_norm, trac_norm, t_norm};

    auto hex_pt = [&](int k, float rr) -> SDL_FPoint {
        const float a = -1.5707963f + float(k) * 1.0471976f;
        return {cx + std::cos(a) * rr, cy + std::sin(a) * rr};
    };

    // Outer & inner wireframe hexagons + spokes
    SDL_SetRenderDrawColor(r, 255, 255, 255, 42);
    for (float ring : {1.0f, 0.55f}) {
        for (int k = 0; k < 6; ++k) {
            const auto a = hex_pt(k, rad * ring);
            const auto b = hex_pt((k + 1) % 6, rad * ring);
            SDL_RenderLine(r, a.x, a.y, b.x, b.y);
        }
    }
    SDL_SetRenderDrawColor(r, 255, 255, 255, 24);
    for (int k = 0; k < 6; ++k) {
        const auto p = hex_pt(k, rad);
        SDL_RenderLine(r, cx, cy, p.x, p.y);
    }

    // Filled radar polygon
    SDL_Vertex rv[7]{};
    const SDL_FColor fc{0.78f, 0.84f, 0.94f, 0.36f};
    rv[0].position = {cx, cy}, rv[0].color = {0.90f, 0.94f, 1.0f, 0.20f};
    for (int k = 0; k < 6; ++k) {
        const auto p = hex_pt(k, rad * vals[static_cast<std::size_t>(k)]);
        rv[k + 1].position = p;
        rv[k + 1].color = fc;
    }
    const int ridx[18] = {0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5, 0, 5, 6, 0, 6, 1};
    SDL_RenderGeometry(r, nullptr, rv, 7, ridx, 18);
    SDL_SetRenderDrawColor(r, 232, 240, 252, 210);
    for (int k = 0; k < 6; ++k) {
        const auto& a = rv[k + 1].position;
        const auto& b = rv[((k + 1) % 6) + 1].position;
        SDL_RenderLine(r, a.x, a.y, b.x, b.y);
    }

    // Right: 3 horizontal telemetry slider bars with crisp tick knobs
    const float sx = cx + rad + 10.0f;
    const float sw = std::max(24.0f, box.right() - sx);
    const std::array<float, 3> svals = {pwr_norm, grip_norm, std::clamp((p_norm + t_norm) * 0.5f, 0.18f, 1.0f)};
    const float step_y = box.h / 3.0f;
    for (int i = 0; i < 3; ++i) {
        const float sy = box.y + step_y * (float(i) + 0.5f);
        ui.fill(sx, sy - 0.9f, sw, 1.8f, Color{255, 255, 255, 36});
        const float fw = sw * svals[static_cast<std::size_t>(i)];
        ui.fill(sx, sy - 0.9f, fw, 1.8f, Color{208, 218, 234, 210});
        ui.fill(sx + fw - 1.2f, sy - 3.2f, 2.2f, 6.4f, Color{248, 250, 255, 245});
    }
}

void draw_corner_tri(SDL_Renderer* r, float x, float y, float sz, Color c) {
    if (!r) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const SDL_FColor fc{float(c.r) / 255.0f, float(c.g) / 255.0f, float(c.b) / 255.0f, float(c.a) / 255.0f};
    SDL_Vertex v[3]{};
    v[0].position = {x, y}, v[0].color = fc;
    v[1].position = {x + sz, y}, v[1].color = fc;
    v[2].position = {x, y + sz}, v[2].color = fc;
    SDL_RenderGeometry(r, nullptr, v, 3, nullptr, 0);
}

void draw_radial_ellipse(SDL_Renderer* r, float cx, float cy, float rx, float ry, Color inner, Color outer) {
    if (!r || rx <= 1.0f || ry <= 1.0f) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    constexpr int kSeg = 28;
    SDL_Vertex v[kSeg + 2]{};
    const SDL_FColor ci{float(inner.r) / 255.0f, float(inner.g) / 255.0f, float(inner.b) / 255.0f, float(inner.a) / 255.0f};
    const SDL_FColor co{float(outer.r) / 255.0f, float(outer.g) / 255.0f, float(outer.b) / 255.0f, float(outer.a) / 255.0f};
    v[0].position = {cx, cy};
    v[0].color = ci;
    for (int i = 0; i <= kSeg; ++i) {
        const float a = float(i) * (6.2831853f / float(kSeg));
        v[i + 1].position = {cx + std::cos(a) * rx, cy + std::sin(a) * ry};
        v[i + 1].color = co;
    }
    int idx[kSeg * 3]{};
    for (int i = 0; i < kSeg; ++i) {
        idx[i * 3 + 0] = 0;
        idx[i * 3 + 1] = i + 1;
        idx[i * 3 + 2] = i + 2;
    }
    SDL_RenderGeometry(r, nullptr, v, kSeg + 2, idx, kSeg * 3);
}

std::string find_maker_logo_vfs(App& app, const std::string& maker_key) {
    if (maker_key.empty() || !app.vfs()) return {};
    const std::string mk = to_lower_v5(maker_key);
    for (const char* dir : {"piece/tuner_logo2/", "piece/maker_logo/", "piece/tuner_logo/"}) {
        const std::string p = std::string(dir) + mk + ".img";
        if (app.vfs()->exists(p)) return p;
    }
    for (const char* dir : {"image/piece/tuner_logo2/", "piece/tuner_logo2/"}) {
        const std::string p = std::string(dir) + mk + ".png";
        if (app.vfs()->exists(p)) return p;
    }
    return {};
}

CarPageData collect_car_data(Runtime& rt, App& app, LiveWidget& page) {
    CarPageData out;
    out.car_face = page.child("CarFace");
    if (out.car_face) out.current_car_code = out.car_face->data.text("car_code");
    if (out.current_car_code.empty()) {
        out.current_car_code = rt.vm().lookup("ArcadeProject::CarRoot::current_car").as_string();
    }
    out.maker_key = rt.vm().lookup("ArcadeProject::CarRoot::current_maker").as_string();

    if (const auto cs = page.child("CarScroll")) {
        if (const auto nm = cs->child("Name")) out.current_car_name = trim_v5(widget_text_v5(rt, &page, nm.get()));
        out.car_box = cs->child("SelectBox");
        if (!out.car_box) out.car_box = cs->child("ListBox");
        if (!out.car_box) {
            for (const auto& c : cs->children) {
                if (c && (c->is("SelectBox") || c->is("ListBox"))) {
                    out.car_box = c;
                    break;
                }
            }
        }
    }

    if (out.car_box) {
        for (const auto& ch : out.car_box->children) {
            if (!ch || !ch->visible()) continue;
            CarThumbItem item;
            item.widget = ch;
            find_image_face(*ch, item.image_path, item.from_disk);
            const size_t slash = item.image_path.rfind('/');
            if (slash != std::string::npos) {
                std::string tail = item.image_path.substr(slash + 1);
                const size_t dot = tail.find('.');
                if (dot != std::string::npos) tail.resize(dot);
                item.car_code = tail;
            }
            if (item.car_code.empty()) {
                for (const char* prop : {"code", "car", "car_code"}) {
                    if (const auto v = ch->find(prop); v && v->value.kind == script::Kind::String && !v->value.as_string().empty()) {
                        item.car_code = v->value.as_string();
                        break;
                    }
                }
            }
            item.name = trim_v5(widget_text_v5(rt, &page, ch.get()));
            out.cars.push_back(std::move(item));
        }

        // Sync car_sel strictly with the live 3D car code first (fixes desynced thumbnail highlight!)
        int matched = -1;
        if (!out.current_car_code.empty()) {
            const std::string cur_low = to_lower_v5(out.current_car_code);
            for (size_t i = 0; i < out.cars.size(); ++i) {
                if (!out.cars[i].car_code.empty() && to_lower_v5(out.cars[i].car_code) == cur_low) {
                    matched = int(i);
                    break;
                }
            }
        }
        if (matched >= 0) {
            out.car_sel = matched;
        } else if (out.car_box->data.has("focus_index")) {
            out.car_sel = std::max(0, int(out.car_box->data.number("focus_index")));
        } else {
            out.car_sel = std::max(0, out.car_box->index());
        }
        if (!out.cars.empty()) out.car_sel = std::clamp(out.car_sel, 0, int(out.cars.size()) - 1);
    }

    if (const auto col_s = page.child("ColScroll")) {
        if (const auto nm = col_s->child("Name")) out.current_col_name = trim_v5(widget_text_v5(rt, &page, nm.get()));
        out.col_box = col_s->child("SelectBox");
        if (!out.col_box) {
            for (const auto& c : col_s->children) {
                if (c && c->is("SelectBox")) {
                    out.col_box = c;
                    break;
                }
            }
        }
    }

    // Collect paint swatches even before entering color mode so the telemetry livery bar shows the live paint
    if (out.col_box) {
        out.col_sel = out.col_box->data.has("focus_index") ? std::max(0, int(out.col_box->data.number("focus_index")))
                                                           : std::max(0, out.col_box->index());
        for (const auto& ch : out.col_box->children) {
            if (ch && ch->visible()) out.colors.push_back(ch);
        }
        if (!out.colors.empty()) out.col_sel = std::clamp(out.col_sel, 0, int(out.colors.size()) - 1);
    }

    // Also pull the car's genuine factory paints directly from SpecDb so SPESIFIKASI & WARNA
    // always show the car's real paint(s) and count even before pressing X to open ColScroll.
    out.spec_paints = collect_specdb_paints(app.db(), out.current_car_code);
    if (out.car_face && out.car_face->data.has("car_color")) {
        out.active_car_color = std::max(0, int(std::lround(out.car_face->data.number("car_color"))));
    } else {
        out.active_car_color = out.col_sel;
    }

    const LiveWidget* foc = rt.focused();
    if (foc) {
        if (foc->name == "ColItem" || (out.col_box && foc->parent_widget() == out.col_box.get())) {
            out.in_color_mode = true;
            out.active_car_color = out.col_sel;
        }
    }

    // Detect category badge & official car/maker logo images
    for (const auto& ch : page.children) {
        if (!ch || !ch->visible()) continue;
        const std::string nl = to_lower_v5(ch->name);
        if (nl.find("category") != std::string::npos || nl.find("type") != std::string::npos || nl.find("kind") != std::string::npos ||
            nl.find("class") != std::string::npos) {
            const std::string t = trim_v5(widget_text_v5(rt, &page, ch.get()));
            if (!t.empty()) out.category_label = to_upper_v5(t);
        }
        if (nl.find("logo") != std::string::npos || nl.find("maker") != std::string::npos) {
            std::string ip;
            bool id = false;
            if (find_image_face(*ch, ip, id)) {
                if (ip.find("car_logo") != std::string::npos || nl.find("car") != std::string::npos) {
                    out.car_logo_path = ip, out.car_logo_disk = id;
                } else {
                    out.maker_logo_path = ip, out.maker_logo_disk = id;
                }
            }
        }
    }
    if (out.maker_logo_path.empty() && !out.maker_key.empty()) {
        out.maker_logo_path = find_maker_logo_vfs(app, out.maker_key);
        out.maker_logo_disk = false;
    }
    if (out.category_label.empty()) {
        const std::string nl = to_lower_v5(out.current_car_name + " " + out.current_car_code);
        if (nl.find("gt-one") != std::string::npos || nl.find("ts020") != std::string::npos || nl.find("lmp") != std::string::npos ||
            nl.find("r89c") != std::string::npos || nl.find("r92cp") != std::string::npos || nl.find("787b") != std::string::npos ||
            nl.find("88c-v") != std::string::npos || nl.find("c9") != std::string::npos || nl.find("r8_race") != std::string::npos ||
            nl.find("pescarolo") != std::string::npos || nl.find("bentley_speed") != std::string::npos || nl.find("v12_lmr") != std::string::npos) {
            out.category_label = "RACING // LMP";
        } else if (nl.find("race") != std::string::npos || nl.find("lm") != std::string::npos || nl.find("gt1") != std::string::npos ||
                   nl.find("jgts") != std::string::npos || nl.find("jgtc") != std::string::npos || nl.find("dtm") != std::string::npos) {
            out.category_label = "RACING // GT";
        } else if (nl.find("rally") != std::string::npos || nl.find("wrc") != std::string::npos) {
            out.category_label = "RACING // WRC";
        } else if (nl.find("fgt") != std::string::npos || nl.find("formula") != std::string::npos) {
            out.category_label = "RACING // F1";
        } else {
            out.category_label = "PRODUCTION";
        }
    } else if (out.category_label == "RACING") {
        const std::string nl = to_lower_v5(out.current_car_name + " " + out.current_car_code);
        if (nl.find("gt-one") != std::string::npos || nl.find("ts020") != std::string::npos || nl.find("lmp") != std::string::npos ||
            nl.find("787b") != std::string::npos || nl.find("88c-v") != std::string::npos || nl.find("r89c") != std::string::npos ||
            nl.find("r92cp") != std::string::npos || nl.find("c9") != std::string::npos || nl.find("pescarolo") != std::string::npos) {
            out.category_label = "RACING // LMP";
        } else if (nl.find("rally") != std::string::npos || nl.find("wrc") != std::string::npos) {
            out.category_label = "RACING // WRC";
        } else {
            out.category_label = "RACING // GT";
        }
    }
    return out;
}

// ============================================================================
// SettingPopup (Driving Options — Opsi A Modal) row collector & widget cycler
// ============================================================================
enum class PopupRowIcon { Transmission, Steering, Tire, Laps, Ai, Generic };

struct PopupOptionRow {
    std::shared_ptr<LiveWidget> widget; // focusable widget (OptionMenu, SliderBar, ScaleBar, or Button)
    std::string label;
    std::string value;
    PopupRowIcon icon = PopupRowIcon::Generic;
    bool is_ok = false;
};

int popup_icon_atlas_col(PopupRowIcon ic) {
    switch (ic) {
        case PopupRowIcon::Transmission: return 6;
        case PopupRowIcon::Steering: return 7;
        case PopupRowIcon::Tire: return 8;
        case PopupRowIcon::Laps: return 9;
        case PopupRowIcon::Ai: return 10;
        case PopupRowIcon::Generic: return 10;
    }
    return 10;
}

std::string first_nonempty_text_outside(Runtime& rt, LiveWidget& page, const LiveWidget& root, const LiveWidget* skip) {
    if (&root == skip) return {};
    if (root.is("TextFace")) {
        const std::string t = trim_v5(widget_text_v5(rt, &page, &root));
        if (!t.empty()) return t;
    }
    for (const auto& ch : root.children) {
        if (!ch || ch.get() == skip) continue;
        const std::string t = first_nonempty_text_outside(rt, page, *ch, skip);
        if (!t.empty()) return t;
    }
    return {};
}

std::string localize_popup_value(const std::string& raw_val) {
    const std::string v = trim_v5(raw_val);
    const std::string u = to_upper_v5(v);
    if (u == "AUTOMATIC" || u == "AT") return dspec::tr("AUTOMATIC", "OTOMATIS");
    if (u == "MANUAL" || u == "MT") return "MANUAL";
    if (u == "NONE" || u == "OFF") return dspec::tr("NONE", "MATI");
    if (u == "TCS ONLY") return dspec::tr("TCS ONLY", "HANYA TCS");
    if (u == "ASM ONLY") return dspec::tr("ASM ONLY", "HANYA ASM");
    if (u == "TCS & ASM" || u == "ASM & TCS" || u == "TCS+ASM") return "TCS & ASM";
    return u;
}

// Cycles a GT4 OptionMenu, SliderBar, or ScaleBar cleanly through GT4's real widget lifecycle
// so onPopupOpen / onValueChanged / onPopupClosed scripts and sounds always fire!
bool cycle_popup_widget(Runtime& rt, LiveWidget& page, LiveWidget& w, int dir, bool wrap) {
    if (dir == 0) return false;
    dir = (dir > 0) ? 1 : -1;

    if (w.is("OptionMenu")) {
        rt.set_focus(page, w.self());
        const bool was_open = (w.data.number("is_popuped") != 0);
        if (!was_open) {
            rt.key(menu::Key::Accept); // Runs option_open -> onPopupOpen (may populate/enable items)
        }
        std::vector<std::shared_ptr<LiveWidget>> items;
        if (const auto pop = w.child("popup")) {
            if (const auto vb = pop->child("vbox")) {
                for (const auto& ch : vb->children) {
                    if (ch && ch->is_composite()) items.push_back(ch);
                }
            }
        }
        const int n = int(items.size());
        if (n <= 1) {
            if (w.data.number("is_popuped") != 0) {
                rt.set_focus(page, w.self());
                rt.key(menu::Key::Cancel);
            }
            return false;
        }
        const int cur = std::clamp(w.index(), 0, n - 1);
        int next = -1;
        for (int step = 1; step < n; ++step) {
            int cand = cur + dir * step;
            if (wrap) cand = ((cand % n) + n) % n;
            else if (cand < 0 || cand >= n) break;
            if (!items[static_cast<std::size_t>(cand)]->insensitive()) {
                next = cand;
                break;
            }
        }
        rt.set_focus(page, w.self());
        if (next < 0 || next == cur) {
            if (w.data.number("is_popuped") != 0) rt.key(menu::Key::Cancel);
            return false;
        }
        w.set_property("index", script::Value::integer(next));
        rt.key(menu::Key::Accept); // Runs option_close -> arrange_option_menu + onValueChanged + onPopupClosed!
        return true;
    }

    if (w.is("SliderBar") || w.is("ScaleBar")) {
        const bool popup_mode = w.is("SliderBar") ? (w.data.number("popup") != 0) : (w.child("popup") != nullptr);
        const bool along_x = w.is("SliderBar") ? (w.data.number("direction") == 0) : (w.data.number("horizontal") != 0);
        const menu::Key step_key = along_x ? (dir > 0 ? menu::Key::Right : menu::Key::Left)
                                           : (dir > 0 ? menu::Key::Down : menu::Key::Up);
        rt.set_focus(page, w.self());
        if (popup_mode && w.data.number("is_popuped") == 0) {
            rt.key(menu::Key::Accept); // Opens slider popup cleanly
        }
        const int before_idx = w.index();
        const float before_val = w.data.number("value");
        rt.key(step_key);

        // If wrap requested (e.g. pressing Cross on a slider at its max), wrap around to min
        if (wrap && dir > 0 && w.is("SliderBar") && w.index() == before_idx && w.data.has("min")) {
            const int lo = int(w.data.number("min"));
            const int hi = int(w.data.number("max"));
            if (hi > lo && before_idx >= hi) {
                w.set_property("index", script::Value::integer(lo));
                if (w.data.number("has_script") != 0) {
                    rt.call_now(w, "onValueChanged", {rt.context(), script::Value::integer(lo)});
                }
            }
        }
        const bool changed = w.is("SliderBar") ? (w.index() != before_idx) : (std::fabs(w.data.number("value") - before_val) > 1e-4f);
        if (popup_mode && w.data.number("is_popuped") != 0) {
            rt.set_focus(page, w.self());
            rt.key(menu::Key::Accept); // Commits and closes slider popup
        }
        return changed;
    }

    rt.set_focus(page, w.self());
    rt.key(dir > 0 ? menu::Key::Right : menu::Key::Left);
    return true;
}

std::vector<PopupOptionRow> collect_popup_rows(Runtime& rt, LiveWidget& page) {
    std::vector<PopupOptionRow> out;
    const auto cands = menu::focus_candidates(page, false);
    for (const auto& c : cands) {
        if (!c.widget || !c.widget->visible()) continue;
        PopupOptionRow row;
        row.widget = c.widget;
        const std::string nl = to_lower_v5(c.widget->name);
        if (nl == "ok" || nl.find("start") != std::string::npos || nl.find("decide") != std::string::npos) {
            row.is_ok = true;
            row.label = trim_v5(widget_text_v5(rt, &page, c.widget.get()));
            if (row.label.empty()) row.label = "OK";
            out.push_back(std::move(row));
            continue;
        }

        // Gather path hints and sibling TextFace labels up to 2 ancestor levels
        std::string path_hint = nl;
        std::string raw_label;
        const LiveWidget* cur_up = c.widget.get();
        for (int depth = 0; depth < 2 && cur_up; ++depth) {
            const LiveWidget* par = cur_up->parent_widget();
            if (!par || par == &page) break;
            path_hint += " " + to_lower_v5(par->name);
            if (raw_label.empty()) {
                if (const auto lbl = par->child("label")) {
                    raw_label = trim_v5(widget_text_v5(rt, &page, lbl.get()));
                }
                if (raw_label.empty()) {
                    raw_label = first_nonempty_text_outside(rt, page, *par, cur_up);
                }
            }
            cur_up = par;
        }

        // Extract current displayed value cleanly
        row.value = trim_v5(widget_text_v5(rt, &page, c.widget.get()));
        if (c.widget->is("OptionMenu")) {
            const int idx = c.widget->index();
            if (const auto pop = c.widget->child("popup")) {
                if (const auto vb = pop->child("vbox")) {
                    std::vector<std::shared_ptr<LiveWidget>> items;
                    for (const auto& ch : vb->children) {
                        if (ch && ch->is_composite()) items.push_back(ch);
                    }
                    if (idx >= 0 && idx < int(items.size())) {
                        const std::string item_txt = trim_v5(widget_text_v5(rt, &page, items[static_cast<std::size_t>(idx)].get()));
                        if (!item_txt.empty()) row.value = item_txt;
                    }
                }
            }
        } else if (c.widget->is("SliderBar")) {
            if (row.value.empty()) {
                const int idx = c.widget->index();
                const int lo = int(c.widget->data.number("min"));
                if (lo < 0 && idx > 0) row.value = "+" + std::to_string(idx);
                else row.value = std::to_string(idx);
            }
        }

        // Classify row semantically from ancestor path, sibling label, AND current value
        // so rows NEVER fall back to raw internal widget names like "OPTIONMENU" or "SLIDER"!
        const std::string hint = to_lower_v5(path_hint + " " + raw_label);
        const std::string val_low = to_lower_v5(row.value);
        auto has = [](const std::string& s, const char* sub) { return s.find(sub) != std::string::npos; };

        if (has(hint, "trans") || has(hint, "gear") || has(hint, "shift") ||
            val_low == "automatic" || val_low == "manual" || val_low == "at" || val_low == "mt") {
            row.icon = PopupRowIcon::Transmission;
            row.label = dspec::tr("TRANSMISSION", "TRANSMISI");
        } else if (has(hint, "assist") || has(hint, "aid") || has(hint, "tcs") || has(hint, "asm") ||
                   has(val_low, "tcs") || has(val_low, "asm")) {
            row.icon = PopupRowIcon::Steering;
            row.label = dspec::tr("DRIVING AIDS", "BANTUAN KEMUDI");
        } else if (has(hint, "tire") || has(hint, "tyre") ||
                   has(val_low, "racing") || has(val_low, "sports") || has(val_low, "normal") ||
                   has(val_low, "comfort") || has(val_low, "dirt") || has(val_low, "snow") ||
                   val_low == "sm" || val_low == "sh" || val_low == "ss" ||
                   val_low == "rm" || val_low == "rh" || val_low == "rs" ||
                   val_low == "r1" || val_low == "r2" || val_low == "r3" || val_low == "r4" || val_low == "r5" ||
                   val_low == "s1" || val_low == "s2" || val_low == "s3" || val_low == "n1" || val_low == "n2" || val_low == "n3") {
            row.icon = PopupRowIcon::Tire;
            row.label = dspec::tr("TIRES", "BAN");
        } else if (has(hint, "lap")) {
            row.icon = PopupRowIcon::Laps;
            row.label = dspec::tr("NO. OF LAPS", "JUMLAH LAP");
        } else if (has(hint, "enemy") || has(hint, "level") || has(hint, "diff") || has(hint, "ai") ||
                   has(hint, "power") || has(hint, "weight") || c.widget->is("SliderBar")) {
            if (has(hint, "power")) {
                row.icon = PopupRowIcon::Ai;
                row.label = dspec::tr("POWER", "TENAGA");
            } else if (has(hint, "weight")) {
                row.icon = PopupRowIcon::Ai;
                row.label = dspec::tr("WEIGHT", "BOBOT");
            } else {
                row.icon = PopupRowIcon::Ai;
                row.label = dspec::tr("AI DIFFICULTY", "KESULITAN AI");
            }
        } else {
            row.icon = PopupRowIcon::Generic;
            row.label = !raw_label.empty() ? raw_label : maker_display_name(c.widget->name);
        }

        row.value = localize_popup_value(row.value);
        out.push_back(std::move(row));
    }
    return out;
}

// ============================================================================
// Pre-Race Starting Grid (QuickGrid — Opsi B: F1 Broadcast Grid) helpers
// ============================================================================
struct TireBadgeInfo {
    std::string code;
    Color ring;
};

TireBadgeInfo resolve_tire_badge(const std::string& tire_str, int tire_idx) {
    const std::string t = to_upper_v5(trim_v5(tire_str));
    auto has = [&](const char* sub) { return t.find(sub) != std::string::npos; };
    const Color kHardWhite{234, 240, 250, 255};  // Authentic F1 Pirelli Hard White
    const Color kMedGold{242, 198, 52, 255};     // Authentic F1 Pirelli Medium Yellow
    const Color kSoftRed{244, 58, 66, 255};      // Authentic F1 Pirelli Soft Red
    const Color kSportsCyan{64, 188, 246, 255};  // Sports Cyan
    const Color kNormalGrey{168, 180, 200, 255}; // Normal Silver/Grey

    // Check Racing Super Hard (RSH/R1) & Hard (RH/R2) BEFORE "RS"/"SH" so "RSH" never matches Soft or Sports!
    if (has("RSH") || has("RH") || t == "H" || has("R1") || has("R2") || (has("RACING") && has("HARD")))
        return {"H", kHardWhite};
    if (has("RM") || t == "M" || has("R3") || (has("RACING") && has("MEDIUM")))
        return {"M", kMedGold};
    if (has("RSS") || has("RS") || t == "S" || has("R4") || has("R5") || (has("RACING") && has("SOFT")))
        return {"S", kSoftRed};
    if (has("SH") || has("S1") || (has("SPORTS") && has("HARD")))
        return {"SH", kSportsCyan};
    if (has("SM") || has("S2") || (has("SPORTS") && has("MEDIUM")))
        return {"SM", kSportsCyan};
    if (has("SS") || has("S3") || (has("SPORTS") && has("SOFT")))
        return {"SS", kSportsCyan};
    if (has("DIRT") || t == "D")
        return {"D", Color{228, 152, 56, 255}};
    if (has("SNOW") || t == "W")
        return {"W", Color{144, 214, 252, 255}};
    if (has("N1") || has("N2") || has("N3") || has("NORMAL") || has("ECONOMY") || has("COMFORT") || has("ROAD") || t == "N")
        return {"N", kNormalGrey};
    if (has("HARD")) return {"H", kHardWhite};
    if (has("MEDIUM")) return {"M", kMedGold};
    if (has("SOFT")) return {"S", kSoftRed};

    // Fallback to QuickWork integer tire index (0-2 normal, 3-5 sports, 6-7 racing hard, 8 med, 9-10 soft, 11 dirt, 12 snow)
    if (tire_idx >= 0) {
        if (tire_idx <= 2) return {"N", kNormalGrey};
        if (tire_idx == 3) return {"SH", kSportsCyan};
        if (tire_idx == 4) return {"SM", kSportsCyan};
        if (tire_idx == 5) return {"SS", kSportsCyan};
        if (tire_idx <= 7) return {"H", kHardWhite};
        if (tire_idx == 8) return {"M", kMedGold};
        if (tire_idx <= 10) return {"S", kSoftRed};
        if (tire_idx == 11) return {"D", Color{228, 152, 56, 255}};
        if (tire_idx == 12) return {"W", Color{144, 214, 252, 255}};
    }
    return {t.size() <= 2 && !t.empty() ? t : std::string("H"), kHardWhite};
}

std::string course_country_code(const std::string& course_label, const std::string& course_name) {
    const std::string s = to_lower_v5(course_label + " " + course_name);
    auto has = [&](const char* k) { return s.find(k) != std::string::npos; };
    if (has("suzuka") || has("tsukuba") || has("fuji") || has("tokyo") || has("r246") || has("motegi") || has("twin ring"))
        return "JPN";
    if (has("nurburg") || has("nürburg") || has("nordschleife") || has("hockenheim"))
        return "GER";
    if (has("sarthe") || has("lemans") || has("le mans") || has("paris") || has("opera") || has("george") || has("cote") || has("côte") ||
        has("monaco") || has("chamonix"))
        return "FRA";
    if (has("monza") || has("citta") || has("città") || has("amalfi") || has("costa") || has("aria") || has("imola"))
        return "ITA";
    if (has("laguna") || has("infineon") || has("seattle") || has("new york") || has("new_york") || has("capitan") || has("canyon") ||
        has("vegas") || has("yosemite") || has("daytona") || has("indianapolis"))
        return "USA";
    if (has("silverstone") || has("brands") || has("london"))
        return "GBR";
    if (has("spa"))
        return "BEL";
    if (has("swiss") || has("eiger"))
        return "CHE";
    if (has("madrid") || has("valencia") || has("barcelona"))
        return "ESP";
    if (has("albert") || has("bathurst") || has("melbourne"))
        return "AUS";
    return "ALL";
}

void draw_slanted_quad_v(SDL_Renderer* r, float x0_top, float x1_top, float x0_bot, float x1_bot, float y0, float y1,
                         Color top_c, Color bot_c) {
    if (!r) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const SDL_FColor tc{float(top_c.r) / 255.0f, float(top_c.g) / 255.0f, float(top_c.b) / 255.0f, float(top_c.a) / 255.0f};
    const SDL_FColor bc{float(bot_c.r) / 255.0f, float(bot_c.g) / 255.0f, float(bot_c.b) / 255.0f, float(bot_c.a) / 255.0f};
    SDL_Vertex v[4]{};
    v[0].position = {x0_top, y0}, v[0].color = tc;
    v[1].position = {x1_top, y0}, v[1].color = tc;
    v[2].position = {x1_bot, y1}, v[2].color = bc;
    v[3].position = {x0_bot, y1}, v[3].color = bc;
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

void draw_smooth_tire_ring(SDL_Renderer* r, float cx, float cy, float r_out, float r_in, Color ring_c, Color core_c) {
    if (!r || r_out <= 1.0f) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    constexpr int N = 32;
    const SDL_FColor rc{float(ring_c.r) / 255.0f, float(ring_c.g) / 255.0f, float(ring_c.b) / 255.0f, float(ring_c.a) / 255.0f};
    const SDL_FColor cc{float(core_c.r) / 255.0f, float(core_c.g) / 255.0f, float(core_c.b) / 255.0f, float(core_c.a) / 255.0f};

    // Inner filled circle
    SDL_Vertex cv[N + 2]{};
    cv[0].position = {cx, cy}, cv[0].color = cc;
    for (int i = 0; i <= N; ++i) {
        const float a = float(i) * (6.2831853f / float(N));
        cv[i + 1].position = {cx + std::cos(a) * (r_in + 0.35f), cy + std::sin(a) * (r_in + 0.35f)};
        cv[i + 1].color = cc;
    }
    int cidx[N * 3]{};
    for (int i = 0; i < N; ++i) {
        cidx[i * 3 + 0] = 0;
        cidx[i * 3 + 1] = i + 1;
        cidx[i * 3 + 2] = i + 2;
    }
    SDL_RenderGeometry(r, nullptr, cv, N + 2, cidx, N * 3);

    // Smooth outer annulus ring
    SDL_Vertex rv[(N + 1) * 2]{};
    for (int i = 0; i <= N; ++i) {
        const float a = float(i) * (6.2831853f / float(N));
        const float ca = std::cos(a), sa = std::sin(a);
        rv[i * 2 + 0].position = {cx + ca * r_in, cy + sa * r_in}, rv[i * 2 + 0].color = rc;
        rv[i * 2 + 1].position = {cx + ca * r_out, cy + sa * r_out}, rv[i * 2 + 1].color = rc;
    }
    int ridx[N * 6]{};
    for (int i = 0; i < N; ++i) {
        const int b = i * 2;
        ridx[i * 6 + 0] = b + 0;
        ridx[i * 6 + 1] = b + 1;
        ridx[i * 6 + 2] = b + 3;
        ridx[i * 6 + 3] = b + 0;
        ridx[i * 6 + 4] = b + 3;
        ridx[i * 6 + 5] = b + 2;
    }
    SDL_RenderGeometry(r, nullptr, rv, (N + 1) * 2, ridx, N * 6);
}

// Tiny bottom-right white + crimson F1 broadcast diagonal corner slash on position boxes (01..06)
void draw_pos_corner_slash(SDL_Renderer* r, const UiRect& box) {
    if (!r) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const float rx = box.right() - 0.8f;
    const float by = box.bottom() - 0.8f;
    // White diagonal stripe
    {
        const SDL_FColor wc{0.96f, 0.97f, 1.0f, 0.95f};
        SDL_Vertex v[4]{};
        v[0].position = {rx - 6.8f, by}, v[0].color = wc;
        v[1].position = {rx, by - 6.8f}, v[1].color = wc;
        v[2].position = {rx, by - 4.4f}, v[2].color = wc;
        v[3].position = {rx - 4.4f, by}, v[3].color = wc;
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
    }
    // Crimson bottom-right corner triangle
    {
        const SDL_FColor rc{0.89f, 0.16f, 0.20f, 0.98f};
        SDL_Vertex v[3]{};
        v[0].position = {rx - 4.4f, by}, v[0].color = rc;
        v[1].position = {rx, by - 4.4f}, v[1].color = rc;
        v[2].position = {rx, by}, v[2].color = rc;
        SDL_RenderGeometry(r, nullptr, v, 3, nullptr, 0);
    }
}

std::pair<Color, Color> car_livery_bar_colors(const std::string& car_name, int idx, const std::vector<SpecDbPaint>& paints, int paint_idx) {
    // 1. Prefer iconic motorsport liveries & genuine SpecDb multi-tone paints
    const std::string l = to_lower_v5(car_name);
    if (l.find("787b") != std::string::npos) return {Color{26, 178, 78, 255}, Color{242, 118, 32, 255}};
    if (l.find("bmw") != std::string::npos) return {Color{244, 248, 255, 255}, Color{44, 138, 232, 255}};
    if (l.find("nissan") != std::string::npos) return {Color{224, 38, 48, 255}, Color{192, 26, 36, 255}};
    if (l.find("honda") != std::string::npos) return {Color{32, 118, 232, 255}, Color{22, 86, 198, 255}};
    if (l.find("ford") != std::string::npos) return {Color{24, 62, 152, 255}, Color{18, 44, 118, 255}};
    if (l.find("peugeot") != std::string::npos) return {Color{240, 244, 252, 255}, Color{46, 124, 224, 255}};
    if (l.find("mercedes") != std::string::npos || l.find("amg") != std::string::npos)
        return {Color{222, 230, 242, 255}, Color{156, 168, 186, 255}};
    if (l.find("panoz") != std::string::npos) return {Color{232, 196, 72, 255}, Color{192, 198, 210, 255}};
    if (l.find("toyota") != std::string::npos || l.find("ferrari") != std::string::npos)
        return {Color{228, 42, 52, 255}, Color{244, 246, 252, 255}};
    if (l.find("audi") != std::string::npos) return {Color{226, 232, 242, 255}, Color{218, 38, 48, 255}};
    if (l.find("mazda") != std::string::npos) return {Color{42, 194, 112, 255}, Color{236, 122, 38, 255}};
    if (l.find("subaru") != std::string::npos) return {Color{26, 94, 218, 255}, Color{244, 202, 52, 255}};
    if (l.find("jaguar") != std::string::npos || l.find("aston") != std::string::npos || l.find("bentley") != std::string::npos)
        return {Color{28, 148, 86, 255}, Color{20, 112, 64, 255}};

    // 2. Otherwise use real SpecDb paint chip if available
    if (!paints.empty()) {
        const auto& ch = paints[static_cast<std::size_t>(std::clamp(paint_idx, 0, int(paints.size()) - 1))].chip;
        if (ch[0] & 0x1000000u) {
            const Color c0{u8(ch[0] & 0xFF), u8((ch[0] >> 8) & 0xFF), u8((ch[0] >> 16) & 0xFF), 255};
            const Color c1 = (ch[1] & 0x1000000u)
                                 ? Color{u8(ch[1] & 0xFF), u8((ch[1] >> 8) & 0xFF), u8((ch[1] >> 16) & 0xFF), 255}
                                 : c0;
            return {c0, c1};
        }
    }

    static const Color kPal[6] = {
        Color{226, 46, 56, 255},  Color{56, 146, 246, 255}, Color{46, 198, 132, 255},
        Color{242, 188, 52, 255}, Color{196, 208, 224, 255}, Color{240, 128, 54, 255},
    };
    const Color c = kPal[idx % 6];
    return {c, c};
}

} // namespace

// ============================================================================
// 1. MakerRoot — Opsi 1: GT7 Brand Central (World Map + Flag Rail + Frosted Logo Grid)
// ============================================================================
DspecMenuUi::Action DspecMenuUi::update_maker(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    const MakerPageData data = collect_maker_data(rt, page);

    // Build visible filtered maker list
    std::vector<int> vis;
    vis.reserve(data.makers.size());
    int cur_vis = -1;
    const LiveWidget* foc = rt.focused();
    bool focus_on_tab = false;
    int tab_idx = -1;
    for (size_t i = 0; i < data.tabs.size(); ++i) {
        if (foc == data.tabs[i].get()) {
            focus_on_tab = true;
            tab_idx = int(i);
            break;
        }
    }
    for (size_t i = 0; i < data.makers.size(); ++i) {
        if (maker_country_filter_ >= 0 && data.makers[i].country_idx != maker_country_filter_) continue;
        if (foc == data.makers[i].widget.get()) cur_vis = int(vis.size());
        vis.push_back(int(i));
    }

    // Clamp stale country filter if maker set changed
    if (maker_country_filter_ >= int(data.countries.size())) {
        maker_country_filter_ = -1;
        maker_scroll_row_ = 0;
    }

    // Auto-focus first visible manufacturer card once upon entering MakerRoot so the grid starts highlighted
    if (!maker_auto_focused_ && !vis.empty()) {
        maker_auto_focused_ = true;
        if (cur_vis < 0) {
            rt.set_focus(page, data.makers[static_cast<std::size_t>(vis[0])].widget);
            cur_vis = 0;
            focus_on_tab = false;
            tab_idx = -1;
        }
    }

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (maker_back_btn_.w > 0 && maker_back_btn_.contains(a.x, a.y)) {
                begin_fade_nav(rt, int(menu::Key::Cancel));
                return Action::None;
            }
            if (const gt3r::HitArea* th = maker_tab_hits_.at(a.x, a.y)) {
                const int tidx = th->id;
                if (tidx >= 0 && tidx < int(data.tabs.size())) {
                    rt.set_focus(page, data.tabs[static_cast<std::size_t>(tidx)]);
                    rt.key(menu::Key::Accept);
                    return Action::None;
                }
            }
            if (const gt3r::HitArea* ch = maker_country_hits_.at(a.x, a.y)) {
                const int cidx = ch->id; // -1 = ALL, -2 = rail up, -3 = rail down, >= 0 = country index
                if (cidx == -2) {
                    maker_country_scroll_ = std::max(0, maker_country_scroll_ - 1);
                    if (audio::AppSound* s = app.sound()) s->menu().play("cursor");
                    return Action::None;
                }
                if (cidx == -3) {
                    maker_country_scroll_ = std::min(std::max(0, int(data.countries.size()) - 6), maker_country_scroll_ + 1);
                    if (audio::AppSound* s = app.sound()) s->menu().play("cursor");
                    return Action::None;
                }
                maker_country_filter_ = (cidx >= 0 && maker_country_filter_ == cidx) ? -1 : cidx;
                maker_scroll_row_ = 0;
                if (audio::AppSound* s = app.sound()) s->menu().play("cursor");
                for (const auto& mi : data.makers) {
                    if (maker_country_filter_ < 0 || mi.country_idx == maker_country_filter_) {
                        rt.set_focus(page, mi.widget);
                        break;
                    }
                }
                return Action::None;
            }
        }
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (const gt3r::HitArea* h = maker_hits_.at(a.x, a.y)) {
                const int midx = h->id;
                if (midx >= 0 && midx < int(data.makers.size())) {
                    const auto& target = data.makers[static_cast<std::size_t>(midx)].widget;
                    const bool was = (rt.focused() == target.get());
                    if (!was) {
                        rt.set_focus(page, target);
                        rt.navigate_sound(page);
                    }
                    if (a.kind == PointerInput::Action::Kind::Click && (!a.finger || was)) {
                        begin_fade_nav(rt, int(menu::Key::Accept));
                        return Action::None;
                    }
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            begin_fade_nav(rt, int(menu::Key::Cancel));
            return Action::None;
        }
    }

    if (!ready) return Action::None;

    // L1 / R1 cycles country filter smoothly
    if (m.pressed(PadButton::L1) || m.pressed(PadButton::R1)) {
        const int nc = int(data.countries.size());
        if (nc > 0) {
            if (m.pressed(PadButton::R1)) {
                maker_country_filter_ = (maker_country_filter_ + 1 >= nc) ? -1 : maker_country_filter_ + 1;
            } else {
                maker_country_filter_ = (maker_country_filter_ <= -1) ? (nc - 1) : (maker_country_filter_ - 1);
            }
            maker_scroll_row_ = 0;
            for (const auto& mi : data.makers) {
                if (maker_country_filter_ < 0 || mi.country_idx == maker_country_filter_) {
                    rt.set_focus(page, mi.widget);
                    rt.navigate_sound(page);
                    break;
                }
            }
            return Action::None;
        }
    }

    const int dh = m.horizontal();
    const int dv = m.vertical();
    constexpr int kCols = 5;

    if (focus_on_tab) {
        if (dh != 0 && !data.tabs.empty()) {
            const int nt = std::clamp(tab_idx + dh, 0, int(data.tabs.size()) - 1);
            if (nt != tab_idx) {
                rt.set_focus(page, data.tabs[static_cast<std::size_t>(nt)]);
                rt.navigate_sound(page);
            }
        } else if (dv > 0 && !vis.empty()) {
            rt.set_focus(page, data.makers[static_cast<std::size_t>(vis[0])].widget);
            rt.navigate_sound(page);
        }
        if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
            rt.key(menu::Key::Accept);
        } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) {
            begin_fade_nav(rt, int(menu::Key::Cancel));
        }
        return Action::None;
    }

    if (cur_vis < 0 && !vis.empty()) {
        if (dh != 0 || dv != 0) {
            rt.set_focus(page, data.makers[static_cast<std::size_t>(vis[0])].widget);
            rt.navigate_sound(page);
            return Action::None;
        }
    } else if (cur_vis >= 0 && !vis.empty()) {
        int next = cur_vis;
        if (dh != 0) next = std::clamp(cur_vis + dh, 0, int(vis.size()) - 1);
        if (dv < 0) {
            if (cur_vis < kCols && !data.tabs.empty()) {
                rt.set_focus(page, data.tabs[0]);
                rt.navigate_sound(page);
                return Action::None;
            }
            next = std::max(0, cur_vis - kCols);
        } else if (dv > 0) {
            next = std::min(int(vis.size()) - 1, cur_vis + kCols);
        }
        if (next != cur_vis) {
            rt.set_focus(page, data.makers[static_cast<std::size_t>(vis[static_cast<std::size_t>(next)])].widget);
            rt.navigate_sound(page);
        }
    }

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        begin_fade_nav(rt, int(menu::Key::Accept));
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) {
        begin_fade_nav(rt, int(menu::Key::Cancel));
    }
    return Action::None;
}

void DspecMenuUi::render_maker(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    maker_hits_.clear();
    maker_tab_hits_.clear();
    maker_country_hits_.clear();
    maker_back_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);

    // 1. Dark World-Map Brand Central Backdrop
    const Tex& wm = load_tex(world_map_bg_, dspec_art::kWorldMapBgPng, dspec_art::kWorldMapBgPng_size);
    const Tex& icons = load_tex(brand_icons_, dspec_art::kBrandCentralIconsPng, dspec_art::kBrandCentralIconsPng_size);
    ui.fill(0, 0, W, H, Color{9, 13, 20, 255});
    draw_cover(r, wm, 0, 0, W, H, 240);
    // Subtle atmospheric vignette top & bottom so floating glass bars pop cleanly
    dspec::draw_grad_v(r, 0, 0, W, 48.0f, Color{6, 9, 14, 120}, Color{6, 9, 14, 0});
    dspec::draw_grad_v(r, 0, H - 44.0f, W, 44.0f, Color{6, 9, 14, 0}, Color{6, 9, 14, 150});

    const MakerPageData data = collect_maker_data(rt, page);
    for (const auto& mi : data.makers) {
        if (!mi.key.empty() && !mi.image_path.empty()) {
            maker_logo_cache_[to_lower_v5(mi.key)] = {mi.image_path, mi.from_disk};
        }
    }
    const LiveWidget* foc = rt.focused();

    // Build visible filtered makers & find active selection early (needed for info chip & grid)
    std::vector<int> vis;
    vis.reserve(data.makers.size());
    int sel_vis = -1;
    for (size_t i = 0; i < data.makers.size(); ++i) {
        if (maker_country_filter_ >= 0 && data.makers[i].country_idx != maker_country_filter_) continue;
        if (foc == data.makers[i].widget.get()) sel_vis = int(vis.size());
        vis.push_back(int(i));
    }
    const int info_vis = (sel_vis >= 0) ? sel_vis : (!vis.empty() ? 0 : -1);

    // 2. Floating Rounded Top Header Bar (Touch-Safe: clear of L1 / R1)
    const float hdr_x = touch ? sz.top_left : (S.x + 12.0f);
    const float hdr_r = touch ? sz.top_right : (S.right() - 12.0f);
    const float hdr_w = std::max(260.0f, hdr_r - hdr_x);
    constexpr float hdr_y = 6.0f;
    constexpr float hdr_h = 33.0f;
    const UiRect hdr{hdr_x, hdr_y, hdr_w, hdr_h};

    draw_aa_fill(r, hdr.x, hdr.y, hdr.w, hdr.h, 7.5f, Color{18, 23, 33, 218});
    dspec::draw_grad_v(r, hdr.x + 2.0f, hdr.y + 1.0f, hdr.w - 4.0f, hdr.h * 0.45f,
                       Color{255, 255, 255, 14}, Color{255, 255, 255, 0});
    draw_aa_frame(r, hdr.x, hdr.y, hdr.w, hdr.h, 7.5f, false, Color{255, 255, 255, 42});

    // Left 2-line Brand Central Title Block
    const float title_x = hdr.x + 12.0f;
    const std::string eyebrow = "BRAND CENTRAL  |  GT4 D-SPEC 7";
    const std::string main_title = dspec::tr("SELECT MANUFACTURER", "PILIH PABRIKAN");
    dspec::font_draw(ui, gt3r::FontFace::Title, 7.4f, title_x, hdr.y + 5.0f, eyebrow, Color{150, 162, 182, 220});
    dspec::font_draw(ui, gt3r::FontFace::Title, 15.2f, title_x, hdr.y + 14.2f, main_title, Color{248, 250, 255, 255}, true);
    const float title_right = title_x + std::max(dspec::font_width(gt3r::FontFace::Title, 7.4f, eyebrow),
                                                 dspec::font_width(gt3r::FontFace::Title, 15.2f, main_title));

    // Right Driver Profile Pill (DRIVER_01 + Racing Helmet Icon)
    std::string drv_name = trim_v5(app.config().get("online", "name").value_or(""));
    if (drv_name.empty() || to_lower_v5(drv_name) == "player") drv_name = "DRIVER_01";
    else drv_name = to_upper_v5(drv_name);
    const bool show_drv_pill = (hdr_w >= 390.0f);
    const float drv_w = show_drv_pill ? std::clamp(hdr_w * 0.165f, 82.0f, 102.0f) : 0.0f;
    const float drv_x = hdr.right() - 7.0f - drv_w;
    if (show_drv_pill) {
        const UiRect drv{drv_x, hdr.y + 5.0f, drv_w, hdr.h - 10.0f};
        draw_aa_fill(r, drv.x, drv.y, drv.w, drv.h, 5.0f, Color{28, 35, 48, 214});
        draw_aa_frame(r, drv.x, drv.y, drv.w, drv.h, 5.0f, false, Color{255, 255, 255, 46});
        const float ico_sz = 16.5f;
        draw_brand_icon(r, icons.tex, 0, 2, SDL_FRect{drv.x + 4.5f, drv.y + (drv.h - ico_sz) * 0.5f, ico_sz, ico_sz}, 248);
        const float tx = drv.x + 4.5f + ico_sz + 5.0f;
        const float avail_tx = std::max(18.0f, drv.right() - 14.0f - tx);
        dspec::font_draw(ui, gt3r::FontFace::Title, 9.2f, tx, drv.y + 3.5f,
                         dspec::font_clip(gt3r::FontFace::Title, 9.2f, drv_name, avail_tx), Color{240, 245, 254, 248});
        const std::string sub_meta = std::to_string(data.makers.size()) + " " + dspec::tr("MAKES", "MEREK") + "  " + dspec::local_clock_hhmm();
        dspec::font_draw(ui, gt3r::FontFace::Body, 6.4f, tx, drv.y + 13.5f,
                         dspec::font_clip(gt3r::FontFace::Body, 6.4f, sub_meta, avail_tx), Color{144, 158, 178, 205});
        draw_brand_icon(r, icons.tex, 5, 2, SDL_FRect{drv.right() - 11.5f, drv.y + (drv.h - 7.5f) * 0.5f, 7.5f, 7.5f}, 190);
    }

    // Center Segmented Pill Tabs: [ BY MAKE (769 CARS) | BY ERA (371 CARS) ]  [ FAVORITES ]
    if (!data.tabs.empty()) {
        struct TabVisual {
            std::string label;
            std::string badge;
            float w = 0.0f;
            bool active = false;
        };
        const size_t ntabs = std::min<size_t>(data.tabs.size(), 4);
        std::vector<TabVisual> tvs(ntabs);
        bool any_tab_focused = false;
        for (size_t i = 0; i < ntabs; ++i) {
            if (foc == data.tabs[i].get()) any_tab_focused = true;
        }
        for (size_t i = 0; i < ntabs; ++i) {
            TabVisual& tv = tvs[i];
            const std::string raw = trim_v5(widget_text_v5(rt, &page, data.tabs[i].get()));
            const bool has_digit = std::any_of(raw.begin(), raw.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
            if (i == 0) tv.label = "BY MAKE";
            else if (i == 1) tv.label = "BY ERA";
            else if (i == 2) tv.label = "FAVORITES";
            else tv.label = !raw.empty() ? to_upper_v5(raw) : ("TAB " + std::to_string(i + 1));

            if (has_digit) tv.badge = to_upper_v5(raw);
            tv.active = (foc == data.tabs[i].get()) || (!any_tab_focused && i == 0);

            const float lw = dspec::font_width(gt3r::FontFace::Title, 9.6f, tv.label);
            const float bw = tv.badge.empty() ? 0.0f : (dspec::font_width(gt3r::FontFace::Title, 6.8f, tv.badge) + 12.0f);
            tv.w = lw + (bw > 0.0f ? (bw + 6.0f) : 0.0f) + 18.0f;
        }

        const bool has_pair_capsule = (ntabs >= 2);
        const float pair_w = has_pair_capsule ? (tvs[0].w + tvs[1].w + 4.0f) : tvs[0].w;
        float total_tabs_w = pair_w;
        for (size_t i = has_pair_capsule ? 2 : 1; i < ntabs; ++i) {
            total_tabs_w += 6.0f + tvs[i].w;
        }

        const float min_tab_x = title_right + 10.0f;
        const float max_tab_r = show_drv_pill ? (drv_x - 8.0f) : (hdr.right() - 10.0f);
        const float avail_tabs = std::max(100.0f, max_tab_r - min_tab_x);
        const float scale_w = (total_tabs_w > avail_tabs) ? (avail_tabs / total_tabs_w) : 1.0f;
        for (auto& tv : tvs) tv.w *= scale_w;
        const float scaled_pair_w = has_pair_capsule ? (tvs[0].w + tvs[1].w + 4.0f) : tvs[0].w;
        const float scaled_total_w = total_tabs_w * scale_w;

        float tx = std::clamp((W - scaled_total_w) * 0.5f, min_tab_x, std::max(min_tab_x, max_tab_r - scaled_total_w));
        constexpr float tab_h = 21.0f;
        const float tab_y = hdr.y + (hdr.h - tab_h) * 0.5f;

        // Shared outer dark capsule behind BY MAKE + BY ERA (matching Foto 1)
        if (has_pair_capsule) {
            draw_aa_fill(r, tx - 1.5f, tab_y - 1.0f, scaled_pair_w + 3.0f, tab_h + 2.0f, 11.0f, Color{28, 34, 46, 224});
            draw_aa_frame(r, tx - 1.5f, tab_y - 1.0f, scaled_pair_w + 3.0f, tab_h + 2.0f, 11.0f, false, Color{255, 255, 255, 46});
        }

        for (size_t i = 0; i < ntabs; ++i) {
            const TabVisual& tv = tvs[i];
            const UiRect tb{tx, tab_y, tv.w, tab_h};
            const bool in_capsule = (has_pair_capsule && i < 2);
            if (tv.active) {
                draw_aa_fill(r, tb.x, tb.y, tb.w, tb.h, 10.0f, Color{245, 248, 253, 252});
            } else if (!in_capsule) {
                draw_aa_fill(r, tb.x, tb.y, tb.w, tb.h, 10.0f, Color{28, 35, 48, 214});
                draw_aa_frame(r, tb.x, tb.y, tb.w, tb.h, 10.0f, false, Color{255, 255, 255, 46});
            }

            const Color fg = tv.active ? Color{14, 18, 26, 255} : Color{226, 234, 246, 236};
            const float cap_lbl = dspec::font_cap(gt3r::FontFace::Title, 9.6f);
            if (tv.badge.empty() || tb.w < 54.0f) {
                dspec::font_center_in(ui, gt3r::FontFace::Title, 9.6f, tb.x + 4.0f, tb.w - 8.0f,
                                      tb.y + (tb.h - cap_lbl) * 0.5f,
                                      dspec::font_clip(gt3r::FontFace::Title, 9.6f, tv.label, tb.w - 10.0f), fg);
            } else {
                const float lw = dspec::font_width(gt3r::FontFace::Title, 9.4f, tv.label);
                const float bw = std::min(tb.w * 0.48f, dspec::font_width(gt3r::FontFace::Title, 6.8f, tv.badge) + 10.0f);
                const float content_w = lw + 5.0f + bw;
                const float cx0 = tb.x + (tb.w - content_w) * 0.5f;
                dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, cx0, tb.y + (tb.h - cap_lbl) * 0.5f, tv.label, fg);
                const UiRect bdg{cx0 + lw + 5.0f, tb.y + 4.0f, bw, tb.h - 8.0f};
                draw_aa_fill(r, bdg.x, bdg.y, bdg.w, bdg.h, 6.0f,
                             tv.active ? Color{216, 224, 236, 245} : Color{48, 56, 72, 220});
                const float cap_bdg = dspec::font_cap(gt3r::FontFace::Title, 6.8f);
                dspec::font_center_in(ui, gt3r::FontFace::Title, 6.8f, bdg.x + 2.0f, bdg.w - 4.0f,
                                      bdg.y + (bdg.h - cap_bdg) * 0.5f,
                                      dspec::font_clip(gt3r::FontFace::Title, 6.8f, tv.badge, bdg.w - 4.0f),
                                      tv.active ? Color{24, 30, 42, 245} : Color{216, 226, 240, 230});
            }

            maker_tab_hits_.add(tb, int(i));
            ui.touch_first(tb);
            if (has_pair_capsule && i == 0) tx += tb.w + 4.0f;
            else tx += tb.w + 6.0f;
        }
    }

    // 3. Touch-Safe Body Region (strictly clear of D-Pad on left & Face Buttons on right)
    const float left_safe = touch ? sz.lower_left : (S.x + 24.0f);
    const float right_safe = touch ? sz.lower_right : (S.right() - 24.0f);
    constexpr float info_h = 18.0f;
    const float info_y = hdr.bottom() + 6.0f;
    constexpr float foot_h = 20.0f;
    const float foot_y = H - foot_h - 6.0f;
    const float grid_y = info_y + info_h + 7.0f;
    const float grid_h = std::max(140.0f, foot_y - 9.0f - grid_y);

    // 4. Active Manufacturer Info Pill top-right above the grid: "TOYOTA • 68 MOBIL • JEPANG [🇯🇵]"
    if (info_vis >= 0 && info_vis < int(vis.size())) {
        const auto& sm = data.makers[static_cast<std::size_t>(vis[static_cast<std::size_t>(info_vis)])];
        const std::string brand_up = to_upper_v5(maker_brand_title(sm.key));
        std::string cc = "USA";
        if (sm.country_idx >= 0 && sm.country_idx < int(data.countries.size())) {
            cc = data.countries[static_cast<std::size_t>(sm.country_idx)].code;
        }
        const std::string country_lbl = to_upper_v5(country_full_name(cc));
        const std::string count_lbl = (sm.car_count > 0)
                                          ? (std::to_string(sm.car_count) + " " + dspec::tr("CARS", "MOBIL"))
                                          : std::string();

        constexpr float dot_gap = 12.0f;
        const float w_brand = dspec::font_width(gt3r::FontFace::Title, 9.5f, brand_up);
        const float w_count_txt = count_lbl.empty() ? 0.0f : dspec::font_width(gt3r::FontFace::Title, 9.2f, count_lbl);
        const float w_count = count_lbl.empty() ? 0.0f : (dot_gap + w_count_txt);
        const float w_country = dot_gap + dspec::font_width(gt3r::FontFace::Title, 9.5f, country_lbl);
        constexpr float flag_w = 13.0f;
        constexpr float flag_h = 13.0f;
        const float pill_w = std::min(right_safe - left_safe, 10.0f + w_brand + w_count + w_country + 6.0f + flag_w + 8.0f);
        const UiRect chip{right_safe - pill_w, info_y, pill_w, info_h};

        draw_aa_fill(r, chip.x, chip.y, chip.w, chip.h, 5.0f, Color{20, 26, 36, 224});
        draw_aa_frame(r, chip.x, chip.y, chip.w, chip.h, 5.0f, false, Color{255, 255, 255, 50});

        const float ty = chip.y + (chip.h - dspec::font_cap(gt3r::FontFace::Title, 9.5f)) * 0.5f;
        const float dot_cy = chip.y + chip.h * 0.5f;
        float px = chip.x + 10.0f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 9.5f, px, ty, brand_up, Color{248, 250, 255, 255});
        px += w_brand;
        if (!count_lbl.empty()) {
            ui.fill_circle(px + dot_gap * 0.5f, dot_cy, 1.35f, Color{144, 158, 180, 220});
            px += dot_gap;
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.2f, px, ty, count_lbl, Color{216, 224, 238, 240});
            px += w_count_txt;
        }
        ui.fill_circle(px + dot_gap * 0.5f, dot_cy, 1.35f, Color{144, 158, 180, 220});
        px += dot_gap;
        dspec::font_draw(ui, gt3r::FontFace::Title, 9.5f, px, ty, country_lbl, Color{244, 248, 255, 250});
        draw_brand_icon(r, icons.tex, brand_flag_col(cc), 1,
                        SDL_FRect{chip.right() - 8.0f - flag_w, chip.y + (chip.h - flag_h) * 0.5f, flag_w, flag_h}, 255);
    }

    // 5. Left Floating Vertical Country Flag Capsule Rail (Circular HD Flags)
    constexpr float rail_w = 34.0f;
    constexpr int kMaxVisCountries = 6; // + 1 ALL globe slot = up to 7 crisp items matching Foto 1
    const int n_countries = int(data.countries.size());
    const int vis_countries = std::min(n_countries, kMaxVisCountries);
    if (maker_country_filter_ >= 0 && n_countries > kMaxVisCountries) {
        if (maker_country_filter_ < maker_country_scroll_) maker_country_scroll_ = maker_country_filter_;
        if (maker_country_filter_ >= maker_country_scroll_ + kMaxVisCountries) {
            maker_country_scroll_ = maker_country_filter_ - kMaxVisCountries + 1;
        }
    }
    maker_country_scroll_ = std::clamp(maker_country_scroll_, 0, std::max(0, n_countries - kMaxVisCountries));

    const int rail_slots = 1 + vis_countries; // ALL globe + visible country flags
    const float slot_h = std::min(32.0f, (grid_h - 10.0f) / float(std::max(1, rail_slots)));
    const float rail_h = float(rail_slots) * slot_h + 10.0f;
    const UiRect rail{left_safe, grid_y + (grid_h - rail_h) * 0.5f, rail_w, rail_h};

    draw_aa_fill(r, rail.x, rail.y, rail.w, rail.h, 7.0f, Color{16, 21, 30, 214});
    draw_aa_frame(r, rail.x, rail.y, rail.w, rail.h, 7.0f, false, Color{255, 255, 255, 44});

    auto draw_rail_entry = [&](float ry, const std::string& code, int filter_id, bool active) {
        const UiRect cr{rail.x + 3.0f, ry, rail.w - 6.0f, slot_h - 2.0f};
        if (active) {
            draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 5.0f, Color{226, 236, 252, 44});
            draw_aa_frame(r, cr.x, cr.y, cr.w, cr.h, 5.0f, false, Color{242, 248, 255, 130});
        }
        const float fdia = std::min(15.5f, cr.h - 11.5f);
        const float fx = cr.x + (cr.w - fdia) * 0.5f;
        const float fy = cr.y + 2.5f;
        draw_brand_icon(r, icons.tex, brand_flag_col(code), 0, SDL_FRect{fx, fy, fdia, fdia}, active ? 255 : 218);
        const float lbl_y = fy + fdia + 2.0f;
        dspec::font_center_in(ui, gt3r::FontFace::Title, 7.0f, cr.x, cr.w, lbl_y, code,
                              active ? Color{250, 252, 255, 255} : Color{166, 178, 198, 220});
        maker_country_hits_.add(cr, filter_id);
        ui.touch_first(cr);
    };

    float ry = rail.y + 5.0f;
    draw_rail_entry(ry, "ALL", -1, maker_country_filter_ < 0);
    ry += slot_h;
    for (int vi = 0; vi < vis_countries; ++vi) {
        const int ci = maker_country_scroll_ + vi;
        const auto& mc = data.countries[static_cast<std::size_t>(ci)];
        draw_rail_entry(ry, mc.code, ci, maker_country_filter_ == ci);
        ry += slot_h;
    }
    // Subtle clickable pagination cues if > 6 countries exist
    if (n_countries > kMaxVisCountries) {
        if (maker_country_scroll_ > 0) {
            const UiRect up_r{rail.x, rail.y - 6.0f, rail.w, 10.0f};
            ui.fill(rail.x + rail.w * 0.5f - 5.0f, rail.y + 1.8f, 10.0f, 1.5f, Color{220, 232, 250, 175});
            maker_country_hits_.add(up_r, -2);
            ui.touch_first(up_r);
        }
        if (maker_country_scroll_ + kMaxVisCountries < n_countries) {
            const UiRect dn_r{rail.x, rail.bottom() - 4.0f, rail.w, 10.0f};
            ui.fill(rail.x + rail.w * 0.5f - 5.0f, rail.bottom() - 3.3f, 10.0f, 1.5f, Color{220, 232, 250, 175});
            maker_country_hits_.add(dn_r, -3);
            ui.touch_first(dn_r);
        }
    }

    // 6. Center-Right 5x4 Frosted Dark-Glass Manufacturer Logo Grid
    const float grid_x = rail.right() + (touch ? 10.0f : 18.0f);
    const float grid_w = std::max(220.0f, right_safe - grid_x);
    constexpr int kCols = 5;
    constexpr int kVisRows = 4;
    const int total_rows = (int(vis.size()) + kCols - 1) / kCols;
    if (sel_vis >= 0) {
        const int sel_row = sel_vis / kCols;
        if (sel_row < maker_scroll_row_) maker_scroll_row_ = sel_row;
        if (sel_row >= maker_scroll_row_ + kVisRows) maker_scroll_row_ = sel_row - kVisRows + 1;
    }
    maker_scroll_row_ = std::clamp(maker_scroll_row_, 0, std::max(0, total_rows - kVisRows));

    const float gap_x = 7.5f, gap_y = 7.5f;
    const float cell_w = (grid_w - gap_x * float(kCols - 1)) / float(kCols);
    const float cell_h = (grid_h - gap_y * float(kVisRows - 1)) / float(kVisRows);

    for (int r_idx = 0; r_idx < kVisRows; ++r_idx) {
        const int row = maker_scroll_row_ + r_idx;
        for (int c_idx = 0; c_idx < kCols; ++c_idx) {
            const int vi = row * kCols + c_idx;
            if (vi >= int(vis.size())) break;
            const int midx = vis[static_cast<std::size_t>(vi)];
            const auto& mi = data.makers[static_cast<std::size_t>(midx)];
            const bool is_sel = (vi == sel_vis);
            const UiRect cell{grid_x + float(c_idx) * (cell_w + gap_x), grid_y + float(r_idx) * (cell_h + gap_y), cell_w, cell_h};

            if (is_sel) {
                // Soft outer ambient ice-white glow (Brand Central signature)
                draw_aa_frame(r, cell.x - 2.4f, cell.y - 2.4f, cell.w + 4.8f, cell.h + 4.8f, 8.0f, true, Color{205, 226, 255, 34});
                draw_aa_frame(r, cell.x - 1.2f, cell.y - 1.2f, cell.w + 2.4f, cell.h + 2.4f, 7.0f, true, Color{226, 240, 255, 84});
                draw_aa_fill(r, cell.x, cell.y, cell.w, cell.h, 6.0f, Color{54, 66, 84, 214});
                dspec::draw_grad_v(r, cell.x + 1.5f, cell.y + 1.5f, cell.w - 3.0f, cell.h * 0.55f,
                                   Color{255, 255, 255, 42}, Color{255, 255, 255, 0});
                draw_aa_frame(r, cell.x, cell.y, cell.w, cell.h, 6.0f, true, Color{246, 250, 255, 248});
                draw_corner_brackets(r, cell, 2.8f, 7.0f, 1.2f, Color{236, 244, 255, 224});
            } else {
                // Translucent smoked dark glass so the world map subtly shines through
                draw_aa_fill(r, cell.x, cell.y, cell.w, cell.h, 6.0f, Color{20, 26, 36, 182});
                dspec::draw_grad_v(r, cell.x + 1.0f, cell.y + 1.0f, cell.w - 2.0f, cell.h * 0.45f,
                                   Color{255, 255, 255, 13}, Color{255, 255, 255, 0});
                draw_aa_frame(r, cell.x, cell.y, cell.w, cell.h, 6.0f, false, Color{255, 255, 255, 44});
            }

            // Generously padded real manufacturer emblem (aspect-ratio preserved)
            const SDL_FRect logo_box{cell.x + cell.w * 0.14f, cell.y + cell.h * 0.13f, cell.w * 0.72f, cell.h * 0.49f};
            const bool drew_logo = draw_widget_image(app, rt, page, mi.image_path, mi.from_disk, logo_box, false, is_sel ? 255 : 235);
            const std::string lbl = maker_brand_title(mi.key);
            const float cap_lbl = dspec::font_cap(gt3r::FontFace::Body, 9.2f);
            const float lbl_y = drew_logo ? (cell.bottom() - cap_lbl - 5.5f) : (cell.y + (cell.h - cap_lbl) * 0.5f);
            dspec::font_center_in(ui, gt3r::FontFace::Body, 9.2f, cell.x + 4.0f, cell.w - 8.0f, lbl_y,
                                  dspec::font_clip(gt3r::FontFace::Body, 9.2f, lbl, cell.w - 10.0f),
                                  is_sel ? Color{252, 254, 255, 255} : Color{208, 216, 230, 230});

            maker_hits_.add(cell, midx);
            ui.touch_first(cell);
        }
    }

    // Discreet slim scrollbar on right edge of grid when > 4 rows
    if (total_rows > kVisRows) {
        const float sb_x = grid_x + grid_w + 4.5f;
        draw_aa_fill(r, sb_x, grid_y, 2.2f, grid_h, 1.1f, Color{255, 255, 255, 22});
        const float thumb_h = std::max(18.0f, grid_h * (float(kVisRows) / float(total_rows)));
        const float frac = float(maker_scroll_row_) / float(std::max(1, total_rows - kVisRows));
        draw_aa_fill(r, sb_x, grid_y + frac * (grid_h - thumb_h), 2.2f, thumb_h, 1.1f, Color{224, 234, 248, 155});
    }

    // 7. Floating Rounded Bottom Footer Bar (Colored PS Cross & Triangle Icons matching Foto 1)
    const float foot_x = touch ? sz.lower_left : hdr.x;
    const float foot_r = touch ? sz.lower_right : hdr.right();
    const float foot_w = std::max(180.0f, foot_r - foot_x);
    const UiRect foot{foot_x, foot_y, foot_w, foot_h};
    draw_aa_fill(r, foot.x, foot.y, foot.w, foot.h, 5.5f, Color{16, 21, 30, 216});
    draw_aa_frame(r, foot.x, foot.y, foot.w, foot.h, 5.5f, false, Color{255, 255, 255, 38});

    const std::string lbl_sel = dspec::tr("SELECT", "PILIH");
    const std::string lbl_back = dspec::tr("BACK", "KEMBALI");
    constexpr float p_ico = 11.5f;
    const float w_sel = p_ico + 4.5f + dspec::font_width(gt3r::FontFace::Title, 9.2f, lbl_sel);
    const float w_back = p_ico + 4.5f + dspec::font_width(gt3r::FontFace::Title, 9.2f, lbl_back);
    constexpr float p_gap = 18.0f;
    const float total_pw = w_sel + p_gap + w_back;
    const float px0 = foot.x + (foot.w - total_pw) * 0.5f;
    const float py_ico = foot.y + (foot.h - p_ico) * 0.5f;
    const float py_txt = foot.y + (foot.h - dspec::font_cap(gt3r::FontFace::Title, 9.2f)) * 0.5f;

    // Blue Cross + PILIH
    draw_brand_icon(r, icons.tex, 1, 2, SDL_FRect{px0, py_ico, p_ico, p_ico}, 255);
    dspec::font_draw(ui, gt3r::FontFace::Title, 9.2f, px0 + p_ico + 4.5f, py_txt, lbl_sel, Color{236, 242, 252, 245});

    // Green Triangle + KEMBALI (tappable back button!)
    const float bx0 = px0 + w_sel + p_gap;
    draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{bx0, py_ico, p_ico, p_ico}, 255);
    dspec::font_draw(ui, gt3r::FontFace::Title, 9.2f, bx0 + p_ico + 4.5f, py_txt, lbl_back, Color{236, 242, 252, 245});
    maker_back_btn_ = {bx0 - 6.0f, foot.y, w_back + 12.0f, foot.h};
    ui.touch_first(maker_back_btn_);
}

// ============================================================================
// 2. CarRoot — Opsi 3: Assetto Corsa EVO / ACC Paddock Telemetry (HD Garage + Real SpecDB Dyno)
// ============================================================================
DspecMenuUi::Action DspecMenuUi::update_car(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    const CarPageData data = collect_car_data(rt, app, page);

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (car_back_btn_.w > 0 && car_back_btn_.contains(a.x, a.y)) {
                if (data.in_color_mode) rt.key(menu::Key::Cancel);
                else begin_fade_nav(rt, int(menu::Key::Cancel));
                return Action::None;
            }
            if (const gt3r::HitArea* th = car_tab_hits_.at(a.x, a.y)) {
                if (th->id >= 0 && th->id <= 2) {
                    car_subtab_ = th->id;
                    if (audio::AppSound* s = app.sound()) s->menu().play("cursor");
                    return Action::None;
                }
            }
            if (!data.in_color_mode) {
                if (car_prev_btn_.w > 0 && car_prev_btn_.contains(a.x, a.y)) {
                    rt.key(menu::Key::Left);
                    return Action::None;
                }
                if (car_next_btn_.w > 0 && car_next_btn_.contains(a.x, a.y)) {
                    rt.key(menu::Key::Right);
                    return Action::None;
                }
            }
        }
        if (data.in_color_mode) {
            if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
                if (const gt3r::HitArea* ch = color_hits_.at(a.x, a.y)) {
                    const int idx = ch->id;
                    if (idx >= 0 && idx < int(data.colors.size())) {
                        const bool was = (idx == data.col_sel);
                        if (!was) {
                            const int diff = idx - data.col_sel;
                            const menu::Key step = diff > 0 ? menu::Key::Right : menu::Key::Left;
                            for (int k = 0; k < std::abs(diff); ++k) rt.key(step);
                        }
                        if (a.kind == PointerInput::Action::Kind::Click && (!a.finger || was)) {
                            rt.key(menu::Key::Accept);
                            return Action::None;
                        }
                    }
                }
            } else if (a.kind == PointerInput::Action::Kind::Back) {
                rt.key(menu::Key::Cancel);
                return Action::None;
            }
        } else {
            if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
                if (const gt3r::HitArea* h = car_hits_.at(a.x, a.y)) {
                    const int idx = h->id;
                    if (idx >= 0 && idx < int(data.cars.size())) {
                        const bool was = (idx == data.car_sel);
                        if (!was) {
                            const int diff = idx - data.car_sel;
                            const menu::Key step = diff > 0 ? menu::Key::Right : menu::Key::Left;
                            for (int k = 0; k < std::abs(diff); ++k) rt.key(step);
                        }
                        if (a.kind == PointerInput::Action::Kind::Click && (!a.finger || was)) {
                            rt.key(menu::Key::Accept);
                            return Action::None;
                        }
                    }
                }
            } else if (a.kind == PointerInput::Action::Kind::Back) {
                begin_fade_nav(rt, int(menu::Key::Cancel));
                return Action::None;
            }
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const int dv = m.vertical();
    if (dh < 0) rt.key(menu::Key::Left);
    else if (dh > 0) rt.key(menu::Key::Right);
    else if (dv < 0) rt.key(menu::Key::Left);
    else if (dv > 0) rt.key(menu::Key::Right);

    if (m.pressed(PadButton::L1)) {
        car_subtab_ = (car_subtab_ + 2) % 3;
        if (audio::AppSound* s = app.sound()) s->menu().play("cursor");
    } else if (m.pressed(PadButton::R1) || m.pressed(PadButton::Square)) {
        car_subtab_ = (car_subtab_ + 1) % 3;
        if (audio::AppSound* s = app.sound()) s->menu().play("cursor");
    } else if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        rt.key(menu::Key::Accept);
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) {
        if (data.in_color_mode) rt.key(menu::Key::Cancel);
        else begin_fade_nav(rt, int(menu::Key::Cancel));
    }
    return Action::None;
}

void DspecMenuUi::render_car(App& app, Runtime& rt, LiveWidget& page, Ui& ui, MenuCars* cars, bool dimmed_for_popup) {
    car_hits_.clear();
    color_hits_.clear();
    car_tab_hits_.clear();
    car_back_btn_ = {};
    car_prev_btn_ = {};
    car_next_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);

    const CarPageData data = collect_car_data(rt, app, page);
    const ParsedCarStats st = parse_car_stats(tooltip_of(rt, page), app.db(), data.current_car_code);
    const Tex& pbg = load_tex(paddock_bg_, dspec_art::kPaddockGarageBgPng, dspec_art::kPaddockGarageBgPng_size);
    const Tex& icons = load_tex(brand_icons_, dspec_art::kBrandCentralIconsPng, dspec_art::kBrandCentralIconsPng_size);
    const Tex& badge = load_tex(gt4_dspec_badge_, dspec_art::kGt4DspecBadgePng, dspec_art::kGt4DspecBadgePng_size);

    // 1. HD Flat-Floor Paddock Garage Backdrop with subtle camera-synced parallax
    ui.fill(0, 0, W, H, Color{10, 12, 16, 255});
    const float yaw_rad = (cars ? cars->last_car_yaw() : 0.0f) * 0.0174533f;
    const float pad_x = W * 0.022f;
    const float pad_y = H * 0.014f;
    const float par_x = std::clamp(std::sin(yaw_rad) * 7.0f, -pad_x + 1.0f, pad_x - 1.0f);
    const float par_y = std::clamp(std::cos(yaw_rad) * 1.6f, -pad_y + 0.5f, pad_y - 0.5f);
    draw_cover(r, pbg, -pad_x + par_x, -pad_y + par_y, W + pad_x * 2.0f, H + pad_y * 2.0f, 255);

    // Subtle overhead volumetric studio spotlight falloff tying the ceiling LED beams to the car bay
    draw_radial_ellipse(r, W * 0.5f + par_x * 0.5f, H * 0.34f, W * 0.30f, H * 0.36f,
                        Color{205, 222, 245, 18}, Color{205, 222, 245, 0});

    // Gentle atmospheric vignette on outer top/bottom edges so HUD & filmstrip stay crisp
    if (!dimmed_for_popup) {
        dspec::draw_grad_v(r, 0, 0, W, 48.0f, Color{6, 8, 12, 110}, Color{6, 8, 12, 0});
        dspec::draw_grad_v(r, 0, H - 104.0f, W, 104.0f, Color{6, 8, 12, 0}, Color{6, 8, 12, 212});
    }

    // 2. Render TRUE 3D y=0 Spinning Turntable + Car-Aligned 3D AO + 3D Floor Reflection + Live 3D Car!
    if (cars && data.car_face) {
        const float scale = float(Ui::kHeight) / 480.0f;
        const float x0 = (W - 640.0f * scale) * 0.5f;
        const float side = std::max(x0 / scale, 0.0f);
        cars->set_still(false);
        cars->set_page_scale(1.0f);
        cars->set_beside(side);
        cars->set_hide_stage(true);           // Composite cleanly over our flat-floor HD paddock garage
        cars->set_paddock_turntable(true);    // True 3D perspective-locked spinning turntable on y = 0!
        cars->set_paddock_reflection(0.22f);  // Real-time 3D mirrored floor reflection on the brushed turntable!
        const menu::Rect at = data.car_face->data.rect("geometry").value_or(menu::Rect{0, 0, 640, 480});
        const SDL_FRect dst{x0 + at.x * scale, at.y * scale, at.w * scale, at.h * scale};
        cars->draw(*data.car_face, rt.project(), page.name, at, dst, 1.0f);
    }

    // When SettingPopup (Driving Options) is open on top, hide CarRoot's HUD chrome cleanly
    // so only the live 3D car & dark paddock garage show behind the frosted modal!
    if (dimmed_for_popup) {
        ui.fill(0, 0, W, H, Color{5, 7, 12, 118});
        return;
    }

    // 3. AC EVO Translucent Frosted-Glass Top Header Bar (matching preview Foto 1 & 3!)
    constexpr float kTopH = 34.0f;
    dspec::draw_grad_v(r, 0, 0, W, kTopH, Color{10, 14, 22, 152}, Color{8, 11, 18, 116});
    dspec::draw_grad_v(r, 0, 0, W, 11.0f, Color{255, 255, 255, 14}, Color{255, 255, 255, 0});
    // Thin translucent glass edge across full width + smooth crimson accent glow across center-right
    ui.fill(0, kTopH, W, 0.9f, Color{255, 255, 255, 34});
    dspec::draw_grad_h(r, W * 0.14f, kTopH - 0.1f, W * 0.36f, 1.2f, Color{220, 38, 48, 0}, Color{226, 42, 52, 228});
    dspec::draw_grad_h(r, W * 0.50f, kTopH - 0.1f, W * 0.44f, 1.2f, Color{226, 42, 52, 228}, Color{220, 38, 48, 22});

    const float hdr_l = touch ? sz.top_left : (S.x + 12.0f);
    const float hdr_r = touch ? sz.top_right : (S.right() - 12.0f);

    // 3a. Left Authentic Slanted GT4 D-SPEC 7 Motorsport Badge + CAR SELECT // GARAGE / PADDOCK
    float cur_x = hdr_l;
    {
        if (badge.tex) {
            constexpr float bw = 52.0f, bh = 26.0f;
            SDL_SetTextureColorMod(badge.tex, 255, 255, 255);
            SDL_SetTextureAlphaMod(badge.tex, 255);
            const SDL_FRect bdst{cur_x, 3.5f, bw, bh};
            SDL_RenderTexture(r, badge.tex, nullptr, &bdst);
            cur_x += bw + 7.0f;
        } else {
            const float gt_w = dspec::font_width(gt3r::FontFace::Title, 15.5f, "GT");
            dspec::font_draw(ui, gt3r::FontFace::Title, 15.5f, cur_x, 5.5f, "GT", Color{248, 250, 255, 255}, true);
            dspec::font_draw(ui, gt3r::FontFace::Title, 15.5f, cur_x + gt_w, 5.5f, "4", Color{230, 42, 52, 255}, true);
            dspec::font_draw(ui, gt3r::FontFace::Title, 6.2f, cur_x + 0.5f, 22.0f, "D-SPEC 7", Color{196, 206, 222, 225});
            cur_x += gt_w + dspec::font_width(gt3r::FontFace::Title, 15.5f, "4") + 8.0f;
        }
        ui.fill(cur_x, 7.0f, 0.8f, 20.0f, Color{255, 255, 255, 44});
        cur_x += 8.0f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 6.8f, cur_x, 6.0f,
                         dspec::tr("CAR SELECT // GARAGE", "PILIH MOBIL // GARASI"), Color{154, 166, 186, 222});
        dspec::font_draw(ui, gt3r::FontFace::Title, 13.5f, cur_x, 14.5f, "PADDOCK", Color{246, 250, 255, 252});
        cur_x += std::max(dspec::font_width(gt3r::FontFace::Title, 6.8f, dspec::tr("CAR SELECT // GARAGE", "PILIH MOBIL // GARASI")),
                          dspec::font_width(gt3r::FontFace::Title, 13.5f, "PADDOCK")) + 14.0f;
    }

    // 3b. Right Top Status + 3 AC EVO Sub-Tabs (SPECIFICATIONS / CUSTOMIZATION / HISTORY)
    const int active_subtab = data.in_color_mode ? 1 : car_subtab_;
    const std::array<const char*, 3> tab_names = {{
        dspec::tr("SPECIFICATIONS", "SPESIFIKASI"),
        dspec::tr("CUSTOMIZATION", "WARNA"),
        dspec::tr("HISTORY", "DETAIL"),
    }};
    std::array<float, 3> tab_ws{};
    float tabs_total_w = 0.0f;
    constexpr float tab_gap = 10.0f;
    for (int i = 0; i < 3; ++i) {
        tab_ws[static_cast<std::size_t>(i)] = dspec::font_width(gt3r::FontFace::Title, 8.2f, tab_names[static_cast<std::size_t>(i)]);
        tabs_total_w += tab_ws[static_cast<std::size_t>(i)] + (i > 0 ? tab_gap : 0.0f);
    }
    const float tabs_x0 = hdr_r - tabs_total_w;
    {
        // Top-right counter & class status pill above sub-tabs
        if (!data.cars.empty()) {
            char cbuf[24];
            std::snprintf(cbuf, sizeof(cbuf), "%02d / %02d", data.car_sel + 1, int(data.cars.size()));
            const float cw = dspec::font_width(gt3r::FontFace::Title, 8.6f, cbuf);
            dspec::font_right(ui, gt3r::FontFace::Title, 8.6f, hdr_r, 5.2f, cbuf, Color{226, 234, 246, 235});
            // Compact class grade pill (matching "C" + telemetry bar in Foto 1)
            const char* grade = (data.category_label.find("LMP") != std::string::npos || data.category_label.find("F1") != std::string::npos) ? "S"
                              : (data.category_label.find("RAC") != std::string::npos ? "R" : "C");
            const UiRect gp{hdr_r - cw - 20.0f, 4.5f, 13.0f, 11.5f};
            draw_aa_fill(r, gp.x, gp.y, gp.w, gp.h, 2.0f, Color{234, 238, 246, 232});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 8.0f, gp.x, gp.w, gp.y + 1.4f, grade, Color{12, 16, 24, 255});
        }

        // Sub-tabs row with bright crimson active indicator sitting directly on header accent line
        float tx = tabs_x0;
        for (int i = 0; i < 3; ++i) {
            const float tw = tab_ws[static_cast<std::size_t>(i)];
            const bool act = (active_subtab == i);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.2f, tx, 21.5f, tab_names[static_cast<std::size_t>(i)],
                             act ? Color{250, 252, 255, 255} : Color{144, 156, 176, 210});
            if (act) {
                ui.fill(tx - 1.0f, kTopH - 1.2f, tw + 2.0f, 2.6f, Color{236, 46, 56, 255});
            }
            const UiRect hit{tx - 4.0f, 18.0f, tw + 8.0f, 16.0f};
            car_tab_hits_.add(hit, i);
            ui.touch_first(hit);
            tx += tw + tab_gap;
        }
    }

    // 3c. Center Car Identity: Official Crisp Maker Emblem + Maker Name + Big Car Name + Crimson Class Pill
    const std::string resolved_maker_key = !data.maker_key.empty() ? data.maker_key : st.maker_key;
    std::string maker_logo;
    bool maker_logo_disk = false;
    if (!resolved_maker_key.empty()) {
        if (const auto it = maker_logo_cache_.find(to_lower_v5(resolved_maker_key)); it != maker_logo_cache_.end()) {
            maker_logo = it->second.first;
            maker_logo_disk = it->second.second;
        }
        if (maker_logo.empty()) {
            maker_logo = find_maker_logo_vfs(app, resolved_maker_key);
            maker_logo_disk = false;
        }
    }
    if (maker_logo.empty()) {
        maker_logo = data.maker_logo_path;
        maker_logo_disk = data.maker_logo_disk;
    }

    const float center_max_r = tabs_x0 - 12.0f;
    if (center_max_r > cur_x + 60.0f) {
        float cx = cur_x;
        if (!maker_logo.empty()) {
            if (draw_widget_image(app, rt, page, maker_logo, maker_logo_disk, SDL_FRect{cx, 5.0f, 32.0f, 24.0f}, false, 255)) {
                cx += 37.0f;
            }
        }
        const std::string maker_up = !resolved_maker_key.empty() ? to_upper_v5(maker_brand_title(resolved_maker_key)) : std::string();
        std::string car_title = !data.current_car_name.empty() ? to_upper_v5(data.current_car_name) : maker_display_name(data.current_car_code);
        // Strip redundant leading maker name if we already display maker_up cleanly above it (like Foto 1: TOYOTA / GT-ONE RACE CAR...)
        if (!maker_up.empty() && car_title.size() > maker_up.size() + 2 &&
            car_title.compare(0, maker_up.size(), maker_up) == 0 && car_title[maker_up.size()] == ' ') {
            car_title = trim_v5(car_title.substr(maker_up.size() + 1));
        }

        const bool is_racing = (data.category_label.find("RAC") != std::string::npos || st.category_id == 1);
        const std::string cat_txt = data.category_label.empty() ? (is_racing ? "RACING // GT" : "PRODUCTION") : data.category_label;
        const float cat_w = dspec::font_width(gt3r::FontFace::Title, 7.6f, cat_txt) + 12.0f;
        const float avail_title = std::max(40.0f, center_max_r - cx - cat_w - 8.0f);
        const std::string clipped_title = dspec::font_clip(gt3r::FontFace::Title, 13.5f, car_title, avail_title);
        const float actual_tw = dspec::font_width(gt3r::FontFace::Title, 13.5f, clipped_title);

        if (!maker_up.empty()) {
            dspec::font_draw(ui, gt3r::FontFace::Title, 7.2f, cx, 6.0f, maker_up, Color{166, 178, 198, 226});
        }
        dspec::font_draw(ui, gt3r::FontFace::Title, 13.5f, cx, 14.5f, clipped_title, Color{250, 252, 255, 255}, true);

        const UiRect cat_pill{cx + actual_tw + 7.0f, 16.0f, cat_w, 12.0f};
        if (cat_pill.right() <= center_max_r + 2.0f) {
            draw_aa_fill(r, cat_pill.x, cat_pill.y, cat_pill.w, cat_pill.h, 2.5f,
                         is_racing ? Color{218, 38, 48, 245} : Color{38, 126, 212, 238});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 7.6f, cat_pill.x, cat_pill.w,
                                  cat_pill.y + (cat_pill.h - dspec::font_cap(gt3r::FontFace::Title, 7.6f)) * 0.5f,
                                  cat_txt, Color{255, 255, 255, 255});
        }
    }

    // Resolve active paint count & real paint name (synced across live ColScroll AND SpecDb!)
    const int live_paint_count = !data.colors.empty() ? int(data.colors.size()) : int(data.spec_paints.size());
    const int active_paint_idx = data.in_color_mode
                                     ? std::clamp(data.col_sel, 0, std::max(0, live_paint_count - 1))
                                     : std::clamp(data.active_car_color, 0, std::max(0, live_paint_count - 1));
    std::string resolved_paint_name = data.current_col_name;
    if (resolved_paint_name.empty() && active_paint_idx >= 0 && active_paint_idx < int(data.spec_paints.size())) {
        resolved_paint_name = data.spec_paints[static_cast<std::size_t>(active_paint_idx)].name;
    }

    // 4. Safe Bottom & Side Geometry (clear of D-Pad, Face Buttons, and R1/START)
    constexpr float kFootH = 20.0f;
    const float left_safe = touch ? sz.lower_left : (S.x + 26.0f);
    const float right_safe = touch ? sz.lower_right : (S.right() - 26.0f);
    const float strip_h = 56.0f;
    const float strip_y = H - kFootH - strip_h - 10.0f;

    // 5. Right Floating AC EVO Telemetry Sheet Card (Real SpecDB HP/Nm/KG/Drivetrain + Dyno Curves + Radar + Real Paint!)
    const float tel_w = touch ? 142.0f : 156.0f;
    const float tel_right = touch ? std::min(sz.upper_right, sz.lower_right) : (S.right() - 18.0f);
    const float tel_x = tel_right - tel_w;
    const float tel_y = kTopH + 10.0f;
    const float tel_h = std::min(196.0f, strip_y - tel_y - 10.0f);

    if (tel_h >= 110.0f) {
        draw_aa_fill(r, tel_x, tel_y, tel_w, tel_h, 5.5f, Color{13, 17, 24, 212});
        dspec::draw_grad_v(r, tel_x + 1.0f, tel_y + 1.0f, tel_w - 2.0f, tel_h * 0.28f,
                           Color{255, 255, 255, 10}, Color{255, 255, 255, 0});
        draw_aa_frame(r, tel_x, tel_y, tel_w, tel_h, 5.5f, false, Color{255, 255, 255, 48});

        const bool is_racing = (data.category_label.find("RAC") != std::string::npos || st.category_id == 1);
        const float pad = 9.0f;
        const float ix = tel_x + pad;
        const float iw = tel_w - pad * 2.0f;

        if (active_subtab == 2) {
            // HISTORY / ENGINEERING DETAILS TAB
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.5f, ix, tel_y + 9.0f,
                             dspec::tr("ENGINEERING SPECS", "DETAIL TEKNIS"), Color{232, 48, 58, 245});
            ui.fill(ix, tel_y + 22.0f, iw, 0.7f, Color{255, 255, 255, 28});

            auto fmt_rpm = [](int rpm) -> std::string { return rpm > 500 ? (std::to_string(rpm) + " RPM") : std::string("--"); };
            std::string pwr_ratio = "--";
            if (st.power_num > 1.0f && st.weight_num > 100.0f) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.2f KG/HP", double(st.weight_num / st.power_num));
                pwr_ratio = buf;
            }
            const std::array<std::pair<const char*, std::string>, 6> rows = {{
                {dspec::tr("PEAK POWER", "PUNCAK TENAGA"), st.power_rpm > 0 ? fmt_rpm(st.power_rpm) : st.power},
                {dspec::tr("PEAK TORQUE", "PUNCAK TORSI"), st.torque_rpm > 0 ? fmt_rpm(st.torque_rpm) : st.torque},
                {dspec::tr("REV LIMIT", "BATAS RPM"), fmt_rpm(st.rev_limit_rpm)},
                {dspec::tr("WEIGHT BAL", "DISTRIBUSI F/R"), std::to_string(st.front_weight_pct) + "% / " + std::to_string(100 - st.front_weight_pct) + "%"},
                {dspec::tr("GEARBOX", "TRANSMISI"), st.gears > 0 ? (std::to_string(st.gears) + "-SPEED") : std::string("--")},
                {dspec::tr("WEIGHT/PWR", "RASIO BOBOT"), pwr_ratio},
            }};
            float ry = tel_y + 30.0f;
            const float step = std::min(22.0f, (tel_h - 68.0f) / 6.0f);
            for (const auto& [k, v] : rows) {
                dspec::font_draw(ui, gt3r::FontFace::Title, 7.6f, ix, ry, k, Color{148, 160, 180, 220});
                dspec::font_right(ui, gt3r::FontFace::Title, 8.8f, ix + iw, ry - 0.5f, v, Color{246, 250, 255, 250});
                ui.fill(ix, ry + step - 4.0f, iw, 0.5f, Color{255, 255, 255, 18});
                ry += step;
            }
        } else if (active_subtab == 1) {
            // CUSTOMIZATION / PAINT & LIVERY PREVIEW TAB (100% Real SpecDb / Live Paint Chips!)
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.5f, ix, tel_y + 9.0f,
                             dspec::tr("FACTORY PAINTS", "WARNA PABRIKAN"), Color{232, 48, 58, 245});
            dspec::font_right(ui, gt3r::FontFace::Title, 8.2f, ix + iw, tel_y + 9.5f,
                              std::to_string(std::max<int>(1, live_paint_count)) + " " + dspec::tr("COLORS", "WARNA"),
                              Color{186, 198, 218, 225});
            ui.fill(ix, tel_y + 22.0f, iw, 0.7f, Color{255, 255, 255, 28});

            if (live_paint_count > 0) {
                constexpr int kSwCols = 4;
                const float sg = 5.0f;
                const float sw = (iw - sg * float(kSwCols - 1)) / float(kSwCols);
                const float sh = 18.0f;
                const int max_show = std::min<int>(live_paint_count, 16);
                for (int i = 0; i < max_show; ++i) {
                    const int r_i = i / kSwCols;
                    const int c_i = i % kSwCols;
                    const float sy = tel_y + 30.0f + float(r_i) * (sh + sg);
                    if (sy + sh > tel_y + tel_h - 38.0f) break;
                    const UiRect sr{ix + float(c_i) * (sw + sg), sy, sw, sh};
                    if (!data.colors.empty() && i < int(data.colors.size())) {
                        if (const LiveWidget* chip = find_first_type(*data.colors[static_cast<std::size_t>(i)], "ColorChipFace")) {
                            draw_gt_color_chip(ui, *chip, sr);
                        } else if (i < int(data.spec_paints.size())) {
                            draw_chip_words(ui, data.spec_paints[static_cast<std::size_t>(i)].chip, sr);
                        } else {
                            ui.fill(sr.x, sr.y, sr.w, sr.h, Color{150, 160, 178, 235});
                        }
                    } else if (i < int(data.spec_paints.size())) {
                        draw_chip_words(ui, data.spec_paints[static_cast<std::size_t>(i)].chip, sr);
                    }
                    const bool cur = (i == active_paint_idx);
                    ui.frame(sr.x, sr.y, sr.w, sr.h, cur ? Color{255, 255, 255, 252} : Color{255, 255, 255, 62});
                }
            } else {
                dspec::font_draw(ui, gt3r::FontFace::Body, 8.2f, ix, tel_y + 34.0f,
                                 dspec::tr("Factory Default Paint", "Warna Standar Pabrik"), Color{206, 214, 230, 226});
            }
        } else {
            // SPECIFICATIONS TAB (Exact AC EVO Paddock layout matching Foto 1!)
            const float row_h = (tel_h - 56.0f) / 5.0f; // 4 stat rows + 1 radar/slider row, leaving 50px at bottom for Livery strip
            const float graph_w = iw * 0.42f;
            const float graph_x = ix + iw - graph_w;

            auto draw_big_metric = [&](float y, const std::string& num, const char* unit, float num_em) {
                const float nw = dspec::font_width(gt3r::FontFace::Title, num_em, num);
                dspec::font_draw(ui, gt3r::FontFace::Title, num_em, ix, y, num, Color{250, 252, 255, 255});
                dspec::font_draw(ui, gt3r::FontFace::Title, 8.5f, ix + nw + 3.0f, y + (num_em - 8.5f) * 0.65f, unit, Color{166, 178, 198, 226});
            };

            float ry = tel_y + 8.0f;
            // Row 1: 764 HP + 12-Bar Dyno Equalizer
            const std::string hp_num = (st.power_num > 1.0f) ? std::to_string(int(std::lround(st.power_num))) : "--";
            draw_big_metric(ry + 1.0f, hp_num, "HP", 16.5f);
            draw_power_bars_ac(r, UiRect{graph_x, ry + 1.5f, graph_w, std::max(14.0f, row_h - 8.0f)}, st.power_bars);
            ry += row_h;
            ui.fill(ix, ry - 2.5f, iw, 0.6f, Color{255, 255, 255, 24});

            // Row 2: 720 Nm + Smooth Torque Curve
            const std::string tq_num = (st.torque_num > 1.0f) ? std::to_string(int(std::lround(st.torque_num))) : "--";
            draw_big_metric(ry + 1.0f, tq_num, "Nm", 15.0f);
            draw_torque_curve_ac(r, UiRect{graph_x, ry + 1.5f, graph_w, std::max(14.0f, row_h - 8.0f)}, st.torque_pts);
            ry += row_h;
            ui.fill(ix, ry - 2.5f, iw, 0.6f, Color{255, 255, 255, 24});

            // Row 3: 900 KG + Weight Balance Schematic
            const std::string wt_num = (st.weight_num > 100.0f) ? std::to_string(int(std::lround(st.weight_num))) : "--";
            draw_big_metric(ry + 1.0f, wt_num, "KG", 15.0f);
            draw_weight_schematic_ac(ui, UiRect{graph_x, ry + 1.5f, graph_w, std::max(14.0f, row_h - 6.0f)}, st.front_weight_pct);
            ry += row_h;
            ui.fill(ix, ry - 2.5f, iw, 0.6f, Color{255, 255, 255, 24});

            // Row 4: MR DRIVETRAIN + 4-Wheel Drivetrain Diagram
            dspec::font_draw(ui, gt3r::FontFace::Title, 15.0f, ix, ry, st.drivetrain, Color{250, 252, 255, 255});
            dspec::font_draw(ui, gt3r::FontFace::Title, 6.4f, ix, ry + 15.5f,
                             dspec::tr("DRIVETRAIN", "PENGGERAK"), Color{144, 158, 178, 215});
            draw_drivetrain_diagram_ac(ui, UiRect{graph_x, ry + 1.0f, graph_w, std::max(16.0f, row_h - 5.0f)}, st.drivetrain);
            ry += row_h;
            ui.fill(ix, ry - 2.0f, iw, 0.6f, Color{255, 255, 255, 24});

            // Row 5: Hexagon Performance Radar + 3 Horizontal Telemetry Sliders
            draw_perf_radar_and_sliders(r, ui, UiRect{ix, ry + 1.0f, iw, std::max(22.0f, row_h + 4.0f)}, st, is_racing);
        }

        // Bottom of Telemetry Card: Genuine Active Paint Swatch Bar (100% synced to live ColScroll & SpecDb!)
        const float liv_y = tel_y + tel_h - 32.0f;
        ui.fill(ix, liv_y, iw, 0.6f, Color{255, 255, 255, 26});
        const UiRect bar_r{ix, liv_y + 5.5f, iw, 9.0f};
        bool drew_chip = false;
        if (!data.colors.empty() && active_paint_idx >= 0 && active_paint_idx < int(data.colors.size())) {
            const auto& active_col = data.colors[static_cast<std::size_t>(active_paint_idx)];
            if (const LiveWidget* chip = find_first_type(*active_col, "ColorChipFace")) {
                draw_gt_color_chip(ui, *chip, bar_r);
                drew_chip = true;
            }
        }
        if (!drew_chip && active_paint_idx >= 0 && active_paint_idx < int(data.spec_paints.size())) {
            draw_chip_words(ui, data.spec_paints[static_cast<std::size_t>(active_paint_idx)].chip, bar_r);
            drew_chip = true;
        }
        if (!drew_chip) {
            // Neutral metallic titanium bar if SpecDb has no color record (never fake red/white stripes)
            dspec::draw_grad_h(r, bar_r.x, bar_r.y, bar_r.w, bar_r.h, Color{118, 126, 140, 235}, Color{156, 166, 180, 235});
        }
        ui.frame(bar_r.x, bar_r.y, bar_r.w, bar_r.h, Color{255, 255, 255, 58});

        std::string liv_lbl;
        if (!resolved_paint_name.empty()) {
            liv_lbl = std::string(dspec::tr("LIVERY: ", "WARNA: ")) + to_upper_v5(resolved_paint_name);
        } else if (live_paint_count <= 1) {
            liv_lbl = dspec::tr("LIVERY: FACTORY DEFAULT", "WARNA: STANDAR PABRIK");
        } else if (data.in_color_mode) {
            liv_lbl = std::string(dspec::tr("PAINT ", "WARNA ")) + std::to_string(active_paint_idx + 1) + " / " + std::to_string(live_paint_count);
        } else {
            liv_lbl = std::string(dspec::tr("PAINTS: ", "WARNA: ")) + std::to_string(live_paint_count) +
                      dspec::tr(" (PRESS X)", " (TEKAN X)");
        }
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.2f, ix, bar_r.bottom() + 4.5f,
                         dspec::font_clip(gt3r::FontFace::Title, 7.2f, liv_lbl, iw), Color{186, 198, 218, 226});
    }

    // 6. Bottom Strip: Paint Swatch Picker (in color mode) OR Centered AC EVO Car Filmstrip Carousel
    const float strip_avail_w = std::max(180.0f, right_safe - left_safe);

    if (data.in_color_mode && !data.colors.empty()) {
        const float bar_h = 56.0f;
        const float bar_w = std::min(strip_avail_w, 440.0f);
        const float bx = left_safe + (strip_avail_w - bar_w) * 0.5f;
        const float by = H - kFootH - bar_h - 10.0f;
        draw_aa_fill(r, bx, by, bar_w, bar_h, 5.5f, Color{12, 16, 24, 224});
        draw_aa_frame(r, bx, by, bar_w, bar_h, 5.5f, false, Color{255, 255, 255, 58});

        dspec::font_draw(ui, gt3r::FontFace::Title, 9.2f, bx + 12.0f, by + 6.5f,
                         dspec::tr("SELECT PAINT / LIVERY", "PILIH WARNA / LIVERY"), Color{234, 52, 62, 245});
        const std::string picker_name = !resolved_paint_name.empty()
                                            ? to_upper_v5(resolved_paint_name)
                                            : (live_paint_count <= 1 ? std::string(dspec::tr("FACTORY DEFAULT", "STANDAR PABRIK"))
                                                                     : (std::to_string(active_paint_idx + 1) + " / " + std::to_string(live_paint_count)));
        dspec::font_right(ui, gt3r::FontFace::Title, 9.2f, bx + bar_w - 12.0f, by + 6.5f,
                          dspec::font_clip(gt3r::FontFace::Title, 9.2f, picker_name, bar_w * 0.55f),
                          Color{248, 250, 255, 255});

        const int nc = int(data.colors.size());
        const int vis_c = std::min(nc, touch ? 9 : 12);
        const int first_c = (nc > vis_c) ? std::clamp(data.col_sel - vis_c / 2, 0, nc - vis_c) : 0;
        const float sw = 24.0f, sh = 20.0f, sg = 6.0f;
        const float tot_sw = float(vis_c) * sw + float(std::max(0, vis_c - 1)) * sg;
        float sx = bx + (bar_w - tot_sw) * 0.5f;
        const float sy = by + 24.0f;
        for (int k = 0; k < vis_c; ++k) {
            const int idx = first_c + k;
            const bool is_sel = (idx == data.col_sel);
            const UiRect sw_r{sx, sy - (is_sel ? 2.0f : 0.0f), sw, sh + (is_sel ? 4.0f : 0.0f)};
            if (const LiveWidget* chip = find_first_type(*data.colors[static_cast<std::size_t>(idx)], "ColorChipFace")) {
                draw_gt_color_chip(ui, *chip, sw_r);
            } else if (idx < int(data.spec_paints.size())) {
                draw_chip_words(ui, data.spec_paints[static_cast<std::size_t>(idx)].chip, sw_r);
            } else {
                ui.fill(sw_r.x, sw_r.y, sw_r.w, sw_r.h, Color{160, 168, 180, 255});
            }
            if (is_sel) {
                ui.frame(sw_r.x - 1.5f, sw_r.y - 1.5f, sw_r.w + 3.0f, sw_r.h + 3.0f, Color{255, 255, 255, 255});
            } else {
                ui.frame(sw_r.x, sw_r.y, sw_r.w, sw_r.h, Color{255, 255, 255, 70});
            }
            color_hits_.add(sw_r, idx);
            ui.touch_first(sw_r);
            sx += sw + sg;
        }
    } else if (!data.cars.empty()) {
        // AC EVO Bottom Car Thumbnail Filmstrip (up to 7 cards desktop / 5-6 touch, synced & centered on active car!)
        const int nc = int(data.cars.size());
        const int max_vis = touch ? (strip_avail_w > 460.0f ? 6 : 5) : 7;
        const int vis_n = std::min(max_vis, nc);
        const float arrow_pad = 16.0f;
        const float usable_w = std::max(140.0f, strip_avail_w - arrow_pad * 2.0f);
        const float cgap = 6.5f;
        const float cw = std::min(88.0f, (usable_w - cgap * float(std::max(0, vis_n - 1))) / float(std::max(1, vis_n)));
        const float ch = strip_h;
        const float tot_w = float(vis_n) * cw + float(std::max(0, vis_n - 1)) * cgap;
        const float cx0 = left_safe + (strip_avail_w - tot_w) * 0.5f;
        const float cy0 = strip_y;
        const int first_i = (nc > vis_n) ? std::clamp(data.car_sel - vis_n / 2, 0, nc - vis_n) : 0;

        // Clickable left / right carousel chevrons
        draw_chevron_l(r, cx0 - 9.5f, cy0 + ch * 0.5f, 4.5f, Color{216, 224, 238, 210});
        draw_chevron_r(r, cx0 + tot_w + 9.5f, cy0 + ch * 0.5f, 4.5f, Color{216, 224, 238, 210});
        car_prev_btn_ = {cx0 - 18.0f, cy0, 18.0f, ch};
        car_next_btn_ = {cx0 + tot_w, cy0, 18.0f, ch};
        ui.touch_first(car_prev_btn_);
        ui.touch_first(car_next_btn_);

        for (int k = 0; k < vis_n && first_i + k < nc; ++k) {
            const int idx = first_i + k;
            const bool is_sel = (idx == data.car_sel);
            const auto& ci = data.cars[static_cast<std::size_t>(idx)];
            const float lift = is_sel ? 4.0f : 0.0f;
            const UiRect card{cx0 + float(k) * (cw + cgap), cy0 - lift, cw, ch + lift};

            if (is_sel) {
                // Signature AC EVO crimson outer glow + bright white card frame + top-left red corner triangle
                draw_aa_frame(r, card.x - 2.6f, card.y - 2.6f, card.w + 5.2f, card.h + 5.2f, 6.5f, true, Color{226, 44, 54, 62});
                draw_aa_frame(r, card.x - 1.3f, card.y - 1.3f, card.w + 2.6f, card.h + 2.6f, 5.5f, true, Color{234, 54, 62, 138});
                draw_aa_fill(r, card.x, card.y, card.w, card.h, 4.5f, Color{36, 42, 54, 236});
                dspec::draw_grad_v(r, card.x + 1.0f, card.y + 1.0f, card.w - 2.0f, card.h * 0.50f,
                                   Color{255, 255, 255, 28}, Color{255, 255, 255, 0});
            } else {
                draw_aa_fill(r, card.x, card.y, card.w, card.h, 4.5f, Color{16, 20, 28, 204});
            }

            const SDL_FRect img_r{card.x + 4.0f, card.y + 4.0f, card.w - 8.0f, card.h - (is_sel ? 14.0f : 8.0f)};
            draw_car_thumb(app, rt, page, ci.car_code, ci.image_path, ci.from_disk, img_r);

            if (is_sel) {
                draw_corner_tri(r, card.x + 1.0f, card.y + 1.0f, 10.5f, Color{226, 44, 54, 248});
                draw_aa_frame(r, card.x, card.y, card.w, card.h, 4.5f, true, Color{248, 250, 255, 252});
                const std::string tag_txt = dspec::tr("SELECTED", "TERPILIH");
                const float tw = std::min(card.w - 8.0f, dspec::font_width(gt3r::FontFace::Title, 7.2f, tag_txt) + 10.0f);
                const UiRect tag{card.right() - tw - 3.0f, card.bottom() - 11.5f, tw, 9.5f};
                draw_aa_fill(r, tag.x, tag.y, tag.w, tag.h, 2.0f, Color{246, 248, 252, 248});
                dspec::font_center_in(ui, gt3r::FontFace::Title, 7.2f, tag.x, tag.w,
                                      tag.y + (tag.h - dspec::font_cap(gt3r::FontFace::Title, 7.2f)) * 0.5f,
                                      tag_txt, Color{12, 16, 24, 255});
            } else {
                draw_aa_frame(r, card.x, card.y, card.w, card.h, 4.5f, false, Color{255, 255, 255, 42});
            }
            car_hits_.add(card, idx);
            ui.touch_first(card);
        }
    }

    // 7. Bottom Footer Bar with Colored PlayStation Icons (matching Foto 1!)
    {
        const float foot_y = H - kFootH;
        ui.fill(0, foot_y, W, kFootH, Color{9, 11, 16, 212});
        ui.fill(0, foot_y, W, 0.8f, Color{255, 255, 255, 34});

        const std::string lbl_ok = data.in_color_mode ? dspec::tr("CONFIRM PAINT", "PILIH WARNA") : dspec::tr("CONFIRM", "PILIH MOBIL");
        const std::string lbl_back = data.in_color_mode ? dspec::tr("BACK TO CARS", "KEMBALI") : dspec::tr("BACK", "KEMBALI");
        const std::string lbl_tab = dspec::tr("TELEMETRY TAB", "GANTI TAB");

        constexpr float p_ico = 11.0f;
        const float py_ico = foot_y + (kFootH - p_ico) * 0.5f;
        const float py_txt = foot_y + (kFootH - dspec::font_cap(gt3r::FontFace::Title, 8.8f)) * 0.5f;

        const float w_ok = p_ico + 4.0f + dspec::font_width(gt3r::FontFace::Title, 8.8f, lbl_ok);
        const float w_back = p_ico + 4.0f + dspec::font_width(gt3r::FontFace::Title, 8.8f, lbl_back);
        const float w_tab = p_ico + 4.0f + dspec::font_width(gt3r::FontFace::Title, 8.8f, lbl_tab);

        if (touch) {
            // Centered strictly inside safe bottom zone on touch phones (clear of D-Pad & Face Buttons)
            const float gap = 14.0f;
            const float tot = w_ok + gap + w_back;
            float px = left_safe + (strip_avail_w - tot) * 0.5f;
            draw_brand_icon(r, icons.tex, 1, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 255);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.8f, px + p_ico + 4.0f, py_txt, lbl_ok, Color{234, 240, 250, 245});
            px += w_ok + gap;
            draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 255);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.8f, px + p_ico + 4.0f, py_txt, lbl_back, Color{234, 240, 250, 245});
            car_back_btn_ = {px - 6.0f, foot_y, w_back + 12.0f, kFootH};
            ui.touch_first(car_back_btn_);
        } else {
            // Split left/right layout matching Foto 1 on desktop / gamepad
            float px = S.x + 16.0f;
            draw_brand_icon(r, icons.tex, 1, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 255);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.8f, px + p_ico + 4.0f, py_txt, lbl_ok, Color{234, 240, 250, 245});
            px += w_ok + 16.0f;
            draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 255);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.8f, px + p_ico + 4.0f, py_txt, lbl_back, Color{234, 240, 250, 245});
            car_back_btn_ = {px - 6.0f, foot_y, w_back + 12.0f, kFootH};
            ui.touch_first(car_back_btn_);

            const float rx = S.right() - 16.0f - w_tab;
            draw_brand_icon(r, icons.tex, 4, 2, SDL_FRect{rx, py_ico, p_ico, p_ico}, 255);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.8f, rx + p_ico + 4.0f, py_txt, lbl_tab, Color{216, 224, 238, 235});
        }
    }
}

// ============================================================================
// 3. SettingPopup (Driving Options) — Opsi A: Centered GT7 Frosted Glass Modal
// ============================================================================
DspecMenuUi::Action DspecMenuUi::update_setting_popup(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    const auto rows = collect_popup_rows(rt, page);

    auto find_focused_row = [&](const LiveWidget* f) -> int {
        if (!f) return -1;
        for (size_t i = 0; i < rows.size(); ++i) {
            for (const LiveWidget* up = f; up; up = up->parent_widget()) {
                if (up == rows[i].widget.get()) return int(i);
                if (up == &page) break;
            }
        }
        return -1;
    };

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (popup_cancel_btn_.w > 0 && popup_cancel_btn_.contains(a.x, a.y)) {
                rt.key(menu::Key::Cancel);
                return Action::None;
            }
            if (popup_ok_btn_.w > 0 && popup_ok_btn_.contains(a.x, a.y)) {
                for (const auto& row : rows) {
                    if (row.is_ok) {
                        rt.set_focus(page, row.widget);
                        begin_fade_nav(rt, int(menu::Key::Accept));
                        return Action::None;
                    }
                }
                begin_fade_nav(rt, int(menu::Key::Accept));
                return Action::None;
            }
            if (const gt3r::HitArea* lh = popup_left_hits_.at(a.x, a.y)) {
                if (lh->id >= 0 && lh->id < int(rows.size())) {
                    const auto& row = rows[static_cast<std::size_t>(lh->id)];
                    if (!row.is_ok && row.widget) {
                        const bool is_slider = row.widget->is("SliderBar") || row.widget->is("ScaleBar");
                        cycle_popup_widget(rt, page, *row.widget, -1, !is_slider);
                    }
                    return Action::None;
                }
            }
            if (const gt3r::HitArea* rh = popup_right_hits_.at(a.x, a.y)) {
                if (rh->id >= 0 && rh->id < int(rows.size())) {
                    const auto& row = rows[static_cast<std::size_t>(rh->id)];
                    if (!row.is_ok && row.widget) {
                        const bool is_slider = row.widget->is("SliderBar") || row.widget->is("ScaleBar");
                        cycle_popup_widget(rt, page, *row.widget, +1, !is_slider);
                    }
                    return Action::None;
                }
            }
            if (const gt3r::HitArea* rowh = popup_row_hits_.at(a.x, a.y)) {
                if (rowh->id >= 0 && rowh->id < int(rows.size())) {
                    const auto& row = rows[static_cast<std::size_t>(rowh->id)];
                    const int cur_i = find_focused_row(rt.focused());
                    const bool was = (cur_i == rowh->id);
                    if (row.is_ok) {
                        rt.set_focus(page, row.widget);
                        begin_fade_nav(rt, int(menu::Key::Accept));
                    } else if (row.widget) {
                        // Tapping an already-focused row OR tapping the right selector half cycles right away!
                        const bool on_val_half = (a.x >= rowh->r.x + rowh->r.w * 0.50f);
                        if (was || on_val_half) {
                            cycle_popup_widget(rt, page, *row.widget, +1, true);
                        } else {
                            rt.set_focus(page, row.widget);
                            rt.navigate_sound(page);
                        }
                    }
                    return Action::None;
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            rt.key(menu::Key::Cancel);
            return Action::None;
        }
    }

    if (!ready) return Action::None;
    const int dv = m.vertical();
    const int dh = m.horizontal();

    int cur = find_focused_row(rt.focused());
    if (cur < 0 && !rows.empty()) {
        cur = 0;
        rt.set_focus(page, rows[0].widget);
    }

    if (dv != 0 && !rows.empty()) {
        const int next = std::clamp(cur + dv, 0, int(rows.size()) - 1);
        if (next != cur) {
            rt.set_focus(page, rows[static_cast<std::size_t>(next)].widget);
            rt.navigate_sound(page);
            cur = next;
        }
    }

    if (dh != 0 && cur >= 0 && cur < int(rows.size())) {
        const auto& row = rows[static_cast<std::size_t>(cur)];
        if (!row.is_ok && row.widget) {
            const bool is_slider = row.widget->is("SliderBar") || row.widget->is("ScaleBar");
            cycle_popup_widget(rt, page, *row.widget, dh, !is_slider);
        }
    }

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        if (cur >= 0 && cur < int(rows.size())) {
            const auto& row = rows[static_cast<std::size_t>(cur)];
            if (row.is_ok) {
                rt.set_focus(page, row.widget);
                begin_fade_nav(rt, int(menu::Key::Accept));
            } else if (m.pressed(PadButton::Start)) {
                // Pressing Start jumps straight to OK & starts race
                for (const auto& r0 : rows) {
                    if (r0.is_ok) {
                        rt.set_focus(page, r0.widget);
                        break;
                    }
                }
                begin_fade_nav(rt, int(menu::Key::Accept));
            } else if (row.widget) {
                // Pressing Cross on an option row cycles cleanly through its values (wrapping at end)
                cycle_popup_widget(rt, page, *row.widget, +1, true);
            }
        }
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) {
        rt.key(menu::Key::Cancel);
    }
    return Action::None;
}

void DspecMenuUi::render_setting_popup(App& app, Runtime& rt, LiveWidget& page, Ui& ui, MenuCars* cars) {
    popup_row_hits_.clear();
    popup_left_hits_.clear();
    popup_right_hits_.clear();
    popup_ok_btn_ = {};
    popup_cancel_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);
    const Tex& icons = load_tex(brand_icons_, dspec_art::kBrandCentralIconsPng, dspec_art::kBrandCentralIconsPng_size);

    // 1. Render clean live 3D CarRoot + paddock garage behind modal (CarRoot HUD chrome hidden!)
    bool drew_bg = false;
    for (const auto& p : rt.open_pages()) {
        if (p && p->name == "CarRoot") {
            render_car(app, rt, *p, ui, cars, true);
            drew_bg = true;
            break;
        }
    }
    if (!drew_bg) {
        ui.fill(0, 0, W, H, Color{8, 10, 15, 255});
    }

    const auto rows = collect_popup_rows(rt, page);
    const LiveWidget* foc = rt.focused();
    int foc_idx = -1;
    if (foc) {
        for (size_t i = 0; i < rows.size(); ++i) {
            for (const LiveWidget* up = foc; up; up = up->parent_widget()) {
                if (up == rows[i].widget.get()) {
                    foc_idx = int(i);
                    break;
                }
                if (up == &page) break;
            }
            if (foc_idx >= 0) break;
        }
    }
    if (foc_idx < 0 && !rows.empty()) foc_idx = 0;

    std::vector<int> opt_indices;
    int ok_idx = -1;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].is_ok) ok_idx = int(i);
        else opt_indices.push_back(int(i));
    }

    // 2. Centered Translucent Frosted Dark-Glass Modal Card (safe from touch D-Pad & Face Buttons!)
    const float safe_w = touch ? std::max(260.0f, sz.lower_right - sz.lower_left + 44.0f) : (W - 96.0f);
    const float modal_w = std::min(316.0f, safe_w);
    const int n_opts = int(opt_indices.size());
    const float row_h = (n_opts > 5) ? 23.0f : 26.0f;
    const float row_gap = (n_opts > 5) ? 4.5f : 6.0f;
    const float hdr_h = 54.0f;
    const float foot_h = 62.0f;
    const float modal_h = hdr_h + float(n_opts) * (row_h + row_gap) + foot_h;
    const float mx = (W - modal_w) * 0.5f;
    const float my = std::max(14.0f, (H - modal_h) * 0.5f);

    // Multi-layer soft elevation shadow + frosted obsidian translucent card + subtle top glass highlight
    draw_aa_fill(r, mx + 2.0f, my + 8.0f, modal_w, modal_h, 9.5f, Color{0, 0, 0, 128});
    draw_aa_fill(r, mx, my, modal_w, modal_h, 8.5f, Color{18, 22, 31, 212});
    dspec::draw_grad_v(r, mx + 1.0f, my + 1.0f, modal_w - 2.0f, modal_h * 0.34f,
                       Color{255, 255, 255, 16}, Color{255, 255, 255, 0});
    draw_aa_frame(r, mx, my, modal_w, modal_h, 8.5f, false, Color{255, 255, 255, 64});

    // Header: Centered HiDPI Barlow "OPSI MENGEMUDI" + Car Full Name + Official Maker Emblem
    const std::string title_txt = dspec::tr("DRIVING OPTIONS", "OPSI MENGEMUDI");
    dspec::font_center_in(ui, gt3r::FontFace::Title, 16.5f, mx, modal_w, my + 12.0f, title_txt, Color{250, 252, 255, 255});

    const std::string car_code = rt.vm().lookup("ArcadeProject::CarRoot::current_car").as_string();
    const std::string maker_key = rt.vm().lookup("ArcadeProject::CarRoot::current_maker").as_string();
    std::string car_disp = maker_display_name(car_code);
    if (db::SpecDb* db = app.db(); db && !car_code.empty()) {
        for (const db::CarEntry& ce : db->cars()) {
            if (ce.label == car_code && !ce.name.empty()) {
                car_disp = ce.name;
                break;
            }
        }
    }
    std::string maker_logo;
    bool maker_logo_disk = false;
    if (!maker_key.empty()) {
        if (const auto it = maker_logo_cache_.find(to_lower_v5(maker_key)); it != maker_logo_cache_.end()) {
            maker_logo = it->second.first;
            maker_logo_disk = it->second.second;
        }
        if (maker_logo.empty()) maker_logo = find_maker_logo_vfs(app, maker_key);
    }
    if (!car_disp.empty()) {
        const float badge_w = !maker_logo.empty() ? 18.0f : 0.0f;
        const float badge_gap = !maker_logo.empty() ? 5.0f : 0.0f;
        const std::string clipped_car = dspec::font_clip(gt3r::FontFace::Body, 9.5f, car_disp, modal_w - 40.0f - badge_w - badge_gap);
        const float tw = dspec::font_width(gt3r::FontFace::Body, 9.5f, clipped_car);
        const float sx = mx + (modal_w - (tw + badge_gap + badge_w)) * 0.5f;
        dspec::font_draw(ui, gt3r::FontFace::Body, 9.5f, sx, my + 32.5f, clipped_car, Color{196, 206, 224, 232});
        if (!maker_logo.empty()) {
            draw_widget_image(app, rt, page, maker_logo, maker_logo_disk,
                              SDL_FRect{sx + tw + badge_gap, my + 31.5f, badge_w, 12.0f}, false, 240);
        }
    }
    ui.fill(mx + 18.0f, my + 48.0f, modal_w - 36.0f, 0.7f, Color{255, 255, 255, 32});

    // 3. Option Rows: Crisp Vector Icon + HiDPI Label + < VALUE > Selector Pills
    float ry = my + hdr_h;
    const float pad_x = 18.0f;
    for (int oi : opt_indices) {
        const auto& row = rows[static_cast<std::size_t>(oi)];
        const bool is_sel = (foc_idx == oi);
        const UiRect rr{mx + pad_x, ry, modal_w - pad_x * 2.0f, row_h};
        if (is_sel) {
            draw_aa_frame(r, rr.x - 1.5f, rr.y - 1.5f, rr.w + 3.0f, rr.h + 3.0f, 6.5f, true, Color{255, 255, 255, 64});
            draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 5.5f, Color{242, 246, 252, 250});
        } else {
            draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 5.5f, Color{255, 255, 255, 16});
            draw_aa_frame(r, rr.x, rr.y, rr.w, rr.h, 5.5f, false, Color{255, 255, 255, 36});
        }

        const Color fg = is_sel ? Color{14, 18, 26, 255} : Color{226, 234, 246, 238};
        const Color val_fg = is_sel ? Color{12, 16, 24, 255} : Color{246, 250, 255, 252};
        const Color chev_fg = is_sel ? Color{22, 28, 38, 235} : Color{186, 198, 218, 210};

        // Crisp tinted 4x-supersampled option icon
        const float ico_sz = 13.0f;
        const float ico_x = rr.x + 9.5f;
        const float ico_y = rr.y + (rr.h - ico_sz) * 0.5f;
        draw_brand_icon_tinted(r, icons.tex, popup_icon_atlas_col(row.icon), 2, SDL_FRect{ico_x, ico_y, ico_sz, ico_sz}, fg);

        // HiDPI Barlow row label
        const float lbl_y = rr.y + (rr.h - dspec::font_cap(gt3r::FontFace::Title, 10.2f)) * 0.5f;
        const float val_zone_w = std::min(132.0f, rr.w * 0.46f);
        const float lbl_max_w = std::max(50.0f, rr.w - val_zone_w - 30.0f);
        dspec::font_draw(ui, gt3r::FontFace::Title, 10.2f, ico_x + ico_sz + 7.5f, lbl_y,
                         dspec::font_clip(gt3r::FontFace::Title, 10.2f, to_upper_v5(row.label), lbl_max_w), fg);

        // Right selector zone: <  VALUE  >
        const float arrow_w = 22.0f;
        const UiRect left_hit{rr.right() - val_zone_w, rr.y, arrow_w, rr.h};
        const UiRect right_hit{rr.right() - arrow_w, rr.y, arrow_w, rr.h};
        draw_chevron_l(r, left_hit.x + arrow_w * 0.5f, rr.y + rr.h * 0.5f, 3.4f, chev_fg);
        draw_chevron_r(r, right_hit.x + arrow_w * 0.5f, rr.y + rr.h * 0.5f, 3.4f, chev_fg);

        const float val_x = left_hit.right();
        const float val_w = std::max(20.0f, right_hit.x - val_x);
        const float val_y = rr.y + (rr.h - dspec::font_cap(gt3r::FontFace::Title, 10.4f)) * 0.5f;
        dspec::font_center_in(ui, gt3r::FontFace::Title, 10.4f, val_x, val_w, val_y,
                              dspec::font_clip(gt3r::FontFace::Title, 10.4f, row.value, val_w - 2.0f), val_fg);

        popup_left_hits_.add(left_hit, oi);
        popup_right_hits_.add(right_hit, oi);
        popup_row_hits_.add(rr, oi);
        ui.touch_first(rr);
        ry += row_h + row_gap;
    }

    // 4. Primary Solid White CTA Button: ▶ MULAI BALAPAN / OK
    const bool ok_sel = (ok_idx >= 0 && foc_idx == ok_idx);
    popup_ok_btn_ = {mx + pad_x, ry + 7.0f, modal_w - pad_x * 2.0f, 27.0f};
    if (ok_sel) {
        draw_aa_frame(r, popup_ok_btn_.x - 2.0f, popup_ok_btn_.y - 2.0f, popup_ok_btn_.w + 4.0f, popup_ok_btn_.h + 4.0f,
                      7.0f, true, Color{255, 255, 255, 118});
        draw_aa_fill(r, popup_ok_btn_.x, popup_ok_btn_.y, popup_ok_btn_.w, popup_ok_btn_.h, 5.5f, Color{252, 254, 255, 255});
    } else {
        draw_aa_fill(r, popup_ok_btn_.x, popup_ok_btn_.y, popup_ok_btn_.w, popup_ok_btn_.h, 5.5f, Color{240, 244, 250, 238});
    }
    const std::string ok_lbl = dspec::tr("START RACE / OK", "MULAI BALAPAN / OK");
    const float play_sz = 10.5f;
    const float ok_tw = dspec::font_width(gt3r::FontFace::Title, 11.0f, ok_lbl);
    const float ok_tot = play_sz + 6.0f + ok_tw;
    const float ok_x0 = popup_ok_btn_.x + (popup_ok_btn_.w - ok_tot) * 0.5f;
    draw_brand_icon_tinted(r, icons.tex, 11, 2,
                           SDL_FRect{ok_x0, popup_ok_btn_.y + (popup_ok_btn_.h - play_sz) * 0.5f, play_sz, play_sz},
                           Color{12, 16, 24, 255});
    dspec::font_draw(ui, gt3r::FontFace::Title, 11.0f, ok_x0 + play_sz + 6.0f,
                     popup_ok_btn_.y + (popup_ok_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 11.0f)) * 0.5f,
                     ok_lbl, Color{12, 16, 24, 255});
    ui.touch_first(popup_ok_btn_);

    // 5. Subtle Cancel Hint with Colored Green Triangle Icon directly beneath OK
    const std::string can_lbl = dspec::tr("CANCEL / BACK", "BATAL / KEMBALI");
    const float can_ico = 10.5f;
    const float can_tw = dspec::font_width(gt3r::FontFace::Title, 8.6f, can_lbl);
    const float can_tot = can_ico + 5.0f + can_tw;
    const float can_y = popup_ok_btn_.bottom() + 6.0f;
    const float can_x0 = mx + (modal_w - can_tot) * 0.5f;
    popup_cancel_btn_ = {can_x0 - 12.0f, can_y - 2.0f, can_tot + 24.0f, 16.0f};
    draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{can_x0, can_y + 1.0f, can_ico, can_ico}, 240);
    dspec::font_draw(ui, gt3r::FontFace::Title, 8.6f, can_x0 + can_ico + 5.0f,
                     can_y + (12.0f - dspec::font_cap(gt3r::FontFace::Title, 8.6f)) * 0.5f,
                     can_lbl, Color{176, 188, 208, 224});
    ui.touch_first(popup_cancel_btn_);
}

// ============================================================================
// 4. QuickGrid (Pre-Race Starting Grid) — Opsi B: F1 Broadcast Grid
// ============================================================================
namespace {

struct QuickButton {
    std::shared_ptr<LiveWidget> widget;
    std::string key;
    std::string label;
    bool is_start = false;
    bool is_exit = false;
};

std::vector<QuickButton> collect_quick_buttons(Runtime& rt, LiveWidget& page) {
    std::vector<QuickButton> out;
    const auto cands = menu::focus_candidates(page, false);
    for (const auto& c : cands) {
        if (!c.widget || !c.widget->visible()) continue;
        const std::string nl = to_lower_v5(c.widget->name);
        QuickButton qb;
        qb.widget = c.widget;
        qb.key = c.widget->name;
        if (nl == "start" || nl.find("aspec") != std::string::npos || nl == "race") {
            qb.label = dspec::tr("START RACE (A-SPEC)", "MULAI A-SPEC");
            qb.is_start = true;
        } else if (nl.find("bspec") != std::string::npos || nl.find("spectator") != std::string::npos) {
            qb.label = "B-SPEC";
        } else if (nl.find("tune") != std::string::npos || nl.find("setting") != std::string::npos) {
            qb.label = dspec::tr("SETUP / TUNE", "QUICK TUNE");
        } else if (nl.find("option") != std::string::npos) {
            qb.label = dspec::tr("OPTIONS", "OPSI");
        } else if (nl.find("replay") != std::string::npos) {
            qb.label = "REPLAY";
        } else if (nl.find("save") != std::string::npos) {
            qb.label = dspec::tr("SAVE", "SIMPAN");
        } else if (nl.find("exit") != std::string::npos || nl.find("quit") != std::string::npos) {
            qb.label = dspec::tr("EXIT", "KELUAR");
            qb.is_exit = true;
        } else {
            qb.label = to_upper_v5(trim_v5(widget_text_v5(rt, &page, c.widget.get())));
            if (qb.label.empty()) qb.label = maker_display_name(c.widget->name);
        }
        out.push_back(std::move(qb));
    }
    return out;
}

} // namespace

DspecMenuUi::Action DspecMenuUi::update_quick_grid(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    const auto btns = collect_quick_buttons(rt, page);

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (const gt3r::HitArea* h = quick_btn_hits_.at(a.x, a.y)) {
                if (h->id >= 0 && h->id < int(btns.size())) {
                    const auto& target = btns[static_cast<std::size_t>(h->id)].widget;
                    const bool was = (rt.focused() == target.get());
                    if (!was) {
                        rt.set_focus(page, target);
                        rt.navigate_sound(page);
                    }
                    if (a.kind == PointerInput::Action::Kind::Click && (!a.finger || was)) {
                        rt.key(menu::Key::Accept);
                        return Action::None;
                    }
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            rt.key(menu::Key::Cancel);
            return Action::None;
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const LiveWidget* foc = rt.focused();
    if (dh != 0 && !btns.empty()) {
        int cur = 0;
        for (size_t i = 0; i < btns.size(); ++i)
            if (foc == btns[i].widget.get()) cur = int(i);
        const int next = std::clamp(cur + dh, 0, int(btns.size()) - 1);
        if (next != cur) {
            rt.set_focus(page, btns[static_cast<std::size_t>(next)].widget);
            rt.navigate_sound(page);
        }
    }
    if (m.pressed(PadButton::L1)) rt.key(menu::Key::L1);
    else if (m.pressed(PadButton::R1)) rt.key(menu::Key::R1);
    if (m.vertical() < 0) rt.key(menu::Key::Up);
    else if (m.vertical() > 0) rt.key(menu::Key::Down);

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        rt.key(menu::Key::Accept);
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) {
        rt.key(menu::Key::Cancel);
    }
    return Action::None;
}

void DspecMenuUi::render_quick_grid(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    quick_btn_hits_.clear();
    quick_prev_rows_btn_ = {};
    quick_next_rows_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);
    const Tex& icons = load_tex(brand_icons_, dspec_art::kBrandCentralIconsPng, dspec_art::kBrandCentralIconsPng_size);
    const Tex& badge = load_tex(gt4_dspec_badge_, dspec_art::kGt4DspecBadgePng, dspec_art::kGt4DspecBadgePng_size);

    // Subtle atmospheric framing vignette over the live 3D track camera behind
    dspec::draw_grad_v(r, 0, 0, W, 56.0f, Color{6, 8, 12, 148}, Color{6, 8, 12, 0});
    dspec::draw_grad_v(r, 0, H - 72.0f, W, 72.0f, Color{6, 8, 12, 0}, Color{6, 8, 12, 198});

    // 1. Top-Left Slanted F1 Broadcast Banner (exact preview geometry, clear of SEL & L1!)
    const menu::QuickWork& qw = menu::quick_work(rt.game());
    const std::string course_label = !qw.course_label.empty() ? qw.course_label : rt.game().race.course;
    const std::string course_name = resolve_course_name(app, rt, page, course_label, nullptr);
    const float course_len_m = resolve_course_length(app, rt, course_label);
    const int laps = qw.get("Laps") > 0 ? int(qw.get("Laps")) : std::max(1, rt.game().race.laps);
    const std::string course_cc = course_country_code(course_label, course_name);

    {
        const float ban_y = 6.0f;
        const float shield_h = 30.0f;
        const float title_h = 21.0f;
        const float sub_h = 13.0f;
        const float slant_s = 10.5f;   // Forward slant of badge shield right seam
        const float slant_t = 8.0f;    // Forward slant of title bar right edge
        const float slant_u = 4.5f;    // Forward slant of hanging sub-banner right edge

        const float shield_top_r = 74.0f;
        const float shield_bot_r = shield_top_r - slant_s; // ~63.5px
        const float seam_mid_x = shield_top_r - slant_s * (title_h / shield_h); // ~66.6px

        const std::string pre_lbl = "STARTING GRID";
        const std::string sep_lbl = " // ";
        const std::string cir_lbl = to_upper_v5(course_name.empty() ? "CIRCUIT" : course_name);
        const float w_pre = dspec::font_width(gt3r::FontFace::Title, 11.8f, pre_lbl);
        const float w_sep = dspec::font_width(gt3r::FontFace::Title, 11.8f, sep_lbl);
        const float max_title_r = touch ? (W * 0.40f - 6.0f) : (W * 0.54f);
        const float title_tx = shield_top_r + 9.0f;
        const float avail_cir = std::max(44.0f, max_title_r - title_tx - w_pre - w_sep - 14.0f);
        const std::string clipped_cir = dspec::font_clip(gt3r::FontFace::Title, 11.8f, cir_lbl, avail_cir);
        const float w_cir = dspec::font_width(gt3r::FontFace::Title, 11.8f, clipped_cir);
        const float title_top_r = std::min(max_title_r, title_tx + w_pre + w_sep + w_cir + 18.0f);
        const float title_bot_r = title_top_r - slant_t;

        // 1a. Hanging Slanted Sub-Banner ([Flag] SINGLE RACE • X LAPS) tucked under title bar & clear of SEL
        const std::string mode_txt = dspec::tr("SINGLE RACE", "BALAP TUNGGAL");
        const std::string lap_txt = std::to_string(laps) + " " + (laps > 1 ? dspec::tr("LAPS", "LAP") : "LAP");
        const float sub_y0 = ban_y + title_h;
        const float sub_y1 = sub_y0 + sub_h;
        const float sub_l_top = seam_mid_x + 1.0f;
        const float sub_l_bot = shield_bot_r - 1.5f;
        const float flag_w = 13.5f, flag_h = 9.0f;
        const float sub_content_w = flag_w + 5.5f + dspec::font_width(gt3r::FontFace::Title, 7.6f, mode_txt) +
                                    10.0f + dspec::font_width(gt3r::FontFace::Title, 7.6f, lap_txt);
        const float sub_r_top = sub_l_top + sub_content_w + 18.0f;
        const float sub_r_bot = sub_r_top - slant_u;

        draw_slanted_quad_v(r, sub_l_top, sub_r_top, sub_l_bot, sub_r_bot, sub_y0, sub_y1,
                            Color{26, 32, 42, 224}, Color{16, 20, 28, 228});
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 255, 255, 255, 44);
        SDL_RenderLine(r, sub_l_bot, sub_y1, sub_r_bot, sub_y1);
        SDL_RenderLine(r, sub_r_top, sub_y0, sub_r_bot, sub_y1);

        float sx = sub_l_top + 6.0f;
        draw_brand_icon(r, icons.tex, brand_flag_col(course_cc), 1,
                        SDL_FRect{sx, sub_y0 + (sub_h - flag_h) * 0.5f, flag_w, flag_h}, 250);
        sx += flag_w + 5.0f;
        const float sub_ty = sub_y0 + (sub_h - dspec::font_cap(gt3r::FontFace::Title, 7.6f)) * 0.5f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.6f, sx, sub_ty, mode_txt, Color{226, 234, 246, 242});
        sx += dspec::font_width(gt3r::FontFace::Title, 7.6f, mode_txt) + 5.0f;
        ui.fill_circle(sx, sub_y0 + sub_h * 0.5f, 1.15f, Color{166, 178, 198, 210});
        sx += 5.0f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.6f, sx, sub_ty, lap_txt, Color{226, 234, 246, 242});

        // 1b. Right Slanted Title Bar (STARTING GRID // CIRCUIT)
        draw_slanted_quad_v(r, shield_top_r, title_top_r, seam_mid_x, title_bot_r, ban_y, ban_y + title_h,
                            Color{22, 27, 36, 242}, Color{11, 14, 20, 246});
        SDL_SetRenderDrawColor(r, 255, 255, 255, 48);
        SDL_RenderLine(r, seam_mid_x, ban_y + title_h, title_bot_r, ban_y + title_h);
        SDL_RenderLine(r, title_top_r, ban_y, title_bot_r, ban_y + title_h);

        const float title_ty = ban_y + 1.5f + (title_h - dspec::font_cap(gt3r::FontFace::Title, 11.8f)) * 0.5f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx, title_ty, pre_lbl, Color{250, 252, 255, 255});
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx + w_pre, title_ty, sep_lbl, Color{138, 150, 170, 226});
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx + w_pre + w_sep, title_ty, clipped_cir, Color{250, 252, 255, 255});

        // 1c. Left Dark Slanted Badge Shield (GT4 D-SPEC 7)
        draw_slanted_quad_v(r, 0.0f, shield_top_r, 0.0f, shield_bot_r, ban_y, ban_y + shield_h,
                            Color{26, 32, 42, 246}, Color{11, 14, 20, 250});
        SDL_SetRenderDrawColor(r, 255, 255, 255, 58);
        SDL_RenderLine(r, 0.0f, ban_y + shield_h, shield_bot_r, ban_y + shield_h);
        SDL_RenderLine(r, shield_top_r, ban_y, shield_bot_r, ban_y + shield_h);

        if (badge.tex) {
            constexpr float bw = 50.0f, bh = 25.0f;
            SDL_SetTextureColorMod(badge.tex, 255, 255, 255);
            SDL_SetTextureAlphaMod(badge.tex, 255);
            const SDL_FRect bdst{10.0f, ban_y + 3.2f, bw, bh};
            SDL_RenderTexture(r, badge.tex, nullptr, &bdst);
        }

        // 1d. Continuous Signature F1 Crimson Top Accent Stripe spanning shield + title bar!
        draw_slanted_quad_v(r, 0.0f, title_top_r, 0.0f, title_top_r - 0.8f, ban_y, ban_y + 2.0f,
                            Color{232, 42, 52, 252}, Color{206, 32, 42, 248});
    }

    // 2. Center F1 Broadcast Starting Grid Table (100% Real QuickWork + SpecDb HP/KG/Drivetrain/Tire!)
    const float tbl_max_w = touch ? std::max(340.0f, sz.lower_right - sz.lower_left + 84.0f) : (W - 96.0f);
    const float tbl_w = std::min(tbl_max_w, 502.0f);
    const float tbl_x = (W - tbl_w) * 0.5f;
    const float hdr_h = 18.0f;
    const float row_h = 24.5f;
    const float row_gap = 2.5f;
    const int kGridRows = 6;
    const float tbl_h = hdr_h + float(kGridRows) * row_h + float(kGridRows - 1) * row_gap + 10.0f;
    const float tbl_y = std::max(56.0f, (H - tbl_h) * 0.5f - 10.0f);

    // Outer frosted obsidian table frame + soft elevation shadow
    draw_aa_fill(r, tbl_x + 2.0f, tbl_y + 5.0f, tbl_w, tbl_h, 6.0f, Color{0, 0, 0, 118});
    draw_aa_fill(r, tbl_x, tbl_y, tbl_w, tbl_h, 5.5f, Color{14, 18, 25, 224});
    dspec::draw_grad_v(r, tbl_x + 1.0f, tbl_y + 1.0f, tbl_w - 2.0f, hdr_h + 6.0f,
                       Color{255, 255, 255, 10}, Color{255, 255, 255, 0});
    draw_aa_frame(r, tbl_x, tbl_y, tbl_w, tbl_h, 5.5f, false, Color{255, 255, 255, 52});

    // Column geometry matching preview proportions
    const float pad_x = 7.0f;
    const float pos_w = 27.0f;
    const float pos_gap = 3.5f;
    const float cap_x = tbl_x + pad_x + pos_w + pos_gap;
    const float cap_w = (tbl_x + tbl_w - pad_x) - cap_x;
    const float tire_col_w = 38.0f;
    const float kg_col_w = 64.0f;
    const float hp_col_w = 60.0f;
    const float col_tire_x = cap_x + cap_w - tire_col_w;
    const float col_kg_x = col_tire_x - kg_col_w;
    const float col_hp_x = col_kg_x - hp_col_w;

    // Column headers in crisp HiDPI Barlow
    const float hdr_ty = tbl_y + (hdr_h - dspec::font_cap(gt3r::FontFace::Title, 8.2f)) * 0.5f + 1.0f;
    const Color hdr_col{162, 174, 194, 228};
    dspec::font_center_in(ui, gt3r::FontFace::Title, 8.2f, tbl_x + pad_x, pos_w, hdr_ty, "POS.", hdr_col);
    dspec::font_draw(ui, gt3r::FontFace::Title, 8.2f, cap_x + 12.0f, hdr_ty,
                     dspec::tr("DRIVER / CAR NAME", "MOBIL / PESERTA"), hdr_col);
    dspec::font_center_in(ui, gt3r::FontFace::Title, 8.2f, col_hp_x, hp_col_w, hdr_ty, "HP", hdr_col);
    dspec::font_center_in(ui, gt3r::FontFace::Title, 8.2f, col_kg_x, kg_col_w, hdr_ty, "KG", hdr_col);
    dspec::font_center_in(ui, gt3r::FontFace::Title, 8.2f, col_tire_x, tire_col_w, hdr_ty, dspec::tr("TIRE", "BAN"), hdr_col);

    auto parse_first_int = [](const std::string& s) -> int {
        int val = 0;
        bool started = false;
        for (char c : s) {
            if (c >= '0' && c <= '9') {
                val = val * 10 + (c - '0');
                started = true;
            } else if (c == ',' && started) {
                continue;
            } else if (started) {
                break;
            }
        }
        return started ? val : 0;
    };

    const int player_grid = int(qw.get("playerGridNumber"));
    const int first_row = qw.first_row();
    db::SpecDb* db = app.db();

    for (int i = 0; i < kGridRows; ++i) {
        const auto gr = page.child("Grid" + std::to_string(i + 1));
        if (!gr || !gr->visible()) continue;
        std::string pos_s = trim_v5(widget_text_v5(rt, &page, gr->child("GridNumber").get()));
        std::string car_s = trim_v5(widget_text_v5(rt, &page, gr->child("CarName").get()));
        std::string hp_s = trim_v5(widget_text_v5(rt, &page, gr->child("PS").get()));
        std::string kg_s = trim_v5(widget_text_v5(rt, &page, gr->child("Weight").get()));
        std::string tire_s = trim_v5(widget_text_v5(rt, &page, gr->child("Tire").get()));
        if (car_s.empty()) continue;

        const int grid_abs = first_row + i;
        const bool is_player = (grid_abs == player_grid) || (player_grid < 0 && i == kGridRows - 1);
        const menu::QuickRow* qr = (grid_abs >= 0 && grid_abs < int(qw.rows.size()))
                                       ? &qw.rows[static_cast<std::size_t>(grid_abs)]
                                       : nullptr;

        // Resolve car_code for genuine SpecDb KG / Maker / Drivetrain / Paint lookup!
        std::string car_code = qr ? qr->car : std::string();
        if (car_code.empty() && is_player && !qw.player_car.empty()) car_code = qw.player_car;
        if (car_code.empty() && db) {
            const std::string low_name = to_lower_v5(car_s);
            for (const db::CarEntry& ce : db->cars()) {
                if (to_lower_v5(ce.name) == low_name) {
                    car_code = ce.label;
                    break;
                }
            }
        }
        const ParsedCarStats st = parse_car_stats({}, db, car_code);
        const std::vector<SpecDbPaint> row_paints = collect_specdb_paints(db, car_code);

        // Resolve exact HP & KG integers + formatted broadcast strings ("641 HP", "1,000 KG")
        int hp_val = parse_first_int(hp_s);
        if (hp_val <= 0 && qr && qr->power > 0) hp_val = qr->power;
        if (hp_val <= 0 && st.power_num > 1.0f) hp_val = int(std::lround(st.power_num));
        const std::string hp_disp = (hp_val > 0) ? (format_commas_v5(hp_val) + " HP") : (hp_s.empty() ? std::string("--") : hp_s);

        int kg_val = parse_first_int(kg_s);
        if (kg_val <= 0 && qr && qr->weight > 0) kg_val = qr->weight;
        if (kg_val <= 0 && st.weight_num > 100.0f) kg_val = int(std::lround(st.weight_num));
        const std::string kg_disp = (kg_val > 0) ? (format_commas_v5(kg_val) + " KG") : "--";

        const float ry = tbl_y + hdr_h + 2.0f + float(i) * (row_h + row_gap);
        const UiRect pbox{tbl_x + pad_x, ry, pos_w, row_h};
        const UiRect rbox{cap_x, ry, cap_w, row_h};

        // 2a. Left Position Number Box (01..06) with Signature F1 Bottom-Right Diagonal Slash!
        char pbuf[16];
        const int pnum = !pos_s.empty() ? std::atoi(pos_s.c_str()) : (grid_abs + 1);
        std::snprintf(pbuf, sizeof(pbuf), "%02d", std::max(1, pnum));
        if (is_player) {
            draw_aa_fill(r, pbox.x, pbox.y, pbox.w, pbox.h, 3.0f, Color{234, 196, 88, 252});
            dspec::draw_grad_v(r, pbox.x + 1.0f, pbox.y + 1.0f, pbox.w - 2.0f, pbox.h - 2.0f,
                               Color{248, 220, 128, 120}, Color{176, 134, 38, 140});
            draw_aa_frame(r, pbox.x, pbox.y, pbox.w, pbox.h, 3.0f, false, Color{252, 228, 136, 240});
        } else {
            draw_aa_fill(r, pbox.x, pbox.y, pbox.w, pbox.h, 3.0f, Color{28, 33, 44, 236});
            dspec::draw_grad_v(r, pbox.x + 1.0f, pbox.y + 1.0f, pbox.w - 2.0f, pbox.h * 0.5f,
                               Color{255, 255, 255, 10}, Color{255, 255, 255, 0});
            draw_aa_frame(r, pbox.x, pbox.y, pbox.w, pbox.h, 3.0f, false, Color{255, 255, 255, 44});
        }
        draw_pos_corner_slash(r, pbox);
        dspec::font_center_in(ui, gt3r::FontFace::Title, 11.4f, pbox.x, pbox.w - 1.5f,
                              pbox.y + (pbox.h - dspec::font_cap(gt3r::FontFace::Title, 11.4f)) * 0.5f,
                              pbuf, is_player ? Color{14, 16, 20, 255} : Color{244, 248, 255, 252});

        // 2b. Main Row Capsule (Gold Glass for PLAYER, Dark Broadcast Glass for AI)
        if (is_player) {
            draw_aa_fill(r, rbox.x, rbox.y, rbox.w, rbox.h, 3.0f, Color{68, 56, 22, 196});
            dspec::draw_grad_h(r, rbox.x + 1.0f, rbox.y + 1.0f, rbox.w - 2.0f, rbox.h - 2.0f,
                               Color{146, 116, 36, 92}, Color{48, 38, 16, 48});
            draw_aa_frame(r, rbox.x, rbox.y, rbox.w, rbox.h, 3.0f, false, Color{234, 196, 82, 238});
        } else {
            draw_aa_fill(r, rbox.x, rbox.y, rbox.w, rbox.h, 3.0f, Color{22, 27, 36, 218});
            dspec::draw_grad_v(r, rbox.x + 1.0f, rbox.y + 1.0f, rbox.w - 2.0f, rbox.h * 0.45f,
                               Color{255, 255, 255, 8}, Color{255, 255, 255, 0});
            draw_aa_frame(r, rbox.x, rbox.y, rbox.w, rbox.h, 3.0f, false, Color{255, 255, 255, 36});
        }

        // 2c. Vertical Bi-Color Livery / Manufacturer Strip
        const float bar_x = rbox.x + 5.5f;
        const float bar_h = rbox.h - 9.0f;
        const float bar_y = rbox.y + (rbox.h - bar_h) * 0.5f;
        if (is_player) {
            dspec::draw_grad_v(r, bar_x, bar_y, 3.0f, bar_h, Color{248, 218, 116, 255}, Color{198, 156, 48, 255});
        } else {
            const auto [c_top, c_bot] = car_livery_bar_colors(car_s, i, row_paints, qr ? qr->paint : 0);
            ui.fill(bar_x, bar_y, 3.0f, bar_h * 0.52f, c_top);
            ui.fill(bar_x, bar_y + bar_h * 0.52f, 3.0f, bar_h * 0.48f, c_bot);
        }

        // 2d. Car Name + Real SpecDb Maker/Drivetrain Subtitle + PLAYER Gold Badge
        const float name_x = bar_x + 7.5f;
        const float tag_w = is_player ? 40.0f : 0.0f;
        const float tag_pad = is_player ? 8.0f : 0.0f;
        const float avail_name_zone = std::max(60.0f, (col_hp_x - 6.0f) - name_x - tag_w - tag_pad);

        // Real subtitle from SpecDb (e.g. "Toyota MR" / "Nissan MR") — 100% genuine data, zero fake team numbers
        std::string sub_spec;
        if (!st.maker_key.empty()) sub_spec = maker_brand_title(st.maker_key);
        if (!st.drivetrain.empty() && st.drivetrain != "--") {
            if (!sub_spec.empty()) sub_spec += "  ";
            sub_spec += st.drivetrain;
        }
        const std::string car_up = to_upper_v5(car_s);
        const float full_car_w = dspec::font_width(gt3r::FontFace::Title, 10.2f, car_up);
        const float sub_w = !sub_spec.empty() ? dspec::font_width(gt3r::FontFace::Body, 8.8f, sub_spec) : 0.0f;
        const bool show_sub = !sub_spec.empty() && (full_car_w + 14.0f + sub_w <= avail_name_zone);
        const std::string clipped_car = show_sub ? car_up : dspec::font_clip(gt3r::FontFace::Title, 10.2f, car_up, avail_name_zone);

        const float name_ty = rbox.y + (rbox.h - dspec::font_cap(gt3r::FontFace::Title, 10.2f)) * 0.5f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 10.2f, name_x, name_ty, clipped_car,
                         is_player ? Color{254, 246, 214, 255} : Color{244, 248, 255, 250});
        if (show_sub) {
            const float dot_x = name_x + full_car_w + 6.0f;
            ui.fill_circle(dot_x, rbox.y + rbox.h * 0.5f, 1.25f,
                           is_player ? Color{226, 192, 98, 210} : Color{148, 160, 180, 196});
            const float sub_ty = rbox.y + (rbox.h - dspec::font_cap(gt3r::FontFace::Body, 8.8f)) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Body, 8.8f, dot_x + 5.5f, sub_ty, sub_spec,
                             is_player ? Color{224, 194, 104, 230} : Color{166, 178, 198, 218});
        }

        if (is_player) {
            const UiRect ptag{col_hp_x - tag_w - 7.0f, rbox.y + (rbox.h - 13.0f) * 0.5f, tag_w, 13.0f};
            draw_aa_fill(r, ptag.x, ptag.y, ptag.w, ptag.h, 2.5f, Color{234, 196, 86, 248});
            dspec::draw_grad_v(r, ptag.x + 1.0f, ptag.y + 1.0f, ptag.w - 2.0f, ptag.h - 2.0f,
                               Color{250, 224, 132, 110}, Color{178, 136, 40, 130});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 8.2f, ptag.x, ptag.w,
                                  ptag.y + (ptag.h - dspec::font_cap(gt3r::FontFace::Title, 8.2f)) * 0.5f,
                                  "PLAYER", Color{16, 18, 22, 255});
        }

        // 2e. Subtle Vertical Column Dividers (Car | HP | KG | TIRE) matching zoomed preview!
        const Color div_col = is_player ? Color{234, 196, 86, 88} : Color{255, 255, 255, 32};
        const float div_y = rbox.y + 4.5f;
        const float div_h = rbox.h - 9.0f;
        ui.fill(col_hp_x, div_y, 0.7f, div_h, div_col);
        ui.fill(col_kg_x, div_y, 0.7f, div_h, div_col);
        ui.fill(col_tire_x, div_y, 0.7f, div_h, div_col);

        // 2f. Centered HP & KG Values
        const Color stat_col = is_player ? Color{242, 206, 94, 255} : Color{232, 238, 248, 242};
        const float stat_ty = rbox.y + (rbox.h - dspec::font_cap(gt3r::FontFace::Title, 9.8f)) * 0.5f;
        dspec::font_center_in(ui, gt3r::FontFace::Title, 9.8f, col_hp_x + 1.0f, hp_col_w - 2.0f, stat_ty, hp_disp, stat_col);
        dspec::font_center_in(ui, gt3r::FontFace::Title, 9.8f, col_kg_x + 1.0f, kg_col_w - 2.0f, stat_ty, kg_disp, stat_col);

        // 2g. Smooth Anti-Aliased F1 Tire Compound Ring + Crisp Centered Code!
        const TireBadgeInfo tb = resolve_tire_badge(tire_s, qr ? qr->tire : -1);
        const float tcx = col_tire_x + tire_col_w * 0.5f;
        const float tcy = rbox.y + rbox.h * 0.5f;
        draw_smooth_tire_ring(r, tcx, tcy, 7.6f, 6.0f, tb.ring, Color{16, 20, 28, 244});
        const float t_em = (tb.code.size() > 1) ? 7.2f : 8.6f;
        dspec::font_center_in(ui, gt3r::FontFace::Title, t_em, tcx - 8.0f, 16.0f,
                              tcy - dspec::font_cap(gt3r::FontFace::Title, t_em) * 0.5f,
                              tb.code, Color{248, 250, 255, 255});
    }

    // 3. Bottom Floating Frosted-Glass Telemetry Action Dock (clear of D-Pad & △□○✕!)
    const auto btns = collect_quick_buttons(rt, page);
    const LiveWidget* foc = rt.focused();
    const float dock_h = 28.0f;
    const float dock_y = H - 18.0f - dock_h - 6.0f;
    const float safe_l = touch ? sz.lower_left : (S.x + 28.0f);
    const float safe_r = touch ? sz.lower_right : (S.right() - 28.0f);
    const float safe_w = std::max(180.0f, safe_r - safe_l);

    if (!btns.empty()) {
        const float bgap = 5.5f;
        std::vector<float> bws(btns.size(), 64.0f);
        float tot_w = 0.0f;
        for (size_t i = 0; i < btns.size(); ++i) {
            const float extra = btns[i].is_start ? 28.0f : (btns[i].is_exit ? 24.0f : 18.0f);
            bws[i] = std::max(btns[i].is_start ? 104.0f : 54.0f,
                              dspec::font_width(gt3r::FontFace::Title, 9.2f, btns[i].label) + extra);
            tot_w += bws[i];
        }
        tot_w += bgap * float(btns.size() - 1);
        const float shrink = (tot_w > safe_w - 12.0f) ? ((safe_w - 12.0f) / tot_w) : 1.0f;
        tot_w *= shrink;

        const float dock_w = tot_w + 12.0f;
        const float dock_x = safe_l + (safe_w - dock_w) * 0.5f;

        draw_aa_fill(r, dock_x + 1.5f, dock_y + 4.0f, dock_w, dock_h, 6.0f, Color{0, 0, 0, 128});
        draw_aa_fill(r, dock_x, dock_y, dock_w, dock_h, 5.5f, Color{14, 18, 26, 224});
        draw_aa_frame(r, dock_x, dock_y, dock_w, dock_h, 5.5f, false, Color{255, 255, 255, 50});

        float bx = dock_x + 6.0f;
        for (size_t i = 0; i < btns.size(); ++i) {
            const float bw = bws[i] * shrink;
            const bool is_sel = (foc == btns[i].widget.get());
            const UiRect br{bx, dock_y + 4.0f, bw, dock_h - 8.0f};
            if (btns[i].is_start) {
                // Deep Crimson Glass CTA matching preview (not flat neon red!)
                if (is_sel) {
                    draw_aa_frame(r, br.x - 1.5f, br.y - 1.5f, br.w + 3.0f, br.h + 3.0f, 4.5f, true, Color{236, 46, 56, 95});
                }
                draw_aa_fill(r, br.x, br.y, br.w, br.h, 3.5f, is_sel ? Color{156, 24, 34, 245} : Color{94, 18, 26, 218});
                dspec::draw_grad_v(r, br.x + 1.0f, br.y + 1.0f, br.w - 2.0f, br.h * 0.5f,
                                   Color{255, 255, 255, u8(is_sel ? 24 : 12)}, Color{255, 255, 255, 0});
                draw_aa_frame(r, br.x, br.y, br.w, br.h, 3.5f, is_sel,
                              is_sel ? Color{244, 58, 68, 255} : Color{216, 52, 62, 168});
            } else if (is_sel) {
                draw_aa_fill(r, br.x, br.y, br.w, br.h, 3.5f, Color{240, 244, 252, 248});
            } else {
                draw_aa_fill(r, br.x, br.y, br.w, br.h, 3.5f, Color{28, 34, 46, 216});
                draw_aa_frame(r, br.x, br.y, br.w, br.h, 3.5f, false, Color{255, 255, 255, 42});
            }

            const Color tcol = (is_sel && !btns[i].is_start) ? Color{14, 18, 26, 255} : Color{248, 250, 255, 252};
            const float ty = br.y + (br.h - dspec::font_cap(gt3r::FontFace::Title, 9.2f)) * 0.5f;
            if (btns[i].is_start || btns[i].is_exit) {
                const float ico_s = 9.5f;
                const std::string clip_lbl = dspec::font_clip(gt3r::FontFace::Title, 9.2f, btns[i].label, br.w - ico_s - 12.0f);
                const float tw = dspec::font_width(gt3r::FontFace::Title, 9.2f, clip_lbl);
                const float x0 = br.x + (br.w - (tw + 4.5f + ico_s)) * 0.5f;
                dspec::font_draw(ui, gt3r::FontFace::Title, 9.2f, x0, ty, clip_lbl, tcol);
                draw_brand_icon(r, icons.tex, btns[i].is_start ? 1 : 2, 2,
                                SDL_FRect{x0 + tw + 4.5f, br.y + (br.h - ico_s) * 0.5f, ico_s, ico_s}, 245);
            } else {
                dspec::font_center_in(ui, gt3r::FontFace::Title, 9.2f, br.x + 2.0f, br.w - 4.0f, ty,
                                      dspec::font_clip(gt3r::FontFace::Title, 9.2f, btns[i].label, br.w - 6.0f), tcol);
            }
            quick_btn_hits_.add(br, int(i));
            ui.touch_first(br);
            bx += bw + bgap * shrink;
        }
    }

    // 4. Clean Translucent Broadcast Footer Hints (PS Icons + Real Track Length on wide/desktop)
    {
        constexpr float kFootH = 17.0f;
        const float foot_y = H - kFootH;
        const float p_ico = 10.0f;
        const float py_ico = foot_y + (kFootH - p_ico) * 0.5f;
        const float py_txt = foot_y + (kFootH - dspec::font_cap(gt3r::FontFace::Title, 8.2f)) * 0.5f;

        const std::string lbl_ok = dspec::tr("SELECT", "PILIH");
        const std::string lbl_back = dspec::tr("EXIT", "KELUAR");
        const float w_ok = p_ico + 4.0f + dspec::font_width(gt3r::FontFace::Title, 8.2f, lbl_ok);
        const float w_back = p_ico + 4.0f + dspec::font_width(gt3r::FontFace::Title, 8.2f, lbl_back);

        std::string len_str;
        if (course_len_m > 100.0f) {
            char lbuf[32];
            std::snprintf(lbuf, sizeof(lbuf), "%.3f KM", double(course_len_m / 1000.0f));
            len_str = lbuf;
        }

        if (touch) {
            const float gap = 12.0f;
            const float len_w = !len_str.empty() ? (gap + dspec::font_width(gt3r::FontFace::Title, 8.2f, len_str)) : 0.0f;
            const float tot = w_ok + gap + w_back + len_w;
            float px = safe_l + (safe_w - tot) * 0.5f;
            draw_brand_icon(r, icons.tex, 1, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 245);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.2f, px + p_ico + 4.0f, py_txt, lbl_ok, Color{226, 234, 246, 235});
            px += w_ok + gap;
            draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 245);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.2f, px + p_ico + 4.0f, py_txt, lbl_back, Color{226, 234, 246, 235});
            if (!len_str.empty()) {
                px += w_back + gap * 0.5f;
                ui.fill_circle(px, foot_y + kFootH * 0.5f, 1.1f, Color{156, 168, 188, 195});
                dspec::font_draw(ui, gt3r::FontFace::Title, 8.2f, px + gap * 0.5f, py_txt, len_str, Color{196, 208, 226, 225});
            }
        } else {
            float px = S.x + 16.0f;
            draw_brand_icon(r, icons.tex, 1, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 245);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.2f, px + p_ico + 4.0f, py_txt, lbl_ok, Color{226, 234, 246, 235});
            px += w_ok + 14.0f;
            draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 245);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.2f, px + p_ico + 4.0f, py_txt, lbl_back, Color{226, 234, 246, 235});

            if (!len_str.empty()) {
                const std::string meta = len_str + "   " + std::to_string(laps) + " " + (laps > 1 ? dspec::tr("LAPS", "LAP") : "LAP");
                dspec::font_right(ui, gt3r::FontFace::Title, 8.6f, S.right() - 16.0f, py_txt, meta, Color{216, 226, 242, 232});
            }
        }
    }
}

// ============================================================================
// 4b. QuickTunePopup (Quick Tune-up) — Opsi 2: F1 Pit Wall Telemetry Setup
// ============================================================================
namespace {

struct QuickTuneSlot {
    std::shared_ptr<LiveWidget> widget;
    std::string label;
    std::string value;
    bool is_slider = false;
    bool enabled = false;
    int min_val = 0;
    int max_val = 0;
    int cur_val = 0;
};

struct QuickTuneData {
    // 0:Power, 1:Weight, 2:TopSpeed, 3:DrivingAids, 4:Transmission, 5:TireType, 6:FrontTires, 7:RearTires
    std::array<QuickTuneSlot, 8> slots{};
    std::shared_ptr<LiveWidget> ok_widget;
    std::shared_ptr<LiveWidget> cancel_widget;
    std::string car_name;
    std::string car_code;
    int base_hp = 0;
    int live_hp = 0;
    int base_kg = 0;
    int live_kg = 0;
    int power_pct = 0;
    int weight_pct = 0;
};

std::string option_menu_current_text(Runtime& rt, LiveWidget& page, const LiveWidget& w) {
    if (w.is("OptionMenu")) {
        const int idx = w.index();
        if (const auto pop = w.child("popup")) {
            if (const auto vb = pop->child("vbox")) {
                std::vector<std::shared_ptr<LiveWidget>> items;
                for (const auto& ch : vb->children) {
                    if (ch && ch->is_composite()) items.push_back(ch);
                }
                if (idx >= 0 && idx < int(items.size())) {
                    const std::string t = trim_v5(widget_text_v5(rt, &page, items[static_cast<std::size_t>(idx)].get()));
                    if (!t.empty()) return t;
                }
            }
        }
    }
    return trim_v5(widget_text_v5(rt, &page, &w));
}

bool set_slider_value_live(Runtime& rt, LiveWidget& page, LiveWidget& w, int target) {
    if (!w.is("SliderBar") || w.insensitive()) return false;
    const int lo = int(w.data.number("min"));
    const int hi = int(w.data.number("max"));
    if (hi < lo) return false;
    target = std::clamp(target, lo, hi);
    if (target == w.index()) return false;
    const bool popup_mode = (w.data.number("popup") != 0);
    rt.set_focus(page, w.self());
    if (popup_mode && w.data.number("is_popuped") == 0) {
        rt.key(menu::Key::Accept);
    }
    w.set_property("index", script::Value::integer(target));
    if (w.data.number("has_script") != 0) {
        rt.call_now(w, "onValueChanged", {rt.context(), script::Value::integer(target)});
    }
    if (popup_mode && w.data.number("is_popuped") != 0) {
        rt.set_focus(page, w.self());
        rt.key(menu::Key::Accept);
    }
    rt.navigate_sound(page);
    return true;
}

std::string localize_qt_option_value(const std::string& raw) {
    const std::string u = to_upper_v5(trim_v5(raw));
    if (u == "AUTOMATIC" || u == "AT") return dspec::tr("AUTOMATIC", "OTOMATIS");
    if (u == "MANUAL" || u == "MT") return "MANUAL";
    if (u == "NONE" || u == "OFF") return dspec::tr("NONE", "MATI");
    if (u == "TCS AND ASM" || u == "TCS & ASM" || u == "ASM AND TCS") return "TCS & ASM";
    if (u == "TCS") return "TCS";
    return u;
}

int parse_first_int_qt(const std::string& s) {
    int val = 0;
    bool started = false;
    for (char c : s) {
        if (c >= '0' && c <= '9') {
            val = val * 10 + (c - '0');
            started = true;
        } else if (c == ',' && started) {
            continue;
        } else if (started) {
            break;
        }
    }
    return started ? val : 0;
}

void walk_quick_tune_widgets(LiveWidget& node, std::vector<std::shared_ptr<LiveWidget>>& sliders,
                             std::vector<std::shared_ptr<LiveWidget>>& options,
                             std::vector<std::shared_ptr<LiveWidget>>& buttons,
                             std::vector<const LiveWidget*>& texts) {
    if (!node.visible()) return;
    if (node.is("SliderBar")) {
        sliders.push_back(node.self());
        return;
    }
    if (node.is("OptionMenu")) {
        options.push_back(node.self());
        return;
    }
    if (node.is("TextFace")) {
        texts.push_back(&node);
    }
    if (node.can_focus() && !node.is("SliderBar") && !node.is("OptionMenu")) {
        buttons.push_back(node.self());
    }
    for (const auto& ch : node.children) {
        if (ch) walk_quick_tune_widgets(*ch, sliders, options, buttons, texts);
    }
}

QuickTuneData collect_quick_tune_data(App& app, Runtime& rt, LiveWidget& page) {
    QuickTuneData out;
    out.slots[0].label = dspec::tr("POWER", "TENAGA");
    out.slots[1].label = dspec::tr("WEIGHT", "BOBOT");
    out.slots[2].label = dspec::tr("TOP SPEED", "TOP SPEED");
    out.slots[3].label = dspec::tr("DRIVING AIDS", "BANTUAN KEMUDI");
    out.slots[4].label = dspec::tr("TRANSMISSION", "TRANSMISI");
    out.slots[5].label = dspec::tr("TIRE TYPE", "TIPE BAN");
    out.slots[6].label = dspec::tr("FRONT TIRES", "BAN DEPAN");
    out.slots[7].label = dspec::tr("REAR TIRES", "BAN BELAKANG");
    out.slots[0].is_slider = out.slots[1].is_slider = out.slots[2].is_slider = true;

    std::vector<std::shared_ptr<LiveWidget>> sliders, options, buttons;
    std::vector<const LiveWidget*> texts;
    walk_quick_tune_widgets(page, sliders, options, buttons, texts);

    auto path_hint_of = [&](const LiveWidget& w) {
        std::string h = to_lower_v5(w.name);
        const LiveWidget* up = w.parent_widget();
        for (int d = 0; d < 3 && up && up != &page; ++d, up = up->parent_widget()) {
            h += " " + to_lower_v5(up->name);
            if (const auto lbl = up->child("label")) {
                h += " " + to_lower_v5(widget_text_v5(rt, &page, lbl.get()));
            }
        }
        return h;
    };
    auto has = [](const std::string& s, const char* k) { return s.find(k) != std::string::npos; };

    // 1. Classify Sliders (0=Power, 1=Weight, 2=TopSpeed)
    std::vector<std::shared_ptr<LiveWidget>> unplaced_sliders;
    for (const auto& sw : sliders) {
        const std::string h = path_hint_of(*sw);
        const int lo = int(sw->data.number("min"));
        const int hi = int(sw->data.number("max"));
        if (!out.slots[0].widget && (has(h, "power") || has(h, "ps") || (lo == -20 && hi == 20))) {
            out.slots[0].widget = sw;
        } else if (!out.slots[1].widget && (has(h, "weight") || has(h, "kg") || (lo == -10 && hi == 10))) {
            out.slots[1].widget = sw;
        } else if (!out.slots[2].widget && (has(h, "speed") || has(h, "gear") || has(h, "max"))) {
            out.slots[2].widget = sw;
        } else {
            unplaced_sliders.push_back(sw);
        }
    }
    for (const auto& sw : unplaced_sliders) {
        for (int s = 0; s < 3; ++s) {
            if (!out.slots[static_cast<std::size_t>(s)].widget) {
                out.slots[static_cast<std::size_t>(s)].widget = sw;
                break;
            }
        }
    }

    // 2. Classify OptionMenus (3=DrivingAids, 4=Transmission, 5=TireType, 6=FrontTires, 7=RearTires)
    std::vector<std::shared_ptr<LiveWidget>> unplaced_opts;
    for (const auto& ow : options) {
        const std::string h = path_hint_of(*ow);
        const std::string v = to_lower_v5(option_menu_current_text(rt, page, *ow));
        if (!out.slots[3].widget && (has(h, "assist") || has(h, "aid") || has(h, "tcs") || has(h, "asm") ||
                                     has(v, "tcs") || has(v, "asm"))) {
            out.slots[3].widget = ow;
        } else if (!out.slots[4].widget && (has(h, "trans") || v == "automatic" || v == "manual" || v == "at" || v == "mt")) {
            out.slots[4].widget = ow;
        } else if (!out.slots[5].widget && (has(h, "tire_type") || has(h, "tiretype") || has(h, "category") ||
                                            v == "normal" || v == "sports" || v == "racing" || v == "dirt" || v == "snow")) {
            out.slots[5].widget = ow;
        } else if (!out.slots[6].widget && (has(h, "front") || has(h, "ftire") || has(h, "f_tire"))) {
            out.slots[6].widget = ow;
        } else if (!out.slots[7].widget && (has(h, "rear") || has(h, "rtire") || has(h, "r_tire"))) {
            out.slots[7].widget = ow;
        } else {
            unplaced_opts.push_back(ow);
        }
    }
    for (const auto& ow : unplaced_opts) {
        for (int s = 3; s < 8; ++s) {
            if (!out.slots[static_cast<std::size_t>(s)].widget) {
                out.slots[static_cast<std::size_t>(s)].widget = ow;
                break;
            }
        }
    }

    // 3. Classify OK & Cancel buttons
    for (const auto& bw : buttons) {
        const std::string nl = to_lower_v5(bw->name + " " + widget_text_v5(rt, &page, bw.get()));
        if (!out.ok_widget && (has(nl, "ok") || has(nl, "apply") || has(nl, "decide"))) out.ok_widget = bw;
        else if (!out.cancel_widget && (has(nl, "cancel") || has(nl, "back"))) out.cancel_widget = bw;
    }

    // 4. Populate current slider / option values & enabled flags
    for (int i = 0; i < 8; ++i) {
        QuickTuneSlot& sl = out.slots[static_cast<std::size_t>(i)];
        if (!sl.widget) continue;
        sl.enabled = !sl.widget->insensitive();
        if (sl.is_slider) {
            sl.min_val = int(sl.widget->data.number("min"));
            sl.max_val = int(sl.widget->data.number("max"));
            sl.cur_val = sl.widget->index();
            if (i == 0 || i == 1) {
                if (sl.min_val == 0 && sl.max_val == 0) {
                    sl.min_val = (i == 0) ? -20 : -10;
                    sl.max_val = (i == 0) ? 20 : 10;
                }
                sl.value = (sl.cur_val > 0 ? "+" : "") + std::to_string(sl.cur_val) + "%";
            } else {
                // Top speed slider (x 10 km/h in GT4)
                if (!sl.enabled || (sl.min_val == 0 && sl.max_val == 0)) {
                    sl.enabled = false;
                    sl.value = dspec::tr("STOCK", "STANDAR");
                } else {
                    const std::string wt = trim_v5(widget_text_v5(rt, &page, sl.widget.get()));
                    if (!wt.empty() && parse_first_int_qt(wt) > 50) {
                        sl.value = to_upper_v5(wt);
                    } else {
                        const int kmh = (sl.cur_val < 100) ? (sl.cur_val * 10) : sl.cur_val;
                        sl.value = std::to_string(kmh) + " KM/H";
                    }
                }
            }
        } else {
            sl.value = localize_qt_option_value(option_menu_current_text(rt, page, *sl.widget));
            if (sl.value.empty()) sl.value = "--";
        }
    }

    out.power_pct = out.slots[0].widget ? out.slots[0].cur_val : 0;
    out.weight_pct = out.slots[1].widget ? out.slots[1].cur_val : 0;

    // 5. Read Player Car Name + Real Base & Live HP/KG Telemetry
    const menu::QuickWork& qw = menu::quick_work(rt.game());
    const int pgrid = int(qw.get("playerGridNumber"));
    const menu::QuickRow* pqr = (pgrid >= 0 && pgrid < int(qw.rows.size()))
                                    ? &qw.rows[static_cast<std::size_t>(pgrid)]
                                    : nullptr;
    out.car_code = (pqr && !pqr->car.empty()) ? pqr->car : qw.player_car;
    if (out.car_code.empty()) {
        out.car_code = rt.vm().lookup("ArcadeProject::CarRoot::current_car").as_string();
    }
    if (db::SpecDb* db = app.db(); db && !out.car_code.empty()) {
        for (const db::CarEntry& ce : db->cars()) {
            if (ce.label == out.car_code && !ce.name.empty()) {
                out.car_name = ce.name;
                break;
            }
        }
    }
    if (out.car_name.empty()) out.car_name = maker_display_name(out.car_code);

    const ParsedCarStats st = parse_car_stats({}, app.db(), out.car_code);
    int info_hp = 0, info_kg = 0;
    for (const LiveWidget* tf : texts) {
        const std::string t = trim_v5(widget_text_v5(rt, &page, tf));
        const std::string tl = to_lower_v5(t);
        const std::string h = path_hint_of(*tf);
        if (info_hp <= 0 && (has(tl, "hp") || has(tl, "ps") || has(h, "info::power") || has(h, "power::value"))) {
            const int v = parse_first_int_qt(t);
            if (v > 20 && v < 4000) info_hp = v;
        }
        if (info_kg <= 0 && (has(tl, "kg") || has(h, "info::weight") || has(h, "weight::value"))) {
            const int v = parse_first_int_qt(t);
            if (v > 200 && v < 5000) info_kg = v;
        }
    }

    // Reconcile Base Stock HP/KG vs Live Tuned HP/KG cleanly
    if (pqr && pqr->power > 0) out.base_hp = pqr->power;
    else if (st.power_num > 10.0f) out.base_hp = int(std::lround(st.power_num));
    else if (info_hp > 0) out.base_hp = int(std::lround(double(info_hp) * 100.0 / double(std::max(10, 100 + out.power_pct))));

    if (pqr && pqr->weight > 0) out.base_kg = pqr->weight;
    else if (st.weight_num > 100.0f) out.base_kg = int(std::lround(st.weight_num));
    else if (info_kg > 0) out.base_kg = int(std::lround(double(info_kg) * 100.0 / double(std::max(10, 100 + out.weight_pct))));

    out.live_hp = (info_hp > 0) ? info_hp : (out.base_hp > 0 ? int(std::lround(double(out.base_hp) * double(100 + out.power_pct) / 100.0)) : 0);
    out.live_kg = (info_kg > 0) ? info_kg : (out.base_kg > 0 ? int(std::lround(double(out.base_kg) * double(100 + out.weight_pct) / 100.0)) : 0);
    if (out.base_hp > 0 && out.power_pct == 0 && info_hp > 0) out.base_hp = info_hp;
    if (out.base_kg > 0 && out.weight_pct == 0 && info_kg > 0) out.base_kg = info_kg;
    return out;
}

// Draw minimalist top-down 4-wheel car chassis schematic with live colored front/rear F1 compound tags!
void draw_qt_tire_schematic(SDL_Renderer* r, Ui& ui, const UiRect& box, const TireBadgeInfo& front_tb, const TireBadgeInfo& rear_tb) {
    if (!r || box.w < 40.0f || box.h < 28.0f) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    const float cx = box.x + box.w * 0.5f;
    const float cy = box.y + box.h * 0.5f;
    const float ax_half_x = std::min(27.0f, box.w * 0.28f);
    const float ax_half_y = std::min(15.0f, box.h * 0.34f);
    const float fx = cx - ax_half_x; // Front axle (left)
    const float rx = cx + ax_half_x; // Rear axle (right)
    const float ty = cy - ax_half_y;
    const float by = cy + ax_half_y;

    // Subtle top-down car silhouette nose & tail curves
    SDL_SetRenderDrawColor(r, 174, 186, 206, 118);
    // Front bumper arc (left)
    for (int i = 0; i < 8; ++i) {
        const float a0 = 1.5708f + float(i) * (3.1416f / 8.0f);
        const float a1 = 1.5708f + float(i + 1) * (3.1416f / 8.0f);
        SDL_RenderLine(r, fx - 6.0f + std::cos(a0) * 11.0f, cy + std::sin(a0) * (ax_half_y + 1.0f),
                       fx - 6.0f + std::cos(a1) * 11.0f, cy + std::sin(a1) * (ax_half_y + 1.0f));
    }
    // Rear bumper arc (right)
    for (int i = 0; i < 8; ++i) {
        const float a0 = -1.5708f + float(i) * (3.1416f / 8.0f);
        const float a1 = -1.5708f + float(i + 1) * (3.1416f / 8.0f);
        SDL_RenderLine(r, rx + 6.0f + std::cos(a0) * 9.0f, cy + std::sin(a0) * (ax_half_y + 1.0f),
                       rx + 6.0f + std::cos(a1) * 9.0f, cy + std::sin(a1) * (ax_half_y + 1.0f));
    }

    // Chassis spine + front & rear axles
    const Color axle_c{166, 178, 198, 188};
    ui.fill(fx, cy - 1.0f, rx - fx, 2.0f, axle_c);
    ui.fill(fx - 1.0f, ty, 2.0f, by - ty, axle_c);
    ui.fill(rx - 1.0f, ty, 2.0f, by - ty, axle_c);
    // Compact front/rear differential hubs
    ui.fill(fx - 3.5f, cy - 3.5f, 7.0f, 7.0f, Color{148, 160, 180, 210});
    ui.fill(rx - 3.0f, cy - 3.0f, 6.0f, 6.0f, Color{148, 160, 180, 210});

    // 4 Glowing Tire Compound Capsules (Front Left/Right = front_tb, Rear Left/Right = rear_tb)
    auto draw_wheel = [&](float wx, float wy, const TireBadgeInfo& tb) {
        const float ww = 16.5f, wh = 10.5f;
        const UiRect wr{wx - ww * 0.5f, wy - wh * 0.5f, ww, wh};
        // Outer compound glow
        ui.fill(wr.x - 1.5f, wr.y - 1.5f, wr.w + 3.0f, wr.h + 3.0f, Color{tb.ring.r, tb.ring.g, tb.ring.b, 64});
        ui.fill(wr.x, wr.y, wr.w, wr.h, Color{tb.ring.r, tb.ring.g, tb.ring.b, 232});
        ui.fill(wr.x + 1.2f, wr.y + 1.2f, wr.w - 2.4f, wr.h - 2.4f, Color{24, 28, 38, 224});
        ui.frame(wr.x, wr.y, wr.w, wr.h, tb.ring);
        const float em = (tb.code.size() > 1) ? 6.8f : 7.8f;
        dspec::font_center_in(ui, gt3r::FontFace::Title, em, wr.x, wr.w,
                              wr.y + (wr.h - dspec::font_cap(gt3r::FontFace::Title, em)) * 0.5f,
                              tb.code, Color{248, 250, 255, 255});
    };
    draw_wheel(fx, ty, front_tb);
    draw_wheel(fx, by, front_tb);
    draw_wheel(rx, ty, rear_tb);
    draw_wheel(rx, by, rear_tb);
}

} // namespace

DspecMenuUi::Action DspecMenuUi::update_quick_tune(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    const QuickTuneData data = collect_quick_tune_data(app, rt, page);

    auto slot_enabled = [&](int s) -> bool {
        if (s >= 0 && s < 8) return data.slots[static_cast<std::size_t>(s)].enabled && data.slots[static_cast<std::size_t>(s)].widget != nullptr;
        return s >= 8 && s <= 10; // 8=OK, 9=RESET, 10=CANCEL
    };
    if (!slot_enabled(qt_focus_slot_)) {
        qt_focus_slot_ = 8;
        for (int i = 0; i < 8; ++i) {
            if (slot_enabled(i)) {
                qt_focus_slot_ = i;
                break;
            }
        }
    }

    auto trigger_ok = [&]() {
        if (data.ok_widget) {
            rt.set_focus(page, data.ok_widget);
            rt.key(menu::Key::Accept);
        } else {
            rt.key(menu::Key::Accept);
        }
    };
    auto trigger_cancel = [&]() {
        if (data.cancel_widget) {
            rt.set_focus(page, data.cancel_widget);
            rt.key(menu::Key::Accept);
        } else {
            rt.key(menu::Key::Cancel);
        }
    };
    auto trigger_reset = [&]() {
        bool any = false;
        if (data.slots[0].enabled && data.slots[0].widget) any |= set_slider_value_live(rt, page, *data.slots[0].widget, 0);
        if (data.slots[1].enabled && data.slots[1].widget) any |= set_slider_value_live(rt, page, *data.slots[1].widget, 0);
        if (data.slots[2].enabled && data.slots[2].widget) {
            const int mid = (data.slots[2].min_val + data.slots[2].max_val) / 2;
            any |= set_slider_value_live(rt, page, *data.slots[2].widget, mid);
        }
        if (!any) rt.navigate_sound(page);
    };

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (qt_ok_btn_.w > 0 && qt_ok_btn_.contains(a.x, a.y)) {
                qt_focus_slot_ = 8;
                trigger_ok();
                return Action::None;
            }
            if (qt_reset_btn_.w > 0 && qt_reset_btn_.contains(a.x, a.y)) {
                qt_focus_slot_ = 9;
                trigger_reset();
                return Action::None;
            }
            if (qt_cancel_btn_.w > 0 && qt_cancel_btn_.contains(a.x, a.y)) {
                qt_focus_slot_ = 10;
                trigger_cancel();
                return Action::None;
            }
            if (const gt3r::HitArea* sh = qt_slider_hits_.at(a.x, a.y)) {
                if (sh->id >= 0 && sh->id < 3 && slot_enabled(sh->id)) {
                    qt_focus_slot_ = sh->id;
                    const auto& sl = data.slots[static_cast<std::size_t>(sh->id)];
                    const float u = std::clamp((a.x - sh->r.x) / std::max(1.0f, sh->r.w), 0.0f, 1.0f);
                    const int target = int(std::lround(float(sl.min_val) + u * float(sl.max_val - sl.min_val)));
                    set_slider_value_live(rt, page, *sl.widget, target);
                    return Action::None;
                }
            }
            if (const gt3r::HitArea* lh = qt_left_hits_.at(a.x, a.y)) {
                if (lh->id >= 0 && lh->id < 8 && slot_enabled(lh->id)) {
                    qt_focus_slot_ = lh->id;
                    const auto& sl = data.slots[static_cast<std::size_t>(lh->id)];
                    cycle_popup_widget(rt, page, *sl.widget, -1, !sl.is_slider);
                    return Action::None;
                }
            }
            if (const gt3r::HitArea* rh = qt_right_hits_.at(a.x, a.y)) {
                if (rh->id >= 0 && rh->id < 8 && slot_enabled(rh->id)) {
                    qt_focus_slot_ = rh->id;
                    const auto& sl = data.slots[static_cast<std::size_t>(rh->id)];
                    cycle_popup_widget(rt, page, *sl.widget, +1, !sl.is_slider);
                    return Action::None;
                }
            }
            if (const gt3r::HitArea* rowh = qt_row_hits_.at(a.x, a.y)) {
                if (rowh->id >= 0 && rowh->id < 8 && slot_enabled(rowh->id)) {
                    const bool was = (qt_focus_slot_ == rowh->id);
                    qt_focus_slot_ = rowh->id;
                    const auto& sl = data.slots[static_cast<std::size_t>(rowh->id)];
                    if (!sl.is_slider && (was || a.x >= rowh->r.x + rowh->r.w * 0.48f)) {
                        cycle_popup_widget(rt, page, *sl.widget, +1, true);
                    } else {
                        rt.set_focus(page, sl.widget);
                        rt.navigate_sound(page);
                    }
                    return Action::None;
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            trigger_cancel();
            return Action::None;
        }
    }

    if (!ready) return Action::None;
    const int dv = m.vertical();
    const int dh = m.horizontal();

    // Vertical navigation across enabled control rows & bottom action dock
    if (dv != 0) {
        if (qt_focus_slot_ >= 8) {
            if (dv < 0) {
                for (int s = 7; s >= 0; --s) {
                    if (slot_enabled(s)) {
                        qt_focus_slot_ = s;
                        rt.set_focus(page, data.slots[static_cast<std::size_t>(s)].widget);
                        rt.navigate_sound(page);
                        break;
                    }
                }
            }
        } else {
            int next = qt_focus_slot_ + dv;
            while (next >= 0 && next < 8 && !slot_enabled(next)) next += dv;
            if (next >= 0 && next < 8) {
                qt_focus_slot_ = next;
                rt.set_focus(page, data.slots[static_cast<std::size_t>(next)].widget);
                rt.navigate_sound(page);
            } else if (next >= 8) {
                qt_focus_slot_ = 8; // Land on APPLY SETUP / OK
                if (data.ok_widget) rt.set_focus(page, data.ok_widget);
                rt.navigate_sound(page);
            }
        }
    }

    // Horizontal navigation: adjust active slider/option OR move across dock buttons (OK / RESET / CANCEL)
    if (dh != 0) {
        if (qt_focus_slot_ >= 8) {
            const int next = std::clamp(qt_focus_slot_ + dh, 8, 10);
            if (next != qt_focus_slot_) {
                qt_focus_slot_ = next;
                rt.navigate_sound(page);
            }
        } else if (slot_enabled(qt_focus_slot_)) {
            const auto& sl = data.slots[static_cast<std::size_t>(qt_focus_slot_)];
            cycle_popup_widget(rt, page, *sl.widget, dh, !sl.is_slider);
        }
    }

    if (m.pressed(PadButton::Start)) {
        trigger_ok();
    } else if (m.pressed(PadButton::Cross)) {
        if (qt_focus_slot_ == 8) trigger_ok();
        else if (qt_focus_slot_ == 9) trigger_reset();
        else if (qt_focus_slot_ == 10) trigger_cancel();
        else if (slot_enabled(qt_focus_slot_)) {
            const auto& sl = data.slots[static_cast<std::size_t>(qt_focus_slot_)];
            cycle_popup_widget(rt, page, *sl.widget, +1, true);
        }
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) {
        trigger_cancel();
    }
    return Action::None;
}

void DspecMenuUi::render_quick_tune(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    qt_row_hits_.clear();
    qt_left_hits_.clear();
    qt_right_hits_.clear();
    qt_slider_hits_.clear();
    qt_ok_btn_ = {};
    qt_reset_btn_ = {};
    qt_cancel_btn_ = {};

    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);
    const Tex& icons = load_tex(brand_icons_, dspec_art::kBrandCentralIconsPng, dspec_art::kBrandCentralIconsPng_size);
    const Tex& badge = load_tex(gt4_dspec_badge_, dspec_art::kGt4DspecBadgePng, dspec_art::kGt4DspecBadgePng_size);
    const QuickTuneData data = collect_quick_tune_data(app, rt, page);

    // 1. Soft cinematic dim over live 3D race track camera behind (zero dull PS2 grey box!)
    ui.fill(0, 0, W, H, Color{6, 9, 14, 134});
    dspec::draw_grad_v(r, 0, 0, W, 54.0f, Color{4, 6, 10, 140}, Color{4, 6, 10, 0});
    dspec::draw_grad_v(r, 0, H - 68.0f, W, 68.0f, Color{4, 6, 10, 0}, Color{4, 6, 10, 188});

    // 2. Top-Left Slanted F1 Broadcast Banner (exact visual match to QuickGrid & approved preview!)
    {
        const float ban_y = 6.0f;
        const float shield_h = 30.0f;
        const float title_h = 21.0f;
        const float sub_h = 13.0f;
        const float slant_s = 10.5f;
        const float slant_t = 8.0f;
        const float slant_u = 4.5f;

        const float shield_top_r = 74.0f;
        const float shield_bot_r = shield_top_r - slant_s;
        const float seam_mid_x = shield_top_r - slant_s * (title_h / shield_h);

        const std::string pre_lbl = "QUICK TUNE";
        const std::string sep_lbl = " // ";
        const std::string suf_lbl = dspec::tr("CAR SETUP", "SETUP MOBIL");
        const float w_pre = dspec::font_width(gt3r::FontFace::Title, 11.8f, pre_lbl);
        const float w_sep = dspec::font_width(gt3r::FontFace::Title, 11.8f, sep_lbl);
        const float w_suf = dspec::font_width(gt3r::FontFace::Title, 11.8f, suf_lbl);
        const float max_title_r = touch ? (W * 0.40f - 6.0f) : (W * 0.54f);
        const float title_tx = shield_top_r + 9.0f;
        const float title_top_r = std::min(max_title_r, title_tx + w_pre + w_sep + w_suf + 20.0f);
        const float title_bot_r = title_top_r - slant_t;

        // 2a. Hanging slanted sub-banner showing player's car full name (clear of SEL!)
        const std::string car_up = to_upper_v5(data.car_name.empty() ? "PLAYER CAR" : data.car_name);
        const float sub_y0 = ban_y + title_h;
        const float sub_y1 = sub_y0 + sub_h;
        const float sub_l_top = seam_mid_x + 1.0f;
        const float sub_l_bot = shield_bot_r - 1.5f;
        const float max_sub_w = std::max(90.0f, max_title_r - sub_l_top - 16.0f);
        const std::string clipped_car = dspec::font_clip(gt3r::FontFace::Title, 7.6f, car_up, max_sub_w);
        const float sub_r_top = sub_l_top + dspec::font_width(gt3r::FontFace::Title, 7.6f, clipped_car) + 18.0f;
        const float sub_r_bot = sub_r_top - slant_u;

        draw_slanted_quad_v(r, sub_l_top, sub_r_top, sub_l_bot, sub_r_bot, sub_y0, sub_y1,
                            Color{26, 32, 42, 224}, Color{16, 20, 28, 228});
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 255, 255, 255, 44);
        SDL_RenderLine(r, sub_l_bot, sub_y1, sub_r_bot, sub_y1);
        SDL_RenderLine(r, sub_r_top, sub_y0, sub_r_bot, sub_y1);
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.6f, sub_l_top + 7.0f,
                         sub_y0 + (sub_h - dspec::font_cap(gt3r::FontFace::Title, 7.6f)) * 0.5f,
                         clipped_car, Color{226, 234, 246, 242});

        // 2b. Right slanted title bar
        draw_slanted_quad_v(r, shield_top_r, title_top_r, seam_mid_x, title_bot_r, ban_y, ban_y + title_h,
                            Color{22, 27, 36, 242}, Color{11, 14, 20, 246});
        SDL_SetRenderDrawColor(r, 255, 255, 255, 48);
        SDL_RenderLine(r, seam_mid_x, ban_y + title_h, title_bot_r, ban_y + title_h);
        SDL_RenderLine(r, title_top_r, ban_y, title_bot_r, ban_y + title_h);

        const float title_ty = ban_y + 1.5f + (title_h - dspec::font_cap(gt3r::FontFace::Title, 11.8f)) * 0.5f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx, title_ty, pre_lbl, Color{250, 252, 255, 255});
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx + w_pre, title_ty, sep_lbl, Color{138, 150, 170, 226});
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx + w_pre + w_sep, title_ty, suf_lbl, Color{250, 252, 255, 255});

        // 2c. Left dark slanted badge shield (GT4 D-SPEC 7)
        draw_slanted_quad_v(r, 0.0f, shield_top_r, 0.0f, shield_bot_r, ban_y, ban_y + shield_h,
                            Color{26, 32, 42, 246}, Color{11, 14, 20, 250});
        SDL_SetRenderDrawColor(r, 255, 255, 255, 58);
        SDL_RenderLine(r, 0.0f, ban_y + shield_h, shield_bot_r, ban_y + shield_h);
        SDL_RenderLine(r, shield_top_r, ban_y, shield_bot_r, ban_y + shield_h);
        if (badge.tex) {
            SDL_SetTextureColorMod(badge.tex, 255, 255, 255);
            SDL_SetTextureAlphaMod(badge.tex, 255);
            const SDL_FRect bdst{10.0f, ban_y + 3.2f, 50.0f, 25.0f};
            SDL_RenderTexture(r, badge.tex, nullptr, &bdst);
        }

        // 2d. Continuous F1 Crimson Top Stripe
        draw_slanted_quad_v(r, 0.0f, title_top_r, 0.0f, title_top_r - 0.8f, ban_y, ban_y + 2.0f,
                            Color{232, 42, 52, 252}, Color{206, 32, 42, 248});
    }

    // 3. Main Centered 2-Column F1 Pit Wall Container (100% Touch-Safe!)
    const float safe_l = touch ? sz.lower_left : (S.x + 28.0f);
    const float safe_r = touch ? sz.lower_right : (S.right() - 28.0f);
    const float max_total_w = touch ? std::max(380.0f, (safe_r - safe_l) + 92.0f) : (W - 88.0f);
    const float total_w = std::min(max_total_w, 528.0f);
    const float col_gap = 8.0f;
    const float left_w = std::round((total_w - col_gap) * 0.59f);
    const float right_w = (total_w - col_gap) - left_w;
    const float dock_h = 28.0f;
    const float dock_y = H - 17.0f - dock_h - 6.0f;
    const float main_y = 58.0f;
    const float main_h = std::min(204.0f, std::max(168.0f, dock_y - main_y - 10.0f));
    const float main_x = (W - total_w) * 0.5f;

    // --- 3A. LEFT PANEL: PERFORMANCE & DRIVING SETUP (5 rows: Power, Weight, Top Speed, Driving Aids, Transmission) ---
    {
        const UiRect lp{main_x, main_y, left_w, main_h};
        draw_aa_fill(r, lp.x + 2.0f, lp.y + 5.0f, lp.w, lp.h, 6.0f, Color{0, 0, 0, 118});
        draw_aa_fill(r, lp.x, lp.y, lp.w, lp.h, 5.5f, Color{14, 18, 26, 224});
        dspec::draw_grad_v(r, lp.x + 1.0f, lp.y + 1.0f, lp.w - 2.0f, 24.0f,
                           Color{255, 255, 255, 10}, Color{255, 255, 255, 0});
        draw_aa_frame(r, lp.x, lp.y, lp.w, lp.h, 5.5f, false, Color{255, 255, 255, 52});

        const float pad = 9.0f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.6f, lp.x + pad, lp.y + 8.0f,
                         dspec::tr("PERFORMANCE & DRIVING SETUP", "PERFORMA & KENDALI"), Color{168, 180, 200, 232});
        ui.fill(lp.x + pad, lp.y + 21.0f, lp.w - pad * 2.0f, 0.7f, Color{255, 255, 255, 28});

        const float rows_y0 = lp.y + 26.0f;
        const float rows_avail_h = lp.bottom() - rows_y0 - 8.0f;
        const float row_gap = 4.5f;
        const float row_h = (rows_avail_h - row_gap * 4.0f) / 5.0f;

        for (int i = 0; i < 5; ++i) {
            const QuickTuneSlot& sl = data.slots[static_cast<std::size_t>(i)];
            const bool is_sel = (qt_focus_slot_ == i);
            const UiRect rr{lp.x + pad, rows_y0 + float(i) * (row_h + row_gap), lp.w - pad * 2.0f, row_h};

            if (is_sel) {
                draw_aa_frame(r, rr.x - 1.4f, rr.y - 1.4f, rr.w + 2.8f, rr.h + 2.8f, 5.5f, true, Color{255, 255, 255, 68});
                draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 4.5f, Color{240, 244, 252, 252});
            } else if (!sl.enabled) {
                draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 4.5f, Color{20, 24, 33, 152});
                draw_aa_frame(r, rr.x, rr.y, rr.w, rr.h, 4.5f, false, Color{255, 255, 255, 22});
            } else {
                draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 4.5f, Color{26, 31, 42, 212});
                draw_aa_frame(r, rr.x, rr.y, rr.w, rr.h, 4.5f, false, Color{255, 255, 255, 36});
            }

            const Color lbl_c = is_sel ? Color{14, 18, 26, 255}
                                       : (sl.enabled ? Color{236, 242, 252, 245} : Color{122, 134, 154, 185});
            const Color val_c = is_sel ? Color{12, 16, 24, 255}
                                       : (sl.enabled ? Color{246, 250, 255, 252} : Color{122, 134, 154, 185});
            const float ty = rr.y + (rr.h - dspec::font_cap(gt3r::FontFace::Title, 10.0f)) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 10.0f, rr.x + 9.0f, ty, sl.label, lbl_c);

            if (sl.is_slider) {
                // Zero-center horizontal precision telemetry slider matching approved preview!
                const float val_w = 50.0f;
                const float lim_w = (i < 2) ? 24.0f : 6.0f;
                const float track_l = rr.x + rr.w * 0.36f + lim_w;
                const float track_r = rr.right() - val_w - lim_w - 4.0f;
                const float track_w = std::max(38.0f, track_r - track_l);
                const float cy = rr.y + rr.h * 0.5f;

                if (i < 2) {
                    const char* l_lim = (i == 0) ? "-20%" : "-10%";
                    const char* r_lim = (i == 0) ? "+20%" : "+10%";
                    const Color lim_c = is_sel ? Color{64, 72, 86, 220} : Color{148, 160, 180, 210};
                    const float ly = rr.y + (rr.h - dspec::font_cap(gt3r::FontFace::Title, 7.6f)) * 0.5f;
                    dspec::font_right(ui, gt3r::FontFace::Title, 7.6f, track_l - 4.0f, ly, l_lim, lim_c);
                    dspec::font_draw(ui, gt3r::FontFace::Title, 7.6f, track_r + 4.0f, ly, r_lim, lim_c);
                }

                // Base track + 5 precision ticks
                const Color trk_bg = is_sel ? Color{146, 156, 172, 220}
                                            : (sl.enabled ? Color{76, 86, 104, 210} : Color{48, 54, 68, 160});
                ui.fill(track_l, cy - 1.5f, track_w, 3.0f, trk_bg);
                const Color tick_c = is_sel ? Color{96, 106, 122, 220} : Color{156, 168, 188, 140};
                for (int t = 0; t <= 4; ++t) {
                    const float tx = track_l + track_w * (float(t) * 0.25f);
                    const float th = (t == 0 || t == 2 || t == 4) ? 8.5f : 5.5f;
                    ui.fill(tx - 0.5f, cy - th * 0.5f, 1.0f, th, tick_c);
                }

                if (sl.enabled && sl.max_val > sl.min_val) {
                    const float u = std::clamp(float(sl.cur_val - sl.min_val) / float(sl.max_val - sl.min_val), 0.0f, 1.0f);
                    const float kx = track_l + u * track_w;
                    const float zero_u = (sl.min_val < 0 && sl.max_val > 0)
                                             ? std::clamp(float(-sl.min_val) / float(sl.max_val - sl.min_val), 0.0f, 1.0f)
                                             : 0.0f;
                    const float zx = track_l + zero_u * track_w;
                    const Color fill_c = (i == 0) ? Color{228, 42, 52, 245}
                                                  : (i == 1 ? (sl.cur_val <= 0 ? Color{74, 206, 134, 235} : Color{236, 148, 54, 235})
                                                            : Color{186, 202, 226, 235});
                    const float fx0 = std::min(zx, kx);
                    const float fw = std::fabs(kx - zx);
                    if (fw > 0.5f) ui.fill(fx0, cy - 1.7f, fw, 3.4f, fill_c);

                    // Crisp vertical thumb marker
                    const UiRect knob{kx - 2.0f, cy - 5.5f, 4.0f, 11.0f};
                    draw_aa_fill(r, knob.x, knob.y, knob.w, knob.h, 1.5f, is_sel ? Color{250, 252, 255, 255} : Color{236, 242, 252, 248});
                    draw_aa_frame(r, knob.x, knob.y, knob.w, knob.h, 1.5f, false, is_sel ? Color{36, 42, 54, 220} : Color{16, 20, 28, 190});

                    qt_slider_hits_.add(UiRect{track_l - 4.0f, rr.y, track_w + 8.0f, rr.h}, i);
                }

                dspec::font_right(ui, gt3r::FontFace::Title, 10.2f, rr.right() - 8.0f, ty, sl.value, val_c);
            } else {
                // Option selector (< VALUE >)
                const float val_zone_w = rr.w * 0.54f;
                const float arrow_w = 20.0f;
                const UiRect lh{rr.right() - val_zone_w, rr.y, arrow_w, rr.h};
                const UiRect rh{rr.right() - arrow_w, rr.y, arrow_w, rr.h};
                const Color chev_c = is_sel ? Color{24, 30, 42, 235} : Color{186, 198, 218, 215};
                if (sl.enabled) {
                    draw_chevron_l(r, lh.x + arrow_w * 0.5f, rr.y + rr.h * 0.5f, 3.4f, chev_c);
                    draw_chevron_r(r, rh.x + arrow_w * 0.5f, rr.y + rr.h * 0.5f, 3.4f, chev_c);
                    qt_left_hits_.add(lh, i);
                    qt_right_hits_.add(rh, i);
                }
                const float vx = lh.right();
                const float vw = std::max(24.0f, rh.x - vx);
                dspec::font_center_in(ui, gt3r::FontFace::Title, 10.0f, vx, vw, ty,
                                      dspec::font_clip(gt3r::FontFace::Title, 10.0f, sl.value, vw - 2.0f), val_c);
            }

            if (sl.enabled) {
                qt_row_hits_.add(rr, i);
                ui.touch_first(rr);
            }
        }
    }

    // --- 3B. RIGHT TOP CARD: LIVE TELEMETRY (HP + Delta, KG + Delta, KG/HP Ratio + Stock-vs-Tuned Bars!) ---
    const float rx = main_x + left_w + col_gap;
    const float card_gap = 7.0f;
    const float top_card_h = std::round(main_h * 0.42f);
    const float bot_card_y = main_y + top_card_h + card_gap;
    const float bot_card_h = main_h - top_card_h - card_gap;

    {
        const UiRect tc{rx, main_y, right_w, top_card_h};
        draw_aa_fill(r, tc.x + 2.0f, tc.y + 4.0f, tc.w, tc.h, 6.0f, Color{0, 0, 0, 114});
        draw_aa_fill(r, tc.x, tc.y, tc.w, tc.h, 5.5f, Color{14, 18, 26, 224});
        dspec::draw_grad_v(r, tc.x + 1.0f, tc.y + 1.0f, tc.w - 2.0f, 20.0f,
                           Color{255, 255, 255, 10}, Color{255, 255, 255, 0});
        draw_aa_frame(r, tc.x, tc.y, tc.w, tc.h, 5.5f, false, Color{255, 255, 255, 52});

        const float pad = 8.5f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.6f, tc.x + pad, tc.y + 7.5f,
                         dspec::tr("LIVE TELEMETRY", "TELEMETRI LANGSUNG"), Color{168, 180, 200, 232});
        ui.fill(tc.x + pad, tc.y + 19.5f, tc.w - pad * 2.0f, 0.7f, Color{255, 255, 255, 26});

        const float ry0 = tc.y + 24.0f;
        const float step = (tc.bottom() - ry0 - 6.0f) / 3.0f;
        const float bar_x = tc.x + tc.w * 0.56f;
        const float bar_w = std::max(34.0f, tc.right() - pad - bar_x);

        auto draw_telem_row = [&](int idx, const std::string& main_v, const std::string& delta_v,
                                  bool delta_good, float base_u, float live_u) {
            const float y = ry0 + float(idx) * step;
            const float cy = y + step * 0.45f;
            const float ty = cy - dspec::font_cap(gt3r::FontFace::Title, 10.2f) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 10.2f, tc.x + pad, ty, main_v, Color{248, 250, 255, 255});

            if (!delta_v.empty()) {
                const float mw = dspec::font_width(gt3r::FontFace::Title, 10.2f, main_v);
                const float dw = dspec::font_width(gt3r::FontFace::Title, 7.6f, delta_v) + 7.0f;
                const UiRect db{tc.x + pad + mw + 4.5f, cy - 5.8f, dw, 11.6f};
                if (db.right() < bar_x - 3.0f) {
                    const Color bg = delta_good ? Color{36, 128, 76, 185} : Color{168, 42, 48, 195};
                    const Color fg = delta_good ? Color{124, 242, 168, 255} : Color{255, 162, 166, 255};
                    draw_aa_fill(r, db.x, db.y, db.w, db.h, 2.0f, bg);
                    dspec::font_center_in(ui, gt3r::FontFace::Title, 7.6f, db.x, db.w,
                                          db.y + (db.h - dspec::font_cap(gt3r::FontFace::Title, 7.6f)) * 0.5f, delta_v, fg);
                }
            }

            // Stock-vs-Tuned horizontal comparison bar with crisp vertical live tick
            ui.fill(bar_x, cy - 1.5f, bar_w, 3.0f, Color{58, 66, 82, 200});
            const float bu = std::clamp(base_u, 0.08f, 0.96f);
            const float lu = std::clamp(live_u, 0.08f, 0.98f);
            ui.fill(bar_x, cy - 1.5f, bar_w * std::min(bu, lu), 3.0f, Color{164, 176, 196, 215});
            if (std::fabs(lu - bu) > 0.005f) {
                const float x0 = bar_x + bar_w * std::min(bu, lu);
                const float w0 = bar_w * std::fabs(lu - bu);
                ui.fill(x0, cy - 1.6f, w0, 3.2f, delta_good ? Color{78, 214, 134, 245} : Color{234, 68, 76, 245});
            }
            ui.fill(bar_x + bar_w * lu - 0.8f, cy - 4.2f, 1.6f, 8.4f, Color{246, 250, 255, 245});
        };

        // Row 0: Live HP
        const std::string hp_txt = data.live_hp > 0 ? (format_commas_v5(data.live_hp) + " HP") : "-- HP";
        const int d_hp = (data.live_hp > 0 && data.base_hp > 0) ? (data.live_hp - data.base_hp) : 0;
        const std::string d_hp_txt = (d_hp != 0) ? ((d_hp > 0 ? "+" : "") + std::to_string(d_hp) + " HP") : "";
        draw_telem_row(0, hp_txt, d_hp_txt, d_hp >= 0,
                       float(data.base_hp) / 1000.0f, float(data.live_hp) / 1000.0f);

        // Row 1: Live KG (lighter is faster -> delta_good when d_kg <= 0!)
        const std::string kg_txt = data.live_kg > 0 ? (format_commas_v5(data.live_kg) + " KG") : "-- KG";
        const int d_kg = (data.live_kg > 0 && data.base_kg > 0) ? (data.live_kg - data.base_kg) : 0;
        const std::string d_kg_txt = (d_kg != 0) ? ((d_kg > 0 ? "+" : "") + std::to_string(d_kg) + " KG") : "";
        draw_telem_row(1, kg_txt, d_kg_txt, d_kg <= 0,
                       float(data.base_kg) / 1800.0f, float(data.live_kg) / 1800.0f);

        // Row 2: Power-to-Weight Ratio (KG/HP)
        std::string ratio_txt = "-- KG/HP";
        float base_r = 0.5f, live_r = 0.5f;
        if (data.live_hp > 10 && data.live_kg > 100) {
            char rbuf[32];
            const float ratio = float(data.live_kg) / float(data.live_hp);
            std::snprintf(rbuf, sizeof(rbuf), "%.2f KG/HP", double(ratio));
            ratio_txt = rbuf;
            const float bratio = (data.base_hp > 10 && data.base_kg > 100) ? (float(data.base_kg) / float(data.base_hp)) : ratio;
            base_r = std::clamp(1.0f - (bratio - 0.8f) / 6.0f, 0.12f, 0.96f);
            live_r = std::clamp(1.0f - (ratio - 0.8f) / 6.0f, 0.12f, 0.96f);
        }
        draw_telem_row(2, ratio_txt, "", live_r >= base_r, base_r, live_r);
    }

    // --- 3C. RIGHT BOTTOM CARD: TIRE STRATEGY (4-Wheel Schematic + 3 Live Tire Selectors!) ---
    {
        const UiRect bc{rx, bot_card_y, right_w, bot_card_h};
        draw_aa_fill(r, bc.x + 2.0f, bc.y + 4.0f, bc.w, bc.h, 6.0f, Color{0, 0, 0, 114});
        draw_aa_fill(r, bc.x, bc.y, bc.w, bc.h, 5.5f, Color{14, 18, 26, 224});
        dspec::draw_grad_v(r, bc.x + 1.0f, bc.y + 1.0f, bc.w - 2.0f, 20.0f,
                           Color{255, 255, 255, 10}, Color{255, 255, 255, 0});
        draw_aa_frame(r, bc.x, bc.y, bc.w, bc.h, 5.5f, false, Color{255, 255, 255, 52});

        const float pad = 8.5f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.6f, bc.x + pad, bc.y + 7.0f,
                         dspec::tr("TIRE STRATEGY", "STRATEGI BAN"), Color{168, 180, 200, 232});
        ui.fill(bc.x + pad, bc.y + 18.5f, bc.w - pad * 2.0f, 0.7f, Color{255, 255, 255, 26});

        // Top-down 4-wheel axle schematic with live Front & Rear tire compound capsules!
        const float list_h = 52.0f;
        const float diag_y = bc.y + 20.0f;
        const float diag_h = std::max(32.0f, bc.bottom() - list_h - diag_y - 4.0f);
        const TireBadgeInfo f_tb = resolve_tire_badge(data.slots[6].value, -1);
        const TireBadgeInfo r_tb = resolve_tire_badge(data.slots[7].value, -1);
        draw_qt_tire_schematic(r, ui, UiRect{bc.x + pad, diag_y, bc.w - pad * 2.0f, diag_h}, f_tb, r_tb);

        // 3 compact interactive tire selector rows (5=TireType, 6=FrontTires, 7=RearTires)
        const float t_y0 = bc.bottom() - list_h - 4.0f;
        const float t_gap = 2.5f;
        const float t_rh = (list_h - t_gap * 2.0f) / 3.0f;
        for (int k = 0; k < 3; ++k) {
            const int slot_i = 5 + k;
            const QuickTuneSlot& sl = data.slots[static_cast<std::size_t>(slot_i)];
            const bool is_sel = (qt_focus_slot_ == slot_i);
            const UiRect rr{bc.x + pad - 2.0f, t_y0 + float(k) * (t_rh + t_gap), bc.w - (pad - 2.0f) * 2.0f, t_rh};

            if (is_sel) {
                draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 3.0f, Color{240, 244, 252, 250});
            } else if (!sl.enabled) {
                draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 3.0f, Color{20, 24, 33, 120});
            } else {
                draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 3.0f, Color{255, 255, 255, 10});
            }

            const Color lc = is_sel ? Color{16, 20, 28, 255} : (sl.enabled ? Color{176, 188, 208, 230} : Color{106, 118, 136, 175});
            const Color vc = is_sel ? Color{12, 16, 24, 255} : (sl.enabled ? Color{246, 250, 255, 250} : Color{106, 118, 136, 175});
            const float ty = rr.y + (rr.h - dspec::font_cap(gt3r::FontFace::Title, 7.8f)) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 7.8f, rr.x + 5.0f, ty, sl.label + ":", lc);

            const float val_zone_w = rr.w * 0.58f;
            const float arr_w = 14.0f;
            const UiRect lh{rr.right() - val_zone_w, rr.y, arr_w, rr.h};
            const UiRect rh{rr.right() - arr_w, rr.y, arr_w, rr.h};
            if (sl.enabled) {
                draw_chevron_l(r, lh.x + arr_w * 0.5f, rr.y + rr.h * 0.5f, 2.8f, vc);
                draw_chevron_r(r, rh.x + arr_w * 0.5f, rr.y + rr.h * 0.5f, 2.8f, vc);
                qt_left_hits_.add(lh, slot_i);
                qt_right_hits_.add(rh, slot_i);
                qt_row_hits_.add(rr, slot_i);
                ui.touch_first(rr);
            }
            const float vx = lh.right();
            const float vw = std::max(24.0f, rh.x - vx);
            dspec::font_center_in(ui, gt3r::FontFace::Title, 7.8f, vx, vw, ty,
                                  dspec::font_clip(gt3r::FontFace::Title, 7.8f, sl.value, vw - 2.0f), vc);
        }
    }

    // 4. Bottom Floating Frosted-Glass Action Dock (APPLY SETUP / OK ✕ | RESET | CANCEL △)
    {
        const std::string ok_lbl = dspec::tr("APPLY SETUP / OK", "TERAPKAN / OK");
        const std::string rst_lbl = "RESET";
        const std::string can_lbl = dspec::tr("CANCEL", "BATAL");

        const float ok_w = std::max(110.0f, dspec::font_width(gt3r::FontFace::Title, 9.4f, ok_lbl) + 30.0f);
        const float rst_w = std::max(54.0f, dspec::font_width(gt3r::FontFace::Title, 9.4f, rst_lbl) + 20.0f);
        const float can_w = std::max(70.0f, dspec::font_width(gt3r::FontFace::Title, 9.4f, can_lbl) + 28.0f);
        const float bgap = 6.0f;
        const float dock_w = ok_w + rst_w + can_w + bgap * 2.0f + 12.0f;
        const float dock_x = (W - dock_w) * 0.5f;

        draw_aa_fill(r, dock_x + 1.5f, dock_y + 4.0f, dock_w, dock_h, 6.0f, Color{0, 0, 0, 128});
        draw_aa_fill(r, dock_x, dock_y, dock_w, dock_h, 5.5f, Color{14, 18, 26, 226});
        draw_aa_frame(r, dock_x, dock_y, dock_w, dock_h, 5.5f, false, Color{255, 255, 255, 50});

        const float by = dock_y + 4.0f;
        const float bh = dock_h - 8.0f;
        const float ico_s = 9.5f;

        // 4a. APPLY SETUP / OK (Deep Crimson Glass matching QuickGrid!)
        qt_ok_btn_ = {dock_x + 6.0f, by, ok_w, bh};
        const bool ok_sel = (qt_focus_slot_ == 8);
        if (ok_sel) {
            draw_aa_frame(r, qt_ok_btn_.x - 1.5f, qt_ok_btn_.y - 1.5f, qt_ok_btn_.w + 3.0f, qt_ok_btn_.h + 3.0f,
                          4.5f, true, Color{236, 46, 56, 110});
        }
        draw_aa_fill(r, qt_ok_btn_.x, qt_ok_btn_.y, qt_ok_btn_.w, qt_ok_btn_.h, 3.5f,
                     ok_sel ? Color{164, 24, 34, 248} : Color{118, 20, 28, 232});
        dspec::draw_grad_v(r, qt_ok_btn_.x + 1.0f, qt_ok_btn_.y + 1.0f, qt_ok_btn_.w - 2.0f, qt_ok_btn_.h * 0.5f,
                           Color{255, 255, 255, u8(ok_sel ? 26 : 14)}, Color{255, 255, 255, 0});
        draw_aa_frame(r, qt_ok_btn_.x, qt_ok_btn_.y, qt_ok_btn_.w, qt_ok_btn_.h, 3.5f, ok_sel,
                      ok_sel ? Color{248, 64, 74, 255} : Color{226, 48, 58, 215});
        {
            const float tw = dspec::font_width(gt3r::FontFace::Title, 9.4f, ok_lbl);
            const float x0 = qt_ok_btn_.x + (qt_ok_btn_.w - (tw + 4.5f + ico_s)) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, x0,
                             qt_ok_btn_.y + (qt_ok_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 9.4f)) * 0.5f,
                             ok_lbl, Color{250, 252, 255, 255});
            draw_brand_icon(r, icons.tex, 1, 2, SDL_FRect{x0 + tw + 4.5f, qt_ok_btn_.y + (qt_ok_btn_.h - ico_s) * 0.5f, ico_s, ico_s}, 248);
        }
        ui.touch_first(qt_ok_btn_);

        // 4b. RESET
        qt_reset_btn_ = {qt_ok_btn_.right() + bgap, by, rst_w, bh};
        const bool rst_sel = (qt_focus_slot_ == 9);
        draw_aa_fill(r, qt_reset_btn_.x, qt_reset_btn_.y, qt_reset_btn_.w, qt_reset_btn_.h, 3.5f,
                     rst_sel ? Color{240, 244, 252, 248} : Color{28, 34, 46, 216});
        if (!rst_sel) draw_aa_frame(r, qt_reset_btn_.x, qt_reset_btn_.y, qt_reset_btn_.w, qt_reset_btn_.h, 3.5f, false, Color{255, 255, 255, 42});
        dspec::font_center_in(ui, gt3r::FontFace::Title, 9.4f, qt_reset_btn_.x, qt_reset_btn_.w,
                              qt_reset_btn_.y + (qt_reset_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 9.4f)) * 0.5f,
                              rst_lbl, rst_sel ? Color{14, 18, 26, 255} : Color{236, 242, 252, 245});
        ui.touch_first(qt_reset_btn_);

        // 4c. CANCEL △
        qt_cancel_btn_ = {qt_reset_btn_.right() + bgap, by, can_w, bh};
        const bool can_sel = (qt_focus_slot_ == 10);
        draw_aa_fill(r, qt_cancel_btn_.x, qt_cancel_btn_.y, qt_cancel_btn_.w, qt_cancel_btn_.h, 3.5f,
                     can_sel ? Color{240, 244, 252, 248} : Color{28, 34, 46, 216});
        if (!can_sel) draw_aa_frame(r, qt_cancel_btn_.x, qt_cancel_btn_.y, qt_cancel_btn_.w, qt_cancel_btn_.h, 3.5f, false, Color{255, 255, 255, 42});
        {
            const float tw = dspec::font_width(gt3r::FontFace::Title, 9.4f, can_lbl);
            const float x0 = qt_cancel_btn_.x + (qt_cancel_btn_.w - (tw + 4.5f + ico_s)) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, x0,
                             qt_cancel_btn_.y + (qt_cancel_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 9.4f)) * 0.5f,
                             can_lbl, can_sel ? Color{14, 18, 26, 255} : Color{236, 242, 252, 245});
            draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{x0 + tw + 4.5f, qt_cancel_btn_.y + (qt_cancel_btn_.h - ico_s) * 0.5f, ico_s, ico_s}, 248);
        }
        ui.touch_first(qt_cancel_btn_);
    }

    // 5. Clean Subtle Footer Hint (Touch-Safe!)
    {
        constexpr float kFootH = 16.0f;
        const float foot_y = H - kFootH;
        const float p_ico = 9.5f;
        const float py_ico = foot_y + (kFootH - p_ico) * 0.5f;
        const float py_txt = foot_y + (kFootH - dspec::font_cap(gt3r::FontFace::Title, 8.0f)) * 0.5f;
        const std::string l1 = dspec::tr("ADJUST / APPLY", "UBAH / TERAPKAN");
        const std::string l2 = dspec::tr("CANCEL", "BATAL");
        const float w1 = p_ico + 4.0f + dspec::font_width(gt3r::FontFace::Title, 8.0f, l1);
        const float w2 = p_ico + 4.0f + dspec::font_width(gt3r::FontFace::Title, 8.0f, l2);
        const float gap = 14.0f;
        const float tot = w1 + gap + w2;
        float px = touch ? (safe_l + ((safe_r - safe_l) - tot) * 0.5f) : (S.x + 16.0f);
        draw_brand_icon(r, icons.tex, 1, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 240);
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.0f, px + p_ico + 4.0f, py_txt, l1, Color{216, 224, 240, 226});
        px += w1 + gap;
        draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 240);
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.0f, px + p_ico + 4.0f, py_txt, l2, Color{216, 224, 240, 226});
    }
}

// ============================================================================
// 5. OptionRoot — Opsi 2: F1 Pit Wall System Setup (3-Column + Smooth Scroll)
// ============================================================================
namespace {

struct OptionGroup {
    std::string title;
    struct Tile {
        std::shared_ptr<LiveWidget> widget;
        std::string label;
        std::string picture;
        int flat_index = 0;
    };
    std::vector<Tile> tiles;
};

struct OptionAtlasIcon {
    int row = 3;
    int col = 10;
};

struct OptionModuleMeta {
    std::string subtitle;
    std::string description;
    std::array<std::string, 4> includes;
    int include_count = 0;
};

std::vector<OptionGroup> collect_option_groups(Runtime& rt, LiveWidget& page, std::vector<std::shared_ptr<LiveWidget>>& flat_tiles) {
    std::vector<OptionGroup> groups;
    const auto scroll = page.child("ScrollWindow");
    const auto clip = scroll ? scroll->child("clip") : nullptr;
    const auto space = clip ? clip->child("space") : nullptr;
    if (!space) return groups;

    for (const auto& w : space->children) {
        if (!w || !w->visible()) continue;
        const auto bg = w->child("bg");
        const std::string pic = bg ? bg->data.text("image_path") : std::string();
        if (pic.empty()) {
            OptionGroup g;
            g.title = trim_v5(widget_text_v5(rt, &page, w.get()));
            if (g.title.empty()) g.title = maker_display_name(w->name);
            groups.push_back(std::move(g));
        } else if (w->can_focus()) {
            if (groups.empty()) groups.push_back(OptionGroup{dspec::tr("GENERAL", "UMUM"), {}});
            OptionGroup::Tile t;
            t.widget = w;
            t.picture = pic;
            t.label = trim_v5(widget_text_v5(rt, &page, w.get()));
            if (t.label.empty()) t.label = maker_display_name(w->name);
            t.flat_index = int(flat_tiles.size());
            flat_tiles.push_back(w);
            groups.back().tiles.push_back(std::move(t));
        }
    }
    // Remove any empty header groups
    groups.erase(std::remove_if(groups.begin(), groups.end(), [](const OptionGroup& g) { return g.tiles.empty(); }), groups.end());
    return groups;
}

std::string option_cat_display_title(const std::string& raw) {
    const std::string u = to_upper_v5(trim_v5(raw));
    if (u == "GENERAL") return dspec::tr("GENERAL", "UMUM");
    if (u == "ARCADE MODE" || u == "ARCADE") return dspec::tr("ARCADE MODE", "MODE ARKADE");
    if (u == "PHOTO MODE" || u == "PHOTO") return dspec::tr("PHOTO MODE", "MODE FOTO");
    if (u == "CONTROLLERS" || u == "CONTROLLER") return dspec::tr("CONTROLLERS", "KONTROLER");
    if (u == "MISCELLANEOUS" || u == "MISC") return dspec::tr("MISCELLANEOUS", "LAIN-LAIN");
    return u;
}

OptionAtlasIcon option_category_atlas_icon(const std::string& title) {
    const std::string low = to_lower_v5(title);
    if (low.find("general") != std::string::npos || low.find("umum") != std::string::npos) return {3, 0};
    if (low.find("arcade") != std::string::npos || low.find("arkade") != std::string::npos) return {2, 7};
    if (low.find("photo") != std::string::npos || low.find("foto") != std::string::npos) return {3, 8};
    if (low.find("control") != std::string::npos || low.find("pad") != std::string::npos || low.find("steer") != std::string::npos)
        return {3, 9};
    return {3, 10};
}

OptionAtlasIcon option_tile_atlas_icon(const std::string& key, const std::string& group_title) {
    const std::string low = to_lower_v5(key);
    const std::string glow = to_lower_v5(group_title);
    auto has = [&](const char* s) { return low.find(s) != std::string::npos; };

    if (has("2p") || has("2-player") || has("split") || has("battle")) return {3, 5};
    if (has("lan") || has("net") || has("multi")) return {3, 6};
    if (has("course") || has("track") || has("regist")) return {3, 7};
    if (has("photo") || has("camera") || has("lab") || has("foto") || has("print")) return {3, 8};
    if (has("picture") || has("quality") || has("color") || has("bright") || has("flicker") || has("gambar")) return {3, 3};
    if (has("screen") || has("display") || has("monitor") || has("aspect") || has("layar")) return {3, 2};
    if (has("sound") || has("audio") || has("bgm") || has("music") || has("volume") || has("suara")) return {3, 4};
    if (has("replay")) return {3, 1};
    if (has("unit") || has("speed") || has("metric") || has("mph") || has("km")) return {3, 11};
    if (has("autosave") || has("auto_save") || has("save") || has("memory") || has("memcard")) return {3, 12};
    if (has("opening") || has("movie") || has("demo") || has("intro") || has("video") || has("cinema")) return {3, 13};
    if (has("lang") || has("locale") || has("region") || has("bahasa")) return {3, 14};
    if (has("utility") || has("data") || has("storage") || has("file") || has("credit") || has("record") || has("clear") || has("reset"))
        return {3, 15};
    if (has("control") || has("pad") || has("wheel") || has("steer") || has("dualshock") || has("button") || has("key") ||
        (has("setting") && glow.find("control") != std::string::npos))
        return {3, 9};
    if (has("spec") || has("misc") || has("secret") || has("mod") || has("cheat") || has("extra") || has("prize") || has("random"))
        return {3, 10};
    if (has("race") || has("arcade") || has("balap")) return {3, 0};
    if (glow.find("misc") != std::string::npos) return {3, 10};
    return {3, 0};
}

OptionModuleMeta describe_option_module(const std::string& label, const std::string& key, const std::string& group_title) {
    const std::string low = to_lower_v5(label + " " + key);
    const std::string glow = to_lower_v5(group_title);
    auto has = [&](const char* s) { return low.find(s) != std::string::npos; };

    if (has("2p") || has("2-player") || has("battle") || has("split")) {
        return {
            dspec::tr("Split-screen rules, time limit & handicap", "Aturan split-screen, batas waktu & handicap"),
            dspec::tr("Configure local 2-player head-to-head race settings including tire wear, time limit, boost, and split-screen display.",
                      "Atur balapan lokal 2-pemain termasuk keausan ban, batas waktu, boost, dan tampilan layar terpisah."),
            {{dspec::tr("Time Limit & Lap Count", "Batas Waktu & Jumlah Lap"),
              dspec::tr("Tire Damage & Fuel Wear", "Keausan Ban & Bahan Bakar"),
              dspec::tr("Boost & Catch-Up Balance", "Keseimbangan Boost & Catch-Up"),
              dspec::tr("2P Handicap Rules", "Aturan Handicap 2P")}},
            4,
        };
    }
    if (has("lan") || has("net")) {
        return {
            dspec::tr("Multi-monitor, host IP & local network", "Multi-monitor, host IP & jaringan lokal"),
            dspec::tr("Adjust local network race parameters, host/client role, and multi-screen synchronization for LAN sessions.",
                      "Sesuaikan parameter balapan jaringan lokal, peran host/klien, dan sinkronisasi multi-layar LAN."),
            {{dspec::tr("LAN Race Host & Client", "Host & Klien Balap LAN"),
              dspec::tr("Multi-Monitor View Angle", "Sudut Pandang Multi-Monitor"),
              dspec::tr("Network Packet Sync", "Sinkronisasi Paket Jaringan"),
              dspec::tr("Room Entry Rules", "Aturan Masuk Ruangan")}},
            4,
        };
    }
    if (has("course") || has("regist")) {
        return {
            dspec::tr("Manage unlocked tracks for Arcade roster", "Kelola daftar sirkuit aktif di mode Arkade"),
            dspec::tr("Select and manage which circuits appear in quick Arcade Mode lists and favorite track rotations.",
                      "Pilih dan kelola sirkuit mana saja yang tampil di daftar Mode Arkade dan rotasi lintasan favorit."),
            {{dspec::tr("Arcade Track Pool", "Daftar Sirkuit Arkade"),
              dspec::tr("Reverse Course Visibility", "Tampilan Lintasan Terbalik"),
              dspec::tr("Category Organization", "Pengelompokan Kategori"),
              ""}},
            3,
        };
    }
    if (has("arcade") && !has("race")) {
        return {
            dspec::tr("AI difficulty, tire wear, laps & penalties", "Kesulitan AI, keausan ban, lap & penalti"),
            dspec::tr("Customize global Arcade Mode racing rules including default lap count, tire wear rate, AI pace, and time penalties.",
                      "Sesuaikan aturan global Mode Arkade seperti jumlah lap default, keausan ban, pace AI, dan penalti waktu."),
            {{dspec::tr("Default Lap Count", "Jumlah Lap Default"),
              dspec::tr("Tire Wear & Fuel Rate", "Laju Keausan Ban & BBM"),
              dspec::tr("Penalty & Wall Collision", "Penalti & Tabrakan Dinding"),
              dspec::tr("AI Difficulty Preset", "Preset Kesulitan AI")}},
            4,
        };
    }
    if (has("replay")) {
        return {
            dspec::tr("Replay cameras, cinema HUD & playback", "Kamera replay, HUD sinema & kontrol putar"),
            dspec::tr("Configure replay display mode, telemetry overlay, camera switching, and playback behavior during race replays.",
                      "Atur tampilan replay, overlay telemetri, perpindahan kamera, serta kamera FPV Cinema Drone saat memutar ulang balapan."),
            {{dspec::tr("Replay Display & HUD Mode", "Mode Tampilan & HUD Replay"),
              dspec::tr("Trackside & Chase Cameras", "Kamera Sirkuit & Chase"),
              dspec::tr("FPV Cinema Drone (R1 / L1)", "FPV Cinema Drone (R1 / L1)"),
              dspec::tr("Theater Playback Rules", "Aturan Putar Replay Theater")}},
            4,
        };
    }
    if (has("picture") || has("quality")) {
        return {
            dspec::tr("Color correction, sharpness & brightness", "Koreksi warna, ketajaman & kecerahan"),
            dspec::tr("Fine-tune racing and replay image tone, exposure balance, sharpness, and color correction filters.",
                      "Atur detail warna balapan dan replay, keseimbangan eksposur, ketajaman gambar, serta filter tampilan."),
            {{dspec::tr("Race Color Correction", "Koreksi Warna Balapan"),
              dspec::tr("Replay Color Tone", "Tone Warna Replay"),
              dspec::tr("Brightness & Contrast", "Kecerahan & Kontras"),
              dspec::tr("Sharpness & Flicker Filter", "Ketajaman & Filter Flicker")}},
            4,
        };
    }
    if (has("screen") || has("display")) {
        return {
            dspec::tr("Aspect ratio, screen position & output", "Rasio aspek, posisi layar & output video"),
            dspec::tr("Calibrate screen alignment, widescreen aspect ratio, and video output mode for crisp display framing.",
                      "Kalibrasi posisi layar, rasio widescreen 16:9, serta mode output video agar tampilan pas dan tajam."),
            {{dspec::tr("Aspect Ratio (4:3 / 16:9)", "Rasio Aspek (4:3 / 16:9)"),
              dspec::tr("Horizontal / Vertical Shift", "Geser Horizontal / Vertikal"),
              dspec::tr("Video Output Format", "Format Output Video"),
              ""}},
            3,
        };
    }
    if (has("sound") || has("audio") || has("bgm")) {
        return {
            dspec::tr("Race BGM, menu music, engine & audio mix", "BGM balap, musik menu, mesin & mix audio"),
            dspec::tr("Balance race soundtrack, menu background music, engine and tire sound effects, and stereo/surround audio output.",
                      "Seimbangkan volume musik balap, musik menu, suara mesin & ban, serta mode output stereo/surround."),
            {{dspec::tr("Race & Menu BGM Volume", "Volume BGM Balap & Menu"),
              dspec::tr("Engine & Tire SFX Level", "Level Suara Mesin & Ban"),
              dspec::tr("Playlist & Track Order", "Playlist & Urutan Lagu"),
              dspec::tr("Stereo / Surround Output", "Output Stereo / Surround")}},
            4,
        };
    }
    if (has("photo") || has("lab") || has("camera")) {
        return {
            dspec::tr("Photo quality, aspect ratio & USB export", "Kualitas foto, rasio aspek & ekspor gambar"),
            dspec::tr("Set output resolution, JPEG compression quality, aspect framing, and storage behavior for Photo Travel & Photo Drive.",
                      "Atur resolusi output, kualitas kompresi foto, rasio bingkai, serta penyimpanan untuk Photo Travel & Photo Drive."),
            {{dspec::tr("Image Quality & Resolution", "Kualitas & Resolusi Gambar"),
              dspec::tr("Photo Aspect Ratio", "Rasio Aspek Foto"),
              dspec::tr("Shutter & Save Destination", "Shutter & Folder Simpan"),
              ""}},
            3,
        };
    }
    if (has("control") || has("pad") || has("wheel") || (has("setting") && glow.find("control") != std::string::npos)) {
        return {
            dspec::tr("Button mapping, vibration & steering wheel", "Pemetaan tombol, getar & setir balap"),
            dspec::tr("Remap controller buttons, analog deadzones, vibration feedback, and steering wheel force feedback preferences.",
                      "Atur ulang tombol kontroler, sensitivitas analog, getaran, serta pengaturan setir & pedal balap."),
            {{dspec::tr("Controller Button Mapping", "Pemetaan Tombol Kontroler"),
              dspec::tr("Throttle / Brake Sensitivity", "Sensitivitas Gas & Rem"),
              dspec::tr("Vibration & Feedback", "Getaran & Force Feedback"),
              dspec::tr("Steering Assist Preset", "Preset Bantuan Kemudi")}},
            4,
        };
    }
    if (has("unit") || has("speed")) {
        return {
            dspec::tr("Speed, power, torque & distance units", "Satuan kecepatan, tenaga, torsi & jarak"),
            dspec::tr("Switch measurement units across HUD, dealership specs, and telemetry between KM/H or MPH and HP, PS, or kW.",
                      "Ubah satuan pengukuran pada HUD, dealer, dan telemetri antara KM/H atau MPH serta HP, PS, atau kW."),
            {{dspec::tr("Speed (KM/H / MPH)", "Kecepatan (KM/H / MPH)"),
              dspec::tr("Power (HP / PS / BHP / kW)", "Tenaga (HP / PS / BHP / kW)"),
              dspec::tr("Torque (kgf.m / ft-lb / Nm)", "Torsi (kgf.m / ft-lb / Nm)"),
              ""}},
            3,
        };
    }
    if (has("autosave") || has("save") || has("memory")) {
        return {
            dspec::tr("Automatic save triggers & save behavior", "Pemicu simpan otomatis & keamanan save"),
            dspec::tr("Control when Gran Turismo 4 automatically writes progress to your save data after races, purchases, and car changes.",
                      "Atur kapan Gran Turismo 4 menyimpan progres otomatis ke data save setelah balapan, pembelian, atau ganti mobil."),
            {{dspec::tr("Auto-Save On / Restricted", "Auto-Save Aktif / Terbatas"),
              dspec::tr("Post-Race Progress Sync", "Simpan Progres Pasca-Balap"),
              dspec::tr("Car Change Protection", "Proteksi Saat Ganti Mobil"),
              ""}},
            3,
        };
    }
    if (has("opening") || has("movie") || has("demo")) {
        return {
            dspec::tr("Intro cinema playback & attract demos", "Pemutaran intro sinema & demo otomatis"),
            dspec::tr("Toggle the GT4 opening movie on startup and configure idle attract-mode demonstration intervals on the title screen.",
                      "Aktifkan atau lewati video pembuka GT4 saat booting serta atur interval demo otomatis di layar judul."),
            {{dspec::tr("Startup Opening Movie", "Video Pembuka Saat Boot"),
              dspec::tr("Title Idle Demo Timer", "Timer Demo Layar Judul"),
              dspec::tr("Replay Attract Rotation", "Rotasi Demo Replay"),
              ""}},
            3,
        };
    }
    if (has("spec") || has("secret") || has("random") || has("prize") || has("mod")) {
        return {
            dspec::tr("Spec II gameplay tweaks & custom options", "Pengaturan khusus & fitur ekstra Spec II"),
            dspec::tr("Access Gran Turismo 4 Spec II enhanced gameplay switches, economy options, and custom quality-of-life features.",
                      "Akses sakelar fitur khusus Gran Turismo 4 Spec II, opsi ekonomi, dan peningkatan kualitas bermain."),
            {{dspec::tr("Spec II Gameplay Switches", "Sakelar Fitur Spec II"),
              dspec::tr("Prize & Event Randomizer", "Acak Hadiah & Event"),
              dspec::tr("HUD & Camera Enhancements", "Peningkatan HUD & Kamera"),
              ""}},
            3,
        };
    }
    if (has("race")) {
        return {
            dspec::tr("HUD display, lap counter & race info", "Tampilan HUD, penghitung lap & info balap"),
            dspec::tr("Configure on-screen HUD elements, split timers, race map, ghost car visibility, and driving display preferences.",
                      "Atur elemen HUD di layar, catatan waktu sektor, peta sirkuit, visibilitas mobil hantu, serta preferensi tampilan kemudi."),
            {{dspec::tr("Race Display & HUD Mode", "Mode Tampilan & HUD Balap"),
              dspec::tr("Lap & Split Time Overlay", "Overlay Lap & Waktu Sektor"),
              dspec::tr("Ghost Car & Map Visibility", "Mobil Hantu & Peta Sirkuit"),
              dspec::tr("View & Mirror Settings", "Pengaturan Kamera & Spion")}},
            4,
        };
    }
    return {
        dspec::tr("System configuration & gameplay preferences", "Konfigurasi sistem & preferensi permainan"),
        dspec::tr("Open this module to adjust Gran Turismo 4 Spec II system preferences and save your changes immediately.",
                  "Buka modul ini untuk menyesuaikan preferensi sistem Gran Turismo 4 Spec II dan simpan perubahan secara langsung."),
        {{dspec::tr("Live System Parameters", "Parameter Sistem Langsung"),
          dspec::tr("Saved to Active Profile", "Tersimpan ke Profil Aktif"),
          dspec::tr("Instant Apply on Exit", "Terapkan Otomatis Saat Keluar"),
          ""}},
        3,
    };
}

std::vector<std::string> wrap_text_v5(gt3r::FontFace face, float em, const std::string& text, float max_w, int max_lines) {
    std::vector<std::string> lines;
    if (text.empty() || max_w <= 12.0f || max_lines <= 0) return lines;
    std::string cur;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && (text[i] == ' ' || text[i] == '\n' || text[i] == '\r' || text[i] == '\t')) ++i;
        if (i >= text.size()) break;
        size_t j = i;
        while (j < text.size() && text[j] != ' ' && text[j] != '\n' && text[j] != '\r' && text[j] != '\t') ++j;
        const std::string word = text.substr(i, j - i);
        i = j;
        const std::string cand = cur.empty() ? word : (cur + " " + word);
        if (dspec::font_width(face, em, cand) <= max_w) {
            cur = cand;
        } else {
            if (!cur.empty()) {
                lines.push_back(cur);
                if (int(lines.size()) >= max_lines) {
                    lines.back() = dspec::font_clip(face, em, lines.back() + " " + word, max_w);
                    return lines;
                }
                cur = word;
            } else {
                lines.push_back(dspec::font_clip(face, em, word, max_w));
                if (int(lines.size()) >= max_lines) return lines;
            }
        }
    }
    if (!cur.empty() && int(lines.size()) < max_lines) lines.push_back(cur);
    return lines;
}

void draw_chevron_right_v5(SDL_Renderer* r, float cx, float cy, float half_h, Color c) {
    if (!r) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const float w = half_h * 0.72f;
    for (int t = 0; t < 2; ++t) {
        const float ox = float(t) * 0.7f;
        SDL_RenderLine(r, cx - w * 0.5f + ox, cy - half_h, cx + w * 0.5f + ox, cy);
        SDL_RenderLine(r, cx + w * 0.5f + ox, cy, cx - w * 0.5f + ox, cy + half_h);
    }
}

} // namespace

DspecMenuUi::Action DspecMenuUi::update_option(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    std::vector<std::shared_ptr<LiveWidget>> flat;
    const auto groups = collect_option_groups(rt, page, flat);

    // Locate currently focused (gi, ci)
    int gi = -1, ci = -1;
    const LiveWidget* foc = rt.focused();
    for (size_t g = 0; g < groups.size(); ++g) {
        for (size_t c = 0; c < groups[g].tiles.size(); ++c) {
            if (groups[g].tiles[c].widget.get() == foc) {
                gi = int(g), ci = int(c);
                break;
            }
        }
        if (gi >= 0) break;
    }

    auto switch_cat = [&](int target_g) {
        if (groups.empty()) return;
        const int ng = std::clamp(target_g, 0, int(groups.size()) - 1);
        if (!groups[static_cast<std::size_t>(ng)].tiles.empty()) {
            rt.set_focus(page, groups[static_cast<std::size_t>(ng)].tiles[0].widget);
            rt.navigate_sound(page);
            option_scroll_y_ = 0.0f;
            option_scroll_target_ = 0.0f;
            option_last_cat_ = ng;
        }
    };

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        // Touch/mouse drag scroll inside center module list
        if (a.kind == PointerInput::Action::Kind::Drag) {
            if (option_list_rect_.w > 0.0f && option_list_rect_.contains(a.sx, a.sy) && option_scroll_max_ > 0.5f) {
                if (option_drag_y_ >= 0.0f) {
                    const float dy = a.y - option_drag_y_;
                    if (std::abs(dy) > 0.15f) {
                        option_scroll_target_ = std::clamp(option_scroll_target_ - dy, 0.0f, option_scroll_max_);
                        option_scroll_y_ = option_scroll_target_;
                        option_drag_moved_ = true;
                    }
                }
                option_drag_y_ = a.y;
            }
            continue;
        }
        if (a.kind == PointerInput::Action::Kind::DragEnd) {
            option_drag_y_ = -1.0f;
            option_drag_moved_ = false;
            continue;
        }
        if (a.kind == PointerInput::Action::Kind::Back) {
            begin_fade_nav(rt, int(menu::Key::Cancel));
            return Action::None;
        }
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (option_back_btn_.w > 0 && option_back_btn_.contains(a.x, a.y)) {
                begin_fade_nav(rt, int(menu::Key::Cancel));
                return Action::None;
            }
            if (option_open_btn_.w > 0 && option_open_btn_.contains(a.x, a.y)) {
                if (gi < 0 && !flat.empty()) rt.set_focus(page, flat[0]);
                rt.key(menu::Key::Accept);
                return Action::None;
            }
            if (const gt3r::HitArea* ch = option_cat_hits_.at(a.x, a.y)) {
                if (ch->id >= 0 && ch->id < int(groups.size())) {
                    switch_cat(ch->id);
                    return Action::None;
                }
            }
        }
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (a.kind == PointerInput::Action::Kind::Click && option_drag_moved_) {
                option_drag_moved_ = false;
                continue;
            }
            if (const gt3r::HitArea* h = option_hits_.at(a.x, a.y)) {
                if (h->id >= 0 && h->id < int(flat.size())) {
                    const auto& target = flat[static_cast<std::size_t>(h->id)];
                    const bool was = (rt.focused() == target.get());
                    if (!was) {
                        rt.set_focus(page, target);
                        rt.navigate_sound(page);
                    }
                    if (a.kind == PointerInput::Action::Kind::Click && (!a.finger || was)) {
                        rt.key(menu::Key::Accept);
                        return Action::None;
                    }
                }
            }
        }
    }

    if (!ready) return Action::None;
    const int dh = m.horizontal();
    const int dv = m.vertical();

    if (gi < 0 && !flat.empty() && (dh != 0 || dv != 0 || m.pressed(PadButton::L1) || m.pressed(PadButton::R1))) {
        rt.set_focus(page, flat[0]);
        rt.navigate_sound(page);
        return Action::None;
    }

    // L1 / R1 or D-Pad Left / Right switches categories instantly!
    if (m.pressed(PadButton::L1) || dh < 0) {
        if (!groups.empty()) {
            const int cur_g = std::max(0, gi);
            const int prev_g = (cur_g > 0) ? (cur_g - 1) : (int(groups.size()) - 1);
            switch_cat(prev_g);
            return Action::None;
        }
    } else if (m.pressed(PadButton::R1) || dh > 0) {
        if (!groups.empty()) {
            const int cur_g = std::max(0, gi);
            const int next_g = (cur_g + 1) % int(groups.size());
            switch_cat(next_g);
            return Action::None;
        }
    }

    // D-Pad Up / Down scrolls smoothly within current category and flows naturally into next/prev category!
    if (dv != 0 && gi >= 0 && !groups.empty()) {
        const auto& tiles = groups[static_cast<std::size_t>(gi)].tiles;
        const int next_c = ci + dv;
        if (next_c >= 0 && next_c < int(tiles.size())) {
            rt.set_focus(page, tiles[static_cast<std::size_t>(next_c)].widget);
            rt.navigate_sound(page);
        } else if (dv > 0 && gi + 1 < int(groups.size())) {
            switch_cat(gi + 1);
        } else if (dv < 0 && gi > 0) {
            const int pg = gi - 1;
            const auto& ptiles = groups[static_cast<std::size_t>(pg)].tiles;
            if (!ptiles.empty()) {
                rt.set_focus(page, ptiles.back().widget);
                rt.navigate_sound(page);
                option_last_cat_ = pg;
            }
        }
    }

    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) {
        if (gi < 0 && !flat.empty()) rt.set_focus(page, flat[0]);
        rt.key(menu::Key::Accept);
    } else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) {
        begin_fade_nav(rt, int(menu::Key::Cancel));
    }
    return Action::None;
}

void DspecMenuUi::render_option(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    option_cat_hits_.clear();
    option_hits_.clear();
    option_open_btn_ = {};
    option_back_btn_ = {};
    option_list_rect_ = {};

    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();
    const dspec::TouchSafeZone sz = dspec::compute_safe_zone(app, ui);

    const Tex& bg = load_tex(paddock_bg_, dspec_art::kPaddockGarageBgPng, dspec_art::kPaddockGarageBgPng_size);
    const Tex& icons = load_tex(brand_icons_, dspec_art::kBrandCentralIconsPng, dspec_art::kBrandCentralIconsPng_size);
    const Tex& badge = load_tex(gt4_dspec_badge_, dspec_art::kGt4DspecBadgePng, dspec_art::kGt4DspecBadgePng_size);

    // 1. Moody Paddock Garage Backdrop + Obsidian Studio Vignette (matches Opsi 2 preview 1:1!)
    if (bg.tex) {
        draw_cover(r, bg, 0.0f, 0.0f, W, H);
    } else {
        ui.fill(0, 0, W, H, Color{10, 13, 20, 255});
    }
    ui.fill(0, 0, W, H, Color{8, 11, 17, 158});
    dspec::draw_grad_v(r, 0, 0, W, 56.0f, Color{4, 6, 10, 152}, Color{4, 6, 10, 0});
    dspec::draw_grad_v(r, 0, H - 72.0f, W, 72.0f, Color{4, 6, 10, 0}, Color{4, 6, 10, 198});

    // Collect real GT4 OptionRoot groups & locate active category + module
    std::vector<std::shared_ptr<LiveWidget>> flat;
    const auto groups = collect_option_groups(rt, page, flat);
    const LiveWidget* foc = rt.focused();
    int active_cat = 0;
    int sel_in_cat = 0;
    int sel_flat = 0;
    bool found_foc = false;
    for (size_t g = 0; g < groups.size(); ++g) {
        for (size_t c = 0; c < groups[g].tiles.size(); ++c) {
            if (groups[g].tiles[c].widget.get() == foc) {
                active_cat = int(g);
                sel_in_cat = int(c);
                sel_flat = groups[g].tiles[c].flat_index;
                found_foc = true;
                break;
            }
        }
        if (found_foc) break;
    }
    if (!groups.empty()) {
        active_cat = std::clamp(active_cat, 0, int(groups.size()) - 1);
        const auto& cur_tiles = groups[static_cast<std::size_t>(active_cat)].tiles;
        if (!cur_tiles.empty()) {
            sel_in_cat = std::clamp(sel_in_cat, 0, int(cur_tiles.size()) - 1);
            sel_flat = cur_tiles[static_cast<std::size_t>(sel_in_cat)].flat_index;
        }
    }

    const std::string active_cat_label =
        !groups.empty() ? option_cat_display_title(groups[static_cast<std::size_t>(active_cat)].title) : dspec::tr("GENERAL", "UMUM");
    const int active_mod_count =
        !groups.empty() ? int(groups[static_cast<std::size_t>(active_cat)].tiles.size()) : 0;

    // 2. Top-Left Slanted F1 Pit Wall Header Banner (Touch-Safe — identical DNA to QuickGrid & QuickTune!)
    {
        const float ban_y = 6.0f;
        const float shield_h = 30.0f;
        const float title_h = 21.0f;
        const float sub_h = 13.0f;
        const float slant_s = 10.5f;
        const float slant_t = 7.5f;
        const float slant_u = 4.5f;
        const float shield_top_r = 74.0f;
        const float shield_bot_r = shield_top_r - slant_s;
        const float seam_mid_x = shield_top_r - slant_s * (title_h / shield_h);

        const std::string pre_lbl = dspec::tr("GAME OPTIONS", "OPSI GAME");
        const std::string sep_lbl = " // ";
        const std::string suf_lbl = dspec::tr("SYSTEM", "SISTEM");
        const float w_pre = dspec::font_width(gt3r::FontFace::Title, 11.8f, pre_lbl);
        const float w_sep = dspec::font_width(gt3r::FontFace::Title, 11.8f, sep_lbl);
        const float w_suf = dspec::font_width(gt3r::FontFace::Title, 11.8f, suf_lbl);
        const float max_title_r = touch ? (W * 0.41f - 4.0f) : (W * 0.56f);
        const float title_tx = shield_top_r + 9.0f;
        const float title_top_r = std::min(max_title_r, title_tx + w_pre + w_sep + w_suf + 20.0f);
        const float title_bot_r = title_top_r - slant_t;

        // 2a. Hanging slanted sub-banner ("CATEGORY: GENERAL — 5 MODULES")
        char sub_buf[96];
        if (dspec::is_id()) {
            std::snprintf(sub_buf, sizeof(sub_buf), "KATEGORI: %s - %d MODUL", active_cat_label.c_str(), active_mod_count);
        } else {
            std::snprintf(sub_buf, sizeof(sub_buf), "CATEGORY: %s - %d %s", active_cat_label.c_str(), active_mod_count,
                          active_mod_count == 1 ? "MODULE" : "MODULES");
        }
        const float sub_y0 = ban_y + title_h;
        const float sub_y1 = sub_y0 + sub_h;
        const float sub_l_top = seam_mid_x + 1.0f;
        const float sub_l_bot = shield_bot_r - 1.5f;
        const float max_sub_w = std::max(96.0f, max_title_r - sub_l_top - 14.0f);
        const std::string clipped_sub = dspec::font_clip(gt3r::FontFace::Title, 7.6f, sub_buf, max_sub_w);
        const float sub_r_top = sub_l_top + dspec::font_width(gt3r::FontFace::Title, 7.6f, clipped_sub) + 18.0f;
        const float sub_r_bot = sub_r_top - slant_u;

        draw_slanted_quad_v(r, sub_l_top, sub_r_top, sub_l_bot, sub_r_bot, sub_y0, sub_y1,
                            Color{26, 32, 42, 224}, Color{16, 20, 28, 228});
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 255, 255, 255, 44);
        SDL_RenderLine(r, sub_l_bot, sub_y1, sub_r_bot, sub_y1);
        SDL_RenderLine(r, sub_r_top, sub_y0, sub_r_bot, sub_y1);
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.6f, sub_l_top + 7.0f,
                         sub_y0 + (sub_h - dspec::font_cap(gt3r::FontFace::Title, 7.6f)) * 0.5f,
                         clipped_sub, Color{226, 234, 246, 242});

        // 2b. Right slanted title bar
        draw_slanted_quad_v(r, shield_top_r, title_top_r, seam_mid_x, title_bot_r, ban_y, ban_y + title_h,
                            Color{22, 27, 36, 242}, Color{11, 14, 20, 246});
        SDL_SetRenderDrawColor(r, 255, 255, 255, 48);
        SDL_RenderLine(r, seam_mid_x, ban_y + title_h, title_bot_r, ban_y + title_h);
        SDL_RenderLine(r, title_top_r, ban_y, title_bot_r, ban_y + title_h);

        const float title_ty = ban_y + 1.5f + (title_h - dspec::font_cap(gt3r::FontFace::Title, 11.8f)) * 0.5f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx, title_ty, pre_lbl, Color{250, 252, 255, 255});
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx + w_pre, title_ty, sep_lbl, Color{138, 150, 170, 226});
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.8f, title_tx + w_pre + w_sep, title_ty, suf_lbl, Color{250, 252, 255, 255});

        // 2c. Left dark slanted badge shield (GT4 D-SPEC 7)
        draw_slanted_quad_v(r, 0.0f, shield_top_r, 0.0f, shield_bot_r, ban_y, ban_y + shield_h,
                            Color{26, 32, 42, 246}, Color{11, 14, 20, 250});
        SDL_SetRenderDrawColor(r, 255, 255, 255, 58);
        SDL_RenderLine(r, 0.0f, ban_y + shield_h, shield_bot_r, ban_y + shield_h);
        SDL_RenderLine(r, shield_top_r, ban_y, shield_bot_r, ban_y + shield_h);
        if (badge.tex) {
            SDL_SetTextureColorMod(badge.tex, 255, 255, 255);
            SDL_SetTextureAlphaMod(badge.tex, 255);
            const SDL_FRect bdst{10.0f, ban_y + 3.2f, 50.0f, 25.0f};
            SDL_RenderTexture(r, badge.tex, nullptr, &bdst);
        }

        // 2d. Continuous F1 Crimson Top Stripe
        draw_slanted_quad_v(r, 0.0f, title_top_r, 0.0f, title_top_r - 0.8f, ban_y, ban_y + 2.0f,
                            Color{232, 42, 52, 252}, Color{206, 32, 42, 248});
    }

    // 3. Centered 3-Column F1 Pit Wall Stage (CATEGORIES | ACTIVE SETTINGS | MODULE DETAIL)
    const float safe_l = touch ? sz.lower_left : (S.x + 24.0f);
    const float safe_r = touch ? sz.lower_right : (S.right() - 24.0f);
    const float max_total_w = touch ? std::max(430.0f, (safe_r - safe_l) + 124.0f) : (W - 60.0f);
    const float total_w = std::min(max_total_w, 584.0f);
    const float col_gap = 7.0f;
    const float usable_w = total_w - col_gap * 2.0f;
    const float left_w = std::round(usable_w * 0.235f);
    const float right_w = std::round(usable_w * 0.310f);
    const float mid_w = usable_w - left_w - right_w;

    const float dock_h = 28.0f;
    const float dock_y = H - 17.0f - dock_h - 6.0f;
    const float main_y = 58.0f;
    const float main_h = std::min(206.0f, std::max(166.0f, dock_y - main_y - 10.0f));
    const float main_x = (W - total_w) * 0.5f;

    auto draw_glass_card = [&](const UiRect& box) {
        draw_aa_fill(r, box.x + 2.0f, box.y + 5.0f, box.w, box.h, 6.0f, Color{0, 0, 0, 118});
        draw_aa_fill(r, box.x, box.y, box.w, box.h, 5.5f, Color{14, 18, 26, 224});
        dspec::draw_grad_v(r, box.x + 1.0f, box.y + 1.0f, box.w - 2.0f, 24.0f,
                           Color{255, 255, 255, 10}, Color{255, 255, 255, 0});
        draw_aa_frame(r, box.x, box.y, box.w, box.h, 5.5f, false, Color{255, 255, 255, 52});
    };

    // --- 3A. LEFT COLUMN: CATEGORIES ---
    {
        const UiRect lp{main_x, main_y, left_w, main_h};
        draw_glass_card(lp);

        const float pad = 8.0f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.6f, lp.x + pad, lp.y + 8.0f,
                         dspec::tr("CATEGORIES", "KATEGORI"), Color{168, 180, 200, 232});
        ui.fill(lp.x + pad, lp.y + 21.0f, lp.w - pad * 2.0f, 0.7f, Color{255, 255, 255, 28});

        const int ng = int(groups.size());
        const float y0 = lp.y + 26.5f;
        const float avail_h = lp.bottom() - y0 - 8.0f;
        const float rgap = 4.5f;
        const float row_h = (ng > 0) ? std::clamp((avail_h - rgap * float(std::max(0, ng - 1))) / float(std::max(5, ng)), 20.0f, 26.5f) : 25.0f;

        for (int g = 0; g < ng; ++g) {
            const auto& grp = groups[static_cast<std::size_t>(g)];
            const bool is_act = (g == active_cat);
            const UiRect cr{lp.x + pad, y0 + float(g) * (row_h + rgap), lp.w - pad * 2.0f, row_h};
            if (cr.bottom() > lp.bottom() - 3.0f) break;

            if (is_act) {
                draw_aa_frame(r, cr.x - 1.3f, cr.y - 1.3f, cr.w + 2.6f, cr.h + 2.6f, 5.2f, true, Color{255, 255, 255, 64});
                draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 4.2f, Color{240, 244, 252, 252});
                // Crisp vertical crimson red accent bar tucked inside left edge (matches preview 1:1!)
                ui.fill(cr.x + 1.0f, cr.y + 3.0f, 2.8f, cr.h - 6.0f, Color{232, 42, 52, 255});
            } else {
                draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 4.2f, Color{24, 30, 42, 208});
                draw_aa_frame(r, cr.x, cr.y, cr.w, cr.h, 4.2f, false, Color{255, 255, 255, 34});
            }

            const Color fg = is_act ? Color{14, 18, 26, 255} : Color{226, 234, 246, 235};
            const OptionAtlasIcon ic = option_category_atlas_icon(grp.title);
            const float ico_s = 12.5f;
            draw_brand_icon_tinted(r, icons.tex, ic.col, ic.row,
                                   SDL_FRect{cr.x + 7.5f, cr.y + (cr.h - ico_s) * 0.5f, ico_s, ico_s}, fg);

            // Count badge on right
            char cbuf[16];
            std::snprintf(cbuf, sizeof(cbuf), "%d", int(grp.tiles.size()));
            const float bw = 15.0f, bh = 13.5f;
            const UiRect bdg{cr.right() - bw - 4.5f, cr.y + (cr.h - bh) * 0.5f, bw, bh};
            draw_aa_fill(r, bdg.x, bdg.y, bdg.w, bdg.h, 3.0f,
                         is_act ? Color{198, 208, 224, 220} : Color{14, 18, 26, 180});
            draw_aa_frame(r, bdg.x, bdg.y, bdg.w, bdg.h, 3.0f, false,
                          is_act ? Color{130, 142, 162, 140} : Color{255, 255, 255, 30});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 7.6f, bdg.x, bdg.w,
                                  bdg.y + (bdg.h - dspec::font_cap(gt3r::FontFace::Title, 7.6f)) * 0.5f,
                                  cbuf, is_act ? Color{20, 26, 38, 255} : Color{176, 188, 208, 235});

            const float tx = cr.x + 24.0f;
            const float max_tw = std::max(28.0f, bdg.x - tx - 4.0f);
            const std::string cat_disp = dspec::font_clip(gt3r::FontFace::Title, 8.8f, option_cat_display_title(grp.title), max_tw);
            dspec::font_draw(ui, gt3r::FontFace::Title, 8.8f, tx,
                             cr.y + (cr.h - dspec::font_cap(gt3r::FontFace::Title, 8.8f)) * 0.5f,
                             cat_disp, fg);

            option_cat_hits_.add(cr, g);
            ui.touch_first(cr);
        }
    }

    // --- 3B. CENTER COLUMN: ACTIVE CATEGORY SETTINGS (SMOOTH SCROLL + CLIP RECT!) ---
    const OptionGroup::Tile* focused_tile = nullptr;
    {
        const UiRect mp{main_x + left_w + col_gap, main_y, mid_w, main_h};
        draw_glass_card(mp);

        const float pad = 9.0f;
        const std::string mid_hdr = dspec::is_id()
                                        ? ("PENGATURAN " + active_cat_label)
                                        : (active_cat_label + " SETTINGS");
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.6f, mp.x + pad, mp.y + 8.0f,
                         dspec::font_clip(gt3r::FontFace::Title, 8.6f, mid_hdr, mp.w - pad * 2.0f),
                         Color{168, 180, 200, 232});
        ui.fill(mp.x + pad, mp.y + 21.0f, mp.w - pad * 2.0f, 0.7f, Color{255, 255, 255, 28});

        const float sb_w = 3.2f;
        const float sb_gap = 6.0f;
        const float list_x = mp.x + pad;
        const float list_y = mp.y + 25.5f;
        const float list_w = mp.w - pad * 2.0f - sb_w - sb_gap;
        const float list_h = std::max(40.0f, mp.bottom() - list_y - 7.0f);
        option_list_rect_ = {list_x, list_y, list_w, list_h};

        if (!groups.empty()) {
            const auto& grp = groups[static_cast<std::size_t>(active_cat)];
            const auto& tiles = grp.tiles;
            const int nt = int(tiles.size());
            const float rgap = 4.5f;
            // Size rows so 5 items fit cleanly on screen, and 6+ items scroll smoothly!
            const float row_h = std::clamp((list_h - rgap * 4.0f) / 5.0f, 27.0f, 33.5f);
            const float content_h = (nt > 0) ? (float(nt) * row_h + float(std::max(0, nt - 1)) * rgap) : 0.0f;
            option_scroll_max_ = std::max(0.0f, content_h - list_h);

            // Snap scroll to top on category change; auto-scroll smoothly when focus moves
            if (option_last_cat_ != active_cat) {
                option_last_cat_ = active_cat;
                option_scroll_target_ = 0.0f;
                option_scroll_y_ = 0.0f;
                option_last_sel_flat_ = -1;
            }
            if (sel_flat != option_last_sel_flat_) {
                option_last_sel_flat_ = sel_flat;
                const float item_top = float(sel_in_cat) * (row_h + rgap);
                const float item_bot = item_top + row_h;
                if (item_top < option_scroll_target_ + 2.0f) {
                    option_scroll_target_ = std::max(0.0f, item_top - 2.0f);
                } else if (item_bot > option_scroll_target_ + list_h - 2.0f) {
                    option_scroll_target_ = std::min(option_scroll_max_, item_bot - list_h + 2.0f);
                }
            }
            option_scroll_target_ = std::clamp(option_scroll_target_, 0.0f, option_scroll_max_);
            const float sdiff = option_scroll_target_ - option_scroll_y_;
            if (std::abs(sdiff) < 0.35f) option_scroll_y_ = option_scroll_target_;
            else option_scroll_y_ += sdiff * 0.28f;

            // Clip cards cleanly inside list viewport so nothing EVER bleeds past panel borders!
            SDL_Rect prev_clip{};
            const bool had_clip = SDL_GetRenderClipRect(r, &prev_clip) && prev_clip.w > 0;
            const SDL_Rect clip_rc{
                int(std::floor(list_x - 2.0f)),
                int(std::floor(list_y - 2.0f)),
                int(std::ceil(list_w + 4.0f)),
                int(std::ceil(list_h + 4.0f)),
            };
            SDL_SetRenderClipRect(r, &clip_rc);

            for (int i = 0; i < nt; ++i) {
                const auto& tile = tiles[static_cast<std::size_t>(i)];
                const bool is_sel = (i == sel_in_cat);
                if (is_sel) focused_tile = &tile;

                const UiRect cr{list_x, list_y + float(i) * (row_h + rgap) - option_scroll_y_, list_w, row_h};
                if (cr.bottom() < list_y - 4.0f || cr.y > list_y + list_h + 4.0f) continue;

                if (is_sel) {
                    draw_aa_frame(r, cr.x - 1.3f, cr.y - 1.3f, cr.w + 2.6f, cr.h + 2.6f, 5.2f, true, Color{255, 255, 255, 68});
                    draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 4.5f, Color{240, 244, 252, 252});
                } else {
                    draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 4.5f, Color{25, 31, 42, 212});
                    draw_aa_frame(r, cr.x, cr.y, cr.w, cr.h, 4.5f, false, Color{255, 255, 255, 36});
                }

                const OptionAtlasIcon ic = option_tile_atlas_icon(tile.label + " " + tile.picture + " " + tile.widget->name, grp.title);
                const OptionModuleMeta meta = describe_option_module(tile.label, tile.picture + " " + tile.widget->name, grp.title);

                const Color title_c = is_sel ? Color{14, 18, 26, 255} : Color{242, 246, 255, 248};
                const Color sub_c = is_sel ? Color{68, 78, 96, 238} : Color{154, 166, 186, 224};
                const Color chev_c = is_sel ? Color{34, 42, 56, 240} : Color{164, 176, 198, 210};

                const float ico_s = 15.0f;
                draw_brand_icon_tinted(r, icons.tex, ic.col, ic.row,
                                       SDL_FRect{cr.x + 8.5f, cr.y + (cr.h - ico_s) * 0.5f, ico_s, ico_s}, title_c);

                const float tx = cr.x + 29.0f;
                const float max_tw = std::max(40.0f, cr.right() - tx - 16.0f);
                const float cap_t = dspec::font_cap(gt3r::FontFace::Title, 9.5f);
                const float cap_s = dspec::font_cap(gt3r::FontFace::Body, 7.2f);
                const float block_h = cap_t + 3.0f + cap_s;
                const float ty = cr.y + (cr.h - block_h) * 0.5f;

                dspec::font_draw(ui, gt3r::FontFace::Title, 9.5f, tx, ty,
                                 dspec::font_clip(gt3r::FontFace::Title, 9.5f, to_upper_v5(tile.label), max_tw), title_c);
                dspec::font_draw(ui, gt3r::FontFace::Body, 7.2f, tx, ty + cap_t + 3.0f,
                                 dspec::font_clip(gt3r::FontFace::Body, 7.2f, meta.subtitle, max_tw), sub_c);

                draw_chevron_right_v5(r, cr.right() - 8.5f, cr.y + cr.h * 0.5f, 3.6f, chev_c);

                // Register only the visible clipped rectangle for taps!
                const float hy0 = std::max(cr.y, list_y);
                const float hy1 = std::min(cr.bottom(), list_y + list_h);
                if (hy1 > hy0 + 4.0f) {
                    const UiRect hit_rc{cr.x, hy0, cr.w, hy1 - hy0};
                    option_hits_.add(hit_rc, tile.flat_index);
                    ui.touch_first(hit_rc);
                }
            }

            SDL_SetRenderClipRect(r, had_clip ? &prev_clip : nullptr);

            // Sleek vertical scrollbar track + glowing thumb on right edge of Center Panel
            const float sb_x = mp.right() - pad - sb_w;
            draw_aa_fill(r, sb_x, list_y, sb_w, list_h, 1.5f, Color{255, 255, 255, 20});
            const float frac_vis = (content_h > 1.0f) ? std::clamp(list_h / content_h, 0.18f, 1.0f) : 1.0f;
            const float thumb_h = std::max(18.0f, list_h * frac_vis);
            const float scroll_ratio = (option_scroll_max_ > 0.5f) ? std::clamp(option_scroll_y_ / option_scroll_max_, 0.0f, 1.0f) : 0.0f;
            const float thumb_y = list_y + (list_h - thumb_h) * scroll_ratio;
            draw_aa_fill(r, sb_x, thumb_y, sb_w, thumb_h, 1.5f,
                         option_scroll_max_ > 0.5f ? Color{226, 234, 248, 220} : Color{168, 180, 202, 128});
        }
    }

    // --- 3C. RIGHT COLUMN: MODULE DETAIL ---
    {
        const UiRect rp{main_x + left_w + col_gap + mid_w + col_gap, main_y, right_w, main_h};
        draw_glass_card(rp);

        const float pad = 9.0f;
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.6f, rp.x + pad, rp.y + 8.0f,
                         dspec::tr("MODULE DETAIL", "DETAIL MODUL"), Color{168, 180, 200, 232});
        ui.fill(rp.x + pad, rp.y + 21.0f, rp.w - pad * 2.0f, 0.7f, Color{255, 255, 255, 28});

        if (focused_tile && !groups.empty()) {
            const auto& grp = groups[static_cast<std::size_t>(active_cat)];
            const OptionAtlasIcon ic = option_tile_atlas_icon(focused_tile->label + " " + focused_tile->picture + " " + focused_tile->widget->name, grp.title);
            const OptionModuleMeta meta = describe_option_module(focused_tile->label, focused_tile->picture + " " + focused_tile->widget->name, grp.title);

            // Showcase Icon Box + Title + Crimson Category Pill
            const float box_sz = 30.0f;
            const UiRect ibox{rp.x + pad, rp.y + 27.5f, box_sz, box_sz};
            draw_aa_fill(r, ibox.x, ibox.y, ibox.w, ibox.h, 4.5f, Color{28, 35, 48, 224});
            draw_aa_frame(r, ibox.x, ibox.y, ibox.w, ibox.h, 4.5f, false, Color{255, 255, 255, 44});
            const float big_ico = 19.0f;
            draw_brand_icon_tinted(r, icons.tex, ic.col, ic.row,
                                   SDL_FRect{ibox.x + (ibox.w - big_ico) * 0.5f, ibox.y + (ibox.h - big_ico) * 0.5f, big_ico, big_ico},
                                   Color{246, 250, 255, 252});

            const float tx = ibox.right() + 8.0f;
            const float max_tw = std::max(40.0f, rp.right() - pad - tx);
            const std::string mod_title = dspec::font_clip(gt3r::FontFace::Title, 11.4f, to_upper_v5(focused_tile->label), max_tw);
            dspec::font_draw(ui, gt3r::FontFace::Title, 11.4f, tx, ibox.y + 2.0f, mod_title, Color{250, 252, 255, 255});

            // Crimson-outlined category pill badge
            const std::string pill_txt = dspec::font_clip(gt3r::FontFace::Title, 6.8f, active_cat_label, max_tw - 10.0f);
            const float pill_w = std::min(max_tw, dspec::font_width(gt3r::FontFace::Title, 6.8f, pill_txt) + 12.0f);
            const float pill_h = 11.5f;
            const UiRect pill{tx, ibox.y + 17.5f, pill_w, pill_h};
            draw_aa_fill(r, pill.x, pill.y, pill.w, pill.h, 5.5f, Color{102, 20, 28, 178});
            draw_aa_frame(r, pill.x, pill.y, pill.w, pill.h, 5.5f, false, Color{230, 54, 64, 224});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 6.8f, pill.x, pill.w,
                                  pill.y + (pill.h - dspec::font_cap(gt3r::FontFace::Title, 6.8f)) * 0.5f,
                                  pill_txt, Color{252, 198, 202, 250});

            // Wrapped Description (prefer GT4 live tooltip if English & rich, otherwise curated EN/ID description)
            const std::string gt_tip = trim_v5(tooltip_of(rt, page));
            const std::string desc_src = (!dspec::is_id() && gt_tip.size() >= 24) ? gt_tip : meta.description;
            const auto lines = wrap_text_v5(gt3r::FontFace::Body, 7.4f, desc_src, rp.w - pad * 2.0f, 3);
            float dy = ibox.bottom() + 7.5f;
            for (const auto& ln : lines) {
                dspec::font_draw(ui, gt3r::FontFace::Body, 7.4f, rp.x + pad, dy, ln, Color{206, 216, 232, 236});
                dy += 9.8f;
            }

            // Divider + INCLUDES list
            const float div_y = std::max(dy + 3.0f, rp.y + 97.0f);
            ui.fill(rp.x + pad, div_y, rp.w - pad * 2.0f, 0.7f, Color{255, 255, 255, 26});
            dspec::font_draw(ui, gt3r::FontFace::Title, 7.4f, rp.x + pad, div_y + 5.0f,
                             dspec::tr("INCLUDES", "MENCAKUP"), Color{156, 168, 188, 224});

            const float status_h = 15.0f;
            const float inc_y0 = div_y + 16.5f;
            const float inc_avail = rp.bottom() - status_h - 4.0f - inc_y0;
            const int ninc = std::min(meta.include_count, 4);
            const float igap = 3.0f;
            const float ih = (ninc > 0) ? std::clamp((inc_avail - igap * float(std::max(0, ninc - 1))) / float(ninc), 12.5f, 15.5f) : 14.0f;

            for (int k = 0; k < ninc; ++k) {
                const UiRect ir{rp.x + pad, inc_y0 + float(k) * (ih + igap), rp.w - pad * 2.0f, ih};
                if (ir.bottom() > rp.bottom() - status_h - 2.0f) break;
                draw_aa_fill(r, ir.x, ir.y, ir.w, ir.h, 2.8f, Color{24, 30, 42, 186});
                ui.fill_circle(ir.x + 6.5f, ir.y + ir.h * 0.5f, 1.8f, Color{232, 52, 62, 245});
                const std::string itxt = dspec::font_clip(gt3r::FontFace::Body, 7.2f, meta.includes[static_cast<std::size_t>(k)], ir.w - 16.0f);
                dspec::font_draw(ui, gt3r::FontFace::Body, 7.2f, ir.x + 12.0f,
                                 ir.y + (ir.h - dspec::font_cap(gt3r::FontFace::Body, 7.2f)) * 0.5f,
                                 itxt, Color{226, 234, 246, 240});
            }

            // Bottom Ready Status Strip
            const float sy = rp.bottom() - 12.0f;
            ui.fill_circle(rp.x + pad + 3.0f, sy + 3.5f, 2.3f, Color{76, 216, 134, 255});
            dspec::font_draw(ui, gt3r::FontFace::Title, 7.2f, rp.x + pad + 9.0f, sy,
                             dspec::tr("READY TO CONFIGURE", "SIAP DIATUR"), Color{176, 188, 208, 224});
        }
    }

    // 4. Bottom Floating Crimson-Glass Action Dock (OPEN SETTING ✕ | BACK △)
    {
        const std::string open_lbl = dspec::tr("OPEN SETTING", "BUKA PENGATURAN");
        const std::string back_lbl = dspec::tr("BACK", "KEMBALI");
        const float open_w = std::max(88.0f, dspec::font_width(gt3r::FontFace::Title, 9.4f, open_lbl) + 34.0f);
        const float back_w = std::max(60.0f, dspec::font_width(gt3r::FontFace::Title, 9.4f, back_lbl) + 30.0f);
        const float bgap = 6.0f;
        const float dock_w = open_w + back_w + bgap + 12.0f;
        const float dock_x = (W - dock_w) * 0.5f;

        draw_aa_fill(r, dock_x + 1.5f, dock_y + 4.0f, dock_w, dock_h, 6.0f, Color{0, 0, 0, 128});
        draw_aa_fill(r, dock_x, dock_y, dock_w, dock_h, 5.5f, Color{14, 18, 26, 226});
        draw_aa_frame(r, dock_x, dock_y, dock_w, dock_h, 5.5f, false, Color{255, 255, 255, 50});

        const float by = dock_y + 4.0f;
        const float bh = dock_h - 8.0f;
        const float ico_s = 9.5f;

        // 4a. OPEN SETTING ✕ (Deep Crimson Glass)
        option_open_btn_ = {dock_x + 6.0f, by, open_w, bh};
        draw_aa_frame(r, option_open_btn_.x - 1.2f, option_open_btn_.y - 1.2f, option_open_btn_.w + 2.4f, option_open_btn_.h + 2.4f,
                      4.2f, true, Color{236, 46, 56, 86});
        draw_aa_fill(r, option_open_btn_.x, option_open_btn_.y, option_open_btn_.w, option_open_btn_.h, 3.5f, Color{138, 22, 32, 242});
        dspec::draw_grad_v(r, option_open_btn_.x + 1.0f, option_open_btn_.y + 1.0f, option_open_btn_.w - 2.0f, option_open_btn_.h * 0.5f,
                           Color{255, 255, 255, 20}, Color{255, 255, 255, 0});
        draw_aa_frame(r, option_open_btn_.x, option_open_btn_.y, option_open_btn_.w, option_open_btn_.h, 3.5f, true, Color{242, 58, 68, 245});
        {
            const float tw = dspec::font_width(gt3r::FontFace::Title, 9.4f, open_lbl);
            const float x0 = option_open_btn_.x + (option_open_btn_.w - (tw + 4.5f + ico_s)) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, x0,
                             option_open_btn_.y + (option_open_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 9.4f)) * 0.5f,
                             open_lbl, Color{250, 252, 255, 255});
            draw_brand_icon(r, icons.tex, 1, 2,
                            SDL_FRect{x0 + tw + 4.5f, option_open_btn_.y + (option_open_btn_.h - ico_s) * 0.5f, ico_s, ico_s}, 248);
        }
        ui.touch_first(option_open_btn_);

        // 4b. BACK △
        option_back_btn_ = {option_open_btn_.right() + bgap, by, back_w, bh};
        draw_aa_fill(r, option_back_btn_.x, option_back_btn_.y, option_back_btn_.w, option_back_btn_.h, 3.5f, Color{28, 34, 46, 218});
        draw_aa_frame(r, option_back_btn_.x, option_back_btn_.y, option_back_btn_.w, option_back_btn_.h, 3.5f, false, Color{255, 255, 255, 44});
        {
            const float tw = dspec::font_width(gt3r::FontFace::Title, 9.4f, back_lbl);
            const float x0 = option_back_btn_.x + (option_back_btn_.w - (tw + 4.5f + ico_s)) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, x0,
                             option_back_btn_.y + (option_back_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 9.4f)) * 0.5f,
                             back_lbl, Color{236, 242, 252, 245});
            draw_brand_icon(r, icons.tex, 2, 2,
                            SDL_FRect{x0 + tw + 4.5f, option_back_btn_.y + (option_back_btn_.h - ico_s) * 0.5f, ico_s, ico_s}, 248);
        }
        ui.touch_first(option_back_btn_);
    }

    // 5. Subtle Centered PlayStation Button Hint Strip (✕ OPEN • △ BACK • L1 / R1 SWITCH CATEGORY)
    {
        constexpr float kFootH = 16.0f;
        const float foot_y = H - kFootH;
        const float p_ico = 9.5f;
        const float py_ico = foot_y + (kFootH - p_ico) * 0.5f;
        const float py_txt = foot_y + (kFootH - dspec::font_cap(gt3r::FontFace::Title, 7.8f)) * 0.5f;
        const std::string l1 = dspec::tr("OPEN", "BUKA");
        const std::string l2 = dspec::tr("BACK", "KEMBALI");
        const std::string l3 = dspec::tr("SWITCH CATEGORY", "GANTI KATEGORI");
        const float w1 = p_ico + 3.5f + dspec::font_width(gt3r::FontFace::Title, 7.8f, l1);
        const float w2 = p_ico + 3.5f + dspec::font_width(gt3r::FontFace::Title, 7.8f, l2);
        const float pill_w = 14.0f;
        const float w3 = pill_w + 5.0f + pill_w + 4.5f + dspec::font_width(gt3r::FontFace::Title, 7.8f, l3);
        const float dot_gap = 12.0f;
        const float tot = w1 + dot_gap + w2 + dot_gap + w3;
        float px = touch ? (safe_l + ((safe_r - safe_l) - tot) * 0.5f) : ((W - tot) * 0.5f);

        draw_brand_icon(r, icons.tex, 1, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 240);
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.8f, px + p_ico + 3.5f, py_txt, l1, Color{216, 224, 240, 224});
        px += w1;
        ui.fill_circle(px + dot_gap * 0.5f, foot_y + kFootH * 0.5f, 1.3f, Color{156, 168, 188, 170});
        px += dot_gap;

        draw_brand_icon(r, icons.tex, 2, 2, SDL_FRect{px, py_ico, p_ico, p_ico}, 240);
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.8f, px + p_ico + 3.5f, py_txt, l2, Color{216, 224, 240, 224});
        px += w2;
        ui.fill_circle(px + dot_gap * 0.5f, foot_y + kFootH * 0.5f, 1.3f, Color{156, 168, 188, 170});
        px += dot_gap;

        // Crisp L1 / R1 keycap pills
        const float kh = 10.0f;
        const float ky = foot_y + (kFootH - kh) * 0.5f;
        draw_aa_fill(r, px, ky, pill_w, kh, 2.5f, Color{34, 40, 54, 210});
        draw_aa_frame(r, px, ky, pill_w, kh, 2.5f, false, Color{255, 255, 255, 52});
        dspec::font_center_in(ui, gt3r::FontFace::Title, 6.8f, px, pill_w,
                              ky + (kh - dspec::font_cap(gt3r::FontFace::Title, 6.8f)) * 0.5f, "L1", Color{232, 238, 248, 242});
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.2f, px + pill_w + 1.2f,
                         ky + (kh - dspec::font_cap(gt3r::FontFace::Title, 7.2f)) * 0.5f, "/", Color{148, 160, 180, 200});
        const float r1x = px + pill_w + 5.0f;
        draw_aa_fill(r, r1x, ky, pill_w, kh, 2.5f, Color{34, 40, 54, 210});
        draw_aa_frame(r, r1x, ky, pill_w, kh, 2.5f, false, Color{255, 255, 255, 52});
        dspec::font_center_in(ui, gt3r::FontFace::Title, 6.8f, r1x, pill_w,
                              ky + (kh - dspec::font_cap(gt3r::FontFace::Title, 6.8f)) * 0.5f, "R1", Color{232, 238, 248, 242});
        dspec::font_draw(ui, gt3r::FontFace::Title, 7.8f, r1x + pill_w + 4.5f, py_txt, l3, Color{216, 224, 240, 224});
    }
}

// ============================================================================
// 6. ReplayTheaterRoot — Opsi A: GT7 Showcase / Media Library
// ============================================================================
namespace {

struct ReplayPageData {
    std::vector<std::shared_ptr<LiveWidget>> tabs;    // Demo, Replay, Playlist
    std::shared_ptr<LiveWidget> list_box;             // List widget
    std::vector<std::string> items;
    int list_sel = 0;
    std::vector<std::shared_ptr<LiveWidget>> actions; // Play, Info, Delete, Export, Exit
};

ReplayPageData collect_replay_data(Runtime& rt, LiveWidget& page) {
    ReplayPageData out;
    const auto cands = menu::focus_candidates(page, false);
    for (const auto& c : cands) {
        if (!c.widget || !c.widget->visible()) continue;
        const std::string nl = to_lower_v5(c.widget->name);
        if (nl == "list" || c.widget->is("ListBox")) {
            out.list_box = c.widget;
            out.list_sel = std::max(0, c.widget->index());
            for (const auto& ch : c.widget->children) {
                if (ch && ch->visible()) {
                    const std::string t = trim_v5(widget_text_v5(rt, &page, ch.get()));
                    if (!t.empty()) out.items.push_back(t);
                }
            }
        } else if (nl.find("demo") != std::string::npos || nl == "replay" || nl.find("playlist") != std::string::npos ||
                   nl.find("theater") != std::string::npos || nl.find("mode") != std::string::npos) {
            out.tabs.push_back(c.widget);
        } else {
            out.actions.push_back(c.widget);
        }
    }
    return out;
}

} // namespace

DspecMenuUi::Action DspecMenuUi::update_replay_theater(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    const ReplayPageData data = collect_replay_data(rt, page);

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (replay_back_btn_.w > 0 && replay_back_btn_.contains(a.x, a.y)) {
                // Trigger Exit widget if present, else Cancel
                for (const auto& act : data.actions) {
                    if (to_lower_v5(act->name).find("exit") != std::string::npos) {
                        rt.set_focus(page, act);
                        begin_fade_nav(rt, int(menu::Key::Accept));
                        return Action::None;
                    }
                }
                begin_fade_nav(rt, int(menu::Key::Cancel));
                return Action::None;
            }
            if (const gt3r::HitArea* th = replay_tab_hits_.at(a.x, a.y)) {
                if (th->id >= 0 && th->id < int(data.tabs.size())) {
                    rt.set_focus(page, data.tabs[static_cast<std::size_t>(th->id)]);
                    rt.key(menu::Key::Accept);
                    return Action::None;
                }
            }
            if (const gt3r::HitArea* lh = replay_list_hits_.at(a.x, a.y)) {
                if (data.list_box) {
                    rt.set_focus(page, data.list_box);
                    const int diff = lh->id - data.list_sel;
                    const menu::Key step = diff > 0 ? menu::Key::Down : menu::Key::Up;
                    for (int k = 0; k < std::abs(diff); ++k) rt.key(step);
                    rt.key(menu::Key::Accept);
                    return Action::None;
                }
            }
            if (const gt3r::HitArea* ah = replay_act_hits_.at(a.x, a.y)) {
                if (ah->id >= 0 && ah->id < int(data.actions.size())) {
                    const auto& act = data.actions[static_cast<std::size_t>(ah->id)];
                    rt.set_focus(page, act);
                    rt.key(menu::Key::Accept);
                    return Action::None;
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            rt.key(menu::Key::Cancel);
            return Action::None;
        }
    }

    if (!ready) return Action::None;
    // Delegate D-Pad directly to ReplayTheaterRoot's native 3-column focus flow so Demo/Replay/List/Play/Exit never desync
    if (m.horizontal() < 0) rt.key(menu::Key::Left);
    else if (m.horizontal() > 0) rt.key(menu::Key::Right);
    if (m.vertical() < 0) rt.key(menu::Key::Up);
    else if (m.vertical() > 0) rt.key(menu::Key::Down);
    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) rt.key(menu::Key::Accept);
    else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) rt.key(menu::Key::Cancel);
    return Action::None;
}

void DspecMenuUi::render_replay_theater(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    replay_tab_hits_.clear();
    replay_list_hits_.clear();
    replay_act_hits_.clear();
    replay_back_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();

    // 1. Full-bleed dark blurred cinematic race track backdrop (ZERO mirror seam!)
    const Tex& bg = load_tex(card_single_, dspec_art::kCardSinglePng, dspec_art::kCardSinglePng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    ui.fill(0, 0, W, H, Color{7, 10, 16, 206});

    // 2. Top Frosted Header Bar
    constexpr float kTopH = 28.0f;
    ui.fill(0, 0, W, kTopH, Color{10, 13, 19, 228});
    ui.fill(0, kTopH, W, 0.8f, Color{255, 255, 255, 36});
    const float edge_pad = touch ? 64.0f : 16.0f;

    replay_back_btn_ = {S.x + edge_pad, 5.0f, 64.0f, 18.0f};
    draw_aa_fill(r, replay_back_btn_.x, replay_back_btn_.y, replay_back_btn_.w, replay_back_btn_.h, 9.0f, Color{255, 255, 255, 16});
    draw_aa_frame(r, replay_back_btn_.x, replay_back_btn_.y, replay_back_btn_.w, replay_back_btn_.h, 9.0f, false, Color{255, 255, 255, 56});
    ui.text_center_in(replay_back_btn_.x, replay_back_btn_.w, 9.5f, dspec::tr("< MAIN", "< MENU"), Color{230, 236, 246, 240});
    ui.touch_first(replay_back_btn_);

    ui.text(replay_back_btn_.right() + 10.0f, 9.5f, dspec::tr("REPLAY THEATER  |  SHOWCASE", "TEATER REPLAY  |  SHOWCASE"), Color{250, 252, 255, 255});

    const ReplayPageData data = collect_replay_data(rt, page);
    const LiveWidget* foc = rt.focused();

    // Right status chips (count + FPV Drone ready)
    const UiRect drone_chip{S.right() - edge_pad - 92.0f, 5.0f, 92.0f, 18.0f};
    draw_aa_fill(r, drone_chip.x, drone_chip.y, drone_chip.w, drone_chip.h, 9.0f, Color{226, 44, 54, 48});
    draw_aa_frame(r, drone_chip.x, drone_chip.y, drone_chip.w, drone_chip.h, 9.0f, false, Color{236, 78, 88, 160});
    ui.text_center_in(drone_chip.x, drone_chip.w, 9.5f, "R1 FPV DRONE", Color{252, 224, 226, 248});

    // 3. 3-Column Showcase Layout (safe between D-Pad & face buttons)
    const float lx = S.x + (touch ? (S.w > 700.0f ? 116.0f : 86.0f) : 24.0f);
    const float rx = S.right() - (touch ? (S.w > 700.0f ? 116.0f : 86.0f) : 24.0f);
    const float body_y = kTopH + 12.0f;
    const float body_h = H - 20.0f - body_y - 8.0f;

    const float tab_w = 104.0f;
    const float act_w = 96.0f;
    const float mid_x = lx + tab_w + 10.0f;
    const float mid_w = std::max(150.0f, rx - act_w - 10.0f - mid_x);

    // Left Column: Source Tabs + FPV Drone Tip
    draw_aa_fill(r, lx, body_y, tab_w, body_h, 5.5f, Color{12, 16, 24, 218});
    draw_aa_frame(r, lx, body_y, tab_w, body_h, 5.5f, false, Color{255, 255, 255, 44});
    ui.text(lx + 10.0f, body_y + 9.0f, dspec::tr("MEDIA SOURCE", "SUMBER MEDIA"), Color{144, 156, 178, 220});

    float ty = body_y + 24.0f;
    for (size_t i = 0; i < data.tabs.size(); ++i) {
        const auto& tb = data.tabs[i];
        const bool is_sel = (foc == tb.get());
        const UiRect tr{lx + 7.0f, ty, tab_w - 14.0f, 24.0f};
        if (is_sel) draw_aa_fill(r, tr.x, tr.y, tr.w, tr.h, 4.5f, Color{244, 247, 252, 252});
        else {
            draw_aa_fill(r, tr.x, tr.y, tr.w, tr.h, 4.5f, Color{22, 27, 38, 175});
            draw_aa_frame(r, tr.x, tr.y, tr.w, tr.h, 4.5f, false, Color{255, 255, 255, 32});
        }
        std::string lbl = to_upper_v5(trim_v5(widget_text_v5(rt, &page, tb.get())));
        if (lbl.empty()) lbl = maker_display_name(tb->name);
        ui.text(tr.x + 8.0f, tr.y + 8.0f, Ui::clip(lbl, tr.w - 14.0f),
                is_sel ? Color{12, 16, 24, 255} : Color{218, 226, 238, 232});
        replay_tab_hits_.add(tr, int(i));
        ui.touch_first(tr);
        ty += 29.0f;
    }

    // FPV Drone hint box at bottom of left panel
    const UiRect tip_box{lx + 7.0f, body_y + body_h - 44.0f, tab_w - 14.0f, 36.0f};
    draw_aa_fill(r, tip_box.x, tip_box.y, tip_box.w, tip_box.h, 4.0f, Color{255, 255, 255, 14});
    ui.text(tip_box.x + 6.0f, tip_box.y + 6.0f, dspec::tr("Press R1 in", "Tekan R1 saat"), Color{168, 180, 200, 225});
    ui.text(tip_box.x + 6.0f, tip_box.y + 16.0f, dspec::tr("replay for", "replay untuk"), Color{168, 180, 200, 225});
    ui.text(tip_box.x + 6.0f, tip_box.y + 26.0f, "FPV Drone Cam", Color{248, 250, 255, 245});

    // Center Column: Media Library Cards (or crisp empty state)
    draw_aa_fill(r, mid_x, body_y, mid_w, body_h, 5.5f, Color{12, 16, 24, 210});
    draw_aa_frame(r, mid_x, body_y, mid_w, body_h, 5.5f, false, Color{255, 255, 255, 44});

    if (data.items.empty()) {
        ui.text_center_in(mid_x, mid_w, body_y + body_h * 0.44f,
                          dspec::tr("No saved replays found.", "Belum ada rekaman replay tersimpan."), Color{196, 206, 222, 228});
        ui.text_center_in(mid_x, mid_w, body_y + body_h * 0.44f + 14.0f,
                          dspec::tr("Finish a race & save a replay to watch it here.", "Simpan replay setelah balapan untuk memutarnya di sini."),
                          Color{140, 152, 174, 210});
    } else {
        const bool list_foc = (foc == data.list_box.get());
        const int vis_cards = 4;
        const int n = int(data.items.size());
        const int first = (n > vis_cards) ? std::clamp(data.list_sel - vis_cards / 2, 0, n - vis_cards) : 0;
        const float card_h = (body_h - 16.0f - float(vis_cards - 1) * 6.0f) / float(vis_cards);
        for (int k = 0; k < vis_cards && first + k < n; ++k) {
            const int idx = first + k;
            const bool is_sel = (idx == data.list_sel);
            const UiRect cr{mid_x + 8.0f, body_y + 8.0f + float(k) * (card_h + 6.0f), mid_w - 16.0f, card_h};
            draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 4.5f,
                         is_sel ? Color{30, 38, 52, 238} : Color{18, 23, 33, 206});
            if (is_sel) {
                draw_aa_frame(r, cr.x, cr.y, cr.w, cr.h, 4.5f, list_foc, Color{248, 250, 255, 250});
            } else {
                draw_aa_frame(r, cr.x, cr.y, cr.w, cr.h, 4.5f, false, Color{255, 255, 255, 36});
            }
            // Thumbnail preview on left of card
            const UiRect th{cr.x + 6.0f, cr.y + 5.0f, 64.0f, cr.h - 10.0f};
            const std::string& title = data.items[static_cast<std::size_t>(idx)];
            const size_t dash = title.find('-');
            const std::string guess_crs = (dash != std::string::npos) ? title.substr(0, dash) : std::string();
            if (guess_crs.empty() || !track_preview_.draw_thumb(app, guess_crs, SDL_FRect{th.x, th.y, th.w, th.h})) {
                draw_cover(r, bg, th.x, th.y, th.w, th.h, 210);
            }
            ui.text(th.right() + 9.0f, cr.y + 9.0f, Ui::clip(to_upper_v5(title), cr.w - th.w - 22.0f), Color{250, 252, 255, 255});
            ui.text(th.right() + 9.0f, cr.y + 22.0f, dspec::tr("SAVED REPLAY  •  GT4 D-SPEC 7", "REKAMAN REPLAY  •  GT4 D-SPEC 7"),
                    Color{154, 166, 188, 220});
            replay_list_hits_.add(cr, idx);
            ui.touch_first(cr);
        }
    }

    // Right Column: Action Rail (PUTAR, INFO, HAPUS, EKSPOR, KELUAR)
    const float act_x = rx - act_w;
    draw_aa_fill(r, act_x, body_y, act_w, body_h, 5.5f, Color{12, 16, 24, 218});
    draw_aa_frame(r, act_x, body_y, act_w, body_h, 5.5f, false, Color{255, 255, 255, 44});
    ui.text(act_x + 10.0f, body_y + 9.0f, dspec::tr("ACTIONS", "AKSI REPLAY"), Color{144, 156, 178, 220});

    float ay = body_y + 24.0f;
    for (size_t i = 0; i < data.actions.size() && ay + 22.0f <= body_y + body_h - 4.0f; ++i) {
        const auto& act = data.actions[i];
        const bool is_sel = (foc == act.get());
        const std::string nl = to_lower_v5(act->name);
        const bool is_del = nl.find("del") != std::string::npos || nl.find("erase") != std::string::npos;
        const UiRect ar{act_x + 7.0f, ay, act_w - 14.0f, 22.0f};
        if (is_sel) {
            draw_aa_fill(r, ar.x, ar.y, ar.w, ar.h, 4.5f, Color{244, 247, 252, 252});
        } else if (is_del) {
            draw_aa_fill(r, ar.x, ar.y, ar.w, ar.h, 4.5f, Color{120, 24, 34, 130});
            draw_aa_frame(r, ar.x, ar.y, ar.w, ar.h, 4.5f, false, Color{236, 72, 82, 120});
        } else {
            draw_aa_fill(r, ar.x, ar.y, ar.w, ar.h, 4.5f, Color{22, 27, 38, 185});
            draw_aa_frame(r, ar.x, ar.y, ar.w, ar.h, 4.5f, false, Color{255, 255, 255, 36});
        }
        std::string albl = maker_display_name(act->name);
        if (nl == "play") albl = dspec::tr("PLAY", "PUTAR");
        else if (nl == "exit") albl = dspec::tr("EXIT", "KELUAR");
        else if (is_del) albl = dspec::tr("DELETE", "HAPUS");
        ui.text_center_in(ar.x, ar.w, ar.y + 7.0f, Ui::clip(albl, ar.w - 8.0f),
                          is_sel ? Color{12, 16, 24, 255} : (is_del ? Color{255, 168, 174, 245} : Color{224, 232, 244, 235}));
        replay_act_hits_.add(ar, int(i));
        ui.touch_first(ar);
        ay += 26.0f;
    }

    constexpr float kFootH = 18.0f;
    ui.fill(0, H - kFootH, W, kFootH, Color{10, 12, 16, 224});
    ui.fill(0, H - kFootH, W, 0.8f, Color{255, 255, 255, 32});
    ui.text_center(H - kFootH + 5.0f,
                   dspec::tr("{Cross} SELECT     {Triangle} BACK     {Left/Right} SWITCH PANEL",
                             "{Cross} PILIH     {Triangle} KEMBALI     {Left/Right} PINDAH PANEL"),
                   Color{234, 238, 248, 240});
}

// ============================================================================
// 7. LobbyRoot (Online Battle Home) — Opsi A: Modern Lobby Hub
// ============================================================================
namespace {

std::array<std::shared_ptr<LiveWidget>, 8> resolve_lobby_home_widgets(LiveWidget& page) {
    std::array<std::shared_ptr<LiveWidget>, 8> out{};
    const auto home = page.child("Home");
    if (!home) return out;
    static constexpr const char* kNames[8] = {"Create", "Internet", "Code", "Local", "Address", "Player", "Server", "Leave"};
    for (int i = 0; i < 8; ++i) out[static_cast<std::size_t>(i)] = home->child(kNames[i]);
    return out;
}

} // namespace

DspecMenuUi::Action DspecMenuUi::update_lobby(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    const auto w = resolve_lobby_home_widgets(page);

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (lobby_back_btn_.w > 0 && lobby_back_btn_.contains(a.x, a.y)) {
                if (w[7]) {
                    rt.set_focus(page, w[7]);
                    rt.key(menu::Key::Accept);
                } else {
                    rt.key(menu::Key::Cancel);
                }
                return Action::None;
            }
        }
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (const gt3r::HitArea* h = lobby_hits_.at(a.x, a.y)) {
                if (h->id >= 0 && h->id < 8 && w[static_cast<std::size_t>(h->id)]) {
                    const auto& target = w[static_cast<std::size_t>(h->id)];
                    const bool was = (rt.focused() == target.get());
                    if (!was) {
                        rt.set_focus(page, target);
                        rt.navigate_sound(page);
                    }
                    if (a.kind == PointerInput::Action::Kind::Click && (!a.finger || was)) {
                        rt.key(menu::Key::Accept);
                        return Action::None;
                    }
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            rt.key(menu::Key::Cancel);
            return Action::None;
        }
    }

    if (!ready) return Action::None;
    const LiveWidget* foc = rt.focused();
    int cur = 0;
    for (int i = 0; i < 8; ++i)
        if (w[static_cast<std::size_t>(i)] && foc == w[static_cast<std::size_t>(i)].get()) cur = i;

    const int dh = m.horizontal();
    const int dv = m.vertical();
    int next = cur;
    if (dh > 0 && cur < 5) next = (cur <= 1) ? 5 : (cur <= 3 ? 6 : 7);
    else if (dh < 0 && cur >= 5) next = (cur == 5) ? 0 : (cur == 6 ? 2 : 4);
    else if (dv != 0) {
        if (cur < 5) next = std::clamp(cur + dv, 0, 4);
        else next = std::clamp(cur + dv, 5, 7);
    }
    if (next != cur && w[static_cast<std::size_t>(next)]) {
        rt.set_focus(page, w[static_cast<std::size_t>(next)]);
        rt.navigate_sound(page);
    }
    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) rt.key(menu::Key::Accept);
    else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) rt.key(menu::Key::Cancel);
    return Action::None;
}

void DspecMenuUi::render_lobby(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    lobby_hits_.clear();
    lobby_back_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();

    // 1. Full-bleed dark motorsport backdrop (ZERO mirror seam!)
    const Tex& bg = load_tex(card_2p_, dspec_art::kCard2PPng, dspec_art::kCard2PPng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    ui.fill(0, 0, W, H, Color{7, 10, 16, 212});

    // 2. Top Frosted Header Bar
    constexpr float kTopH = 28.0f;
    ui.fill(0, 0, W, kTopH, Color{10, 13, 19, 232});
    ui.fill(0, kTopH, W, 0.8f, Color{255, 255, 255, 36});
    const float edge_pad = touch ? 64.0f : 16.0f;

    lobby_back_btn_ = {S.x + edge_pad, 5.0f, 68.0f, 18.0f};
    draw_aa_fill(r, lobby_back_btn_.x, lobby_back_btn_.y, lobby_back_btn_.w, lobby_back_btn_.h, 9.0f, Color{255, 255, 255, 16});
    draw_aa_frame(r, lobby_back_btn_.x, lobby_back_btn_.y, lobby_back_btn_.w, lobby_back_btn_.h, 9.0f, false, Color{255, 255, 255, 56});
    ui.text_center_in(lobby_back_btn_.x, lobby_back_btn_.w, 9.5f, dspec::tr("< ARCADE", "< ARCADE"), Color{230, 236, 246, 240});
    ui.touch_first(lobby_back_btn_);

    ui.text(lobby_back_btn_.right() + 10.0f, 9.5f, dspec::tr("ONLINE BATTLE  |  MULTIPLAYER", "BALAP ONLINE  |  MULTIPLAYER"),
            Color{250, 252, 255, 255});

    // Online Relay Status pill top-right
    const UiRect relay_pill{S.right() - edge_pad - 96.0f, 5.0f, 96.0f, 18.0f};
    draw_aa_fill(r, relay_pill.x, relay_pill.y, relay_pill.w, relay_pill.h, 9.0f, Color{22, 74, 52, 160});
    draw_aa_frame(r, relay_pill.x, relay_pill.y, relay_pill.w, relay_pill.h, 9.0f, false, Color{94, 230, 168, 160});
    ui.text_center_in(relay_pill.x, relay_pill.w, 9.5f, dspec::tr("RELAY READY", "RELAY AKTIF"), Color{144, 246, 198, 250});

    // 3. Two-Column Modern Lobby Hub (Left 5-item menu list + Right Driver & Server cards)
    const auto w = resolve_lobby_home_widgets(page);
    const LiveWidget* foc = rt.focused();
    const float lx = S.x + (touch ? (S.w > 700.0f ? 118.0f : 86.0f) : 28.0f);
    const float rx = S.right() - (touch ? (S.w > 700.0f ? 118.0f : 86.0f) : 28.0f);
    const float body_y = kTopH + 16.0f;
    const float body_h = H - 20.0f - body_y - 12.0f;
    const float total_w = std::max(280.0f, rx - lx);
    const float left_w = total_w * 0.54f;
    const float right_x = lx + left_w + 12.0f;
    const float right_w = std::max(120.0f, rx - right_x);

    // Left 5-item glass panel (senada Main Menu Opsi B)
    draw_aa_fill(r, lx, body_y, left_w, body_h, 6.0f, Color{12, 16, 24, 220});
    draw_aa_frame(r, lx, body_y, left_w, body_h, 6.0f, false, Color{255, 255, 255, 48});
    ui.text(lx + 12.0f, body_y + 10.0f, dspec::tr("SELECT CONNECTION MODE", "PILIH MODE KONEKSI"), Color{146, 158, 180, 220});

    const float row_gap = 6.0f;
    const float row_h = (body_h - 32.0f - 4.0f * row_gap) / 5.0f;
    float ry = body_y + 24.0f;
    for (int i = 0; i < 5; ++i) {
        const auto& item = w[static_cast<std::size_t>(i)];
        const bool is_sel = (item && foc == item.get());
        const UiRect rr{lx + 10.0f, ry, left_w - 20.0f, row_h};
        if (is_sel) draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 4.5f, Color{244, 247, 252, 252});
        else {
            draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 4.5f, Color{22, 27, 38, 180});
            draw_aa_frame(r, rr.x, rr.y, rr.w, rr.h, 4.5f, false, Color{255, 255, 255, 30});
        }
        std::string lbl = item ? trim_v5(widget_text_v5(rt, &page, item->child("label").get())) : std::string();
        std::string info = item ? trim_v5(widget_text_v5(rt, &page, item->child("info").get())) : std::string();
        char num[8];
        std::snprintf(num, sizeof(num), "0%d", i + 1);
        const Color fg = is_sel ? Color{12, 16, 24, 255} : Color{242, 246, 254, 245};
        const Color sub_fg = is_sel ? Color{56, 66, 84, 230} : Color{154, 166, 186, 222};
        ui.text(rr.x + 10.0f, rr.y + 6.0f, std::string(num) + "  " + Ui::clip(to_upper_v5(lbl), rr.w - 44.0f), fg);
        if (!info.empty()) ui.text(rr.x + 26.0f, rr.y + 17.5f, Ui::clip(info, rr.w - 42.0f), sub_fg);
        if (is_sel) draw_chevron_r(r, rr.right() - 10.0f, rr.y + rr.h * 0.5f, 3.5f, fg);
        lobby_hits_.add(rr, i);
        ui.touch_first(rr);
        ry += row_h + row_gap;
    }

    // Right Column: Driver Profile Card + Relay Server Card + Exit Button
    const std::string player_name = w[5] ? trim_v5(widget_text_v5(rt, &page, w[5]->child("info").get())) : "Player1";
    const std::string relay_addr = w[6] ? trim_v5(widget_text_v5(rt, &page, w[6]->child("info").get())) : "relay";

    const UiRect pcard{right_x, body_y, right_w, body_h * 0.44f};
    const bool p_sel = (w[5] && foc == w[5].get());
    draw_aa_fill(r, pcard.x, pcard.y, pcard.w, pcard.h, 6.0f, p_sel ? Color{34, 42, 58, 240} : Color{12, 16, 24, 220});
    draw_aa_frame(r, pcard.x, pcard.y, pcard.w, pcard.h, 6.0f, p_sel, p_sel ? Color{250, 252, 255, 252} : Color{255, 255, 255, 48});
    ui.text(pcard.x + 12.0f, pcard.y + 10.0f, dspec::tr("DRIVER PROFILE", "PROFIL PEMBALAP"), Color{146, 158, 180, 225});
    draw_shadow_big_v5(ui, pcard.x + 12.0f, pcard.y + 24.0f, Ui::clip(player_name.empty() ? "Player1" : player_name, pcard.w - 24.0f),
                       2, Color{252, 254, 255, 255});
    ui.text(pcard.x + 12.0f, pcard.bottom() - 16.0f, dspec::tr("Tap / X to change name", "Ketuk / X ubah nama"), Color{164, 176, 198, 215});
    lobby_hits_.add(pcard, 5);
    ui.touch_first(pcard);

    const UiRect scard{right_x, pcard.bottom() + 8.0f, right_w, body_h * 0.36f};
    const bool s_sel = (w[6] && foc == w[6].get());
    draw_aa_fill(r, scard.x, scard.y, scard.w, scard.h, 6.0f, s_sel ? Color{34, 42, 58, 240} : Color{12, 16, 24, 220});
    draw_aa_frame(r, scard.x, scard.y, scard.w, scard.h, 6.0f, s_sel, s_sel ? Color{250, 252, 255, 252} : Color{255, 255, 255, 48});
    ui.text(scard.x + 12.0f, scard.y + 10.0f, dspec::tr("RELAY SERVER", "SERVER RELAY"), Color{146, 158, 180, 225});
    ui.text_right(scard.right() - 12.0f, scard.y + 10.0f, "ONLINE", Color{118, 242, 182, 245});
    ui.text(scard.x + 12.0f, scard.y + 26.0f, Ui::clip(relay_addr, scard.w - 24.0f), Color{246, 250, 255, 250});
    ui.text(scard.x + 12.0f, scard.bottom() - 14.0f, dspec::tr("Tap / X to configure relay", "Ketuk / X atur relay"), Color{164, 176, 198, 215});
    lobby_hits_.add(scard, 6);
    ui.touch_first(scard);

    const UiRect lbtn{right_x, scard.bottom() + 8.0f, right_w, std::max(22.0f, body_y + body_h - scard.bottom() - 8.0f)};
    const bool l_sel = (w[7] && foc == w[7].get());
    draw_aa_fill(r, lbtn.x, lbtn.y, lbtn.w, lbtn.h, 5.0f, l_sel ? Color{244, 247, 252, 252} : Color{18, 23, 33, 212});
    if (!l_sel) draw_aa_frame(r, lbtn.x, lbtn.y, lbtn.w, lbtn.h, 5.0f, false, Color{255, 255, 255, 48});
    ui.text_center_in(lbtn.x, lbtn.w, lbtn.y + (lbtn.h - 8.0f) * 0.5f,
                      dspec::tr("EXIT TO ARCADE", "KELUAR KE ARCADE"),
                      l_sel ? Color{12, 16, 24, 255} : Color{226, 232, 244, 238});
    lobby_hits_.add(lbtn, 7);
    ui.touch_first(lbtn);

    constexpr float kFootH = 18.0f;
    const std::string tip = tooltip_of(rt, page);
    ui.fill(0, H - kFootH, W, kFootH, Color{10, 12, 16, 224});
    ui.fill(0, H - kFootH, W, 0.8f, Color{255, 255, 255, 32});
    ui.text_center(H - kFootH + 5.0f,
                   !tip.empty() ? Ui::clip(tip, W - 40.0f)
                                : dspec::tr("{Cross} ENTER     {Triangle} BACK TO ARCADE", "{Cross} MASUK     {Triangle} KEMBALI KE ARCADE"),
                   Color{234, 238, 248, 240});
}

// ============================================================================
// 8. HomeRoot (Ddd's Home / Garasi) — Opsi B: Minimalist Glass Sidebar & Full Garage Hero
// ============================================================================
namespace {

struct HomeItem {
    std::shared_ptr<LiveWidget> widget;
    std::string label;
};

std::vector<HomeItem> collect_home_items(Runtime& rt, LiveWidget& page) {
    std::vector<HomeItem> out;
    const auto cands = menu::focus_candidates(page, false);
    for (const auto& c : cands) {
        if (!c.widget || !c.widget->visible()) continue;
        HomeItem hi;
        hi.widget = c.widget;
        const std::string nl = to_lower_v5(c.widget->name);
        if (nl.find("garage") != std::string::npos) hi.label = dspec::tr("GARAGE", "GARASI");
        else if (nl.find("status") != std::string::npos) hi.label = dspec::tr("CAREER STATUS", "STATUS KARIER");
        else if (nl.find("option") != std::string::npos) hi.label = dspec::tr("GAME OPTIONS", "OPSI GAME");
        else if (nl.find("photo") != std::string::npos) hi.label = "PHOTO LAB";
        else if (nl.find("trade") != std::string::npos) hi.label = dspec::tr("TRADE CARS", "TUKAR MOBIL");
        else if (nl.find("diary") != std::string::npos) hi.label = "DIARY";
        else if (nl.find("save") != std::string::npos) hi.label = dspec::tr("SAVE GAME", "SIMPAN GAME");
        else {
            hi.label = to_upper_v5(trim_v5(widget_text_v5(rt, &page, c.widget.get())));
            if (hi.label.empty()) hi.label = maker_display_name(c.widget->name);
        }
        out.push_back(std::move(hi));
    }
    return out;
}

} // namespace

DspecMenuUi::Action DspecMenuUi::update_home(App& app, Runtime& rt, LiveWidget& page, const MenuInput& m, bool keys_on) {
    const bool ready = keys_on && scripts_ready_v5(rt);
    const auto items = collect_home_items(rt, page);

    for (const PointerInput::Action& a : app.pointer()) {
        if (!ready) continue;
        if (a.kind == PointerInput::Action::Kind::Click) {
            if (home_back_btn_.w > 0 && home_back_btn_.contains(a.x, a.y)) {
                begin_fade_nav(rt, int(menu::Key::Cancel));
                return Action::None;
            }
        }
        if (a.kind == PointerInput::Action::Kind::Hover || a.kind == PointerInput::Action::Kind::Click) {
            if (const gt3r::HitArea* h = home_hits_.at(a.x, a.y)) {
                if (h->id >= 0 && h->id < int(items.size())) {
                    const auto& target = items[static_cast<std::size_t>(h->id)].widget;
                    const bool was = (rt.focused() == target.get());
                    if (!was) {
                        rt.set_focus(page, target);
                        rt.navigate_sound(page);
                    }
                    if (a.kind == PointerInput::Action::Kind::Click && (!a.finger || was)) {
                        rt.key(menu::Key::Accept);
                        return Action::None;
                    }
                }
            }
        } else if (a.kind == PointerInput::Action::Kind::Back) {
            begin_fade_nav(rt, int(menu::Key::Cancel));
            return Action::None;
        }
    }

    if (!ready) return Action::None;
    const int dv = m.vertical();
    const int dh = m.horizontal();
    const LiveWidget* foc = rt.focused();
    const int step = (dv != 0) ? dv : dh;
    if (step != 0 && !items.empty()) {
        int cur = 0;
        for (size_t i = 0; i < items.size(); ++i)
            if (foc == items[i].widget.get()) cur = int(i);
        const int next = std::clamp(cur + step, 0, int(items.size()) - 1);
        if (next != cur) {
            rt.set_focus(page, items[static_cast<std::size_t>(next)].widget);
            rt.navigate_sound(page);
        }
    }
    if (m.pressed(PadButton::Cross) || m.pressed(PadButton::Start)) rt.key(menu::Key::Accept);
    else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Square) || m.pressed(PadButton::Circle)) {
        begin_fade_nav(rt, int(menu::Key::Cancel));
    }
    return Action::None;
}

void DspecMenuUi::render_home(App& app, Runtime& rt, LiveWidget& page, Ui& ui) {
    home_hits_.clear();
    home_back_btn_ = {};
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    const UiRect& S = ui.safe();
    const bool touch = app.touch_ui();

    // 1. Full-bleed Dark Modern Architectural Garage Hero Backdrop (zero mirror seam!)
    const Tex& bg = load_tex(card_garage_, dspec_art::kCardGaragePng, dspec_art::kCardGaragePng_size);
    draw_cover(r, bg, 0, 0, W, H, 255);
    dspec::draw_grad_h(r, 0, 0, W * 0.56f, H, Color{6, 8, 12, 212}, Color{6, 8, 12, 28});
    dspec::draw_grad_v(r, 0, 0, W, 42.0f, Color{6, 8, 12, 180}, Color{6, 8, 12, 0});

    // 2. Top Frosted Bar: < BACK | HOME | DAY & Cr.
    constexpr float kTopH = 26.0f;
    ui.fill(0, 0, W, kTopH, Color{10, 12, 18, 215});
    ui.fill(0, kTopH, W, 0.8f, Color{255, 255, 255, 34});
    const float edge_pad = touch ? 64.0f : 16.0f;

    home_back_btn_ = {S.x + edge_pad, 4.0f, 56.0f, 18.0f};
    draw_aa_fill(r, home_back_btn_.x, home_back_btn_.y, home_back_btn_.w, home_back_btn_.h, 9.0f, Color{255, 255, 255, 16});
    draw_aa_frame(r, home_back_btn_.x, home_back_btn_.y, home_back_btn_.w, home_back_btn_.h, 9.0f, false, Color{255, 255, 255, 56});
    ui.text_center_in(home_back_btn_.x, home_back_btn_.w, 8.5f, dspec::tr("< BACK", "< KEMBALI"), Color{230, 236, 246, 240});
    ui.touch_first(home_back_btn_);

    ui.text(home_back_btn_.right() + 10.0f, 8.5f, dspec::tr("HOME GARAGE", "RUMAH & GARASI"), Color{250, 252, 255, 255});

    const menu::GameState& g = rt.game();
    const s64 day_num = (g.today >= menu::GameState::kFirstDay) ? s64(g.today - menu::GameState::kFirstDay + 1) : 1;
    const std::string day_str = std::string(dspec::tr("DAY ", "HARI ")) + std::to_string(day_num);
    const std::string cr_str = "Cr. " + format_commas_v5(g.money);
    const float cr_w = Ui::text_width(cr_str) + 16.0f;
    const UiRect cr_chip{S.right() - edge_pad - cr_w, 4.0f, cr_w, 18.0f};
    draw_aa_fill(r, cr_chip.x, cr_chip.y, cr_chip.w, cr_chip.h, 9.0f, Color{56, 44, 14, 180});
    draw_aa_frame(r, cr_chip.x, cr_chip.y, cr_chip.w, cr_chip.h, 9.0f, false, Color{245, 208, 97, 155});
    ui.text_center_in(cr_chip.x, cr_chip.w, 8.5f, cr_str, Color{248, 218, 118, 252});
    ui.text_right(cr_chip.x - 10.0f, 8.5f, day_str, Color{216, 224, 238, 235});

    // 3. Left Asymmetric Glass Sidebar (senada Main Menu Opsi B, safely clear of D-Pad!)
    const auto items = collect_home_items(rt, page);
    const LiveWidget* foc = rt.focused();
    const float px = S.x + (touch ? (S.w > 700.0f ? 142.0f : 98.0f) : 28.0f);
    const float pw = touch ? 196.0f : 210.0f;
    const float row_h = 23.0f;
    const float ph = 28.0f + float(std::max<size_t>(1, items.size())) * row_h + 8.0f;
    const float py = std::max(kTopH + 14.0f, (H - 18.0f - ph) * 0.5f);

    draw_aa_fill(r, px, py, pw, ph, 6.0f, Color{12, 16, 24, 224});
    draw_aa_frame(r, px, py, pw, ph, 6.0f, false, Color{255, 255, 255, 50});
    ui.text(px + 12.0f, py + 10.0f, dspec::tr("HOME & GARAGE", "MENU RUMAH & GARASI"), Color{148, 160, 182, 224});

    float ry = py + 24.0f;
    for (size_t i = 0; i < items.size(); ++i) {
        const bool is_sel = (foc == items[i].widget.get());
        const UiRect rr{px + 8.0f, ry, pw - 16.0f, row_h - 3.0f};
        if (is_sel) {
            draw_aa_fill(r, rr.x, rr.y, rr.w, rr.h, 4.5f, Color{244, 247, 252, 252});
        }
        char num[8];
        std::snprintf(num, sizeof(num), "0%d", int(i + 1));
        const Color fg = is_sel ? Color{12, 16, 24, 255} : Color{216, 224, 238, 235};
        ui.text(rr.x + 9.0f, rr.y + 6.0f, std::string(num) + "  " + Ui::clip(items[i].label, rr.w - 38.0f), fg);
        if (is_sel) draw_chevron_r(r, rr.right() - 8.0f, rr.y + rr.h * 0.5f, 3.2f, fg);
        home_hits_.add(rr, int(i));
        ui.touch_first(rr);
        ry += row_h;
    }

    // 4. Top-Right Compact Floating Stats Card (leaves garage hero architecture open!)
    const float st_w = 186.0f, st_h = 56.0f;
    const float st_x = S.right() - edge_pad - st_w;
    const float st_y = kTopH + 16.0f;
    draw_aa_fill(r, st_x, st_y, st_w, st_h, 6.0f, Color{12, 16, 24, 214});
    draw_aa_frame(r, st_x, st_y, st_w, st_h, 6.0f, false, Color{255, 255, 255, 48});
    ui.text(st_x + 12.0f, st_y + 9.0f, dspec::tr("QUICK STATS", "STATISTIK SINGKAT"), Color{150, 162, 184, 224});

    const std::string garage_cnt = std::to_string(g.garage_count());
    const std::string aspec_pts = std::to_string(g.score);
    u32 bspec_sum = 0;
    for (u16 v : g.bspec_book) bspec_sum += v;
    const std::string bspec_pts = std::to_string(bspec_sum / 100);
    const std::array<std::pair<const char*, std::string>, 3> stats = {{
        {dspec::tr("CARS", "MOBIL"), garage_cnt},
        {"A-SPEC", aspec_pts},
        {"B-SPEC", bspec_pts},
    }};
    const float sw = (st_w - 20.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        const float sx = st_x + 10.0f + float(i) * sw;
        ui.text(sx, st_y + 23.0f, stats[static_cast<std::size_t>(i)].first, Color{144, 156, 178, 215});
        ui.text(sx, st_y + 35.0f, stats[static_cast<std::size_t>(i)].second,
                i == 1 ? Color{248, 216, 108, 252} : Color{250, 252, 255, 255});
    }

    // 5. Footer Bar
    constexpr float kFootH = 18.0f;
    const std::string tip = tooltip_of(rt, page);
    ui.fill(0, H - kFootH, W, kFootH, Color{10, 12, 16, 220});
    ui.fill(0, H - kFootH, W, 0.8f, Color{255, 255, 255, 32});
    ui.text_center(H - kFootH + 5.0f,
                   !tip.empty() ? Ui::clip(tip, W - 40.0f)
                                : dspec::tr("{Cross} ENTER     {Triangle} BACK     {Up/Down} SELECT",
                                            "{Cross} MASUK     {Triangle} KEMBALI     {Up/Down} PILIH"),
                   Color{234, 238, 248, 240});
}

} // namespace gt4r
