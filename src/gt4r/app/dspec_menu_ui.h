#pragma once

// GT4 D-Spec 7: Native HD UI renderer for ArcadeProject's three flagship menus
// when Menu style == GT7 Dark Glass:
//   1. TopRoot      - Main Menu (twin Porsche 911 GT3 RS sunset backdrop, top telemetry bar,
//                     luminous GT4 + D-Spec 7 logo, numbered glass list 01..09 with live descriptions)
//   2. GameRoot     - Arcade Mode Selection (Forza Motorsport 5-card Welcome Center layout:
//                     left tall GARAGE portrait card + 2x2 landscape mode cards over blue/red studio)
//   3. CategoryRoot - Single Race / Time Trial / 2-Player Battle (4 angled chrome-framed trapezium
//                     cards around the central carbon-fiber mode emblem with live course counts)
//
// Underlying GT4 scripts, sounds, save state, and transitions remain 100% intact.

#include "app/ui.h"

#include <SDL3/SDL_render.h>

#include <array>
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

    // Advances smooth dip-to-black outgoing/incoming menu page transitions (runs every frame).
    void tick_transition(App& app, menu::Runtime& rt, float dt, bool player);

    // Draws the smooth black fade overlay when transitioning between non-faded menu pages.
    void render_fade(gt3r::Ui& ui) const;

    // Handles pad & pointer input when active(). Returns Action::LeaveForHub if Hub pill was clicked.
    Action update(App& app, menu::Runtime& rt, const gt3r::MenuInput& m, bool keys_on);

    // Draws the active HD menu page across the full logical viewport.
    void render(App& app, menu::Runtime& rt, gt3r::Ui& ui);

private:
    enum class PageKind { None, TopRoot, GameRoot, CategoryRoot };
    enum class GarageHop { None, ToGtMode, OpeningGarage, InGarage, ReturnArcade, InOnline };

    struct PendingNav {
        bool active = false;
        float alpha = 0.0f;
        int key = 0; // menu::Key cast to int
    };

    struct Tex {
        SDL_Texture* tex = nullptr;
        int w = 0, h = 0;
        bool tried = false;
    };

    PageKind page_kind(menu::Runtime* rt, bool player) const;
    void ensure_renderer(SDL_Renderer* r);
    const Tex& load_tex(Tex& slot, const unsigned char* bytes, std::size_t size);
    void begin_fade_nav(int key);

    // Drawing helpers
    void draw_cover(SDL_Renderer* r, const Tex& t, float x, float y, float w, float h, uint8_t alpha = 255) const;
    void draw_poly_fill(SDL_Renderer* r, const SDL_FPoint* pts, int count, gt3r::Color c) const;
    void draw_poly_outline(SDL_Renderer* r, const SDL_FPoint* pts, int count, float thickness, gt3r::Color c) const;
    static bool point_in_poly(const SDL_FPoint* pts, int count, float px, float py);

    // Per-page update & render
    Action update_top(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_game(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);
    Action update_category(App& app, menu::Runtime& rt, menu::LiveWidget& page, const gt3r::MenuInput& m, bool keys_on);

    void render_top(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_game(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);
    void render_category(App& app, menu::Runtime& rt, menu::LiveWidget& page, gt3r::Ui& ui);

    // Helpers to resolve GT4's real widgets on GameRoot & CategoryRoot
    std::array<std::shared_ptr<menu::LiveWidget>, 5> resolve_game_cards(menu::LiveWidget& page) const;
    std::array<std::shared_ptr<menu::LiveWidget>, 4> resolve_category_wings(menu::LiveWidget& page) const;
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
    Tex category_wings_{};

    // Interactive state & cached hitboxes from last render
    PageKind last_page_ = PageKind::None;
    int game_sel_ = 1;        // 0=Garage, 1=SingleRace, 2=TimeTrial, 3=2P, 4=Online
    int last_game_sel_ = 1;   // Preserves selected Arcade card when returning from Category/Online
    int last_arcade_mode_ = 1; // 1=SingleRace, 2=TimeTrial, 3=2P (fallback for CategoryRoot title)
    int cat_sel_ = 0;         // 0=Real(World), 1=Road(Original), 2=City, 3=Dirt
    int top_scroll_ = 0;

    gt3r::HitList top_hits_;
    gt3r::UiRect top_hub_pill_{};

    gt3r::HitList game_hits_;
    gt3r::UiRect game_main_menu_btn_{};
    gt3r::UiRect game_lang_btn_{};

    std::array<std::array<SDL_FPoint, 6>, 4> cat_polys_{};
    std::array<int, 4> cat_poly_counts_{};

    GarageHop hop_ = GarageHop::None;
    int hop_frames_ = 0;
    bool hop_mask_black_ = false;

    PendingNav pending_{};
    float fade_in_alpha_ = 0.0f;
    std::string last_page_key_;
};

} // namespace gt4r
