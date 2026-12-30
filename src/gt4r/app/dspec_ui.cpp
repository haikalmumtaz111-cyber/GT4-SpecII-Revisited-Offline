#include "gt4r/app/dspec_ui.h"

#include "gt4r/app/app.h"
#include "gt4r/app/app_identity.h"
#include "gt4r/app/page.h"

#include "formats/png_reader.h"

#include <SDL3/SDL_render.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <unordered_map>

namespace gt4r {

namespace icon_data {
extern const unsigned char kAppIconPng[];
extern const std::size_t kAppIconPng_size;
extern const unsigned char kHeroBgPng[];
extern const std::size_t kHeroBgPng_size;
} // namespace icon_data

namespace dspec {

namespace {

constexpr const char* kSection = "dspec";
constexpr const char* kStyleKey = "menu_style";
constexpr const char* kLangKey = "language";

bool g_synced = false;
bool g_gt7_theme = true;
bool g_is_id = false;

struct TexCache {
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* icon = nullptr;
    int icon_w = 0, icon_h = 0;
    SDL_Texture* hero = nullptr;
    int hero_w = 0, hero_h = 0;
    bool tried_icon = false;
    bool tried_hero = false;

    void reset(SDL_Renderer* r) {
        if (renderer == r) return;
        if (icon) SDL_DestroyTexture(icon), icon = nullptr;
        if (hero) SDL_DestroyTexture(hero), hero = nullptr;
        renderer = r;
        icon_w = icon_h = hero_w = hero_h = 0;
        tried_icon = tried_hero = false;
    }

    SDL_Texture* make_from_png(const unsigned char* bytes, std::size_t size, int& out_w, int& out_h) {
        if (!renderer || !bytes || size == 0) return nullptr;
        try {
            const gt3r::PngImage img = gt3r::decode_png(gt3r::ByteSpan{bytes, size}, 2048);
            if (!img.width || !img.height || img.rgba.empty()) return nullptr;
            SDL_Texture* tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, int(img.width), int(img.height));
            if (!tex) return nullptr;
            SDL_UpdateTexture(tex, nullptr, img.rgba.data(), int(img.width) * 4);
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
            out_w = int(img.width), out_h = int(img.height);
            return tex;
        } catch (const std::exception&) {
            return nullptr;
        }
    }

    SDL_Texture* get_icon(SDL_Renderer* r) {
        reset(r);
        if (!tried_icon) {
            tried_icon = true;
            icon = make_from_png(icon_data::kAppIconPng, icon_data::kAppIconPng_size, icon_w, icon_h);
        }
        return icon;
    }

    SDL_Texture* get_hero(SDL_Renderer* r) {
        reset(r);
        if (!tried_hero) {
            tried_hero = true;
            hero = make_from_png(icon_data::kHeroBgPng, icon_data::kHeroBgPng_size, hero_w, hero_h);
        }
        return hero;
    }
};

TexCache g_tex;

SDL_FColor to_fcolor(gt3r::Color c) {
    return {float(c.r) / 255.0f, float(c.g) / 255.0f, float(c.b) / 255.0f, float(c.a) / 255.0f};
}

const std::unordered_map<std::string_view, const char*>& id_table() {
    static const std::unordered_map<std::string_view, const char*> kMap = {
        // Navigation & Global
        {"< Back", "< Kembali"},
        {"Back", "Kembali"},
        {"Go back", "Kembali ke Game"},
        {"Go Back", "Kembali ke Game"},
        {"Quit", "Keluar"},
        {"Exit Game", "Keluar Game"},
        {"OK", "OK"},
        {"Cancel", "Batal"},
        {"Save", "Simpan"},
        {"Delete", "Hapus"},
        {"Start", "Mulai Balapan"},
        {"On", "Aktif"},
        {"Off", "Mati"},
        {"Hidden", "Sembunyi"},
        {"Shown", "Tampil"},
        {"Automatic", "Otomatis"},
        {"Manual", "Manual"},
        {"None", "Tidak Ada"},
        {"Original", "Asli GT4"},
        {"Gran Turismo 7 style", "Gaya Gran Turismo 7"},

        // D-Spec 7 Theme & Language
        {"GT4 D-Spec 7", "GT4 D-Spec 7"},
        {"Menu style", "Gaya menu"},
        {"GT7 Dark Glass", "GT7 Dark Glass"},
        {"Classic GT4", "GT4 Klasik"},
        {"Language", "Bahasa"},
        {"English", "English"},
        {"Bahasa Indonesia", "Bahasa Indonesia"},

        // Hub / Main Menu
        {"Play", "Main GT4"},
        {"Play GT4", "Main GT4"},
        {"Resume race", "Lanjut Balap"},
        {"Quick race", "Balap Cepat"},
        {"QUICK RACE", "BALAP CEPAT"},
        {"Quick Race", "Balap Cepat"},
        {"Event creator", "Buat Event"},
        {"Online battle", "Balap Online"},
        {"Saved games", "Data Save"},
        {"Settings", "Pengaturan"},
        {"SETTINGS", "PENGATURAN"},
        {"Controls", "Kontrol"},
        {"CONTROLS", "KONTROL"},
        {"Mods", "Mod"},
        {"MODS", "MOD"},
        {"Car database", "Database Mobil"},
        {"Save editor", "Editor Save"},
        {"Discs...", "Daftar Disc"},
        {"Developer tools", "Alat Pengembang"},
        {"DEVELOPER TOOLS", "ALAT PENGEMBANG"},
        {"Developer Tools", "Alat Pengembang"},
        {"Touch screen", "Layar sentuh"},

        // Settings Tabs
        {"Display", "Tampilan"},
        {"Audio", "Audio"},
        {"Views & replays", "Kamera & Replay"},
        {"Disc & saves", "Disc & Save"},
        {"Leaderboard", "Papan Skor"},

        // Settings Display & General Rows
        {"Screen", "Layar"},
        {"Window", "Jendela"},
        {"Full screen", "Layar penuh"},
        {"Aspect ratio", "Rasio layar"},
        {"Fill the screen", "Penuh layar"},
        {"Two-player split", "Layar belah 2 pemain"},
        {"Top and bottom", "Atas & bawah"},
        {"Side by side", "Kiri & kanan"},
        {"Game menus", "Menu game"},
        {"Stretch images to 16:9", "Regangkan gambar 16:9"},
        {"VSync", "VSync"},
        {"Lowest input delay", "Delay input terendah"},
        {"No tearing", "Tanpa tearing"},
        {"Frame rate target", "Target FPS"},
        {"Thermal control", "Kontrol suhu"},
        {"Race display", "Tampilan HUD balap"},
        {"Frame rate counter", "Penghitung FPS"},
        {"Gamma", "Gamma"},
        {"Performance benchmark", "Benchmark performa"},
        {"3D resolution", "Resolusi 3D"},
        {"Dynamic resolution", "Resolusi dinamis"},
        {"Anti-aliasing", "Anti-aliasing"},
        {"Anisotropic filtering", "Filter anisotropik"},
        {"Car detail", "Detail mobil"},
        {"Lighting", "Pencahayaan"},
        {"Ray tracing", "Ray tracing"},
        {"Tire smoke", "Asap ban"},
        {"Renderer", "Renderer GPU"},
        {"Music", "Musik"},
        {"Sound effects", "Efek suara"},
        {"Rear audio cue", "Isyarat audio belakang"},
        {"Output device", "Perangkat audio"},
        {"Your music", "Musik kustom"},
        {"Show song title", "Tampilkan judul lagu"},
        {"Install a mod", "Pasang mod (.zip)"},
        {"No mods are installed.", "Belum ada mod terpasang."},
        {"Refresh mods", "Muat ulang mod"},
        {"Open mods folder", "Buka folder mod"},
        {"Save folder", "Folder save"},
        {"Open disc image", "Buka file ISO disc"},
        {"Active disc", "Disc aktif"},

        // Quick Race & Custom Race
        {"Custom race", "Balap Kustom"},
        {"Last event", "Event Terakhir"},
        {"Single Race", "Balapan Tunggal"},
        {"Arcade", "Arcade"},
        {"Gran Turismo mode", "Mode Gran Turismo"},
        {"Course", "Sirkuit"},
        {"Courses", "Pilih Sirkuit"},
        {"Car", "Mobil"},
        {"Your car", "Mobil Anda"},
        {"Color", "Warna"},
        {"Transmission", "Transmisi"},
        {"Difficulty", "Tingkat Kesulitan"},
        {"Laps", "Jumlah Lap"},
        {"Run", "Mode Lari"},
        {"The test", "Tes Lisensi"},
        {"A free run on its course", "Latihan bebas di sirkuit"},
        {"Opponents", "Lawan AI"},
        {"Your place", "Posisi Start"},
        {"Fill the grid like Arcade", "Isi grid otomatis ala Arcade"},
        {"Save as...", "Simpan preset..."},
        {"Time of day", "Waktu Balap"},
        {"Time speed", "Kecepatan Waktu"},
        {"The course's own", "Bawaan sirkuit"},
        {"Smarter drivers", "AI Cerdas"},
        {"AI tire grip", "Grip Ban AI"},
        {"AI pace", "Kecepatan AI"},
        {"0% Fair (No AI Cheat)", "0% Adil (Tanpa Cheat AI)"},
        {"Default (+20% GT4 Arcade)", "Bawaan (+20% Arcade GT4)"},
        {"-20% (Very Easy)", "-20% (Sangat Mudah)"},
        {"-15% (Easy)", "-15% (Mudah)"},
        {"-10% (Relaxed)", "-10% (Santai)"},
        {"-5% (Slightly Easier)", "-5% (Sedikit Lebih Mudah)"},
        {"75% (Very Slow)", "75% (Sangat Pelan)"},
        {"80% (Easy)", "80% (Mudah)"},
        {"85% (Relaxed)", "85% (Santai)"},
        {"90% (Mild)", "90% (Sedang)"},
        {"95% (Close)", "95% (Ketat)"},
        {"100% (Normal)", "100% (Normal)"},
        {"105% (Fast)", "105% (Cepat)"},
        {"110% (Alien)", "110% (Alien)"},
        {"Your option's", "Ikut pengaturan"},
        {"The race's", "Bawaan balapan"},
        {"1st (pole)", "Ke-1 (Pole)"},
        {"none on this course", "tidak ada di sirkuit ini"},

        // Developer Tools
        {"Cars", "Daftar Mobil 3D"},
        {"Drive", "Uji Coba Trek"},
        {"Menu pages", "Halaman Menu"},
        {"Asset browser", "Penjelajah Aset"},
        {"Car wheel texture choice", "Pilihan tekstur velg"},
        {"Resolution beside the frame rate", "Tampilkan resolusi di samping FPS"},

        // Action Hints, Time of Day & Smart AI
        {"open", "buka"},
        {"run", "jalankan"},
        {"results", "hasil"},
        {"choose another", "pilih lain"},
        {"set it up", "atur balapan"},
        {"race here", "balap di sini"},
        {"list its events", "lihat daftar event"},
        {"start the race", "mulai balapan"},
        {"keep it under a name", "simpan dengan nama"},
        {"delete it", "hapus"},
        {"draw the opponents at this level", "acak lawan di level ini"},
        {"unchanged", "reset default"},
        {"Dawn", "Subuh"},
        {"Morning", "Pagi"},
        {"Midday", "Siang"},
        {"Afternoon", "Sore"},
        {"Sunset", "Senja"},
        {"Dusk", "Magrib"},
        {"Night", "Malam"},
        {"Easy", "Mudah"},
        {"Normal", "Normal"},
        {"Hard", "Sulit"},
        {"Professional", "Profesional"},
    };
    return kMap;
}

} // namespace

void sync(App& app) {
    const std::string st = app.config().get(kSection, kStyleKey).value_or("gt7");
    const std::string lg = app.config().get(kSection, kLangKey).value_or("en");
    g_gt7_theme = (st != "classic");
    g_is_id = (lg == "id");
    g_synced = true;
}

bool gt7_theme() { return g_gt7_theme; }
bool is_id() { return g_is_id; }

void set_gt7_theme(App& app, bool on) {
    g_gt7_theme = on;
    g_synced = true;
    app.config().set(kSection, kStyleKey, on ? "gt7" : "classic");
    app.save_config();
}

void set_language(App& app, bool indonesian) {
    g_is_id = indonesian;
    g_synced = true;
    app.config().set(kSection, kLangKey, indonesian ? "id" : "en");
    app.save_config();
}

std::string t(std::string_view text) {
    if (!g_is_id || text.empty()) return std::string(text);
    const auto& tbl = id_table();
    if (const auto it = tbl.find(text); it != tbl.end()) return std::string(it->second);
    // Pattern translations for dynamic strings ("Opponent 1", "< Display", etc.)
    if (text.rfind("Opponent ", 0) == 0) return "Lawan " + std::string(text.substr(9));
    if (text.rfind("< ", 0) == 0) return "< " + t(text.substr(2));
    if (text.rfind("The event's ", 0) == 0) return std::string(text.substr(12)) + " lawan event";
    return std::string(text);
}

void add_settings_rows(PageRows& rows, App& app) {
    sync(app);
    App* a = &app;
    rows.heading("GT4 D-Spec 7");
    rows.choice(
        "Menu style",
        {"GT7 Dark Glass", "Classic GT4"},
        gt7_theme() ? 0 : 1,
        [a](size_t i) { set_gt7_theme(*a, i == 0); });
    rows.choice(
        "Language",
        {"English", "Bahasa Indonesia"},
        is_id() ? 1 : 0,
        [a](size_t i) { set_language(*a, i == 1); });
}

void draw_grad_v(SDL_Renderer* r, float x, float y, float w, float h, gt3r::Color top, gt3r::Color bot) {
    if (!r || w <= 0 || h <= 0) return;
    const SDL_FColor ct = to_fcolor(top), cb = to_fcolor(bot);
    SDL_Vertex v[4] = {
        {{x, y}, ct, {0, 0}},
        {{x + w, y}, ct, {0, 0}},
        {{x + w, y + h}, cb, {0, 0}},
        {{x, y + h}, cb, {0, 0}},
    };
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

void draw_grad_h(SDL_Renderer* r, float x, float y, float w, float h, gt3r::Color left, gt3r::Color right) {
    if (!r || w <= 0 || h <= 0) return;
    const SDL_FColor cl = to_fcolor(left), cr = to_fcolor(right);
    SDL_Vertex v[4] = {
        {{x, y}, cl, {0, 0}},
        {{x + w, y}, cr, {0, 0}},
        {{x + w, y + h}, cr, {0, 0}},
        {{x, y + h}, cl, {0, 0}},
    };
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

void draw_icon(App& app, float x, float y, float size) {
    SDL_Renderer* r = app.renderer();
    SDL_Texture* tex = g_tex.get_icon(r);
    if (!tex) return;
    const SDL_FRect dst{x, y, size, size};
    SDL_SetTextureAlphaMod(tex, 255);
    SDL_RenderTexture(r, tex, nullptr, &dst);
}

void draw_backdrop(App& app, gt3r::Ui& ui, bool hero_mode) {
    SDL_Renderer* r = ui.renderer();
    const float W = ui.width(), H = ui.height();
    draw_grad_v(r, 0, 0, W, H, pal::kBgTop, pal::kBgBot);

    if (SDL_Texture* tex = g_tex.get_hero(r); tex && g_tex.hero_w > 0 && g_tex.hero_h > 0) {
        const float src_aspect = float(g_tex.hero_w) / float(g_tex.hero_h);
        const float dst_aspect = W / std::max(1.0f, H);
        SDL_FRect src{0, 0, float(g_tex.hero_w), float(g_tex.hero_h)};
        if (src_aspect > dst_aspect) {
            const float nw = float(g_tex.hero_h) * dst_aspect;
            src.x = (float(g_tex.hero_w) - nw) * 0.5f;
            src.w = nw;
        } else {
            const float nh = float(g_tex.hero_w) / dst_aspect;
            src.y = (float(g_tex.hero_h) - nh) * 0.5f;
            src.h = nh;
        }
        const SDL_FRect dst{0, 0, W, H};
        SDL_SetTextureAlphaMod(tex, hero_mode ? 228 : 54);
        SDL_RenderTexture(r, tex, &src, &dst);
        SDL_SetTextureAlphaMod(tex, 255);
    }

    if (hero_mode) {
        // Restrained GT7 cinema vignette: open hero photography across upper 60%, soft dark floor for bottom dock
        draw_grad_v(r, 0, 0, W, H * 0.24f, gt3r::Color{5, 7, 12, 165}, gt3r::Color{5, 7, 12, 0});
        draw_grad_v(r, 0, H * 0.56f, W, H * 0.44f, gt3r::Color{5, 7, 12, 0}, gt3r::Color{5, 7, 12, 232});
    } else {
        // Deep neutral obsidian wash for Settings / Quick Race lists
        draw_grad_v(r, 0, 0, W, H, gt3r::Color{8, 10, 16, 205}, gt3r::Color{5, 7, 12, 238});
    }
}

void draw_card(gt3r::Ui& ui, const gt3r::UiRect& r, bool focused, gt3r::Color /*accent*/, float radius) {
    const gt3r::Color bg = focused ? gt3r::Color{24, 29, 40, 232} : gt3r::Color{10, 13, 20, 198};
    ui.fill_round(r.x, r.y, r.w, r.h, radius, bg);
    if (focused) {
        ui.frame_round(r.x, r.y, r.w, r.h, radius, 1.35f, pal::kBorderHi);
    } else {
        ui.frame_round(r.x, r.y, r.w, r.h, radius, 0.9f, pal::kBorder);
    }
}

void draw_pill(gt3r::Ui& ui, const gt3r::UiRect& r, std::string_view label, bool active, bool focused, gt3r::Color /*accent*/) {
    const float rad = r.h * 0.5f;
    // Authentic GT7 monochrome glass pills: pure obsidian glass at rest, crisp white ring + bright fill when focused.
    gt3r::Color bg = gt3r::Color{10, 13, 20, 188};
    gt3r::Color border = gt3r::Color{255, 255, 255, 72};
    gt3r::Color fg = gt3r::Color{215, 222, 234, 240};

    if (focused) {
        bg = active ? gt3r::Color{244, 247, 252, 242} : gt3r::Color{28, 34, 46, 232};
        border = pal::kBorderHi;
        fg = active ? gt3r::Color{10, 13, 20, 255} : gt3r::Color{255, 255, 255, 255};
    } else if (active) {
        bg = gt3r::Color{16, 21, 32, 212};
        border = gt3r::Color{255, 255, 255, 130};
        fg = gt3r::Color{244, 247, 252, 250};
    }

    ui.fill_round(r.x, r.y, r.w, r.h, rad, bg);
    ui.frame_round(r.x, r.y, r.w, r.h, rad, focused ? 1.4f : 0.95f, border);
    const std::string lbl = t(label);
    const float ty = r.y + (r.h - float(gt3r::Ui::kChar)) * 0.5f;
    ui.text_center_in(r.x, r.w, ty, gt3r::Ui::clip(lbl, std::max(12.0f, r.w - 14.0f)), fg);
}

std::string local_clock_hhmm() {
    const std::time_t now = std::time(nullptr);
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s(&tm_buf, &now);
#else
    localtime_r(&now, &tm_buf);
#endif
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", tm_buf.tm_hour, tm_buf.tm_min);
    return std::string(buf);
}

void draw_top_bar(App& app, gt3r::Ui& ui, std::string_view title, std::string_view hint, bool with_back, std::string_view back_label) {
    const gt3r::UiRect& S = ui.safe();
    const float W = ui.width();
    constexpr float kBarH = 22.0f;

    ui.fill(0, 0, W, kBarH, gt3r::Color{7, 9, 15, 218});
    ui.fill(0, kBarH - 1.0f, W, 1.0f, gt3r::Color{255, 255, 255, 30});

    float tx = S.x + 8.0f;
    if (with_back) {
        const std::string bl = t(back_label);
        const float bw = std::max(app.touch_ui() ? 64.0f : 54.0f, gt3r::Ui::text_width(bl) + 18.0f);
        const gt3r::UiRect b{S.x + 6.0f, 3.0f, bw, 16.0f};
        float mx = 0, my = 0;
        const bool hov = app.mouse_at(mx, my) && b.contains(mx, my);
        draw_pill(ui, b, bl, false, hov, pal::kBlue);
        app.set_back_button(b);
        tx = b.right() + 10.0f;
    } else {
        draw_icon(app, S.x + 7.0f, 3.0f, 16.0f);
        tx = S.x + 28.0f;
    }

    const std::string tl = t(title);
    ui.text(tx, 7.0f, tl, pal::kText);

    // Right status cluster: Clock + subtle monochrome Mods count + disc hint
    float right = S.right() - 8.0f;
    const std::string clk = local_clock_hhmm();
    const float cw = gt3r::Ui::text_width(clk) + 10.0f;
    ui.text_right(right, 7.0f, clk, gt3r::Color{215, 222, 234, 235});
    right -= cw + 6.0f;

    if (app.vfs() && !app.vfs()->mods().empty()) {
        int active_mods = 0;
        for (const auto& m : app.vfs()->mods())
            if (m.active()) ++active_mods;
        const std::string mb = std::to_string(active_mods) + (is_id() ? " MOD" : " MODS");
        const float mw = gt3r::Ui::text_width(mb) + 12.0f;
        ui.fill_round(right - mw, 4.0f, mw, 14.0f, 7.0f, gt3r::Color{255, 255, 255, 18});
        ui.frame_round(right - mw, 4.0f, mw, 14.0f, 7.0f, 0.8f, gt3r::Color{255, 255, 255, 52});
        ui.text_center_in(right - mw, mw, 7.0f, mb, pal::kText);
        right -= mw + 8.0f;
    }

    const float title_end = tx + gt3r::Ui::text_width(tl) + 14.0f;
    const float room = right - title_end;
    if (room > 24.0f && !hint.empty()) {
        ui.text_right(right, 7.0f, gt3r::Ui::elide(t(hint), room), pal::kDim);
    }
}

void draw_footer_bar(gt3r::Ui& ui, std::string_view hint) {
    const float W = ui.width(), H = ui.height();
    constexpr float kFootH = 17.0f;
    ui.fill(0, H - kFootH, W, kFootH, gt3r::Color{6, 8, 13, 218});
    ui.fill(0, H - kFootH, W, 1.0f, gt3r::Color{255, 255, 255, 24});
    const gt3r::UiRect& S = ui.safe();
    if (!hint.empty()) {
        ui.text(S.x + 10.0f, H - kFootH + 5.0f, gt3r::Ui::elide(hint, std::max(60.0f, S.w - 130.0f)), pal::kDim);
    }
    ui.text_right(S.right() - 10.0f, H - kFootH + 5.0f, "GT4 D-Spec 7", gt3r::Color{150, 160, 178, 185});
}

} // namespace dspec

} // namespace gt4r
