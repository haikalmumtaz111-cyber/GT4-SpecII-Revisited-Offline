#pragma once

// GT4 D-Spec 7 (UI v5): Native HD UI renderer for flagship GT4 menus when Menu style == GT7 Dark Glass:
//   Bab A (Core Racing Flow):
//     1. TopRoot       - Main Menu (Opsi B: asymmetric left glass panel, Porsche GT3 RS sunset)
//     2. GameRoot      - Arcade Mode Selection (Forza Motorsport 5-card layout + safe Garage/Online hops)
//     3. CategoryRoot  - Track Category Select (Ide 3: asymmetric left list + dynamic full-bleed backdrop)
//     4. CourseRoot    - Circuit Selection (GT7 World Circuits Hero + real RNW4 S1/S2/S3 sector map)
//     5. MakerRoot     - Manufacturer Select (Opsi 1: GT7 Brand Central — vertical flag rail + glass logo grid)
//     6. CarRoot       - Car Showroom (Opsi 3: AC EVO Paddock Telemetry — live 3D CarFace + telemetry sheet + filmstrip)
//     7. SettingPopup  - Driving Options Modal (Opsi A: centered GT7 Dark Glass modal over live 3D CarRoot)
//     8. QuickGrid     - Pre-Race Starting Grid (Opsi B: F1 Broadcast Grid + crimson telemetry action dock)
//   Bab B (Supporting Menus):
//     9. OptionRoot        - Game Options (Opsi A: dark obsidian 3-group glass icon card grid)
//    10. ReplayTheaterRoot - Replay Theater (Opsi A: GT7 Showcase media cards + R1 FPV Drone tip + action rail)
//    11. LobbyRoot         - Online Battle Home (Opsi A: Modern Lobby Hub — 5-item left glass menu + driver/relay cards)
//    12. HomeRoot          - Ddd's Home / Garage (Opsi B: minimalist left glass sidebar + dark garage hero + mini stats)
//
// All rounded corners use pre-baked analytical SDF 9-slice textures for silky-smooth anti-aliasing.
// Underlying GT4 scripts, sounds, save state, 3D CarFace, and transitions remain 100% intact.

#include "app/ui.h"
#include "formats/tex1.h"
#include "gt4r/app/track_preview.h"

#include <SDL3/SDL_render.h>

#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gt4r {

class App;
class MenuCars;

namespace menu {
struct LiveWidget;
class Project;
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

    // True when the active page is a live 3D car showroom page (CarRoot / SettingPopup over CarRoot)
    // so the host menu viewer knows to tick MenuCars::begin_frame / end_frame.
    bool needs_3d_cars(menu::Runtime* rt, bool player) const;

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
    // `cars` is optional (passed from screen_menu_viewer so CarRoot / SettingPopup draw the real 3D car).
    void render(App& app, menu::Runtime& rt, gt3r::Ui& ui, MenuCars* cars = nullptr);

private:
    enum class PageKind {
        None,
        TopRoot,
        GameRoot,
        CategoryRoot,
        CourseRoot,
        MakerRoot,
        CarRoot,
        SettingPopup,
        QuickGrid,
        QuickTunePopup,
        OptionRoot,
        ReplayTheaterRoot,
        LobbyRoot,
        HomeRoot,
        ConfirmDialog,
    };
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

    struct CachedGtTex {
        SDL_Texture* tex = nullptr;
        int w = 0, h = 0;
        std::uint64_t used = 0;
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

    PageKind classify_single_page(const std::string& proj, const menu::LiveWidget& page) const;
    PageKind page_kind(menu::Runtime* rt, bool player) const;
    void render_page_kind(PageKind kind, App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui, MenuCars* cars);
    void ensure_renderer(SDL_Renderer* r);
    const Tex& load_tex(Tex& slot, const unsigned char* bytes, std::size_t size);
    void ensure_aa_textures();
    void begin_fade_nav(menu::Runtime& rt, int key);

    // Dynamic GT4 image / mod picture texture upload helper (for maker logos, flags, car thumbs, car logos)
    SDL_Texture* upload_gt_image(const gt3r::Tex1::Image* img, int& out_w, int& out_h);
    bool draw_widget_image(App& app, menu::Runtime& rt, const menu::LiveWidget& page, const std::string& path, bool from_disk,
                           const SDL_FRect& dst, bool cover, uint8_t alpha = 255);
    bool draw_car_thumb(App& app, menu::Runtime& rt, const menu::LiveWidget& page, const std::string& car_code,
                        const std::string& fallback_path, bool from_disk, const SDL_FRect& dst);

    // Anti-aliased SDF 9-slice rounded rectangle drawing helpers (zero jagged curves)
    void draw_9slice(SDL_Renderer* r, SDL_Texture* tex, float x, float y, float w, float h, float radius, gt3r::Color c, bool draw_center) const;
    void draw_aa_fill(SDL_Renderer* r, float x, float y, float w, float h, float radius, gt3r::Color c) const;
    void draw_aa_frame(SDL_Renderer* r, float x, float y, float w, float h, float radius, bool bold, gt3r::Color c) const;

    // Drawing helpers
    void draw_cover(SDL_Renderer* r, const Tex& t, float x, float y, float w, float h, uint8_t alpha = 255) const;
    void draw_poly_fill(SDL_Renderer* r, const SDL_FPoint* pts, int count, gt3r::Color c) const;
    void draw_thick_line(SDL_Renderer* r, float x0, float y0, float x1, float y1, float thickness, gt3r::Color c) const;
    std::string resolve_course_name(App& app, menu::Runtime& rt, const menu::LiveWidget& page, const std::string& label, const menu::LiveWidget* row_widget = nullptr) const;
    float resolve_course_length(App& app, menu::Runtime& rt, const std::string& label);

    // CourseRoot sector map loader & renderer
    const SectorMap& load_sector_map(App& app, const std::string& label);
    void draw_sector_map(App& app, gt3r::Ui& ui, const std::string& label, const gt3r::UiRect& box);

    // Per-page update & render (opening flagship pages + global ConfirmDialog modal in dspec_menu_ui.cpp)
    Action update_top(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_game(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_category(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_course(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_confirm_dialog(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);

    void render_top(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_game(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_category(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_course(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_confirm_dialog(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui, MenuCars* cars);

    // Per-page update & render (v5 Bab A & Bab B pages in dspec_menu_ui_v5.cpp)
    Action update_maker(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_car(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_setting_popup(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_quick_grid(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_quick_tune(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_option(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_replay_theater(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_lobby(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_home(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);

    void render_maker(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_car(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui, MenuCars* cars, bool dimmed_for_popup = false);
    void render_setting_popup(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui, MenuCars* cars);
    void render_quick_grid(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_quick_tune(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_option(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_replay_theater(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_lobby(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_home(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);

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
    Tex world_map_bg_{};
    Tex brand_icons_{};
    Tex paddock_bg_{};
    Tex gt4_dspec_badge_{};

    // Pre-baked 128x128 analytical SDF rounded-rect textures for silky anti-aliased curves
    SDL_Texture* aa_fill_tex_ = nullptr;
    SDL_Texture* aa_ring_thin_tex_ = nullptr;
    SDL_Texture* aa_ring_bold_tex_ = nullptr;

    // Dynamic texture cache for GT4 project & disk images (maker logos, flags, car thumbnails, car logos)
    std::map<std::uint64_t, CachedGtTex> gt_tex_cache_;
    std::map<std::string, std::unique_ptr<gt3r::Tex1::Image>> gt_disk_img_cache_;
    std::uint64_t gt_tex_frame_ = 0;

    // Track previews & cached RNW4 sector maps for CourseRoot & ReplayTheaterRoot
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
    gt3r::UiRect cat_back_btn_{};

    gt3r::HitList course_hits_;
    gt3r::UiRect course_back_btn_{};
    gt3r::UiRect course_normal_btn_{};
    gt3r::UiRect course_reverse_btn_{};
    bool course_has_reverse_ = false;
    bool course_in_dir_mode_ = false;
    bool course_dir_reverse_ = false;

    gt3r::HitList dialog_hits_;
    gt3r::UiRect dialog_card_rect_{};

    // UI v5 hitboxes & lightweight scroll/filter state
    gt3r::HitList maker_hits_;
    gt3r::HitList maker_tab_hits_;
    gt3r::HitList maker_country_hits_;
    gt3r::UiRect maker_back_btn_{};
    int maker_country_filter_ = -1; // -1 = ALL countries
    int maker_scroll_row_ = 0;
    int maker_country_scroll_ = 0;
    bool maker_auto_focused_ = false;
    std::map<std::string, std::pair<std::string, bool>> maker_logo_cache_;

    gt3r::HitList car_hits_;
    gt3r::HitList color_hits_;
    gt3r::HitList car_tab_hits_;
    gt3r::UiRect car_back_btn_{};
    gt3r::UiRect car_prev_btn_{};
    gt3r::UiRect car_next_btn_{};
    int car_subtab_ = 0; // 0=Specifications, 1=Customization/Paint, 2=History/Specs

    gt3r::HitList popup_row_hits_;
    gt3r::HitList popup_left_hits_;
    gt3r::HitList popup_right_hits_;
    gt3r::UiRect popup_ok_btn_{};
    gt3r::UiRect popup_cancel_btn_{};

    gt3r::HitList quick_btn_hits_;
    gt3r::UiRect quick_prev_rows_btn_{};
    gt3r::UiRect quick_next_rows_btn_{};

    gt3r::HitList qt_row_hits_;
    gt3r::HitList qt_left_hits_;
    gt3r::HitList qt_right_hits_;
    gt3r::HitList qt_slider_hits_;
    gt3r::UiRect qt_ok_btn_{};
    gt3r::UiRect qt_reset_btn_{};
    gt3r::UiRect qt_cancel_btn_{};
    int qt_focus_slot_ = 0; // 0..7 controls, 8=OK, 9=RESET, 10=CANCEL

    gt3r::HitList option_cat_hits_;
    gt3r::HitList option_hits_;
    gt3r::UiRect option_open_btn_{};
    gt3r::UiRect option_back_btn_{};
    gt3r::UiRect option_list_rect_{};
    float option_scroll_y_ = 0.0f;
    float option_scroll_target_ = 0.0f;
    float option_scroll_max_ = 0.0f;
    int option_last_cat_ = -1;
    int option_last_sel_flat_ = -1;
    float option_drag_y_ = -1.0f;
    bool option_drag_moved_ = false;

    gt3r::HitList replay_tab_hits_;
    gt3r::HitList replay_list_hits_;
    gt3r::HitList replay_act_hits_;
    gt3r::UiRect replay_back_btn_{};

    gt3r::HitList lobby_hits_;
    gt3r::UiRect lobby_back_btn_{};

    gt3r::HitList home_hits_;
    gt3r::UiRect home_back_btn_{};

    GarageHop hop_ = GarageHop::None;
    int hop_frames_ = 0;
    int home_settle_frames_ = 0;
    bool hop_mask_black_ = false;

    PendingNav pending_{};
    float fade_in_alpha_ = 0.0f;
    std::string last_page_key_;
};

} // namespace gt4r
