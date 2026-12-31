#pragma once

// GT4 D-Spec 7 (UI v4): Native HD UI renderer for ArcadeProject's four flagship menus
// when Menu style == GT7 Dark Glass:
//   1. TopRoot      - Main Menu (Opsi B: asymmetric left glass panel clear of D-Pad, uniform rows,
//                     anti-aliased frosted white pill, flush auto-wrapping description bar, right hero logo & Porsche)
//   2. GameRoot     - Arcade Mode Selection (Forza Motorsport 5-card layout: GARAGE + 2x2 modes,
//                     safe Garage & Online return-to-arcade hops, preserved focus)
//   3. CategoryRoot - Single Race / Time Trial / 2-Player Battle (Ide 3: asymmetric left category panel
//                     with live full-bleed dynamic backdrop & featured category card — zero chrome slop)
//   4. CourseRoot   - Circuit Selection (Opsi 1 GT7 World Circuits Hero: full-bleed per-course photo,
//                     official logo, spec bar, Normal/Reverse pills, real RNW4 S1/S2/S3 sector map, 5-card carousel)
//
// All rounded corners use pre-baked analytical SDF 9-slice textures for silky-smooth anti-aliasing.
// Underlying GT4 scripts, sounds, save state, and transitions remain 100% intact.

#include "app/ui.h"
#include "gt4r/app/track_preview.h"

#include <SDL3/SDL_render.h>

#include <array>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gt4r {

class App;

namespace menu {
struct LiveWidget;
class Runtime;
} // namespace menu

class DspecMenuUi {
public:
    enum class Action { None, LeaveForHub };

    DspecMenuUi() = default;
    ~DspecMenuUi();

    DspecMenuUi(const DspecMenuUi&) = delete;
    DspecMenuUi& operator=(const DspecMenuUi&) = delete;

    // Releases GPU textures (call when another screen covers menus or menus stop).
    void release_textures();

    // True when D-Spec 7 native HD UI owns rendering and input for the current menu page.
    bool active(menu::Runtime* rt, bool player) const;

    // Advances the Arcade -> GT Mode Garage / Online -> Arcade hop state machine (runs every frame).
    void step_garage_hop(App& app, menu::Runtime& rt);

    // Advances smooth zero-flicker dip-to-black outgoing/incoming menu page transitions (runs every frame).
    void tick_transition(App& app, menu::Runtime& rt, float dt, bool player);

    // Triggers a smooth fade-in reveal (call when returning from covered native screens like Leaderboards/Saves/Hub).
    void trigger_fade_in();

    // Draws the smooth black fade overlay when transitioning between non-faded menu pages.
    void render_fade(gt3r::Ui& ui) const;

    // Handles pad & pointer input when active(). Returns Action::LeaveForHub if Hub pill was clicked.
    Action update(App& app, menu::Runtime& rt, const gt3r::MenuInput& m, bool keys_on);

    // Draws the active HD menu page across the full logical viewport.
    void render(App& app, menu::Runtime& rt, gt3r::Ui& ui);

private:
    enum class PageKind { None, TopRoot, GameRoot, CategoryRoot, CourseRoot };
    enum class GarageHop { None, ToGtMode, OpeningGarage, InHomeFromArcade, InGarage, ReturnArcade, InOnline };

    struct PendingNav {
        bool active = false;
        bool waiting_change = false;
        float alpha = 0.0f;
        float wait_time = 0.0f;
        int key = 0; // menu::Key cast to int
        std::string from_page_key;
    };

    struct Tex {
        SDL_Texture* tex = nullptr;
        int w = 0, h = 0;
        bool tried = false;
    };

    // Cached real RNW4 circuit layout + S1/S2/S3 sector splits for CourseRoot map display
    struct SectorMap {
        struct Pt {
            float x = 0.0f, y = 0.0f; // normalized 0..1 preserving track aspect ratio
            uint8_t sec = 0;          // 0=S1, 1=S2, 2=S3
        };
        bool tried = false;
        bool valid = false;
        float length_m = 0.0f;
        float elev_m = 0.0f;
        float norm_w = 1.0f, norm_h = 1.0f; // normalized bounding box inside 0..1
        std::vector<Pt> pts;
        std::array<SDL_FPoint, 3> sec_anchor{}; // normalized S1, S2, S3 badge anchor points
        SDL_FPoint start_pt{};
    };

    PageKind page_kind(menu::Runtime* rt, bool player) const;
    void ensure_renderer(SDL_Renderer* r);
    const Tex& load_tex(Tex& slot, const unsigned char* bytes, std::size_t size);
    void ensure_aa_textures();
    void begin_fade_nav(menu::Runtime& rt, int key);

    // Anti-aliased SDF 9-slice rounded rectangle drawing helpers (zero jagged curves)
    void draw_9slice(SDL_Renderer* r, SDL_Texture* tex, float x, float y, float w, float h, float radius, gt3r::Color c, bool draw_center) const;
    void draw_aa_fill(SDL_Renderer* r, float x, float y, float w, float h, float radius, gt3r::Color c) const;
    void draw_aa_frame(SDL_Renderer* r, float x, float y, float w, float h, float radius, bool bold, gt3r::Color c) const;

    // Drawing helpers
    void draw_cover(SDL_Renderer* r, const Tex& t, float x, float y, float w, float h, uint8_t alpha = 255) const;
    void draw_poly_fill(SDL_Renderer* r, const SDL_FPoint* pts, int count, gt3r::Color c) const;
    void draw_thick_line(SDL_Renderer* r, float x0, float y0, float x1, float y1, float thickness, gt3r::Color c) const;

    // CourseRoot sector map loader & renderer
    const SectorMap& load_sector_map(App& app, const std::string& label);
    void draw_sector_map(App& app, gt3r::Ui& ui, const std::string& label, const gt3r::UiRect& box);

    // Per-page update & render
    Action update_top(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_game(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_category(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_course(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);

    void render_top(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_game(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_category(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_course(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);

    // Helpers to resolve GT4's real widgets on GameRoot, CategoryRoot & CourseRoot
    std::array<std::shared_ptr<menu::LiveWidget>, 5> resolve_game_cards(menu::LiveWidget& page) const;
    std::array<std::shared_ptr<menu::LiveWidget>, 4> resolve_category_wings(menu::LiveWidget& page) const;
    std::shared_ptr<menu::LiveWidget> resolve_course_box(menu::LiveWidget& page) const;
    std::string resolve_arcade_mode(menu::Runtime& rt, const menu::LiveWidget& page) const;
    void start_garage_hop(App& app, menu::Runtime& rt);

    SDL_Renderer* renderer_ = nullptr;
    Tex title_bg_{};
    Tex gt4_logo_{};
    Tex arcade_bg_{};
    Tex card_garage_{};
    Tex card_single_{};
    Tex card_timetrial_{};
    Tex card_2p_{};
    Tex card_online_{};
    Tex category_bg_{};

    // Pre-baked 128x128 analytical SDF rounded-rect textures for silky anti-aliased curves
    SDL_Texture* aa_fill_tex_ = nullptr;
    SDL_Texture* aa_ring_thin_tex_ = nullptr;
    SDL_Texture* aa_ring_bold_tex_ = nullptr;

    // Track previews & cached RNW4 sector maps for CourseRoot
    TrackPreview track_preview_;
    std::map<std::string, SectorMap> sector_maps_;
    std::deque<std::string> sector_map_lru_;

    // Interactive state & cached hitboxes from last render
    PageKind last_page_ = PageKind::None;
    int game_sel_ = 1;         // 0=Garage, 1=SingleRace, 2=TimeTrial, 3=2P, 4=Online
    int last_game_sel_ = 1;    // Preserves selected Arcade card when returning from Category/Garage/Online
    int last_arcade_mode_ = 1; // 1=SingleRace, 2=TimeTrial, 3=2P
    int cat_sel_ = 0;          // 0=Real(World), 1=Road(Original), 2=City, 3=Dirt
    int top_scroll_ = 0;

    gt3r::HitList top_hits_;
    gt3r::UiRect top_hub_pill_{};

    gt3r::HitList game_hits_;
    gt3r::UiRect game_main_menu_btn_{};
    gt3r::UiRect game_lang_btn_{};

    gt3r::HitList cat_hits_;

    gt3r::HitList course_hits_;
    gt3r::UiRect course_normal_btn_{};
    gt3r::UiRect course_reverse_btn_{};
    bool course_has_reverse_ = false;
    bool course_in_dir_mode_ = false;
    bool course_dir_reverse_ = false;

    GarageHop hop_ = GarageHop::None;
    int hop_frames_ = 0;
    int home_settle_frames_ = 0;
    bool hop_mask_black_ = false;

    PendingNav pending_{};
    float fade_in_alpha_ = 0.0f;
    std::string last_page_key_;
};

} // namespace gt4r
