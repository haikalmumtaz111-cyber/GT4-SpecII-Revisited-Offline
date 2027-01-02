#include "gt4r/app/dspec_ui.h"

#include "gt4r/app/app.h"
#include "gt4r/app/app_identity.h"
#include "gt4r/app/page.h"

#include "formats/png_reader.h"

#include <SDL3/SDL_render.h>

#include <algorithm>
#include <cmath>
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

namespace dspec_art {
extern const unsigned char kPaddockGarageBgPng[];
extern const std::size_t kPaddockGarageBgPng_size;
extern const unsigned char kBrandCentralIconsPng[];
extern const std::size_t kBrandCentralIconsPng_size;
extern const unsigned char kGt4DspecSettingsBadgePng[];
extern const std::size_t kGt4DspecSettingsBadgePng_size;
} // namespace dspec_art

namespace dspec {

namespace {

constexpr const char* kSection = "dspec";
constexpr const char* kStyleKey = "menu_style";
constexpr const char* kLangKey = "language";
constexpr int kAaTexSize = 128;
constexpr float kAaCorner = 48.0f;

bool g_synced = false;
bool g_gt7_theme = true;
bool g_is_id = false;

SDL_Texture* bake_sdf_tex(SDL_Renderer* r, bool is_ring, float ring_thickness) {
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

struct TexCache {
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* icon = nullptr;
    int icon_w = 0, icon_h = 0;
    SDL_Texture* hero = nullptr;
    int hero_w = 0, hero_h = 0;
    SDL_Texture* paddock = nullptr;
    int paddock_w = 0, paddock_h = 0;
    SDL_Texture* atlas = nullptr;
    int atlas_w = 0, atlas_h = 0;
    SDL_Texture* settings_badge = nullptr;
    int settings_badge_w = 0, settings_badge_h = 0;
    SDL_Texture* aa_fill = nullptr;
    SDL_Texture* aa_ring_thin = nullptr;
    SDL_Texture* aa_ring_bold = nullptr;
    bool tried_icon = false;
    bool tried_hero = false;
    bool tried_paddock = false;
    bool tried_atlas = false;
    bool tried_settings_badge = false;
    std::unique_ptr<gt3r::UiFontRenderer> font;

    void reset(SDL_Renderer* r) {
        if (renderer == r) return;
        if (icon) SDL_DestroyTexture(icon), icon = nullptr;
        if (hero) SDL_DestroyTexture(hero), hero = nullptr;
        if (paddock) SDL_DestroyTexture(paddock), paddock = nullptr;
        if (atlas) SDL_DestroyTexture(atlas), atlas = nullptr;
        if (settings_badge) SDL_DestroyTexture(settings_badge), settings_badge = nullptr;
        if (aa_fill) SDL_DestroyTexture(aa_fill), aa_fill = nullptr;
        if (aa_ring_thin) SDL_DestroyTexture(aa_ring_thin), aa_ring_thin = nullptr;
        if (aa_ring_bold) SDL_DestroyTexture(aa_ring_bold), aa_ring_bold = nullptr;
        font.reset();
        renderer = r;
        icon_w = icon_h = hero_w = hero_h = paddock_w = paddock_h = atlas_w = atlas_h = settings_badge_w = settings_badge_h = 0;
        tried_icon = tried_hero = tried_paddock = tried_atlas = tried_settings_badge = false;
    }

    gt3r::UiFontRenderer* get_font(SDL_Renderer* r) {
        reset(r);
        if (!r) return nullptr;
        if (!font) font = std::make_unique<gt3r::UiFontRenderer>(r);
        return font.get();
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

    SDL_Texture* get_paddock(SDL_Renderer* r) {
        reset(r);
        if (!tried_paddock) {
            tried_paddock = true;
            paddock = make_from_png(dspec_art::kPaddockGarageBgPng, dspec_art::kPaddockGarageBgPng_size, paddock_w, paddock_h);
        }
        return paddock;
    }

    SDL_Texture* get_atlas(SDL_Renderer* r) {
        reset(r);
        if (!tried_atlas) {
            tried_atlas = true;
            atlas = make_from_png(dspec_art::kBrandCentralIconsPng, dspec_art::kBrandCentralIconsPng_size, atlas_w, atlas_h);
        }
        return atlas;
    }

    SDL_Texture* get_settings_badge(SDL_Renderer* r) {
        reset(r);
        if (!tried_settings_badge) {
            tried_settings_badge = true;
            settings_badge = make_from_png(dspec_art::kGt4DspecSettingsBadgePng, dspec_art::kGt4DspecSettingsBadgePng_size, settings_badge_w, settings_badge_h);
        }
        return settings_badge;
    }

    void ensure_aa(SDL_Renderer* r) {
        reset(r);
        if (!renderer) return;
        if (!aa_fill) aa_fill = bake_sdf_tex(renderer, false, 0.0f);
        if (!aa_ring_thin) aa_ring_thin = bake_sdf_tex(renderer, true, 12.0f);
        if (!aa_ring_bold) aa_ring_bold = bake_sdf_tex(renderer, true, 24.0f);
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
        {"Yes", "Ya"},
        {"YES", "YA"},
        {"No", "Tidak"},
        {"NO", "TIDAK"},
        {"Retry", "Coba Lagi"},
        {"Confirm", "Konfirmasi"},
        {"Notice", "Pemberitahuan"},
        {"Warning", "Peringatan"},
        {"Error", "Kesalahan"},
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
        {"Mods folder", "Folder mod"},
        {"Texture packs", "Paket tekstur HD"},
        {"The game's own textures", "Tekstur asli game"},
        {"The mods' textures", "Tekstur dari mod"},
        {"Save the game's textures", "Ekstrak tekstur asli game"},
        {"for making a pack", "untuk bahan texture pack"},
        {"Add a PCSX2 texture pack", "Tambah texture pack PCSX2"},
        {"folder or ZIP", "folder atau ZIP"},
        {"The upper one wins where two change the same file", "Mod di atas menang jika ada file yang sama"},
        {"Used", "Aktif"},
        {"Not used", "Nonaktif"},
        {"For another disc", "Untuk disc lain"},
        {"In the game", "Status di game"},
        {"For the discs", "Untuk disc"},
        {"Move up", "Naikkan prioritas"},
        {"Move down", "Turunkan prioritas"},
        {"Its folder", "Buka folder mod"},
        {"Remove", "Hapus mod"},
        {"Save folder", "Folder save"},
        {"Open a disc image", "Buka file ISO/CHD disc"},
        {"Open disc image", "Buka file ISO disc"},
        {"Active disc", "Disc aktif"},
        {"Discs opened before", "Disc yang pernah dibuka"},
        {"AI difficulty (Offline)", "Kesulitan AI (Offline)"},
        {"AI tire grip", "Grip ban AI"},
        {"AI pace", "Kecepatan AI"},
        {"Online races", "Balapan online"},
        {"Online scoreboard", "Papan skor online"},
        {"This app", "Aplikasi ini"},
        {"About", "Tentang"},
        {"Saves", "Data save"},
        {"Updates", "Pembaruan"},
        {"Races", "Balapan"},
        {"Replays", "Replay"},
        {"Your cameras", "Kamera kustom"},
        {"Connected", "Perangkat terhubung"},
        {"choose the file", "pilih file"},
        {"open it", "buka"},
        {"save them", "simpan"},
        {"choose a source", "pilih sumber"},
        {"open", "buka"},
        {"remove", "hapus"},
        {"unchanged", "reset"},
        {"run", "jalankan"},
        {"results", "hasil"},
        {"open the list", "buka daftar"},
        {"open the folder", "buka folder"},
        {"copy", "salin"},
        {"open the page", "buka halaman"},
        {"off the list", "hapus daftar"},
        {"Unlimited", "Bebas"},
        {"Hidden", "Tersembunyi"},
        {"Texture compression", "Kompresi tekstur"},
        {"Tire smoke quality", "Kualitas asap ban"},
        {"Car reflection method", "Metode refleksi mobil"},
        {"Scenery draw order", "Urutan gambar sirkuit"},
        {"Weather effects", "Efek cuaca"},
        {"Cars and prizes in menus", "Mobil & hadiah di menu"},
        {"Menu car reflections", "Refleksi mobil di menu"},
        {"Car detail in races", "Detail mobil di balapan"},
        {"Generate LODs for mod cars", "Buat LOD mobil mod"},
        {"Draw distance in races", "Jarak pandang balapan"},
        {"Showroom wheels in races", "Velg showroom di balapan"},
        {"Lighting & shading", "Pencahayaan & bayangan"},
        {"Tire spray & dust", "Cipratan & debu ban"},
        {"Loading pages", "Halaman loading"},
        {"3D renderer", "Renderer 3D"},
        {"Graphics driver", "Driver grafis"},
        {"Music volume", "Volume musik"},
        {"Effects volume", "Volume efek"},
        {"Sounds behind you", "Suara di belakang"},
        {"Sample interpolation", "Interpolasi audio"},
        {"Sounds at once", "Jumlah suara bersamaan"},
        {"Player 1's controls", "Kontrol Pemain 1"},
        {"Player 2's controls", "Kontrol Pemain 2"},
        {"Layout", "Tata letak tombol"},
        {"On-screen controls", "Tombol layar sentuh"},
        {"Steering", "Kemudi"},
        {"Pedals", "Pedal"},
        {"Controls' opacity", "Transparansi tombol"},
        {"Controls' size", "Ukuran tombol"},
        {"Phone vibration", "Getaran HP"},

        // Quick Race & Custom Race
        {"Custom race", "Balap Kustom"},
        {"Quick Start", "Mulai Cepat"},
        {"Last event", "Event Terakhir"},
        {"Single Race", "Balapan Tunggal"},
        {"Arcade", "Arcade"},
        {"Gran Turismo mode", "Mode Gran Turismo"},
        {"Beginner Events", "Event Pemula"},
        {"Professional Events", "Event Profesional"},
        {"Extreme Events", "Event Ekstrem"},
        {"Japanese-Style Races", "Balapan Jepang"},
        {"Japanese Events", "Event Jepang"},
        {"European Events", "Event Eropa"},
        {"American Events", "Event Amerika"},
        {"Special Conditions", "Kondisi Khusus"},
        {"Endurance", "Balap Ketahanan"},
        {"Endurance Events", "Balap Ketahanan"},
        {"Manufacturer Events", "Event Pabrikan"},
        {"Driving Missions", "Misi Mengemudi"},
        {"Missions", "Misi Mengemudi"},
        {"License tests", "Tes Lisensi"},
        {"Domestic B License", "Lisensi Domestik B"},
        {"Domestic A License", "Lisensi Domestik A"},
        {"International B License", "Lisensi Internasional B"},
        {"International A License", "Lisensi Internasional A"},
        {"Super License", "Lisensi Super"},
        {"B License", "Lisensi B"},
        {"A License", "Lisensi A"},
        {"IB License", "Lisensi IB"},
        {"IA License", "Lisensi IA"},
        {"S License", "Lisensi S"},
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

TouchSafeZone compute_safe_zone(const App& app, const gt3r::Ui& ui) {
    const gt3r::UiRect& S = ui.safe();
    const float W = ui.width(), H = ui.height();
    TouchSafeZone sz;
    sz.top_left = S.x + 12.0f;
    sz.top_right = S.right() - 12.0f;
    sz.upper_left = S.x + 16.0f;
    sz.upper_right = S.right() - 16.0f;
    sz.lower_left = S.x + 28.0f;
    sz.lower_right = S.right() - 28.0f;
    sz.top_center_left = W * 0.5f;
    sz.top_center_right = W * 0.5f;

    if (!app.touch_ui()) return sz;

    const std::vector<SDL_FRect> bounds = app.touch_control_bounds();
    if (bounds.empty()) {
        // Fallback touch margins if queried before overlay layout runs on frame 0
        sz.top_left = S.x + 76.0f;
        sz.top_right = S.right() - 76.0f;
        sz.upper_left = S.x + 78.0f;
        sz.upper_right = S.right() - 78.0f;
        sz.lower_left = S.x + (S.w > 700.0f ? 136.0f : 114.0f);
        sz.lower_right = S.right() - (S.w > 700.0f ? 136.0f : 114.0f);
        return sz;
    }

    const float mid_x = W * 0.5f;
    for (const SDL_FRect& b : bounds) {
        if (b.w <= 0.5f || b.h <= 0.5f) continue;
        const float cx = b.x + b.w * 0.5f;
        const float bx1 = b.x + b.w;
        const float by1 = b.y + b.h;

        // Band 1: Top header bar (y overlaps [0, 30))
        if (b.y < 30.0f && by1 > 0.0f) {
            if (b.x > W * 0.24f && bx1 < W * 0.76f) {
                sz.top_center_blocked = true;
                sz.top_center_left = std::min(sz.top_center_left, b.x - 8.0f);
                sz.top_center_right = std::max(sz.top_center_right, bx1 + 8.0f);
                sz.top_center_bottom = std::max(sz.top_center_bottom, by1 + 6.0f);
            } else if (cx < mid_x) {
                sz.top_left = std::max(sz.top_left, bx1 + 10.0f);
            } else {
                sz.top_right = std::min(sz.top_right, b.x - 10.0f);
            }
        }

        // Band 2: Upper sub-header / stacked SELECT & START (y overlaps [26, 74))
        if (b.y < 74.0f && by1 > 26.0f) {
            if (b.x > W * 0.24f && bx1 < W * 0.76f) {
                sz.top_center_blocked = true;
                sz.top_center_left = std::min(sz.top_center_left, b.x - 8.0f);
                sz.top_center_right = std::max(sz.top_center_right, bx1 + 8.0f);
                sz.top_center_bottom = std::max(sz.top_center_bottom, by1 + 6.0f);
            } else if (cx < mid_x) {
                sz.upper_left = std::max(sz.upper_left, bx1 + 10.0f);
            } else {
                sz.upper_right = std::min(sz.upper_right, b.x - 10.0f);
            }
        }

        // Band 3: Lower body — D-Pad & Face buttons (y overlaps [74, H))
        if (by1 > 74.0f && b.y < H) {
            if (cx < mid_x) {
                sz.lower_left = std::max(sz.lower_left, bx1 + 12.0f);
            } else {
                sz.lower_right = std::min(sz.lower_right, b.x - 12.0f);
            }
        }
    }

    // Keep reasonable inner floor so content stays balanced even if one side has fewer buttons
    if (sz.lower_right - sz.lower_left < 240.0f) {
        const float c = W * 0.5f;
        sz.lower_left = c - 120.0f;
        sz.lower_right = c + 120.0f;
    }
    return sz;
}

std::string to_upper_utf8(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char b0 = static_cast<unsigned char>(s[i]);
        if (b0 >= 'a' && b0 <= 'z') {
            out.push_back(static_cast<char>(b0 - 32));
        } else if (b0 == 0xC3 && i + 1 < s.size()) {
            const unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
            // Latin-1 Supplement lowercase: à..ö (0xA0..0xB6) and ø..þ (0xB8..0xBE) -> subtract 0x20
            if ((b1 >= 0xA0 && b1 <= 0xB6) || (b1 >= 0xB8 && b1 <= 0xBE)) {
                out.push_back(static_cast<char>(0xC3));
                out.push_back(static_cast<char>(b1 - 0x20));
                ++i;
                continue;
            }
            out.push_back(static_cast<char>(b0));
        } else if ((b0 == 0xC4 || b0 == 0xC5) && i + 1 < s.size()) {
            const unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
            // Common European motorsport letters: č (C4 8D->8C), œ (C5 93->92), š (C5 A1->A0), ž (C5 BE->BD)
            if ((b0 == 0xC4 && b1 == 0x8D) || (b0 == 0xC5 && (b1 == 0x93 || b1 == 0xA1 || b1 == 0xBE))) {
                out.push_back(static_cast<char>(b0));
                out.push_back(static_cast<char>(b1 - 1));
                ++i;
                continue;
            }
            out.push_back(static_cast<char>(b0));
        } else {
            out.push_back(static_cast<char>(b0));
        }
    }
    return out;
}

float font_cap(gt3r::FontFace face, float em) {
    if (gt3r::ui_font::available()) return gt3r::ui_font::cap_height(face, em);
    return float(gt3r::Ui::kChar) * (em / gt3r::Ui::kBodyEm);
}

float font_width(gt3r::FontFace face, float em, std::string_view s) {
    if (s.empty()) return 0.0f;
    const std::string exp = gt3r::Ui::expand_prompts(s);
    if (gt3r::ui_font::available()) return gt3r::ui_font::width(face, em, exp);
    return float(exp.size() * gt3r::Ui::kChar) * (em / gt3r::Ui::kBodyEm);
}

std::string font_clip(gt3r::FontFace face, float em, std::string_view s, float max_w) {
    if (max_w <= 0.0f || s.empty()) return {};
    const std::string exp = gt3r::Ui::expand_prompts(s);
    if (gt3r::ui_font::available()) {
        if (gt3r::ui_font::width(face, em, exp) <= max_w) return exp;
        const float dots_w = gt3r::ui_font::width(face, em, "...");
        if (dots_w >= max_w) return {};
        const float budget = max_w - dots_w;
        // Collect UTF-8 codepoint end offsets
        std::vector<std::size_t> ends;
        ends.reserve(exp.size());
        for (std::size_t i = 0; i < exp.size();) {
            const unsigned char c = static_cast<unsigned char>(exp[i]);
            std::size_t step = 1;
            if ((c & 0xE0) == 0xC0) step = 2;
            else if ((c & 0xF0) == 0xE0) step = 3;
            else if ((c & 0xF8) == 0xF0) step = 4;
            i = std::min(exp.size(), i + step);
            ends.push_back(i);
        }
        std::size_t lo = 0, hi = ends.size();
        while (lo < hi) {
            const std::size_t mid = (lo + hi + 1) / 2;
            if (gt3r::ui_font::width(face, em, std::string_view(exp).substr(0, ends[mid - 1])) <= budget) lo = mid;
            else hi = mid - 1;
        }
        return (lo == 0 ? std::string() : exp.substr(0, ends[lo - 1])) + "...";
    }
    return gt3r::Ui::clip(exp, max_w);
}

std::vector<std::string> font_wrap(gt3r::FontFace face, float em, std::string_view s, float max_w) {
    std::vector<std::string> lines;
    if (s.empty() || max_w <= 4.0f) return lines;
    const std::string exp = gt3r::Ui::expand_prompts(s);
    std::size_t pos = 0;
    while (pos < exp.size()) {
        if (exp[pos] == '\n') {
            lines.emplace_back();
            ++pos;
            continue;
        }
        const std::size_t nl = exp.find('\n', pos);
        const std::string_view para = std::string_view(exp).substr(pos, nl == std::string::npos ? std::string_view::npos : (nl - pos));
        std::string cur;
        std::size_t wpos = 0;
        while (wpos < para.size()) {
            while (wpos < para.size() && para[wpos] == ' ') ++wpos;
            if (wpos >= para.size()) break;
            const std::size_t next_sp = para.find(' ', wpos);
            const std::string_view word = para.substr(wpos, next_sp == std::string_view::npos ? std::string_view::npos : (next_sp - wpos));
            std::string cand = cur.empty() ? std::string(word) : (cur + " " + std::string(word));
            const float cw = gt3r::ui_font::available() ? gt3r::ui_font::width(face, em, cand) : gt3r::Ui::text_width(cand);
            if (!cur.empty() && cw > max_w) {
                lines.push_back(std::move(cur));
                cur = std::string(word);
            } else {
                cur = std::move(cand);
            }
            if (next_sp == std::string_view::npos) break;
            wpos = next_sp + 1;
        }
        if (!cur.empty()) lines.push_back(std::move(cur));
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return lines;
}

void font_draw(gt3r::Ui& ui, gt3r::FontFace face, float em, float x, float y, std::string_view s, gt3r::Color c, bool shadow) {
    if (s.empty() || c.a == 0) return;
    const std::string exp = gt3r::Ui::expand_prompts(s);
    if (gt3r::UiFontRenderer* fr = g_tex.get_font(ui.renderer()); fr && gt3r::ui_font::available()) {
        const float baseline = y + gt3r::ui_font::cap_height(face, em);
        if (shadow) {
            const gt3r::Color sc{0, 0, 0, static_cast<u8>((int(c.a) * 175) / 255)};
            fr->draw(face, em, x + 0.85f, baseline + 1.05f, exp, to_fcolor(sc));
        }
        fr->draw(face, em, x, baseline, exp, to_fcolor(c));
        return;
    }
    if (shadow) ui.text(x + 0.85f, y + 1.05f, exp, gt3r::Color{0, 0, 0, static_cast<u8>((int(c.a) * 175) / 255)});
    ui.text(x, y, exp, c);
}

void font_right(gt3r::Ui& ui, gt3r::FontFace face, float em, float right_x, float y, std::string_view s, gt3r::Color c, bool shadow) {
    if (s.empty() || c.a == 0) return;
    font_draw(ui, face, em, right_x - font_width(face, em, s), y, s, c, shadow);
}

void font_center_in(gt3r::Ui& ui, gt3r::FontFace face, float em, float x, float w, float y, std::string_view s, gt3r::Color c, bool shadow) {
    if (s.empty() || c.a == 0) return;
    const float tw = font_width(face, em, s);
    font_draw(ui, face, em, x + (w - tw) * 0.5f, y, s, c, shadow);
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
    if (text.rfind("Used   ", 0) == 0) return "Aktif  |  " + std::string(text.substr(7));
    if (text.rfind("Not used   ", 0) == 0) return "Nonaktif  |  " + std::string(text.substr(11));
    if (text.rfind("For another disc   ", 0) == 0) return "Disc lain  |  " + std::string(text.substr(19));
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

namespace {
void draw_9slice_impl(SDL_Renderer* r, SDL_Texture* tex, float x, float y, float w, float h, float radius, gt3r::Color c, bool draw_center) {
    if (!r || !tex || w <= 0.0f || h <= 0.0f || c.a == 0) return;
    const float rad = std::clamp(radius, 0.5f, std::min(w, h) * 0.5f);
    const float S = float(kAaTexSize);
    const float C = kAaCorner;
    SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(tex, c.a);
    const float sx[4] = {0.0f, C, S - C, S};
    const float sy[4] = {0.0f, C, S - C, S};
    const float dx[4] = {x, x + rad, x + w - rad, x + w};
    const float dy[4] = {y, y + rad, y + h - rad, y + h};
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
} // namespace

void draw_aa_fill(SDL_Renderer* r, float x, float y, float w, float h, float radius, gt3r::Color c) {
    if (!r || w <= 0.0f || h <= 0.0f || c.a == 0) return;
    g_tex.ensure_aa(r);
    if (radius <= 0.5f || !g_tex.aa_fill) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
        const SDL_FRect dst{x, y, w, h};
        SDL_RenderFillRect(r, &dst);
        return;
    }
    draw_9slice_impl(r, g_tex.aa_fill, x, y, w, h, radius, c, true);
}

void draw_aa_frame(SDL_Renderer* r, float x, float y, float w, float h, float radius, bool bold, gt3r::Color c) {
    if (!r || w <= 0.0f || h <= 0.0f || c.a == 0) return;
    g_tex.ensure_aa(r);
    SDL_Texture* tex = bold ? g_tex.aa_ring_bold : g_tex.aa_ring_thin;
    if (!tex) return;
    draw_9slice_impl(r, tex, x, y, w, h, std::max(radius, 3.0f), c, false);
}

void draw_paddock_backdrop(SDL_Renderer* r, float w, float h, uint8_t vignette_alpha) {
    if (!r || w <= 0.0f || h <= 0.0f) return;
    draw_grad_v(r, 0, 0, w, h, gt3r::Color{10, 13, 19, 255}, gt3r::Color{6, 8, 13, 255});
    if (SDL_Texture* tex = g_tex.get_paddock(r); tex && g_tex.paddock_w > 0 && g_tex.paddock_h > 0) {
        const float sa = float(g_tex.paddock_w) / float(g_tex.paddock_h);
        const float da = w / std::max(1.0f, h);
        SDL_FRect src{0.0f, 0.0f, float(g_tex.paddock_w), float(g_tex.paddock_h)};
        if (sa > da) {
            const float nw = float(g_tex.paddock_h) * da;
            src.x = (float(g_tex.paddock_w) - nw) * 0.5f;
            src.w = nw;
        } else {
            const float nh = float(g_tex.paddock_w) / da;
            src.y = (float(g_tex.paddock_h) - nh) * 0.5f;
            src.h = nh;
        }
        const SDL_FRect dst{0.0f, 0.0f, w, h};
        SDL_SetTextureColorMod(tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(tex, 255);
        SDL_RenderTexture(r, tex, &src, &dst);
    }
    if (vignette_alpha > 0) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 7, 10, 16, vignette_alpha);
        const SDL_FRect full{0.0f, 0.0f, w, h};
        SDL_RenderFillRect(r, &full);
    }
    const uint8_t top_a = static_cast<uint8_t>(std::min(138, int(vignette_alpha) + 26));
    const uint8_t bot_a = static_cast<uint8_t>(std::min(190, int(vignette_alpha) + 64));
    draw_grad_v(r, 0, 0, w, 44.0f, gt3r::Color{4, 6, 10, top_a}, gt3r::Color{4, 6, 10, 0});
    draw_grad_v(r, 0, h - 54.0f, w, 54.0f, gt3r::Color{4, 6, 10, 0}, gt3r::Color{4, 6, 10, bot_a});
}

float draw_settings_badge(SDL_Renderer* r, float x, float y, float h) {
    if (!r || h <= 0.0f) return 0.0f;
    SDL_Texture* tex = g_tex.get_settings_badge(r);
    if (!tex || g_tex.settings_badge_w <= 0 || g_tex.settings_badge_h <= 0) return 0.0f;
    const float w = h * (float(g_tex.settings_badge_w) / float(g_tex.settings_badge_h));
    const SDL_FRect dst{x, y, w, h};
    SDL_SetTextureColorMod(tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex, 255);
    SDL_RenderTexture(r, tex, nullptr, &dst);
    return w;
}

float draw_settings_badge_right(SDL_Renderer* r, float right_x, float y, float h) {
    if (!r || h <= 0.0f) return 0.0f;
    SDL_Texture* tex = g_tex.get_settings_badge(r);
    if (!tex || g_tex.settings_badge_w <= 0 || g_tex.settings_badge_h <= 0) return 0.0f;
    const float w = h * (float(g_tex.settings_badge_w) / float(g_tex.settings_badge_h));
    const SDL_FRect dst{right_x - w, y, w, h};
    SDL_SetTextureColorMod(tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex, 255);
    SDL_RenderTexture(r, tex, nullptr, &dst);
    return w;
}

void draw_atlas_icon(SDL_Renderer* r, int col, int row, const SDL_FRect& dst, gt3r::Color tint) {
    if (!r || dst.w <= 0.5f || dst.h <= 0.5f) return;
    SDL_Texture* tex = g_tex.get_atlas(r);
    if (!tex) return;
    SDL_SetTextureColorMod(tex, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(tex, tint.a);
    const SDL_FRect src{float(col * 64), float(row * 64), 64.0f, 64.0f};
    SDL_RenderTexture(r, tex, &src, &dst);
    SDL_SetTextureColorMod(tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex, 255);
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

void draw_editorial_hero_backdrop(SDL_Renderer* r, float w, float h, float rail_right_x) {
    if (!r || w <= 0.0f || h <= 0.0f) return;
    draw_grad_v(r, 0.0f, 0.0f, w, h, gt3r::Color{6, 8, 14, 255}, gt3r::Color{4, 6, 10, 255});

    if (SDL_Texture* tex = g_tex.get_hero(r); tex && g_tex.hero_w > 0 && g_tex.hero_h > 0) {
        const float tw = float(g_tex.hero_w);
        const float th = float(g_tex.hero_h);
        const float src_aspect = tw / th;
        const float dst_aspect = w / std::max(1.0f, h);

        SDL_FRect src{0.0f, 0.0f, tw, th};
        if (src_aspect > dst_aspect) {
            const float nw = th * dst_aspect;
            src.x = (tw - nw) * 0.5f;
            src.w = nw;
        } else {
            const float nh = tw / dst_aspect;
            src.y = (th - nh) * 0.5f;
            src.h = nh;
        }

        // In hero_gt7.png the Cadillac rear wing sits around u=0.244 and nose at u=0.664.
        // Shift horizontally so the car clears the left editorial glass rail cleanly while
        // preserving the bright right-side headlight beam.
        const float rear_u = (0.244f * tw - src.x) / std::max(1.0f, src.w);
        const float front_u = (0.664f * tw - src.x) / std::max(1.0f, src.w);
        const float desired_rear_x = rail_right_x + std::clamp(w * 0.036f, 16.0f, 34.0f);
        const float max_shift = std::max(0.0f, w * 0.80f - front_u * w);
        const float shift_x = std::clamp(desired_rear_x - rear_u * w, 0.0f, max_shift);

        SDL_SetTextureColorMod(tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(tex, 252);

        if (shift_x > 0.5f) {
            // Seamless horizontal motion-blur continuation behind the translucent left glass rail
            const SDL_FRect src_ext{src.x, src.y, std::min(2.0f, src.w), src.h};
            const SDL_FRect dst_ext{0.0f, 0.0f, shift_x + 1.0f, h};
            SDL_RenderTexture(r, tex, &src_ext, &dst_ext);

            const float vis_w = w - shift_x;
            const SDL_FRect src_main{src.x, src.y, src.w * (vis_w / w), src.h};
            const SDL_FRect dst_main{shift_x, 0.0f, vis_w, h};
            SDL_RenderTexture(r, tex, &src_main, &dst_main);
        } else {
            const SDL_FRect dst{0.0f, 0.0f, w, h};
            SDL_RenderTexture(r, tex, &src, &dst);
        }
        SDL_SetTextureAlphaMod(tex, 255);
    }

    // Whisper-light natural corner scrims for top-right clock & bottom-right prompts (keeps Cadillac 100% crisp)
    draw_grad_v(r, 0.0f, 0.0f, w, h * 0.14f, gt3r::Color{4, 6, 11, 78}, gt3r::Color{4, 6, 11, 0});
    draw_grad_v(r, 0.0f, h * 0.84f, w, h * 0.16f, gt3r::Color{4, 6, 11, 0}, gt3r::Color{4, 6, 11, 108});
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
    const bool tall = r.h >= 23.0f;
    const gt3r::FontFace face = tall ? gt3r::FontFace::Title : gt3r::FontFace::Body;
    const float em = tall ? 14.0f : 11.0f;
    const float ty = r.y + (r.h - font_cap(face, em)) * 0.5f;
    font_center_in(ui, face, em, r.x, r.w, ty, font_clip(face, em, lbl, std::max(12.0f, r.w - 14.0f)), fg);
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
