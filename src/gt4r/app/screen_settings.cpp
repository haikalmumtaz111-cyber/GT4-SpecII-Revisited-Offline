// The app's settings: the display, the sound, the controls, the discs and saved games, the mods. The game's own Options keep the
// game's own settings (volumes, units, the race display, the picture, the aids, the button configurations). Kept in config.ini and
// applied at once, except where a row says when.

#include "gt4r/app/app.h"
#include "gt4r/app/car_picker.h"
#include "gt4r/app/dspec_ui.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/mod_makers.h"
#include "gt4r/app/app_identity.h"
#include "platform/device_test_process.h"
#include "gt4r/app/offline_ai.h"
#include "gt4r/app/online.h"
#include "gt4r/app/screen_saves.h"
#include "gt4r/app/settings_help.h"
#include "gt4r/app/settings_vr.h"
#include "gt4r/app/page.h"
#include "gt4r/app/presence.h"
#include "gt4r/app/rspec_face.h"
#include "gt4r/app/scoreboard.h"
#include "gt4r/net/time_upload.h"
#include "gt4r/app/text_field.h"
#include "gt4r/app/updates.h"
#include "gt4r/app/texture_dump.h"
#include "gt4r/input/player_controls.h"
#include "gt4r/settings/mod_files.h"
#include "formats/pcsx2_textures.h"
#include "race/custom_cameras.h"

#include "app/frame_rate_choices.h"
#include "base/build_info.h"
#include "base/file.h"
#include "base/log.h"
#include "base/log_file.h"
#include "gt3r_version.h"
#include "gt4r_version.h"
#include "platform/document_tree.h"
#include "platform/music_folder.h"
#include "platform/render_scale.h"
#include "platform/user_files.h"
#include "render/mod_shaders.h"
#include "vfs/mod_archive.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <thread>

namespace gt4r {

namespace {

namespace fs = std::filesystem;
using gt3r::UiRect;
using Pointer = gt3r::PointerInput::Action;

constexpr SDL_DialogFileFilter kZipFilters[] = {{"Mods (.zip)", "zip"}, {"All files", "*"}};
constexpr SDL_DialogFileFilter kCameraFilters[] = {{"Cameras (.ini)", "ini"}, {"All files", "*"}};

std::string count_text(size_t n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

// Reading a mod's archive and unpacking it, off the app's thread.
class InstallJob {
public:
    enum class Stage { Reading, Planned, Installing, Done, Failed };
    InstallJob(std::string path, std::string mods_dir, std::string staging) : mods_dir_(std::move(mods_dir)), staging_(std::move(staging)) {
        thread_ = std::thread([this, path = std::move(path)] {
            zip_ = gt3r::ZipArchive::open(path, &error_);
            if (zip_) plan_ = gt3r::plan_mod_install(*zip_, gt3r::platform::picked_file_name(path), mods_dir_, &error_);
            stage_.store(plan_ ? Stage::Planned : Stage::Failed, std::memory_order_release);
        });
    }
    ~InstallJob() {
        if (thread_.joinable()) thread_.join();
    }
    void install() {
        thread_.join();
        stage_ = Stage::Installing;
        thread_ = std::thread([this] {
            const bool ok = gt3r::install_mod_archive(*zip_, *plan_, mods_dir_, staging_, &progress_, &error_);
            stage_.store(ok ? Stage::Done : Stage::Failed, std::memory_order_release);
        });
    }
    Stage stage() const { return stage_.load(std::memory_order_acquire); }
    const gt3r::ModArchivePlan& plan() const { return *plan_; } // from Planned on
    const std::string& error() const { return error_; }         // once Failed
    float progress() const {
        const u64 total = progress_.total;
        return total ? float(double(progress_.done) / double(total)) : 0.0f;
    }

private:
    std::string mods_dir_, staging_, error_;
    std::atomic<Stage> stage_{Stage::Reading};
    std::thread thread_;
    std::unique_ptr<gt3r::ZipArchive> zip_;
    std::optional<gt3r::ModArchivePlan> plan_;
    gt3r::ModInstallProgress progress_;
};

class SettingsScreen : public Screen {
    gt3r::FrameRateMenu frame_rates_;

public:
    enum Page { kDisplay, kAudio, kControls, kViews, kDisc, kMods, kBoard, kPages };
    static_assert(int(kDisplay) == kDisplayPage && int(kMods) == kModsPage && int(kDisc) == kDiscPage && int(kBoard) == kBoardPage);

    SettingsScreen(App& app, int page, std::string install) : scripted_(app.scripted()), page_(std::clamp(page, 0, int(kPages) - 1)), install_(std::move(install)) {}

    bool menu_input_any_device() const override { return true; }
    bool follows_aspect() const override { return native() || dspec::gt7_theme(); }
    bool holds_dynamic_resolution() const override { return native(); }
    // (nothing is taken in while a job reads the disc or the mods)
    bool takes_dropped_file(const std::string& path) const override { return dump_.running() || job_ || is_zip(path); }
    static bool is_zip(const std::string& path) { return path.size() > 4 && gt3r::to_lower(path.substr(path.size() - 4)) == ".zip"; }

    void on_event(App& app, const SDL_Event& e) override {
        if (name_field_.active()) return name_field_.event(e);
        if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && is_zip(e.drop.data)) install(app, e.drop.data);
        // (back from a file manager: what was copied in or taken away)
        if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) look_again_ = true;
    }

    void update(App& app, double dt) override {
        dspec::sync(app);
        // (the leaderboard has a page of the game's own, opened from the title: its tab is for where that cannot be shown)
        tab_count_ = leaderboard_page_shown(app) ? int(kBoard) : int(kPages);
        if (page_ >= tab_count_) turn_to(app, kDisc);
        if (!install_.empty()) {
            const std::string path = std::move(install_);
            install_.clear();
            install(app, path);
        }
        poll(app);
        board_.poll();
        poll_music_pick(app);
        poll_save_pick(app);
        poll_camera_file(app);
        NativePage::ready(app);
        if (name_field_.active()) return name_camera(app), still(app, dt);
        if (look_again_ && !job_ && !dump_.running()) {
            look_again_ = false;
            discs_known_ = false;
            if (page_ == kMods) app.rescan_mods();
            if (page_ == kAudio) app.follow_music_folder(true); // (songs copied in meanwhile)
        }
        if (question_.open()) {
            question_.update(app, dt);
            return still(app, dt);
        }
        if (job_ && job_->stage() != InstallJob::Stage::Planned) return still(app, dt); // (unpacking: it waits)
        const MenuInput& m = app.menu();
        // (a benchmark run from here that ends with a result: its results page)
        const bool bench_running = app.device_test_status().running;
        if (bench_running_ && !bench_running && app.device_test_result()) open_bench_results();
        bench_running_ = bench_running;
        if (dump_.running()) {
            if (m.pressed(PadButton::Triangle)) dump_.cancel();
            return still(app, dt);
        }
        build(app);
        if (native()) {
            const NativePage::Did did = native_.update(app, dt, look(app), rows_);
            if (native()) {
                on_tabs_ = false;
                if (did.tab >= 0 && did.tab < tab_count_ && !sub_page()) turn_to(app, did.tab);
                if (did.back) back(app);
                return build(app);
            }
        }
        if (dspec::gt7_theme()) {
            update_gt7_split_deck(app, dt, m);
            build(app);
            return;
        }
        if (!sub_page()) // (a sub-page: its own page, no tabs)
            for (const Pointer& a : app.pointer()) {
                if (a.kind != Pointer::Kind::Click) continue;
                for (int i = 0; i < tab_count_; ++i)
                    if (tabs_[i].contains(a.x, a.y)) return turn_to(app, i);
            }
        if (m.pressed(PadButton::Triangle)) {
            back(app);
            return build(app); // (the page it came back to, drawn this frame)
        }
        if (!sub_page() && (m.pressed(PadButton::L1) || m.pressed(PadButton::R1)))
            return turn_to(app, (page_ + (m.pressed(PadButton::R1) ? 1 : tab_count_ - 1)) % tab_count_);
        if (on_tabs_) {
            if (m.horizontal()) return turn_to(app, (page_ + m.horizontal() + tab_count_) % tab_count_, true);
            if (m.vertical() > 0 || m.pressed(PadButton::Cross)) on_tabs_ = false;
            return;
        }
        const PageRows::Done done = rows_.update(app);
        if (done.above && !sub_page()) on_tabs_ = true;
        build(app);
    }

    void render(App& app, Ui& ui) override {
        dspec::sync(app);
        if (name_field_.keyboard_open()) {
            if (native()) native_.render(app, ui); // (in view behind the keyboard)
            else if (dspec::gt7_theme()) render_gt7_split_deck(app, ui);
            else page_header(app, ui, "SETTINGS", "The camera's name");
            return name_field_.draw(ui);
        }
        if (native()) {
            native_.render(app, ui);
            if (question_.open()) question_.render(ui);
            return;
        }
        if (dspec::gt7_theme()) {
            render_gt7_split_deck(app, ui);
            if (job_ && (job_->stage() == InstallJob::Stage::Reading || job_->stage() == InstallJob::Stage::Installing))
                work(ui, job_->stage() == InstallJob::Stage::Reading ? dspec::tr("Reading the archive", "Membaca arsip") : dspec::tr("Installing", "Memasang"), job_->progress());
            if (dump_.running())
                work(ui, std::string(dspec::tr("Saving the textures (", "Menyimpan tekstur (")) + std::to_string(dump_.saved()) + ")", dump_.progress(), dspec::tr("{Triangle}: stop", "{Triangle}: hentikan"));
            if (question_.open()) question_.render(ui);
            return;
        }
        const bool sub = sub_page();
        if (sub) { // a sub-page: its name in the title, back to its tab, and no tabs
            page_header(app, ui, dspec::t("SETTINGS") + "  >  " + dspec::t(page_title_), "", std::string("< ") + kNames[page_]);
            for (gt3r::UiRect& t : tabs_) t = {};
        } else {
            page_header(app, ui, "SETTINGS", "GT4 D-Spec 7 " GT4R_VERSION);
            float x = 20;
            for (int i = 0; i < tab_count_; ++i) {
                const std::string tn = dspec::t(kNames[i]);
                tabs_[i] = {x, 25, ui.tab_width(tn), 17};
                ui.tab(x, 25, 17, tn, i == page_, on_tabs_ && i == page_);
                x += tabs_[i].w + 6;
            }
        }
        if (page_ == kMods && mod_.empty() && app.vfs() && app.vfs()->mods().empty())
            ui.text(30, 150, dspec::t("No mods are installed."), colors::kDim);
        const gt3r::UiRect rows_area = sub ? gt3r::UiRect{20, 28, 600, 17 * 17 + 1} : gt3r::UiRect{20, 48, 600, 17 * 16 + 1};
        rows_.render(ui, rows_area, !on_tabs_);
        if (name_field_.active()) ui.text(24, 327, Ui::elide(std::string(dspec::tr("Type its name, then Enter: ", "Ketik namanya, lalu Enter: ")) + name_field_.text + "_", 590), colors::kAccent);
        else if (!message_.empty()) ui.text(24, 327, Ui::elide(message_, 590), message_bad_ ? colors::kBad : colors::kGood);
        std::string hint = on_tabs_ ? std::string(dspec::tr("{Left/Right}: page", "{Left/Right}: tab")) : rows_.hint();
        hint += (hint.empty() ? "" : "  ") + (sub ? std::string(dspec::tr("{Triangle}: back to ", "{Triangle}: kembali ke ")) + dspec::t(kNames[page_]) : std::string(on_tabs_ ? "" : dspec::tr("{L1} {R1}: page  ", "{L1} {R1}: tab  ")) + dspec::tr("{Triangle}: back", "{Triangle}: kembali"));
        ui.footer(hint);
        if (job_ && (job_->stage() == InstallJob::Stage::Reading || job_->stage() == InstallJob::Stage::Installing)) work(ui, job_->stage() == InstallJob::Stage::Reading ? dspec::tr("Reading the archive", "Membaca arsip") : dspec::tr("Installing", "Memasang"), job_->progress());
        if (dump_.running()) work(ui, std::string(dspec::tr("Saving the textures (", "Menyimpan tekstur (")) + std::to_string(dump_.saved()) + ")", dump_.progress(), dspec::tr("{Triangle}: stop", "{Triangle}: hentikan"));
        if (question_.open()) question_.render(ui);
    }

private:
    static constexpr const char* kNames[kPages] = {"Display", "Audio", "Controls", "Views & replays", "Disc & saves", "Mods", "Leaderboard"};

    // ---- On the game's own page (app/rspec_face.h) ----

    bool native() const { return NativePage::on(); }
    // The page goes on while something else takes the keys.
    void still(App& app, double dt) {
        if (!native()) return;
        build(app);
        native_.update(app, dt, look(app), rows_, false);
    }
    NativePage::Look look(App&) const {
        NativePage::Look l;
        const bool sub = sub_page();
        l.place = sub ? "settings/" + std::to_string(page_) : std::string("settings");
        l.title = "Settings", l.tab = page_, l.side = "GT4 D-Spec 7 " GT4R_VERSION;
        l.window = sub ? page_title_ : std::string(kNames[page_]);
        if (!sub) l.tabs.assign(std::begin(kNames), std::begin(kNames) + tab_count_);
        l.message = message_, l.bad = message_bad_;
        if (name_field_.active()) l.typing = "Type its name, then Enter", l.typed = name_field_.text + "_";
        if (job_ && job_->stage() != InstallJob::Stage::Planned) l.work = job_->stage() == InstallJob::Stage::Reading ? "Reading the archive" : "Installing", l.work_part = job_->progress();
        if (dump_.running()) l.work = "Saving the textures (" + std::to_string(dump_.saved()) + ")", l.work_part = dump_.progress(), l.work_hint = "Triangle stops it";
        return l;
    }

    // A sub-page (a camera's, the song list, the benchmark's results, a mod's, a track's leaderboard): its own page under its
    // tab, back one step to it.
    bool sub_page() const {
        return (page_ == kViews && camera_page_) || (page_ == kAudio && song_list_) || (page_ == kDisplay && bench_results_) ||
               (page_ == kMods && !mod_.empty()) || (page_ == kBoard && !board_.course().empty());
    }

    void turn_to(App& app, int page, bool keep_tabs = false) {
        if (page == page_) return;
        stop_preview(app);
        page_ = page, mod_.clear(), message_.clear(), song_list_ = false, bench_results_ = false, camera_page_ = 0;
        rows_.selected = 0, rows_.scroll.first = 0;
        gt7_scroll_y_ = gt7_scroll_target_ = 0.0f;
        gt7_last_sel_ = -1;
        gt7_need_scroll_ = true;
        gt7_drag_slider_ = -1;
        gt7_drag_list_ = false;
        on_tabs_ = keep_tabs;
        look_again_ = page == kMods || page == kDisc;
        board_back_.clear();
        if (page == kBoard && board_.state() != net::BoardQuery::State::Asking) ask_board(""); // (afresh each visit)
    }
    void back(App& app) {
        gt7_scroll_y_ = gt7_scroll_target_ = 0.0f;
        gt7_last_sel_ = -1;
        gt7_need_scroll_ = true;
        gt7_drag_slider_ = -1;
        gt7_drag_list_ = false;
        if (page_ == kBoard && !board_.course().empty()) { // a track's times: back to every track's fastest
            ask_board("");
            board_back_ = board_track_name_; // (its row, once the times are there)
            rows_.selected = 0, rows_.scroll.first = 0;
            return;
        }
        if (camera_page_) { // a camera's page: back to the list, at it
            select_camera_ = std::exchange(camera_page_, 0);
            return;
        }
        if (song_list_) { // (back at its row)
            song_list_ = false, rows_.selected = 0, rows_.scroll.first = 0, select_label_ = kSongListRow;
            return;
        }
        if (bench_results_) {
            bench_results_ = false, rows_.selected = 0, rows_.scroll.first = 0, select_label_ = kBenchRow;
            return;
        }
        if (!mod_.empty()) {
            mod_.clear(), message_.clear();
            rows_.selected = list_row_, rows_.scroll.first = list_first_;
            return;
        }
        stop_preview(app);
        app.pop();
    }
    void say(std::string text, bool bad = false) { message_ = std::move(text), message_bad_ = bad; }

    static void work(Ui& ui, const std::string& what, float done, const char* hint = nullptr) {
        const float W = ui.width(), H = ui.height();
        ui.fill(0, 0, W, H, Color{0, 0, 0, 185});
        if (dspec::gt7_theme()) {
            SDL_Renderer* r = ui.renderer();
            const float cw = 300.0f, ch = 70.0f;
            const float cx = (W - cw) * 0.5f, cy = (H - ch) * 0.5f;
            dspec::draw_aa_fill(r, cx, cy, cw, ch, 7.0f, Color{14, 18, 26, 242});
            dspec::draw_aa_frame(r, cx, cy, cw, ch, 7.0f, false, Color{255, 255, 255, 72});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 11.0f, cx, cw, cy + 13.0f, what, Color{246, 249, 255, 255});
            const float bx = cx + 22.0f, bw = cw - 44.0f, by = cy + 36.0f, bh = 5.0f;
            dspec::draw_aa_fill(r, bx, by, bw, bh, 2.5f, Color{255, 255, 255, 36});
            const float fw = std::clamp(done, 0.0f, 1.0f) * bw;
            if (fw > 1.0f) dspec::draw_aa_fill(r, bx, by, fw, bh, 2.5f, Color{234, 38, 56, 255});
            if (hint) dspec::font_center_in(ui, gt3r::FontFace::Body, 8.8f, cx, cw, cy + 49.0f, hint, Color{168, 178, 194, 235});
        } else {
            ui.fill_round(170, 150, 300, 60, 6, colors::kPanel);
            ui.text_center(162, what, colors::kText);
            ui.bar(190, 182, 260, 6, done, colors::kAccent);
            if (hint) ui.text_center(194, hint, colors::kDim);
        }
    }

    void build(App& app) {
        rows_.rows.clear();
        page_title_.clear();
        pages(app);
        if ((native() || dspec::gt7_theme()) && page_ == kMods && mod_.empty() && app.vfs() && app.vfs()->mods().empty()) rows_.info("No mods are installed.", "");
        if (native() || dspec::gt7_theme())
            for (PageRow& r : rows_.rows)
                if (r.help.empty() && (page_ != kMods || r.kind != PageRow::Kind::Info)) r.help = settings_help(r.label);
        if (select_label_.empty()) return;
        for (size_t i = 0; i < rows_.rows.size(); ++i) // (back from a sub-page: the row that opened it)
            if (rows_.rows[i].label == select_label_) rows_.selected = int(i), rows_.scroll.keep(int(i), int(rows_.rows.size()), 16);
        select_label_.clear();
    }
    void pages(App& app) {
        switch (page_) {
        case kDisplay:
            if (bench_results_) return bench_results(app);
            return display(app), vr_display_rows(app, rows_); // (a headset's build: its rows first)
        case kAudio: return song_list_ ? song_list(app) : audio(app);
        case kControls: return controls(app);
        case kViews: return views(app);
        case kDisc: return disc(app);
        case kBoard: return board(app);
        default:
            // Both the list and a mod's details show counts, including for disabled mods after a rescan.
            if (app.vfs()) app.vfs()->list_textures();
            return mod_.empty() ? mods(app) : mod(app);
        }
    }

    // --- Display ---

    void display(App& app) {
        dspec::add_settings_rows(rows_, app);
        rows_.heading("Display");
        App* a = &app;
        const settings::Video v = app.video();
        const auto set = [a](auto&& change) {
            settings::Video n = a->video();
            change(n);
            a->set_video(n);
        };
        if (!gt3r::platform::is_mobile()) // (phones and tablets: always the whole screen)
            rows_.choice("Screen", {"Window", "Full screen"}, v.fullscreen, [set](size_t i) { set([&](auto& n) { n.fullscreen = i == 1; }); });
        {
            using gt3r::platform::Aspect;
            static constexpr Aspect kShapes[] = {Aspect::Fill, Aspect::Wide, Aspect::Classic};
            const size_t at = v.aspect == Aspect::Wide ? 1 : v.aspect == Aspect::Classic ? 2 : 0;
            rows_.choice("Aspect ratio", {"Fill the screen", "16:9", "4:3"}, at, [set](size_t i) { set([&](auto& n) { n.aspect = kShapes[std::min<size_t>(i, 2)]; }); });
            // (Side by side needs a picture of 16:9 or wider: at 4:3 the halves are one above the other.)
            PageRow& r = rows_.choice("Two-player split", {"Top and bottom", "Side by side"}, v.split_side_by_side,
                                      [set](size_t i) { set([&](auto& n) { n.split_side_by_side = i == 1; }); });
            if (v.split_side_by_side && v.aspect == Aspect::Classic) r.tag = "top and bottom at 4:3";
        }
        {
            PageRow& r = rows_.choice("Game menus", {"Fill the screen", "4:3"}, v.wide_menus ? 0 : 1, [set](size_t i) { set([&](auto& n) { n.wide_menus = i == 0; }); });
            if (v.wide_menus && v.aspect == gt3r::platform::Aspect::Classic) r.tag = "4:3 with the aspect ratio";
        }
        // (for mods drawn for a TV that stretches the console's 4:3 picture to 16:9: their pictures drawn narrow, each drawn wider)
        {
            using settings::Stretch;
            static constexpr Stretch kWays[] = {Stretch::Automatic, Stretch::On, Stretch::Off};
            const size_t at = v.stretch_16_9 == Stretch::On ? 1 : v.stretch_16_9 == Stretch::Off ? 2 : 0;
            // (Automatic: on while an enabled mod has pictures drawn narrow for a TV that stretches the console's picture)
            const std::string automatic = app.stretches_16_9() && v.stretch_16_9 == Stretch::Automatic ? "Automatic, on for your mods" : "Automatic";
            rows_.choice("Stretch images to 16:9", {automatic, "On", "Off"}, at, [set](size_t i) { set([&](auto& n) { n.stretch_16_9 = kWays[std::min<size_t>(i, 2)]; }); });
        }
        rows_.choice("VSync", {"Lowest input delay", "No tearing"}, v.vsync, [set](size_t i) { set([&](auto& n) { n.vsync = i == 1; }); });
        auto rates = frame_rates_.choices(app.window(), v.frame_rate_target);
        rows_.choice("Frame rate target", std::move(rates.labels), rates.selected,
                     [set, targets = std::move(rates.targets)](size_t i) { set([&](auto& n) { n.frame_rate_target = targets.at(i); }); });
#if defined(SDL_PLATFORM_ANDROID) && !GT3R_XR
        // ([video] thermal: the frame rate stepped down as the device warms and back up as it cools; app/app_thermal.cpp)
        rows_.choice("Thermal control", {"Automatic", "Off"}, !v.thermal, [set](size_t i) { set([&](auto& n) { n.thermal = i == 0; }); }).tag = "ANDROID";
#endif
        {
            // (the disc's, ours, then the active mods' HUDs: race/mod_hud.h)
            std::vector<std::string> names{"Original", "Gran Turismo 7 style"}, ids{"", ""};
            for (const race::ModHud& h : app.mod_huds())
                if (h.usable()) names.push_back(h.layout.name), ids.push_back(h.id);
            size_t at = v.race_display == settings::RaceDisplay::Gt7 ? 1 : 0;
            const bool missing = v.race_display == settings::RaceDisplay::Mod && !app.chosen_mod_hud();
            if (missing) names.push_back("Original (the chosen mod is off)"), ids.push_back(v.race_display_mod);
            if (v.race_display == settings::RaceDisplay::Mod)
                for (size_t i = 2; i < ids.size(); ++i)
                    if (ids[i] == v.race_display_mod) at = i;
            rows_.choice("Race display", names, at, [set, ids](size_t i) {
                set([&](auto& n) {
                    n.race_display = i == 0 ? settings::RaceDisplay::Original : i == 1 ? settings::RaceDisplay::Gt7 : settings::RaceDisplay::Mod;
                    n.race_display_mod = i < 2 ? std::string() : ids.at(i);
                });
            });
        }
        rows_.choice("Frame rate counter", {"Hidden", "Shown"}, v.show_fps, [set](size_t i) { set([&](auto& n) { n.show_fps = i == 1; }); });
        rows_.slider("Gamma", v.gamma, gt3r::render::kGammaMin, gt3r::render::kGammaMax, gt3r::render::kGammaStep,
                     [](float g) {
                         char b[32];
                         std::snprintf(b, sizeof b, gt3r::render::gamma_changes(g) ? "%.2f" : "%.2f, unchanged", double(g));
                         return std::string(b);
                     },
                     [set](float g) { set([&](auto& n) { n.gamma = gt3r::render::gamma_changes(g) ? g : 1.0f; }); });
        PageRow& gamma = rows_.rows.back();
        gamma.other = [set] { set([](auto& n) { n.gamma = 1.0f; }); }, gamma.other_hint = "unchanged";
        gamma.enabled = app.gpu() != nullptr;

        // The device test (app/device_test.cpp): what Automatic means on this device for anti-aliasing, tire smoke, car detail
        // and the 3D resolution, measured in a copy of the game.
        if (gt3r::platform::device_test_available()) {
            const App::DeviceTestStatus t = app.device_test_status();
            const std::string value = t.running ? "Running" : t.done ? "Done" : t.failed ? "Failed" : t.stopped ? "Stopped" : "Uses its own settings";
            const bool results = app.device_test_result() != nullptr;
            PageRow& r = rows_.action(kBenchRow, value, results ? "results" : "run", [this, &app, results] {
                if (results) open_bench_results();
                else app.start_device_test();
            });
            r.enabled = app.gpu() != nullptr && app.disc() && !t.running;
        }
        const std::vector<int> levels = app.gpu() ? app.gpu()->msaa_levels() : std::vector<int>{1, 2, 4, 8};
        const int in_use = app.gpu() ? app.gpu()->msaa() : app.msaa();
        const auto level_name = [](int n) { return n > 1 ? std::to_string(n) + "x MSAA" : std::string("None"); };
        // (Automatic names the level it draws: one the GPU lacks is the next lower, 2x is 4x: GpuContext::set_msaa)
        int automatic_msaa = std::atoi(app.automatic_value("msaa", std::to_string(gt3r::platform::default_msaa(gt3r::platform::is_mobile()))).c_str());
        const auto offers = [&levels](int n) { return std::find(levels.begin(), levels.end(), n) != levels.end(); };
        if (automatic_msaa == 2 && !offers(2) && offers(4)) automatic_msaa = 4;
        std::vector<std::string> names{""};
        size_t at = 0;
        int automatic_level = 1;
        for (size_t i = 0; i < levels.size(); ++i) {
            names.push_back(level_name(levels[i]));
            if (in_use >= levels[i]) at = i + 1;
            if (automatic_msaa >= levels[i]) automatic_level = levels[i];
        }
        names[0] = "Automatic (" + level_name(automatic_level) + ")";
        rows_.choice("Anti-aliasing", names, v.msaa ? at : 0, [set, levels](size_t i) {
            set([&](auto& n) { n.msaa = i ? std::optional<int>(levels[i - 1]) : std::nullopt; });
        }).enabled = app.gpu() != nullptr;
        static constexpr int kAniso[] = {1, 2, 4, 8, 16};
        const int aniso = app.gpu() ? app.gpu()->anisotropy() : v.anisotropy;
        at = 0;
        for (size_t i = 0; i < 5; ++i)
            if (aniso >= kAniso[i]) at = i;
        rows_.choice("Anisotropic filtering", {"None", "2x", "4x", "8x", "16x"}, at, [set](size_t i) { set([&](auto& n) { n.anisotropy = kAniso[i]; }); }).enabled =
            app.gpu() && app.gpu()->anisotropy_supported();
        rows_.choice("Texture compression", {"Off", "On"}, v.texture_compression,
                     [set](size_t i) { set([&](auto& n) { n.texture_compression = i == 1; }); })
            .enabled = app.gpu() && app.gpu()->texture_compression_supported();
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(app.window(), &pw, &ph);
        const float automatic = gt3r::platform::auto_render_scale(pw, ph, gt3r::platform::is_mobile());
        const std::vector<settings::Resolution> sizes = settings::resolutions(automatic, v.dynamic_resolution ? std::max(automatic, gt3r::platform::dynamic_ceiling(pw, ph)) : automatic,
                                                                              gt3r::platform::supersample_limit(float(pw), float(ph)));
        names.clear();
        const auto [picture_w, picture_h] = settings::race_picture_pixels(v.aspect, pw, ph); // (a split screen's views share it)
        for (const settings::Resolution& r : sizes) names.push_back(settings::resolution_name(r, picture_w, picture_h)); // (its pixels beside the percent)
        rows_.choice("3D resolution", names, settings::resolution_index(sizes, v.render_scale), [set, sizes](size_t i) { set([&](auto& n) { n.render_scale = sizes[i].scale; }); }).enabled = app.gpu() != nullptr;
        std::string lowered = "Lowered when the GPU is too slow";
        if (const auto* d = app.dynamic_scale()) lowered += " (now " + settings::percent(d->scale()) + ")";
        rows_.choice("Dynamic resolution", {"Never lowered", lowered}, v.dynamic_resolution, [set](size_t i) { set([&](auto& n) { n.dynamic_resolution = i == 1; }); }).enabled = app.gpu() != nullptr;
        // The tire smoke on the courses whose data divides its picture: at the view's size (Full), or a quarter of its width and
        // height (Reduced).
        const bool smoke_smaller = app.automatic_value("smoke_picture", settings::smaller_smoke(settings::SmokePicture::Automatic, gt3r::platform::is_mobile()) ? "smaller" : "full") == "smaller";
        const std::string smoke_auto = smoke_smaller ? "Automatic (Reduced)" : "Automatic (Full)";
        rows_.choice("Tire smoke quality", {smoke_auto, "Full", "Reduced"}, size_t(v.smoke_picture),
                     [set](size_t i) { set([&](auto& n) { n.smoke_picture = settings::SmokePicture(i); }); })
            .enabled = app.gpu() != nullptr;
        // The cars' reflections weighted per pixel or per triangle (render/car_reflections.h): the Automatic choice names what it
        // draws here, the tag what Per pixel draws where that is not per pixel now.
        {
            const bool mobile = gt3r::platform::is_mobile();
            const bool stencil = app.gpu() && app.gpu()->stencil(), supported = app.gpu() && app.gpu()->stencil_supported();
            PageRow& r = rows_.choice("Car reflection method", gt3r::render::car_reflections_choices(mobile, stencil, supported), size_t(v.car_reflections),
                                      [set](size_t i) { set([&](auto& n) { n.car_reflections = settings::CarReflections(i); }); });
            r.enabled = app.gpu() != nullptr;
            if (const std::string note = gt3r::render::car_reflections_note(v.car_reflections, mobile, stencil, supported); !note.empty()) r.tag = note;
        }
        // The course's solid scenery drawn grouped (less GPU and driver time on phones and tablets) or in the game's order.
        rows_.choice("Scenery draw order",
                     {gt3r::platform::is_mobile() ? "Automatic (grouped)" : "Automatic (game's order)", "Grouped", "Game's order"},
                     size_t(v.scenery_sort), [set](size_t i) { set([&](auto& n) { n.scenery_sort = settings::ScenerySort(i); }); })
            .enabled = app.gpu() != nullptr;
        // A mod course's rain, lightning and storm light (the shared engine's race/weather.h), from the next race: as the course
        // asks (Full), fewer raindrops (Reduced), or none of it (Off: no rain, flashes or thunder, the course's own light).
        rows_.choice("Weather effects",
                     {gt3r::platform::is_mobile() ? "Automatic (Reduced)" : "Automatic (Full)", "Full", "Reduced", "Off"},
                     size_t(v.weather_effects), [set](size_t i) { set([&](auto& n) { n.weather_effects = settings::WeatherEffects(i); }); })
            .enabled = app.gpu() != nullptr;
        rows_.choice("Cars and prizes in menus", {"640x448, as the console's", "The 3D resolution"}, v.sharp_menu_models, [set](size_t i) { set([&](auto& n) { n.sharp_menu_models = i == 1; }); }).enabled = app.gpu() != nullptr;
        // The car pages' floor reflection, stage shadow and Arcade backdrop: at the page's size with anti-aliasing (Enhanced), or
        // at most 640x480 without it, the console's size and look (Original).
        const std::string stage_auto = settings::smaller_menu_car_stage(settings::MenuCarStage::Automatic, gt3r::platform::is_mobile()) ? "Automatic (Original)" : "Automatic (Enhanced)";
        rows_.choice("Menu car reflections", {stage_auto, "Enhanced", "Original"}, size_t(v.menu_car_stage),
                     [set](size_t i) { set([&](auto& n) { n.menu_car_stage = settings::MenuCarStage(i); }); })
            .enabled = app.gpu() != nullptr;

        const std::string detail_auto = app.automatic_value("car_detail", "original");
        rows_.choice("Car detail in races", {detail_auto == "full" ? "Automatic (Full)" : detail_auto == "high" ? "Automatic (High)" : "Automatic (Original)", "Original", "High", "Full"},
                     v.car_detail ? size_t(*v.car_detail) + 1 : 0,
                     [set](size_t i) { set([&](auto& n) { n.car_detail = i ? std::optional(settings::CarDetail(i - 1)) : std::nullopt; }); });
        rows_.choice("Generate LODs for mod cars", {"Off", "On"}, v.generate_mod_lods,
                     [set](size_t i) { set([&](auto& n) { n.generate_mod_lods = i == 1; }); });
        rows_.choice("Draw distance in races", {"Original", "Unlimited"}, size_t(v.draw_distance),
                     [set](size_t i) { set([&](auto& n) { n.draw_distance = settings::DrawDistance(i); }); });
        rows_.choice("Showroom wheels in races", {"Off", "On"}, v.showroom_wheels, [set](size_t i) { set([&](auto& n) { n.showroom_wheels = i == 1; }); });
        {
            const bool active_vk = app.gpu() != nullptr && app.gpu()->cinema_supported();
            const bool chosen_non_vk = v.gpu == settings::Gpu::Gles || v.gpu == settings::Gpu::GlesDriver || v.gpu == settings::Gpu::Off;
            const bool cinema_ok = active_vk && !chosen_non_vk;
            const std::string note = !active_vk ? "needs Vulkan or Metal"
                                   : chosen_non_vk ? "not on OpenGL ES"
                                   : "";
            // (Automatic: the performance benchmark's for this device, else the default)
            const std::string ls_auto = app.automatic_value("lighting_shading", "original"), rt_auto = app.automatic_value("ray_tracing", "off");
            const char* ls_name = ls_auto == "full" ? "Automatic (Full)" : ls_auto == "hdr" ? "Automatic (HDR & bloom)" : "Automatic (Original)";
            const char* rt_name = rt_auto == "full" ? "Automatic (Full)" : rt_auto == "standard" ? "Automatic (Standard)" : rt_auto == "shadows" ? "Automatic (Shadows only)" : "Automatic (Off)";
            config_row(app, "Lighting & shading", "video", "lighting_shading",
                       {{"auto", ls_name}, {"original", "Original"}, {"hdr", "HDR & bloom"}, {"full", "Full"}}, "auto");
            PageRow& ls = rows_.rows.back();
            ls.enabled = cinema_ok;
            if (!note.empty()) ls.tag = note;
            const bool full_ls = app.effect_settings().use_full_lighting();
            config_row(app, "Ray tracing", "video", "ray_tracing",
                       {{"auto", rt_name}, {"off", "Off"}, {"shadows", "Shadows only"}, {"standard", "Standard"}, {"full", "Full"}}, "auto");
            PageRow& rt = rows_.rows.back();
            rt.enabled = cinema_ok && full_ls;
            if (!note.empty()) rt.tag = note;
            else if (!full_ls) rt.tag = "needs Full lighting";
            config_row(app, "Tire spray & dust", "video", "tire_spray",
                       {{"original", "Original"}, {"volumetric", "Volumetric"}}, "original");
            PageRow& ts = rows_.rows.back();
            ts.enabled = cinema_ok;
            if (!note.empty()) ts.tag = note;
        }
        rows_.choice("Loading pages", {"Quick", "Original"}, !v.quick_loading, [set](size_t i) { set([&](auto& n) { n.quick_loading = i == 0; }); });

        std::vector<std::pair<std::string, std::string>> gpus{{"0", automatic_renderer(app)}};
#if GT3R_GLES
#ifdef SDL_PLATFORM_WINDOWS
        gpus.emplace_back("1", "OpenGL ES (ANGLE)"), gpus.emplace_back("2", "OpenGL ES (the driver's)");
#else
        gpus.emplace_back("1", "OpenGL ES");
#endif
#endif
        gpus.emplace_back("3", "None: the 2D pages only");
        PageRow& gpu = rows_.pick("3D renderer", gpus, std::to_string(int(v.gpu)), [set](const std::string& s) { set([&](auto& n) { n.gpu = settings::Gpu(std::atoi(s.c_str())); }); });
        if (app.renderer_needs_restart()) gpu.tag = "after a restart";
#if GT3R_GLES
        if (app.gpu() && app.gpu()->gles()) rows_.info("Graphics driver", gt3r::render::gles::description());
        else
#endif
            rows_.info("Graphics driver", driver_name(app));
    }

    // "Automatic" with what it took at this start. Another choice was running: not known until the restart.
    static std::string automatic_renderer(App& app) {
        if (app.video().gpu != settings::Gpu::Automatic || app.renderer_needs_restart()) return "Automatic";
        if (!app.gpu()) return "Automatic (2D pages only)";
        return "Automatic (" + (app.gpu()->gles() ? std::string("OpenGL ES") : driver_name(app)) + ")";
    }

    static std::string driver_name(App& app) {
        std::string d = app.gpu() ? app.gpu()->driver_name() : SDL_GetRendererName(app.renderer());
        return d == "metal" ? "Metal" : d == "vulkan" ? "Vulkan" : d == "direct3d12" ? "Direct3D 12" : d;
    }

    // --- Audio ---

    void audio(App& app) {
        App* a = &app;
        const App::Sound s = app.sound_settings();
        const auto set = [a](auto&& change) {
            App::Sound n = a->sound_settings();
            change(n);
            a->set_sound(n);
        };
        std::vector<std::pair<std::string, std::string>> devices{{"", "The system's"}};
        for (const std::string& d : gt3r::AudioEngine::playback_devices()) devices.emplace_back(d, d);
        if (std::none_of(devices.begin(), devices.end(), [&](const auto& d) { return d.first == s.device; })) devices.emplace_back(s.device, s.device + " (not connected)");
        rows_.pick("Output device", devices, s.device, [set](const std::string& d) { set([&](auto& n) { n.device = d; }); });
        rows_.slider("Music volume", s.music, 0, 1, 0.05f, settings::percent, [this, set, a](float v) {
            set([&](auto& n) { n.music = v; });
            preview(*a);
        });
        rows_.slider("Effects volume", s.effects, 0, 1, 0.05f, settings::percent, [set, a](float v) {
            set([&](auto& n) { n.effects = v; });
            if (audio::AppSound* sound = a->sound()) sound->menu().play("ok");
        });
        rows_.choice("Sounds behind you", {"Plain stereo", "As the console sends them, for a surround decoder"}, s.rear_cue, [set](size_t i) { set([&](auto& n) { n.rear_cue = i == 1; }); });
        rows_.choice("Sample interpolation", {"PS2 (Gaussian)", "Cubic", "Sinc (clearest, more CPU)"}, size_t(std::clamp(s.interpolation, 0, 2)),
                     [set](size_t i) { set([&](auto& n) { n.interpolation = int(i); }); });
        {
            static constexpr int kLimits[] = {gt3r::VoiceMixer::kVoices, 64, 96, 128, gt3r::VoiceMixer::kMaxVoices};
            size_t li = 0;
            for (size_t k = 0; k < 5; ++k)
                if (kLimits[k] <= s.voices) li = k;
            rows_.choice("Sounds at once", {"46 (PS2)", "64", "96", "128", "256"}, li, [set](size_t i) { set([&](auto& n) { n.voices = kLimits[i]; }); });
        }
        your_music(app);
    }

    // Your music (audio/your_music.h): the songs' source, the next race's first song, the folder, what is in it, the pause's song.
    void your_music(App& app) {
        App* a = &app;
        audio::YourMusic& music = app.your_music();
        const gt3r::race::MusicLibrary& lib = music.library();
        const auto keep = [a](const char* key, const char* value) {
            a->config().set("music", key, value);
            a->save_config();
        };
        rows_.heading("Your music: MP3, FLAC, WAV and Ogg files play as race songs");
        static constexpr audio::SongSource kSources[] = {audio::SongSource::Game, audio::SongSource::Yours, audio::SongSource::Both};
        const size_t source = music.source() == audio::SongSource::Game ? 0 : music.source() == audio::SongSource::Yours ? 1 : 2;
        PageRow& src = rows_.choice("Race songs", {"The game's music list", "Your songs", "Both, mixed"}, source, [a, keep](size_t i) {
            a->your_music().set_source(kSources[std::min<size_t>(i, 2)]);
            keep("source", std::string(audio::song_source_name(kSources[std::min<size_t>(i, 2)])).c_str());
        });
        if (source != 0 && !lib.has_songs()) src.tag = "the game's until songs are found";
        rows_.choice("Next race starts with", {"The next song", "The same song"}, music.same_song(), [a, keep](size_t i) {
            a->your_music().set_same_song(i == 1);
            keep("next_race", i == 1 ? "same" : "next");
        });
        // Phones and tablets: a chosen folder by its name (its path is long), the game's as the Files app shows it.
        const bool mobile = gt3r::platform::is_mobile(), chosen = app.music_folder_chosen();
        std::string shown = app.music_folder();
        while (shown.size() > 1 && (shown.back() == '/' || shown.back() == '\\')) shown.pop_back();
        if (mobile) shown = shown.substr(shown.find_last_of("/\\") + 1);
        PageRow& folder = rows_.action("Music folder", chosen ? shown : mobile ? "GT4 R-Spec > music" : "music, in the data folder", "choose another", [this, a] { choose_music_folder(*a); });
        if (chosen) folder.other = [a] { a->set_music_folder(""); }, folder.other_hint = "the game's music folder";
        if (!mobile || !chosen) rows_.action("Open the music folder", "", mobile ? "in the Files app" : "copy songs in", [this, a] { show(*a, a->music_folder()); });
        // Android: reading audio files not allowed (refused, or turned off in its settings).
        if (music_refused_ || (chosen && !app.music_access()))
            rows_.action("Allow music access", "Permissions > Music and audio", "open Android's settings", [this] {
                if (!gt3r::platform::open_app_settings()) say("Android's settings could not be opened", true);
            });
        std::string songs = lib.scanning() ? "looking for songs..." : lib.has_songs() ? count_text(lib.songs().size(), "song", "songs") : "none yet";
        if (!lib.scanning()) {
            if (chosen && !app.music_access()) songs = "music access is off";
            else if (!lib.folder_found() && !app.music_folder().empty() && !lib.has_songs()) songs = "folder not found";
            else if (lib.capped()) songs += " (the first ones kept)";
            // Files in other formats (AAC, Opus...) and damaged ones are skipped: said, as they are missing.
            if (const size_t skipped = lib.unplayable() + lib.broken())
                songs += ", " + count_text(skipped, "file", "files") + " skipped (" + (lib.broken() ? "damaged, or not MP3, FLAC, WAV or Ogg)" : "not MP3, FLAC, WAV or Ogg)");
        }
        rows_.action("Songs", songs, "look for new songs", [a] { a->your_music().rescan(); });
        if (lib.has_songs()) {
            const std::string checked = std::to_string(music.playlist().checked_count()) + " of " + std::to_string(lib.songs().size()) + " on the list";
            rows_.action(kSongListRow, checked, "check or uncheck songs", [this] { song_list_ = true, rows_.selected = 0, rows_.scroll.first = 0; });
        }
        rows_.choice("Song on the race's pause", {"Not shown", "Its title, and {L1} {R1} to skip"}, app.show_song(), [keep](size_t i) { keep("show_song", i ? "on" : "off"); });
    }

    // The player's songs, each checked (on the list) or not.
    // The performance benchmark's results (app/device_test.cpp): what it measured and what each Automatic setting is now.
    static constexpr const char* kBenchRow = "Performance benchmark";
    void open_bench_results() { bench_results_ = true, page_ = kDisplay, on_tabs_ = false, rows_.selected = 0, rows_.scroll.first = 0; }
    void bench_results(App& app) {
        const App::DeviceTestStatus t = app.device_test_status();
        const gt3r::render::device_test::FileState* f = app.device_test_result();
        page_title_ = kBenchRow;
        if (t.running) rows_.info("Running", "");
        else if (t.failed) rows_.info("The benchmark could not finish.", "");
        else if (t.stopped) rows_.info("The benchmark was stopped.", "");
        rows_.info("Measured with the benchmark's settings, not yours.", "");
        if (f && !t.running) {
            const gt3r::render::device_test::Result& r = *f->result;
            if (app.device_test_hand_set()) rows_.action("Use the benchmark's settings", "", "use", [&app] { app.use_device_result(); });
            rows_.info("Graphics", app.device_test_gpu());
            for (const gt3r::render::device_test::ResultRow& row : gt3r::render::device_test::measured_rows(*f, "Ray tracing")) {
                if (row.heading) rows_.heading(row.label);
                else rows_.info(row.label, row.value);
            }
            rows_.heading("Automatic settings");
            const auto value = [&](const char* key) {
                for (const auto& [k, v] : r.values)
                    if (k == key) return v;
                return std::string();
            };
            // (a setting chosen by hand keeps its value: shown beside the benchmark's)
            const auto row = [&](const char* label, const char* key, const std::string& shown) {
                PageRow& p = rows_.info(label, shown);
                if (gt3r::render::device_test::set_by_hand(app.config(), key)) p.tag = "set by you";
            };
            const std::string msaa = value("msaa");
            row("Anti-aliasing", "msaa", msaa.empty() || msaa == "1" ? "None" : msaa + "x MSAA");
            const std::string detail = value("car_detail");
            row("Car detail in races", "car_detail", detail == "full" ? "Full" : detail == "high" ? "High" : "Original");
            row("Tire smoke quality", "smoke_picture", value("smoke_picture") == "smaller" ? "Reduced" : "Full");
            // Lighting and ray tracing: tried where the passes run, when the highest settings hold 60 fps.
            const std::string lighting = value("lighting_shading"), rt = value("ray_tracing");
            if (lighting.empty()) {
                rows_.info("Lighting & shading", "Original").tag = "ray tracing needs Vulkan or Metal";
                rows_.info("Ray tracing", "Not tried");
            } else {
                row("Lighting & shading", "lighting_shading", lighting == "full" ? "Full" : lighting == "hdr" ? "HDR & bloom" : "Original");
                row("Ray tracing", "ray_tracing", rt == "full" ? "Full" : rt == "standard" ? "Standard" : rt == "shadows" ? "Shadows only" : "Off");
                PageRow& p = rows_.rows.back();
                if (p.tag.empty()) p.tag = r.trials.empty() ? "tried at 60 fps only" : r.trial < 0 ? "no tier held 60 fps" : "";
            }
            // (the 3D resolution is dynamic resolution's to move; the benchmark only lets it go lower)
            row("3D resolution", "render_scale", "Automatic");
            if (app.video().dynamic_resolution)
                rows_.info("Dynamic resolution's lowest", settings::percent(r.low_floor ? gt3r::platform::kMinRenderScale : gt3r::render::DynamicScale::kMin));
        }
        rows_.action("Run again", "", "run", [&app] { app.start_device_test(); }).enabled = app.gpu() != nullptr && app.disc() && !t.running;
    }

    static constexpr const char* kSongListRow = "Your songs' list";
    void song_list(App& app) {
        App* a = &app;
        audio::YourMusic& music = app.your_music();
        page_title_ = "Your songs";
        rows_.heading("Your songs: checked songs play (in the game's list's order, or shuffled as it is)");
        for (const gt3r::race::CustomSong& song : music.library().songs()) {
            const bool on = music.playlist().checked(song.id);
            std::string label = song.title.empty() ? song.rel : song.title;
            if (!song.artist.empty()) label += " / " + song.artist;
            PageRow& r = rows_.action(Ui::elide(label, 420), on ? "on the list" : "off", on ? "take it off" : "put it on", [a, id = song.id, on] { a->your_music().set_checked(id, !on); });
            r.bad = !on;
        }
    }

    void choose_music_folder(App& app) {
        if (music_picking_ || save_picking_) return;
        if (app.scripted()) { // (a scripted run's answer: GT4R_DIALOG)
            if (const char* path = SDL_getenv("GT4R_DIALOG")) app.set_music_folder(path);
            return;
        }
        if (!gt3r::platform::start_folder_pick(app.window(), app.music_folder(), gt3r::platform::FolderUse::Music)) return say("A folder picker could not be shown", true);
        music_picking_ = true;
    }

    void poll_music_pick(App& app) {
        if (pack_picking_ || save_picking_) return;
        // (also a picker left open by an earlier Settings page: answered here)
        const std::optional<gt3r::platform::FolderAnswer> answer = gt3r::platform::take_folder_pick();
        if (!answer) return;
        music_picking_ = false;
        using Kind = gt3r::platform::FolderAnswer::Kind;
        music_refused_ = answer->kind == Kind::NoAccess;
        switch (answer->kind) {
        case Kind::Picked: app.set_music_folder(answer->path); return;
        case Kind::Cancelled: break;
        case Kind::NoAccess: say("Music access was not allowed: Allow music access opens Android's settings", true); break;
        case Kind::Elsewhere: say("Choose a folder on this device or its memory card (not in a cloud drive)", true); break;
        default: say("A folder picker could not be shown", true); break;
        }
        app.follow_music_folder(false); // (access may have been allowed before a cancel)
    }
    // The menus' music while its volume is changed.
    void preview(App& app) {
        if (previewing_) return;
        if (audio::AppSound* sound = app.sound(); sound && sound->menu().start_music("arcade")) previewing_ = true;
    }
    void stop_preview(App& app) {
        if (!previewing_) return;
        previewing_ = false;
        if (audio::AppSound* sound = app.sound()) sound->menu().stop_music();
    }

    // --- Controls ---

    void controls(App& app) {
        App* a = &app;
        gt3r::InputManager& in = app.input();
        // (a touch screen's on-screen controls are player 1's whenever no controller is)
        const std::string first = in.device_name(0);
        rows_.action("Player 1's controls", app.touch_ui() && first == "Keyboard" ? std::string("Touch screen") : first, "open", [a] { a->push(make_controls_screen(*a, 0)); });
        rows_.action("Player 2's controls", in.device_name(1), "open", [a] { a->push(make_controls_screen(*a, 1)); });
        const auto keep = [a] {
            input::save_config(a->input(), a->config());
            a->save_config();
        };
        if (!gt3r::platform::is_mobile()) // (a phone's app in the background stops)
            rows_.choice("Another window in front", {"The race pauses", "Controllers keep driving"}, in.background(), [&in, keep](size_t i) { in.set_background(i == 1), keep(); });
#ifdef SDL_PLATFORM_WINDOWS
        PageRow& xbox = rows_.choice("Xbox controllers", {"XInput", "Raw Input, with the triggers' motors"}, in.xbox_rawinput(), [&in, keep](size_t i) { in.set_xbox_rawinput(i == 1), keep(); });
        if (const char* started = SDL_GetHint(SDL_HINT_JOYSTICK_RAWINPUT); started && in.xbox_rawinput() != (*started == '1')) xbox.tag = "after a restart";
#endif
        if (app.touch_ui()) touch(app);
        rows_.heading("Connected");
        const std::vector<std::string> names = in.device_names();
        for (const std::string& n : names) rows_.info(n, "");
        if (names.empty()) rows_.info(app.touch_ui() ? "Only the touch screen" : "Only the keyboard", "");
    }

    // Phones and tablets: the on-screen controls (the shared engine's, input/touch_controls.h) and the phone's own vibration.
    void touch(App& app) {
        App* a = &app;
        const gt3r::TouchConfig c = app.touch_config();
        using TC = gt3r::TouchConfig;
        const auto set = [a, c](const std::function<void(TC&)>& change) {
            TC n = c;
            change(n);
            a->set_touch_config(n);
        };
        const auto percent = [](float v) { return std::to_string(int(std::lround(v * 100))) + " %"; };
        rows_.heading("Touch screen");
        rows_.action("Layout", "", "place, size and hide the controls", [a] { a->push(make_touch_editor_screen()); });
        rows_.choice("On-screen controls", {"Shown after a touch", "Always shown", "Never shown"}, size_t(c.mode), [set](size_t i) { set([&](TC& n) { n.mode = TC::Mode(i); }); });
        rows_.choice("Steering", {"Drag on the left half", "Tilt the device", "Left and right buttons"}, size_t(c.steering),
                     [set](size_t i) { set([&](TC& n) { n.steering = TC::Steering(i); }); });
        rows_.choice("Pedals", {"Higher on the pedal, harder", "As hard as the screen is pressed", "Always all the way"}, size_t(c.pedals),
                     [set](size_t i) { set([&](TC& n) { n.pedals = TC::Pedals(i); }); });
        rows_.slider("Steering drag for full lock", c.steer_range, 0.03f, 0.5f, 0.01f, [percent](float v) { return percent(v) + " of the screen"; },
                     [set](float v) { set([&](TC& n) { n.steer_range = v; }); });
        rows_.slider("Tilt for full lock", c.tilt_range, 10, 90, 1, [](float v) { return std::to_string(int(std::lround(v))) + " degrees"; },
                     [set](float v) { set([&](TC& n) { n.tilt_range = v; }); });
        rows_.choice("Look around", {"Off", "Drag sideways on the open screen"}, c.look, [set](size_t i) { set([&](TC& n) { n.look = i == 1; }); });
        rows_.slider("Controls' opacity", c.opacity, 0.05f, 1, 0.05f, percent, [set](float v) { set([&](TC& n) { n.opacity = v; }); });
        rows_.slider("Controls' size", c.size, 0.6f, 1.6f, 0.05f, percent, [set](float v) { set([&](TC& n) { n.size = v; }); });
        rows_.choice("Pedals on the", {"Right, steering on the left", "Left, steering on the right"}, c.left_handed,
                     [set](size_t i) { set([&](TC& n) { n.left_handed = i == 1; }); });
        if (gt3r::InputManager::phone_vibration_available()) {
            gt3r::InputManager& in = app.input();
            rows_.choice("Phone vibration", {"Off", "When the controls have no motor"}, in.phone_vibration(), [a, &in](size_t i) {
                in.set_phone_vibration(i == 1);
                input::save_config(a->input(), a->config());
                a->save_config();
            });
        }
    }

    // --- Views & replays ---

    // The race reads these from the config as it starts and as its pause closes (race/replay_effects.h). `otherwise`:
    // the value while the config has none of `options`.
    void config_row(App& app, const char* label, const char* section, const char* key, const std::vector<std::pair<std::string, std::string>>& options, const char* otherwise) {
        App* a = &app;
        std::string now = gt3r::to_lower(app.config().get(section, key).value_or(otherwise));
        if (std::none_of(options.begin(), options.end(), [&](const auto& o) { return o.first == now; })) now = otherwise;
        rows_.pick(label, options, now, [a, section, key](const std::string& v) {
            a->config().set(section, key, v);
            a->save_config();
            a->prepare_rendering_passes();
            a->log_display(); // (the replays' passes are among its settings)
        });
    }

    void views(App& app) {
        const std::vector<gt3r::race::CustomCamera> cams = gt3r::race::load_custom_cameras(app.config());
        if (new_camera_ && gt3r::race::find_custom_camera(cams, new_camera_)) // a new camera saved: its page
            camera_page_ = std::exchange(new_camera_, 0), rows_.selected = 0, rows_.scroll.first = 0;
        if (camera_page_ && gt3r::race::find_custom_camera(cams, camera_page_)) return camera_page(app, cams);
        camera_page_ = 0;
        rows_.heading("Races");
        config_row(app, "Views", "cameras", "race_views", {{"original", "The game's three"}, {"all", "All"}}, "original");
        config_row(app, "In-car camera", "cameras", "in_car_shake", {{"off", "Steady"}, {"on", "Shakes as the game's"}}, "on");
        your_cameras(app, cams);
        rows_.heading("Replays");
        // (screen_race.cpp: on, the Replay Theater's and the photo drive's Select opens Gran Turismo 4's own photo pause, as the
        // original; off, it holds the replay still as every other replay's does, with our photo mode and the video export.)
        config_row(app, "GT4 photo pause", "replays", "gt4_photo_pause", {{"on", "As the original game"}, {"off", "Our photo mode and video export"}}, "on");
        const std::vector<std::pair<std::string, std::string>> drawn{{"off", "Not drawn"}, {"on", "As the game draws it"}};
        const bool full_lighting = app.effect_settings().use_full_lighting() &&
                                   app.gpu() && app.gpu()->cinema_supported() &&
                                   app.video().gpu == settings::Gpu::Automatic;
        config_row(app, "Heat haze", "video", "heat_haze", drawn, "off");
        config_row(app, "Vignette", "video", "replay_vignette", drawn, "on");
        config_row(app, "Motion blur", "video", "replay_trail",
                   {{"off", "Not drawn"}, {"trail", "Original trail"}, {"on", "Shutter blur"}}, "on");
        if (!full_lighting && gt3r::to_lower(app.config().get("video", "replay_trail").value_or("on")) == "on")
            rows_.rows.back().tag = "original trail until Full lighting";
        config_row(app, "Depth of field", "video", "depth_of_field", {{"off", "Not drawn"}, {"standard", "Standard"}, {"high", "High"}}, "high");
        if (full_lighting && gt3r::to_lower(app.config().get("video", "depth_of_field").value_or("high")) != "off")
            rows_.rows.back().tag = "optical bokeh";
        if (!app.gpu())
            for (PageRow& r : rows_.rows) r.enabled = false;
    }

    // --- Your cameras (engine race/custom_cameras.h): the change-view button comes to them after the built-in views, in the
    // list's order. A camera's row opens its page (camera_page_) to rename, switch, edit, reorder, copy, export or delete it.
    // The camera editor is a race (make_camera_editor_screen): it needs a disc, and saves the camera itself.

    void your_cameras(App& app, const std::vector<gt3r::race::CustomCamera>& cams) {
        App* a = &app;
        rows_.heading("Your cameras");
        for (const gt3r::race::CustomCamera& c : cams) {
            const int id = c.id;
            if (select_camera_ == id) rows_.selected = int(rows_.rows.size()), select_camera_ = 0;
            rows_.action(c.name, c.enabled ? "Enabled" : "Disabled", "open", [this, id] {
                camera_page_ = id, message_.clear(), rows_.selected = 0, rows_.scroll.first = 0;
            });
        }
        const bool disc = app.db() != nullptr, room = int(cams.size()) < gt3r::race::CustomCamera::kMaxCameras;
        PageRow& add = rows_.action("New camera", !disc ? "needs a disc" : room ? "placed round your car in a moment of a race" : "as many as there can be", "place it", [this, a, cams] {
            gt3r::race::CustomCamera c;
            c.id = gt3r::race::new_custom_camera_id(cams);
            c.name = gt3r::race::new_custom_camera_name(cams);
            new_camera_ = c.id; // (its page once saved)
            a->push(make_camera_editor_screen(*a, std::move(c), true));
        });
        add.enabled = disc && room;
        PageRow& in = rows_.action("Import cameras", room ? "a camera file's, added after yours" : "as many as there can be", "choose the file", [this, a] {
            camera_import_ = true;
            camera_file_.open_file(*a, kCameraFilters, int(SDL_arraysize(kCameraFilters)));
        });
        in.enabled = room && !camera_file_.waiting();
        PageRow& out = rows_.action("Export all cameras", "into a file, to keep or to share", "choose the place", [this, a, cams] { export_cameras(*a, cams, "GT4R cameras.ini"); });
        out.enabled = !cams.empty() && !camera_file_.waiting();
    }

    void camera_page(App& app, const std::vector<gt3r::race::CustomCamera>& cams) {
        App* a = &app;
        const size_t i = size_t(std::find_if(cams.begin(), cams.end(), [&](const gt3r::race::CustomCamera& c) { return c.id == camera_page_; }) - cams.begin());
        const gt3r::race::CustomCamera c = cams[i];
        const auto store = [a](const std::vector<gt3r::race::CustomCamera>& v) {
            gt3r::race::save_custom_cameras(a->config(), v);
            a->save_config();
        };
        page_title_ = c.name;
        rows_.action("Name", c.name, "type a new one", [this, a, c] {
            naming_id_ = c.id;
            name_field_.open(*a, "Camera name", "OK", c.name);
        });
        rows_.choice("Status", {"Disabled", "Enabled"}, c.enabled ? 1 : 0, [cams, i, store](size_t v) {
            std::vector<gt3r::race::CustomCamera> n = cams;
            n[i].enabled = v == 1;
            store(n);
        });
        PageRow& edit = rows_.action("Edit the view", app.db() ? "round your car in a moment of a race" : "needs a disc", "place it", [a, c] { a->push(make_camera_editor_screen(*a, c, false)); });
        edit.enabled = app.db() != nullptr;
        rows_.info("Order", std::to_string(i + 1) + " of " + std::to_string(cams.size()) + ", after the built-in views");
        PageRow& up = rows_.action("Move earlier", "the camera button comes to it sooner", "move it", [cams, i, store] {
            std::vector<gt3r::race::CustomCamera> n = cams;
            std::swap(n[i], n[i - 1]);
            store(n);
        });
        up.enabled = i > 0;
        PageRow& down = rows_.action("Move later", "the camera button comes to it later", "move it", [cams, i, store] {
            std::vector<gt3r::race::CustomCamera> n = cams;
            std::swap(n[i], n[i + 1]);
            store(n);
        });
        down.enabled = i + 1 < cams.size();
        PageRow& copy = rows_.action("Duplicate", "a copy after it, to make a variation", "copy it", [this, cams, i, store] {
            std::vector<gt3r::race::CustomCamera> n = cams;
            gt3r::race::CustomCamera k = n[i];
            k.id = gt3r::race::new_custom_camera_id(n);
            k.name = (k.name + " copy").substr(0, gt3r::race::CustomCamera::kMaxName);
            n.insert(n.begin() + std::ptrdiff_t(i) + 1, k);
            store(n);
            camera_page_ = k.id, rows_.selected = 0;
        });
        copy.enabled = int(cams.size()) < gt3r::race::CustomCamera::kMaxCameras;
        PageRow& out = rows_.action("Export this camera", "into a file, to keep or to share", "choose the place", [this, a, c] { export_cameras(*a, {c}, gt3r::race::camera_file_name(c.name)); });
        out.enabled = !camera_file_.waiting();
        rows_.action("Delete", "", "delete it", [this, cams, i, store] {
            question_.ask("Delete the camera?", {"\"" + cams[i].name + "\" is removed."}, "Delete", "Keep", [this, cams, i, store] {
                std::vector<gt3r::race::CustomCamera> n = cams;
                n.erase(n.begin() + std::ptrdiff_t(i));
                store(n);
                camera_page_ = 0;
                if (!n.empty()) select_camera_ = n[std::min(i, n.size() - 1)].id;
            });
        });
    }

    void export_cameras(App& app, std::vector<gt3r::race::CustomCamera> cams, const std::string& name) {
        camera_import_ = false, camera_export_ = std::move(cams);
        camera_file_.save_file(app, kCameraFilters, int(SDL_arraysize(kCameraFilters)), name);
    }

    // The file window's answer: the cameras written to it, or the ones in it added.
    void poll_camera_file(App& app) {
        std::string path, error;
        if (!camera_file_.take(path, error)) return;
        if (path.empty()) {
            if (!error.empty()) say(error, true);
            return;
        }
        const std::string file = gt3r::platform::picked_file_name(path);
        if (!camera_import_) {
            const std::string text = gt3r::race::export_custom_cameras(camera_export_);
            const bool ok = gt3r::write_host_file(path, ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
            say(ok ? "Exported " + count_text(camera_export_.size(), "camera", "cameras") + " to " + file : "Could not save " + file, !ok);
            return;
        }
        const std::optional<Bytes> b = gt3r::read_host_file(path);
        const std::vector<gt3r::race::CustomCamera> in = b ? gt3r::race::import_custom_cameras(std::string_view(reinterpret_cast<const char*>(b->data()), b->size())) : std::vector<gt3r::race::CustomCamera>{};
        if (in.empty()) return say(b ? "No cameras in " + file : "Could not read " + file, true);
        std::vector<gt3r::race::CustomCamera> cams = gt3r::race::load_custom_cameras(app.config());
        const int added = gt3r::race::add_custom_cameras(cams, in);
        gt3r::race::save_custom_cameras(app.config(), cams);
        app.save_config();
        std::string said = "Imported " + count_text(size_t(added), "camera", "cameras") + " from " + file;
        if (size_t(added) < in.size()) said += " (" + std::to_string(gt3r::race::CustomCamera::kMaxCameras) + " cameras at most)";
        say(said);
        if (added > 0) select_camera_ = cams[cams.size() - size_t(added)].id, camera_page_ = 0;
    }

    // A camera's name: a real keyboard's typing, or ours on a pad.
    void name_camera(App& app) {
        const TextField::Result r = name_field_.update(app);
        if (r == TextField::Result::None) return;
        std::string name(gt3r::trim(name_field_.text));
        if (r != TextField::Result::Done || name.empty()) return;
        std::vector<gt3r::race::CustomCamera> cams = gt3r::race::load_custom_cameras(app.config());
        for (gt3r::race::CustomCamera& c : cams)
            if (c.id == naming_id_) c.name = name.substr(0, gt3r::race::CustomCamera::kMaxName);
        gt3r::race::save_custom_cameras(app.config(), cams);
        app.save_config();
    }

    // --- Disc & saves ---

    // --- Leaderboard: the online scoreboard's times (net::BoardQuery, through the lobby directory) ---

    void ask_board(std::string course) {
        board_.start(std::move(course), net::BoardQuery::Tune(board_tune_));
    }

    static std::string lap_time(u32 ms) { // M'SS.mmm
        char text[24];
        std::snprintf(text, sizeof text, "%u'%02u.%03u", ms / 60000, ms / 1000 % 60, ms % 1000);
        return text;
    }

    void board(App& app) {
        using Q = net::BoardQuery;
        if (!app.disc() || !app.disc()->info().specii) {
            rows_.info("Online leaderboard", "open a Spec II disc to see it");
            return;
        }
        // (on a fresh visit the screen may have opened on this page: ask once)
        if (board_.state() == Q::State::Idle) ask_board("");
        const bool all = board_.course().empty();
        if (!all) page_title_ = board_track_name_;
        // The page on the game's own menus (screen_leaderboard.cpp), over the plain list that follows.
        if (all && leaderboard_page_shown(app)) {
            App* a = &app;
            rows_.action("Open it in the game's style", "with class, drivetrain and car filters", "open it", [a] { a->push(make_leaderboard_screen(*a)); });
        }
        rows_.choice("Cars", {"Stock and tuned", "Stock cars only", "Tuned cars only"}, size_t(board_tune_), [this](size_t i) {
            board_tune_ = int(i);
            ask_board(board_.course());
        });
        const std::string me = gt3r::to_lower(Scoreboard::player_name(app));
        switch (board_.state()) {
        case Q::State::Idle:
        case Q::State::Asking: rows_.info(all ? "Every track's fastest" : "The track's 20 fastest", "getting the times..."); break;
        case Q::State::Failed:
            rows_.info("The leaderboard", "could not be reached").bad = true;
            rows_.action("Try again", "", "ask again", [this] { ask_board(board_.course()); });
            break;
        case Q::State::Ready:
            if (board_.rows().empty()) {
                rows_.info(all ? "No times yet" : "No times on this track yet", board_tune_ ? "with these cars" : "");
                break;
            }
            if (all) {
                rows_.heading("Fastest on each track: choose one for its 20 fastest");
                for (const Q::Row& r : board_.rows()) {
                    const std::string course = r.course, name = r.course_name;
                    PageRow& row = rows_.action(r.course_name, lap_time(r.time_ms) + "  " + r.player, "its 20 fastest", [this, course, name] {
                        board_first_ = rows_.scroll.first, board_track_name_ = name;
                        rows_.selected = 0, rows_.scroll.first = 0;
                        ask_board(course);
                    });
                    if (gt3r::to_lower(r.player) == me) row.tag = "you";
                }
                if (!board_back_.empty()) rows_.scroll.first = board_first_, select_label_ = std::exchange(board_back_, {});
            } else {
                int place = 0;
                for (const Q::Row& r : board_.rows()) {
                    PageRow& row = rows_.info(std::to_string(++place) + ". " + r.player,
                                              lap_time(r.time_ms) + "  " + r.car_name + (r.tuned ? "  (tuned)" : ""));
                    if (gt3r::to_lower(r.player) == me) row.tag = "you";
                }
            }
            break;
        }
        rows_.heading("");
        rows_.info("Your name there", Scoreboard::named(app) ? Scoreboard::player_name(app) + "  (set in Online battle)" : std::string("none yet: set it in Online battle"));
        rows_.action("See it on the web", "gtmods.site", "open the page", [] { SDL_OpenURL("https://gtmods.site/gt4-re-specii/leaderboards"); });
    }

    void disc(App& app) {
        App* a = &app;
        if (!discs_known_) {
            discs_known_ = true;
            discs_.clear();
            for (const std::string& p : app.recent_discs()) discs_.push_back({p, p.find("://") != std::string::npos || gt3r::host_path_exists(p), app.disc_record(p)});
        }
        const std::string current = app.disc() ? app.remembered_disc() : std::string();
        if (app.disc()) {
            const DiscInfo& d = app.disc()->info();
            rows_.info("Disc", d.description + (d.serial.empty() ? std::string() : ", " + d.key + (d.specii ? std::string() : " v" + d.version)));
            rows_.info("Its files", d.verified ? "a tested release's own" : d.modified ? "a modified copy of a tested release" : "not a tested release");
            if (d.problem.empty()) rows_.info("The image", "complete");
            else {
                PageRow& r = rows_.info("The image", "not complete");
                r.bad = true;
                for (const std::string& line : Ui::wrap(d.problem, 560)) rows_.info(line, "");
            }
        }
        rows_.action("Open a disc image", ".iso or .chd", "choose the file", [a] { a->show_open_dialog(); });
        if (!app.last_error().empty()) {
            rows_.info("The last one could not be opened", "").bad = true;
            for (const std::string& line : Ui::wrap(app.last_error(), 560)) rows_.info(line, "");
        }
        if (!discs_.empty()) rows_.heading("Discs opened before");
        for (const Known& k : discs_) {
            const bool open = !current.empty() && gt3r::platform::same_disc_path(k.path, current);
            const std::string what = k.record ? k.record->description + (k.record->modified ? ", modified" : "") : std::string();
            PageRow& r = rows_.action(gt3r::platform::disc_file_name(k.path), open ? "in use" : !k.there ? "not found" : what, open || !k.there ? "" : "open", [a, open, k] {
                if (!open && k.there) a->request_disc(k.path);
            });
            r.bad = !k.there;
            r.other = [this, a, path = k.path] { a->forget_disc(path), discs_known_ = false; }, r.other_hint = "off the list";
        }
        save_rows(app);
        rows_.action("Saved games", "", "open the list", [a] { a->push(make_saves_screen(*a)); });
        rows_.heading("AI difficulty (Offline)");
        offline_ai::add_rows(rows_, app.config(), [a] { a->save_config(); });
        // The server the races over the internet meet through (the offered one until another or none is chosen; the Multi-LAN
        // Race's page takes a name typed).
        rows_.heading("Online races");
        {
            const std::string now = online_server(app.config());
            std::vector<std::pair<std::string, std::string>> servers{{"", "none"}, {kOfferedServer, kOfferedServer}};
            if (!now.empty() && now != kOfferedServer) servers.emplace_back(now, now);
            rows_.pick("Internet server", servers, now, [a](const std::string& v) {
                a->config().set("online", "server", v);
                a->save_config();
            });
        }
        if (app.disc() && app.disc()->info().specii) {
            rows_.heading("Online scoreboard");
            if (net::can_sign_laps())
                rows_.choice("Upload best laps", {"Off", "Ask after each race"}, Scoreboard::enabled(app), [a](size_t i) { Scoreboard::set_enabled(*a, i == 1); });
            else
                rows_.info("Upload best laps", "only in the official builds"); // (cmake/scores_key.cmake)
            rows_.info("Your name there", Scoreboard::named(app) ? Scoreboard::player_name(app) + "  (set in Online battle)" : std::string("none yet: set it in Online battle"));
            rows_.action("See the times", tab_count_ > kBoard ? "Settings > Leaderboard" : "every track's fastest laps", "open the list", [this, a] {
                if (tab_count_ > kBoard) turn_to(*a, kBoard);
                else a->push(make_leaderboard_screen(*a));
            });
        }
        updates_rows(app);
        rows_.heading("This app");
        rows_.choice("Starts in", {"The game", "The home screen"}, app.config().get("game", "start").value_or("game") == "hub", [a](size_t i) {
            a->config().set("game", "start", i ? "hub" : "game");
            a->save_config();
        });
        rows_.action("Data folder", app.data_dir(), "open it", [this, a] { show(*a, a->data_dir()); });
        rows_.action("Screenshots (F12)", "", "open the folder", [this, a] {
            SDL_CreateDirectory((a->data_dir() + "screenshots").c_str());
            show(*a, a->data_dir() + "screenshots");
        });
        const std::string log = gt3r::log_file::path();
        if (!log.empty()) {
            rows_.action("Log of this session", "", "open it", [this, a, log] { show(*a, log); });
            const std::string before = app.data_dir() + log_file_name(true);
            if (gt3r::host_path_exists(before)) rows_.action("Log of the session before", "", "open it", [this, a, before] { show(*a, before); });
            rows_.action("Copy both logs", "to the clipboard", "copy", [this, log, before] { copy_logs(log, before); });
        }
        rows_.info("Settings file", app.config_path());
        about_rows();
    }

    // Where the game comes from (the engine's base/build_info.h). A fork's build names its own repository, then the project's.
    void about_rows() {
        const gt3r::SourceInfo& src = gt3r::build_info().source;
        rows_.heading("About");
        rows_.info("Version", "GT4 D-Spec 7 " GT4R_VERSION ", engine " GT3R_VERSION);
        rows_.info("Made by", src.made_by());
        auto page = [this](const char* label, const std::string& address) {
            rows_.action(label, address, "open the page", [url = "https://" + address] { open_web_page(url); });
        };
        if (src.fork()) page("This version", src.repository);
        page(src.fork() ? "Based on" : "Project page", src.upstream);
    }

    // The update check (app/updates.h) and the Discord status (app/presence.h).
    void updates_rows(App& app) {
        App* a = &app;
        Updates& up = updates();
        rows_.heading("Updates");
        const bool launcher = started_by_launcher(); // (it installs every release: only online play's minimum here, no download)
        rows_.choice(launcher ? "Online version check" : "Check for updates", {"Only when asked", "At startup"}, Updates::enabled(app),
                     [a](size_t i) { Updates::set_enabled(*a, i == 1); });
        rows_.action("Check now", up.status_text(), "ask " + Updates::server(app), [a] { updates().check_now(*a); });
        rows_.info("This version", net::this_version().to_string());
        rows_.info("Latest release", (up.latest().known() ? up.latest().number() : std::string("unknown")) + (up.checked().empty() ? "" : "  (as of " + up.checked() + ")"));
        // (races through the relay server need it; the local network and addresses never do)
        rows_.info("Online play needs", up.min_online().known() ? "version " + up.min_online().number() + " or later" : "any version");
        const gt3r::net::UpdateLinks links = up.links();
        const bool due = up.prompt() != gt3r::net::UpdatePrompt::None;
        if (!launcher)
            rows_.action("Download update", due ? "version " + up.latest().number() : up.known() ? std::string("up to date") : std::string("no release known"), "open the update", [] { updates().open_dialog(); }).enabled = due;
        rows_.action("Release notes", links.notes.empty() ? std::string("not known yet") : links.notes, "open the page", [] { updates().open_notes(); }).enabled = !links.notes.empty();
        if (Presence::supported() && !Presence::app_id(app).empty()) {
            rows_.heading("Discord");
            rows_.choice("Show what you're playing", {"No", "Yes"}, Presence::enabled(app), [a](size_t i) { discord_status().set_enabled(*a, i == 1); });
            // (online through a relay server: the session code, for friends to join with)
            rows_.choice("Show the join code", {"No", "Yes"}, Presence::show_join_code(app), [a](size_t i) { discord_status().set_show_join_code(*a, i == 1); });
            rows_.info("Discord", discord_status().status_text(app));
        }
    }

    // The save folder: another one (such as one a sync app keeps the same on the player's other devices; Android: any folder its
    // picker offers, read and written through its provider), or the data folder again.
    void save_rows(App& app) {
        App* a = &app;
        rows_.heading("Saves");
        const bool mobile = gt3r::platform::is_mobile(), chosen = app.save_dir_chosen();
        const bool picked = gt3r::platform::is_document_tree_path(app.save_dir()); // (Android's)
        // Looked at again when the folder changes (a picked folder's name and access are its provider's).
        if (saves_view_.folder != app.save_dir()) {
            saves_view_.folder = app.save_dir();
            saves_view_.reachable = app.save_dir_reachable();
            std::string shown = saves_view_.folder;
            while (shown.size() > 1 && (shown.back() == '/' || shown.back() == '\\')) shown.pop_back();
#if defined(SDL_PLATFORM_ANDROID)
            if (picked) shown = gt3r::platform::document_tree_name(gt3r::platform::document_tree_of(shown));
            if (picked && shown.empty()) shown = "the folder chosen";
#endif
            // Phones and tablets: a chosen folder by its name (its path is long), the game's as the Files app shows it.
            if (mobile && !picked) shown = shown.substr(shown.find_last_of("/\\") + 1);
            if (!chosen) shown = mobile ? "GT4 R-Spec" : "the data folder";
            saves_view_.shown = std::move(shown);
        }
        PageRow& saves = rows_.action("Save folder", saves_view_.shown, "choose another", [this, a] { choose_save_folder(*a); });
        if (chosen) saves.other = [this, a] { use_save_folder(*a, ""); }, saves.other_hint = "the data folder";
        if (chosen && !saves_view_.reachable) {
            rows_.info("The folder can't be reached", "").bad = true;
            for (const std::string& line : Ui::wrap("It is gone, its drive or memory card is out, or the game no longer has access to it. Choose it again, or go back to the data folder.", 560))
                rows_.info(line, "");
        }
        if (!picked && (!mobile || !chosen)) rows_.action("Open the save folder", "", mobile ? "in the Files app" : "open it", [this, a] { show(*a, a->save_dir()); });
    }

    void choose_save_folder(App& app) {
        if (save_picking_ || music_picking_ || pack_picking_) return;
        if (app.scripted()) { // (a scripted run's answer: GT4R_DIALOG)
            if (const char* path = SDL_getenv("GT4R_DIALOG")) use_save_folder(app, path);
            return;
        }
        if (!gt3r::platform::start_folder_pick(app.window(), app.save_dir_chosen() ? app.save_dir() : std::string(), gt3r::platform::FolderUse::Saves))
            return say("A folder picker could not be shown", true);
        save_picking_ = true;
    }

    void poll_save_pick(App& app) {
        if (!save_picking_) return;
        const std::optional<gt3r::platform::FolderAnswer> answer = gt3r::platform::take_folder_pick();
        if (!answer) return;
        save_picking_ = false;
        using Kind = gt3r::platform::FolderAnswer::Kind;
        switch (answer->kind) {
        case Kind::Picked: use_save_folder(app, answer->path); break;
        case Kind::Cancelled: break;
        case Kind::NotKept: say("That folder's app doesn't let the game keep using it: choose another", true); break;
        default: say("A folder picker could not be shown", true); break;
        }
    }

    void use_save_folder(App& app, const std::string& path) {
        bool its_own = false;
        const std::string why = app.set_save_dir(path, &its_own);
        if (!why.empty()) return say(why, true);
        saves_view_.folder.clear(); // (shown again)
        std::string where = app.save_dir_chosen() ? app.save_dir() : std::string("the data folder");
        if (gt3r::platform::is_document_tree_path(where)) where = "the folder chosen";
        say((its_own ? "The games already there are used: " : "Games, replays and photos are kept there now: ") + where);
    }

    void show(App& app, const std::string& path) {
        if (app.scripted()) return say("(not opened in a scripted run) " + path);
        if (!gt3r::platform::open_user_folder(path, app.data_dir())) say("It could not be opened: " + path, true);
    }

    void copy_logs(const std::string& now, const std::string& before) {
        std::string text;
        for (const std::string& p : {before, now})
            if (const auto b = gt3r::read_host_file(p)) text += "--- " + fs::path(p).filename().string() + "\n" + std::string(b->begin(), b->end()) + "\n";
        // (the clipboard of a scripted run is left alone)
        if (scripted_ || SDL_SetClipboardText(text.c_str())) say("Copied (" + std::to_string(text.size() / 1024 + 1) + " KB).");
        else say(std::string("Not copied: ") + SDL_GetError(), true);
    }

    // --- Mods ---

    // A mod's courses, a reverse one with its forward course (as the course pages list them).
    static std::vector<const db::SpecDb::ModCourse*> mod_courses(App& app, const gt3r::ModInfo& m) {
        std::vector<const db::SpecDb::ModCourse*> out;
        db::SpecDb* sdb = m.active() ? app.db() : nullptr;
        if (!sdb || sdb->prologue()) return out;
        for (const db::SpecDb::ModCourse& c : sdb->mod_courses())
            if (c.mod == m.id && !(c.loaded() && c.label.rfind("r_", 0) == 0 && sdb->mod_course(c.label.substr(2)))) out.push_back(&c);
        return out;
    }
    // Where the game lists a mod's course.
    static std::string course_place(App& app, const db::SpecDb::ModCourse& c) {
        if (!c.loaded()) return c.error;
        std::string page;
        try {
            page = CarCatalog::of(app)->course_page(c.label);
        } catch (const std::exception&) {
        }
        return page.empty() ? "Quick race, at the end" : page + ", at the end"; // (after the disc's own)
    }
    static std::string contents(App& app, const gt3r::ModInfo& m) {
        std::string out;
        const auto add = [&out](const std::string& s) { out += (out.empty() ? "" : ", ") + s; };
        if (const size_t n = mod_courses(app, m).size()) add(count_text(n, "course", "courses"));
        if (!m.files.empty()) add(count_text(m.files.size(), "file", "files"));
        if (!m.makers.empty()) add(count_text(m.makers.size(), "maker", "makers"));
        if (!m.cars.empty()) add(count_text(m.cars.size(), "car", "cars"));
        if (m.texture_count() != 0) add(count_text(m.texture_count(), "texture", "textures"));
        if (!m.shaders.empty()) add(count_text(m.shaders.size(), "shader pass", "shader passes"));
        const std::vector<race::ModHud>& huds = app.mod_huds();
        if (const auto n = std::count_if(huds.begin(), huds.end(), [&](const race::ModHud& h) { return h.mod == m.id; })) add(count_text(size_t(n), "race display", "race displays"));
        return out.empty() ? "nothing this game reads" : out;
    }

    void mods(App& app) {
        App* a = &app;
        rows_.action("Install a mod", gt3r::platform::is_mobile() ? ".zip" : ".zip, or drop it on the window", "choose the file", [this, a] { archive_.open_file(*a, kZipFilters, SDL_arraysize(kZipFilters)); });
        rows_.action("Mods folder", app.mods_dir(), "open it", [this, a] { show(*a, a->mods_dir()); });
        {
            const settings::Video v = app.video();
            rows_.choice("Texture packs", {"The game's own textures", "The mods' textures"}, v.texture_packs, [a](size_t i) {
                settings::Video n = a->video();
                n.texture_packs = i == 1;
                a->set_video(n);
            });
        }
        rows_.action("Save the game's textures", "for making a pack", "save them", [this, a] {
            question_.ask("Save the game's textures?", {"Every car's, course's and figure's texture as a PNG picture: a few minutes and about a gigabyte, into", Ui::elide(dump_dir(*a), 340)}, "Save", "Cancel",
                          [this, a] { dump_.start(*a, dump_dir(*a)); });
        });
        rows_.action("Add a PCSX2 texture pack", "folder or ZIP", "choose a source", [this, a] {
            if (pack_picking_ || save_picking_ || job_ || dump_.running()) return;
            PageQuestion::Question q;
            q.title = "PCSX2 Texture Pack", q.yes = "ZIP", q.other = "Folder", q.no = "Cancel";
            q.lines = {"Choose a folder to use it in place, or a ZIP to unpack into Mods."};
            q.on_yes = [this, a] { archive_.open_file(*a, kZipFilters, SDL_arraysize(kZipFilters)); };
            q.on_other = [this, a] {
                if (a->scripted()) {
                    if (const char* path = SDL_getenv("GT4R_DIALOG")) register_pack(*a, path);
                    return;
                }
                pack_picking_ = gt3r::platform::start_folder_pick(a->window(), "", gt3r::platform::FolderUse::Saves);
                if (!pack_picking_) say("A folder picker could not be shown.", true);
            };
            question_.ask(std::move(q));
        });
        if (!app.vfs() || app.vfs()->mods().empty()) return;
        rows_.heading("The upper one wins where two change the same file");
        for (const settings::ModPlace& place : places(app))
            for (const gt3r::ModInfo& m : app.vfs()->mods())
                if (m.id == place.id) {
                    PageRow& r = rows_.choice(m.version.empty() ? m.name : m.name + "  " + m.version, {"Not used", "Used"}, m.enabled, [a, id = m.id](size_t i) { a->set_mod_enabled(id, i == 1); });
                    r.value = (m.for_disc ? r.value : "For another disc") + "   " + contents(app, m);
                    r.enabled = true;
                    if (!m.for_disc) r.change = nullptr;
                    r.press = [this, id = m.id] { mod_ = id, message_.clear(), list_row_ = rows_.selected, list_first_ = rows_.scroll.first, rows_.selected = 0, rows_.scroll.first = 0; }, r.press_hint = "open";
                    r.other = [this, a, id = m.id] { ask_remove(*a, id); }, r.other_hint = "remove";
                }
    }

    static std::vector<settings::ModPlace> places(App& app) {
        std::vector<settings::ModPlace> out;
        for (const gt3r::ModInfo& m : app.vfs()->mods()) out.push_back({m.id, m.priority});
        settings::sort_places(out);
        return out;
    }

    const gt3r::ModInfo* find(App& app, const std::string& id) const {
        if (app.vfs())
            for (const gt3r::ModInfo& m : app.vfs()->mods())
                if (m.id == id) return &m;
        return nullptr;
    }

    // One mod's page.
    void mod(App& app) {
        App* a = &app;
        const gt3r::ModInfo* m = find(app, mod_);
        if (!m) {
            mod_.clear();
            return mods(app);
        }
        page_title_ = m->name;
        rows_.heading(m->version.empty() ? m->name : m->name + "  " + m->version);
        const std::string id = m->id;
        if (m->for_disc) rows_.choice("In the game", {"Not used", "Used"}, m->enabled, [a, id](size_t i) { a->set_mod_enabled(id, i == 1); });
        else {
            std::string discs;
            for (const std::string& d : m->discs) discs += (discs.empty() ? "" : ", ") + d;
            rows_.info("For the discs", discs);
        }
        const std::vector<settings::ModPlace> all = places(app);
        size_t at = 0;
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].id == id) at = i;
        if (at > 0) rows_.action("Move up", "over " + name_of(app, all[at - 1].id), "move", [this, a, all, at] { reorder(*a, all, at, -1); });
        if (at + 1 < all.size()) rows_.action("Move down", "under " + name_of(app, all[at + 1].id), "move", [this, a, all, at] { reorder(*a, all, at, 1); });
        rows_.action("Its folder", m->root, "open it", [this, a, root = m->root] { show(*a, root); });
        rows_.action("Remove", "", "remove it", [this, a, id] { ask_remove(*a, id); });
        rows_.info("Holds", contents(app, *m));
        if (!m->author.empty()) rows_.info("By", m->author);
        for (const std::string& line : Ui::wrap(m->description, 560)) rows_.info(line, "");
        mod_shader_errors(app, *m);
        mod_huds(app, *m);
        mod_makers(app, *m);
        mod_cars(app, *m);
        if (const std::vector<const db::SpecDb::ModCourse*> courses = mod_courses(app, *m); !courses.empty()) {
            rows_.heading(courses.size() == 1 ? "Its course" : "Its courses");
            for (const db::SpecDb::ModCourse* c : courses) rows_.info(c->name.empty() ? c->label : c->name, course_place(app, *c)).bad = !c->loaded();
        }
        mod_events(app, *m);
        if (!m->liveries.empty())
            rows_.info("Liveries", count_text(m->liveries.size(), "livery", "liveries") + ", on the color page when you buy the car");
    }
    // A mod's shader passes that are not drawn (the engine's render/mod_shaders.h), each with the first of the compiler's
    // messages (all of them in the log).
    void mod_shader_errors(App& app, const gt3r::ModInfo& m) {
        gt3r::render::ModShaders* shaders = app.gpu() ? app.gpu()->mod_shaders() : nullptr;
        if (!shaders || !m.active()) return;
        for (const gt3r::render::ModShaders::Error& e : shaders->errors()) {
            if (std::find(m.shaders.begin(), m.shaders.end(), e.path) == m.shaders.end()) continue;
            const size_t slash = e.path.find_last_of("/\\");
            rows_.info((slash == std::string::npos ? e.path : e.path.substr(slash + 1)) + " is not drawn", e.message.substr(0, e.message.find('\n')));
        }
    }
    // A mod's events (formats/db/mod_events.h): each one's title and hall, or why it is not in the game, and what of its file
    // this game does otherwise or leaves out.
    void mod_events(App& app, const gt3r::ModInfo& m) {
        if (m.events.empty()) return;
        rows_.heading("Its events");
        db::SpecDb* sdb = m.active() ? app.db() : nullptr;
        if (!sdb) {
            rows_.info(count_text(m.events.size(), "event", "events"), m.active() ? "the disc's car database is not read" : "not used");
            return;
        }
        if (sdb->prologue()) {
            rows_.info(count_text(m.events.size(), "event", "events"), "Gran Turismo 4 Prologue takes no mod events");
            return;
        }
        const db::ModEvents& events = sdb->mod_events();
        // A dealer's maker as the disc names it ("Ford"), for a one-make event's line.
        std::map<std::string, std::string> makers;
        try {
            for (const auto& car : CarCatalog::of(app)->cars())
                if (!car.maker_key.empty() && !car.maker.empty()) makers.emplace(car.maker_key, car.maker);
        } catch (const std::exception&) {
        }
        for (const db::ModEventStatus& e : events.statuses()) {
            if (e.mod != m.id) continue;
            const db::ModEventSeries* s = e.loaded() ? events.series_of(e.series + "_0000") : nullptr;
            std::string name = s ? s->title : e.file.substr(e.file.find_last_of("/\\") + 1);
            std::string where = e.error;
            if (s) {
                const auto maker = makers.find(db::mod_event_dealer(s->league));
                where = db::mod_event_destination(s->league, maker != makers.end() ? maker->second : std::string()) + ", " +
                        count_text(s->races.size(), "race", "races");
            }
            rows_.info(name, e.loaded() && !e.warnings.empty() ? where + "; " + e.warnings.front() : where);
            if (e.loaded())
                for (size_t i = 1; i < e.warnings.size() && i < 6; ++i) rows_.info("", e.warnings[i]);
        }
    }
    // A mod's HUDs (race/mod_hud.h): each one's name and what of its file is not drawn.
    void mod_huds(App& app, const gt3r::ModInfo& m) {
        if (!m.active()) return;
        bool any = false;
        for (const race::ModHud& h : app.mod_huds()) {
            if (h.mod != m.id) continue;
            if (!std::exchange(any, true)) rows_.heading("Its race displays");
            rows_.info(h.layout.name, !h.loaded() ? h.error : h.warnings.empty() ? "under Display > Race display" : h.warnings.front());
            if (h.loaded())
                for (size_t i = 1; i < h.warnings.size() && i < 8; ++i) rows_.info("", h.warnings[i]);
        }
    }
    // A mod's makers (formats/db/mod_makers.h): each one's name, or why it is not in the game.
    void mod_makers(App& app, const gt3r::ModInfo& m) {
        if (m.makers.empty()) return;
        rows_.heading("Its makers");
        db::SpecDb* sdb = m.active() ? app.db() : nullptr;
        if (!sdb) {
            rows_.info(count_text(m.makers.size(), "maker", "makers"), m.active() ? "the disc's car database is not read" : "not used");
            return;
        }
        if (sdb->prologue()) {
            rows_.info(count_text(m.makers.size(), "maker", "makers"), "Gran Turismo 4 Prologue takes no mod makers");
            return;
        }
        for (const db::ModMakers::Status& s : sdb->mod_makers().statuses()) {
            if (s.mod != m.id) continue;
            const db::ModMakerDef* def = s.error.empty() ? sdb->mod_makers().by_key(s.key) : nullptr;
            const bool replaced = s.error.empty() && def && def->file != s.file; // (a later mod's file of the same key)
            rows_.info(s.name.empty() ? s.key : s.name, !s.error.empty() ? s.error : replaced ? "replaced by " + def->mod + "'s" : s.warnings.empty() ? "in the game" : "in the game; " + s.warnings.front());
            if (s.error.empty())
                for (size_t i = 1; i < s.warnings.size() && i < 4; ++i) rows_.info("", s.warnings[i]);
        }
    }
    // A mod's cars (formats/db/mod_cars.h): each one's name, or why it is not in the game.
    void mod_cars(App& app, const gt3r::ModInfo& m) {
        if (m.cars.empty()) return;
        rows_.heading("Its cars");
        db::SpecDb* sdb = m.active() ? app.db() : nullptr;
        if (!sdb) {
            rows_.info(count_text(m.cars.size(), "car", "cars"), m.active() ? "the disc's car database is not read" : "not used");
            return;
        }
        if (sdb->prologue()) {
            rows_.info(count_text(m.cars.size(), "car", "cars"), "Gran Turismo 4 Prologue takes no mod cars");
            return;
        }
        for (const db::ModCarStatus& c : sdb->mod_cars().statuses()) {
            if (c.mod != m.id) continue;
            rows_.info(c.name.empty() ? c.label : c.name, c.loaded() ? (c.warnings.empty() ? "in the game" : "in the game; " + c.warnings.front()) : c.error);
            if (c.loaded())
                for (size_t i = 1; i < c.warnings.size() && i < 4; ++i) rows_.info("", c.warnings[i]);
        }
    }

    std::string name_of(App& app, const std::string& id) const {
        const gt3r::ModInfo* m = find(app, id);
        return m ? m->name : id;
    }

    void reorder(App& app, const std::vector<settings::ModPlace>& all, size_t at, int direction) {
        for (const settings::ModPlace& p : settings::move_mod(all, at, direction)) {
            const std::string path = app.mods_dir() + "/" + p.id + "/mod.ini";
            const std::optional<Bytes> was = gt3r::read_host_file(path);
            const std::string text = settings::with_priority(was ? std::string_view(reinterpret_cast<const char*>(was->data()), was->size()) : std::string_view(), p.priority);
            if (!gt3r::write_host_file(path, gt3r::ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()))) return say("It could not be written: " + path, true);
        }
        app.rescan_mods();
    }

    void ask_remove(App& app, const std::string& id) {
        App* a = &app;
        const gt3r::ModInfo* m = find(app, id);
        if (!m) return;
        question_.ask("Remove " + m->name + "?", {"Its folder and everything in it is deleted:", Ui::elide(m->root, 340)}, "Remove", "Keep", [this, a, id] {
            std::string error;
            a->course_ahead().forget(); // (it may be reading the mod's files)
            if (gt3r::remove_mod_folder(a->mods_dir(), id, &error)) say("Removed.");
            else say(error, true);
            mod_.clear();
            a->rescan_mods();
        });
    }

    void install(App& app, const std::string& path) {
        if (job_ || dump_.running()) return;
        page_ = kMods, mod_.clear(), on_tabs_ = false;
        say("");
        job_ = std::make_unique<InstallJob>(path, app.mods_dir(), app.data_dir() + "mods-staging");
    }

    void register_pack(App& app, const std::string& picked) {
        if (job_ || dump_.running() || !app.disc() || !app.vfs()) return;
        std::string error;
        const auto serial = gt3r::texture_pack::pcsx2_serial(app.disc()->info().serial);
        const auto id = gt3r::texture_pack::register_pcsx2_pack(app.mods_dir(), picked, serial, error);
        if (id.empty()) return say(error, true);
        app.config().set(app.vfs()->mods_section(), id, "on");
        app.save_config();
        app.rescan_mods();
        say("Texture pack added.");
    }

    static std::string dump_dir(App& app) { return app.data_dir() + "textures/" + app.disc()->info().key; }

    void poll(App& app) {
        std::string path, error;
        if (archive_.take(path, error)) {
            if (!error.empty()) say(error, true);
            else if (!path.empty()) install(app, path);
        }
        if (pack_picking_) {
            if (const auto answer = gt3r::platform::take_folder_pick()) {
                pack_picking_ = false;
                using Kind = gt3r::platform::FolderAnswer::Kind;
                if (answer->kind == Kind::Picked) register_pack(app, answer->path);
                else if (answer->kind != Kind::Cancelled) say("Could not keep access to the selected folder.", true);
            }
        }
        if (dump_.finished()) {
            std::string message = dump_.message();
            const bool ok = dump_.ok();
            dump_.close(app);
            say(message, !ok);
        }
        if (!job_) return;
        switch (job_->stage()) {
        case InstallJob::Stage::Planned: {
            if (question_.open() || asked_) break;
            const gt3r::ModArchivePlan& plan = job_->plan();
            bool replaces = false;
            std::vector<std::string> lines;
            for (const gt3r::ArchiveMod& m : plan.mods) {
                replaces = replaces || m.replaces;
                if (lines.size() < 6) lines.push_back(m.name + (m.version.empty() ? "" : " " + m.version) + (m.replaces ? "  (replaces " + (m.installed_version.empty() ? std::string("the one there") : m.installed_version) + ")" : ""));
            }
            if (!replaces) {
                job_->install();
                break;
            }
            asked_ = true;
            question_.ask("Replace what is installed?", lines, "Replace", "Cancel", [this] { job_->install(), asked_ = false; });
            break;
        }
        case InstallJob::Stage::Done: {
            std::string names;
            for (const gt3r::ArchiveMod& m : job_->plan().mods) names += (names.empty() ? "" : ", ") + m.name;
            job_.reset();
            app.rescan_mods();
            say("Installed: " + names);
            break;
        }
        case InstallJob::Stage::Failed:
            say("Not installed: " + job_->error(), true);
            job_.reset();
            break;
        default: break;
        }
        if (job_ && asked_ && !question_.open() && job_->stage() == InstallJob::Stage::Planned) job_.reset(), asked_ = false; // (cancelled)
    }

    // ---- Opsi 2: GT7 Dark Glass Split-Deck UI & Input ----

    struct Gt7RowPlace {
        UiRect card, back, fwd, track;
        int index = -1;
    };

    struct ProfileTile {
        std::string label;
        std::string value;
    };

    static float gt7_row_span(const PageRow& r, bool first_row) {
        if (r.kind == PageRow::Kind::Heading) return first_row ? 15.0f : 20.0f;
        return 27.5f; // 24.0f card + 3.5f gap
    }

    static float gt7_row_card_h(const PageRow& r) {
        return r.kind == PageRow::Kind::Heading ? 14.0f : 24.0f;
    }

    void gt7_ensure_selection_valid() {
        const int n = int(rows_.rows.size());
        if (n <= 0) {
            rows_.selected = -1;
            return;
        }
        rows_.selected = std::min(rows_.selected, n - 1);
        if (rows_.selected < 0 || !rows_.rows[size_t(rows_.selected)].selectable()) {
            const int was = std::max(0, rows_.selected);
            rows_.selected = -1;
            for (int i = was; i < n && rows_.selected < 0; ++i)
                if (rows_.rows[size_t(i)].selectable()) rows_.selected = i;
            for (int i = std::min(was, n) - 1; i >= 0 && rows_.selected < 0; --i)
                if (rows_.rows[size_t(i)].selectable()) rows_.selected = i;
        }
    }

    void gt7_move_selection(int dir) {
        const int n = int(rows_.rows.size());
        for (int i = rows_.selected + dir; i >= 0 && i < n; i += dir) {
            if (rows_.rows[size_t(i)].selectable()) {
                rows_.selected = i;
                return;
            }
        }
    }

    void gt7_scroll_to_selected() {
        if (rows_.selected < 0 || rows_.selected >= int(rows_.rows.size()) || gt7_list_rect_.h <= 1.0f) return;
        // Keep top headings visible when on the first selectable row
        bool is_first_sel = true;
        for (int i = 0; i < rows_.selected; ++i)
            if (rows_.rows[size_t(i)].selectable()) is_first_sel = false;
        if (is_first_sel) {
            gt7_scroll_target_ = 0.0f;
            return;
        }
        float y = 0.0f;
        for (int i = 0; i < rows_.selected; ++i) y += gt7_row_span(rows_.rows[size_t(i)], i == 0);
        const float h = gt7_row_card_h(rows_.rows[size_t(rows_.selected)]);
        const float pad = 16.0f;
        if (y - pad < gt7_scroll_target_) gt7_scroll_target_ = std::max(0.0f, y - pad);
        else if (y + h + pad > gt7_scroll_target_ + gt7_list_rect_.h)
            gt7_scroll_target_ = std::min(gt7_scroll_max_, y + h + pad - gt7_list_rect_.h);
    }

    static std::string gt7_inspector_help(const PageRow& r) {
        if (!r.help.empty()) return r.help;
        if (r.label == "Menu style")
            return dspec::tr("Switch between GT4 D-Spec 7's native HD GT7 Dark Glass theme and Classic GT4 menus.",
                             "Beralih antara tema HD GT7 Dark Glass khas GT4 D-Spec 7 dan menu Classic GT4.");
        if (r.label == "Language")
            return dspec::tr("Changes interface language across GT4 D-Spec 7 native menus and settings immediately.",
                             "Mengubah bahasa antarmuka di seluruh menu native dan pengaturan GT4 D-Spec 7 secara instan.");
        if (r.label == "AI tire grip")
            return dspec::tr("Replaces GT4 Arcade's hidden +20% AI tire grip bonus. 0% Fair gives equal tire grip to player and AI.",
                             "Mengganti bonus grip ban AI +20% bawaan GT4 Arcade. 0% Fair menyamakan grip ban pemain dan AI.");
        if (r.label == "AI pace")
            return dspec::tr("Scales offline AI throttle, braking, and cornering pace from 75% (Easy) to 110% (Alien).",
                             "Mengatur kecepatan gas, rem, dan tikungan AI offline dari 75% (Mudah) hingga 110% (Alien).");
        if (r.label == "Disc")
            return dspec::tr("Active Gran Turismo 4 disc image currently mounted by the engine.",
                             "Image disc Gran Turismo 4 yang sedang aktif digunakan oleh engine.");
        if (r.label == "Version" || r.label == "Made by" || r.label == "This version" || r.label == "Based on" || r.label == "Project page")
            return dspec::tr("GT4 D-Spec 7 offline Android build information and repository links.",
                             "Informasi build GT4 D-Spec 7 Android offline serta tautan repositori.");
        if (r.kind == PageRow::Kind::Choice)
            return dspec::tr("Use Left/Right or tap the arrows to cycle this option.",
                             "Gunakan Kiri/Kanan atau ketuk panah untuk mengganti opsi ini.");
        if (r.kind == PageRow::Kind::Slider)
            return dspec::tr("Drag the slider bar or use Left/Right to fine-tune this value.",
                             "Geser bilah slider atau gunakan Kiri/Kanan untuk menyetel nilai ini.");
        if (r.kind == PageRow::Kind::Action)
            return dspec::tr("Press Select or tap this row to open or run this action.",
                             "Tekan Pilih atau ketuk baris ini untuk membuka atau menjalankan aksi.");
        return dspec::tr("Read-only system status reported directly by the engine.",
                         "Status sistem hanya-baca yang dilaporkan langsung oleh engine.");
    }

    void gt7_profile_cards(App& app, std::string& heading, std::array<ProfileTile, 4>& tiles) const {
        const auto active_mods_count = [&]() {
            int active = 0;
            if (app.vfs())
                for (const auto& m : app.vfs()->mods())
                    if (m.active()) ++active;
            return active;
        };
        switch (page_) {
        case kDisplay: {
            heading = dspec::tr("CURRENT DISPLAY PROFILE", "PROFIL TAMPILAN SAAT INI");
            const settings::Video v = app.video();
            const std::string fps_s = v.frame_rate_target == gt3r::render::FrameRateTarget::Unlimited
                ? std::string(dspec::tr("UNLIM", "BEBAS"))
                : std::string(gt3r::render::frame_rate_word(v.frame_rate_target));
            const std::string scale_s = v.render_scale.has_value()
                ? (std::to_string(int(std::lround(*v.render_scale * 100.0f))) + "%")
                : std::string("AUTO");
            tiles = {{
                {dspec::tr("THEME", "TEMA"), dspec::gt7_theme() ? "GT7 DARK" : "CLASSIC"},
                {"FPS", fps_s},
                {dspec::tr("SCALE", "SKALA"), scale_s},
                {"VSYNC", v.vsync ? dspec::tr("NO TEAR", "HALUS") : dspec::tr("LOW DELAY", "RESPONSIF")},
            }};
            break;
        }
        case kAudio: {
            heading = dspec::tr("CURRENT AUDIO PROFILE", "PROFIL AUDIO SAAT INI");
            const App::Sound s = app.sound_settings();
            const char* interp = s.interpolation == 0 ? "PS2" : s.interpolation == 1 ? "CUBIC" : "SINC";
            tiles = {{
                {dspec::tr("MUSIC", "MUSIK"), std::to_string(int(std::lround(s.music * 100.0f))) + "%"},
                {dspec::tr("EFFECTS", "EFEK"), std::to_string(int(std::lround(s.effects * 100.0f))) + "%"},
                {dspec::tr("VOICES", "SUARA"), std::to_string(s.voices)},
                {"INTERP", interp},
            }};
            break;
        }
        case kControls: {
            heading = dspec::tr("CURRENT CONTROLS PROFILE", "PROFIL KONTROL SAAT INI");
            const gt3r::TouchConfig tc = app.touch_config();
            const char* steer = tc.steering == gt3r::TouchConfig::Steering::Tilt ? "TILT"
                              : tc.steering == gt3r::TouchConfig::Steering::Buttons ? "BUTTONS" : "DRAG";
            std::string p1 = app.input().device_name(0);
            if (app.touch_ui() && p1 == "Keyboard") p1 = "TOUCH";
            tiles = {{
                {"PLAYER 1", dspec::to_upper_utf8(p1)},
                {dspec::tr("STEER", "KEMUDI"), steer},
                {dspec::tr("OPACITY", "OPASITAS"), std::to_string(int(std::lround(tc.opacity * 100.0f))) + "%"},
                {dspec::tr("SIZE", "UKURAN"), std::to_string(int(std::lround(tc.size * 100.0f))) + "%"},
            }};
            break;
        }
        case kViews: {
            heading = dspec::tr("CURRENT CAMERA PROFILE", "PROFIL KAMERA SAAT INI");
            const auto cams = gt3r::race::load_custom_cameras(app.config());
            const std::string views_v = gt3r::to_lower(app.config().get("cameras", "race_views").value_or("original"));
            const std::string blur_v = gt3r::to_lower(app.config().get("video", "replay_trail").value_or("on"));
            const std::string dof_v = gt3r::to_lower(app.config().get("video", "depth_of_field").value_or("high"));
            tiles = {{
                {dspec::tr("VIEWS", "KAMERA"), views_v == "all" ? "ALL" : "ORIG"},
                {dspec::tr("CUSTOM", "KUSTOM"), std::to_string(cams.size())},
                {"BLUR", blur_v == "off" ? "OFF" : blur_v == "trail" ? "TRAIL" : "SHUTTER"},
                {"DOF", dspec::to_upper_utf8(dof_v)},
            }};
            break;
        }
        case kDisc: {
            heading = dspec::tr("SYSTEM & AI PROFILE", "PROFIL SISTEM & AI");
            const std::string gk = offline_ai::grip_key(app.config());
            const std::string grip_s = gk == "0" ? "0% FAIR" : gk == "default" ? "+20% GT4" : (gk + "%");
            const std::string pace_s = std::to_string(offline_ai::pace_percent(app.config())) + "%";
            const std::string start_s = app.config().get("game", "start").value_or("game") == "hub" ? "HUB" : "GAME";
            tiles = {{
                {"AI GRIP", grip_s},
                {"AI PACE", pace_s},
                {dspec::tr("START IN", "MULAI DI"), start_s},
                {dspec::tr("BUILD", "VERSI"), GT4R_VERSION},
            }};
            break;
        }
        case kMods: {
            heading = dspec::tr("MOD MANAGER STATUS", "STATUS MANAJER MOD");
            const int active = active_mods_count();
            const int total = app.vfs() ? int(app.vfs()->mods().size()) : 0;
            tiles = {{
                {dspec::tr("ACTIVE", "AKTIF"), std::to_string(active)},
                {"TOTAL", std::to_string(total)},
                {dspec::tr("TEXTURES", "TEKSTUR"), app.video().texture_packs ? "MODS" : "ORIG"},
                {dspec::tr("PRIORITY", "PRIORITAS"), dspec::tr("TOP WINS", "ATAS MENANG")},
            }};
            break;
        }
        default: {
            heading = dspec::tr("LEADERBOARD STATUS", "STATUS PAPAN SKOR");
            tiles = {{
                {"DISC", (app.disc() && app.disc()->info().specii) ? "SPEC II" : "GT4"},
                {dspec::tr("UPLOAD", "UNGGAH"), Scoreboard::enabled(app) ? "ON" : "OFF"},
                {dspec::tr("ACTIVE MODS", "MOD AKTIF"), std::to_string(active_mods_count())},
                {dspec::tr("BUILD", "VERSI"), GT4R_VERSION},
            }};
            break;
        }
        }
    }

    void update_gt7_split_deck(App& app, double dt, const MenuInput& m) {
        gt7_ensure_selection_valid();

        // Smooth scroll interpolation
        if (gt7_scroll_max_ > 0.0f) {
            gt7_scroll_target_ = std::clamp(gt7_scroll_target_, 0.0f, gt7_scroll_max_);
            const float diff = gt7_scroll_target_ - gt7_scroll_y_;
            if (std::fabs(diff) < 0.25f) gt7_scroll_y_ = gt7_scroll_target_;
            else gt7_scroll_y_ += diff * std::min(1.0f, float(dt) * 16.0f);
        } else {
            gt7_scroll_y_ = gt7_scroll_target_ = 0.0f;
        }

        const bool sub = sub_page();
        const auto play_sfx = [&](const char* name) {
            if (audio::AppSound* s = app.sound()) s->menu().play(name);
        };
        const auto activate_selected = [&]() {
            if (rows_.selected < 0 || rows_.selected >= int(rows_.rows.size())) return;
            PageRow& r = rows_.rows[size_t(rows_.selected)];
            if (!r.selectable()) return;
            if (r.press) {
                play_sfx("ok");
                r.press();
            } else if (r.change) {
                play_sfx("cursor");
                r.change(1);
            }
        };

        // 1. Pointer / Touch interactions
        for (const Pointer& a : app.pointer()) {
            if (a.kind == Pointer::Kind::Drag) {
                // Active slider drag
                if (gt7_drag_slider_ >= 0 && gt7_drag_slider_ < int(rows_.rows.size())) {
                    PageRow& sr = rows_.rows[size_t(gt7_drag_slider_)];
                    if (sr.slide && gt7_drag_track_.w > 1.0f)
                        sr.slide((a.x - gt7_drag_track_.x) / gt7_drag_track_.w);
                    continue;
                }
                // Check if drag started on a slider track
                if (!gt7_drag_list_) {
                    for (const Gt7RowPlace& p : gt7_places_) {
                        if (p.track.w > 1.0f && p.index >= 0 && p.index < int(rows_.rows.size()) && p.track.contains(a.sx, a.sy)) {
                            PageRow& sr = rows_.rows[size_t(p.index)];
                            if (sr.selectable() && sr.slide) {
                                rows_.selected = p.index;
                                gt7_last_sel_ = p.index;
                                on_tabs_ = false;
                                gt7_drag_slider_ = p.index;
                                gt7_drag_track_ = p.track;
                                sr.slide((a.x - p.track.x) / p.track.w);
                                break;
                            }
                        }
                    }
                    if (gt7_drag_slider_ >= 0) continue;
                }
                // Smooth touch/mouse drag scroll inside left panel
                if (gt7_list_rect_.w > 0.0f && gt7_list_rect_.contains(a.sx, a.sy) && gt7_scroll_max_ > 0.5f) {
                    gt7_drag_list_ = true;
                    if (gt7_drag_last_y_ >= 0.0f) {
                        const float dy = a.y - gt7_drag_last_y_;
                        if (std::fabs(dy) > 0.15f) {
                            gt7_scroll_target_ = std::clamp(gt7_scroll_target_ - dy, 0.0f, gt7_scroll_max_);
                            gt7_scroll_y_ = gt7_scroll_target_;
                        }
                    }
                    gt7_drag_last_y_ = a.y;
                }
                continue;
            }
            if (a.kind == Pointer::Kind::DragEnd) {
                gt7_drag_slider_ = -1;
                gt7_drag_list_ = false;
                gt7_drag_last_y_ = -1.0f;
                continue;
            }
            if (a.kind == Pointer::Kind::Wheel && gt7_list_rect_.contains(a.x, a.y) && gt7_scroll_max_ > 0.5f) {
                gt7_scroll_target_ = std::clamp(gt7_scroll_target_ - a.wheel * 34.0f, 0.0f, gt7_scroll_max_);
                continue;
            }
            if (a.kind == Pointer::Kind::Back) {
                play_sfx("cancel");
                back(app);
                return;
            }
            if (a.kind == Pointer::Kind::Hover && !a.finger) {
                if (gt7_list_rect_.contains(a.x, a.y)) {
                    for (const Gt7RowPlace& p : gt7_places_) {
                        if (p.card.contains(a.x, a.y) && p.index >= 0 && p.index < int(rows_.rows.size()) && rows_.rows[size_t(p.index)].selectable()) {
                            rows_.selected = p.index;
                            gt7_last_sel_ = p.index;
                            on_tabs_ = false;
                            break;
                        }
                    }
                }
                continue;
            }
            if (a.kind != Pointer::Kind::Click) continue;

            // Header pills: EN / ID toggle & N MODS shortcut
            if (gt7_lang_btn_.w > 0.0f && gt7_lang_btn_.contains(a.x, a.y)) {
                play_sfx("ok");
                dspec::set_language(app, !dspec::is_id());
                return;
            }
            if (gt7_mods_btn_.w > 0.0f && gt7_mods_btn_.contains(a.x, a.y)) {
                play_sfx("cursor");
                if (page_ == kMods && !mod_.empty()) {
                    mod_.clear();
                    rows_.selected = list_row_;
                    gt7_need_scroll_ = true;
                } else {
                    turn_to(app, kMods);
                }
                return;
            }

            // Tab rail / Sub-page back button
            if (sub) {
                if (gt7_sub_back_btn_.w > 0.0f && gt7_sub_back_btn_.contains(a.x, a.y)) {
                    play_sfx("cancel");
                    back(app);
                    return;
                }
            } else {
                if (gt7_l1_btn_.w > 0.0f && gt7_l1_btn_.contains(a.x, a.y)) {
                    play_sfx("cursor");
                    turn_to(app, (page_ + tab_count_ - 1) % tab_count_);
                    return;
                }
                if (gt7_r1_btn_.w > 0.0f && gt7_r1_btn_.contains(a.x, a.y)) {
                    play_sfx("cursor");
                    turn_to(app, (page_ + 1) % tab_count_);
                    return;
                }
                for (int i = 0; i < tab_count_; ++i) {
                    if (tabs_[i].w > 0.0f && tabs_[i].contains(a.x, a.y)) {
                        play_sfx("cursor");
                        turn_to(app, i);
                        return;
                    }
                }
            }

            // Bottom dock clickable prompts
            if (gt7_foot_back_btn_.w > 0.0f && gt7_foot_back_btn_.contains(a.x, a.y)) {
                play_sfx("cancel");
                back(app);
                return;
            }
            if (gt7_foot_sel_btn_.w > 0.0f && gt7_foot_sel_btn_.contains(a.x, a.y)) {
                on_tabs_ = false;
                activate_selected();
                return;
            }
            if (gt7_foot_opt_btn_.w > 0.0f && gt7_foot_opt_btn_.contains(a.x, a.y)) {
                if (rows_.selected >= 0 && rows_.selected < int(rows_.rows.size())) {
                    PageRow& r = rows_.rows[size_t(rows_.selected)];
                    if (r.selectable() && r.other) {
                        play_sfx("ok");
                        r.other();
                        return;
                    }
                }
            }

            // Row clicks inside clipped list viewport
            if (gt7_list_rect_.contains(a.x, a.y)) {
                for (const Gt7RowPlace& p : gt7_places_) {
                    if (!p.card.contains(a.x, a.y) || p.index < 0 || p.index >= int(rows_.rows.size())) continue;
                    PageRow& r = rows_.rows[size_t(p.index)];
                    if (!r.selectable()) break;
                    const bool was_sel = (!on_tabs_ && rows_.selected == p.index);
                    rows_.selected = p.index;
                    gt7_last_sel_ = p.index;
                    on_tabs_ = false;
                    if (p.back.w > 0.0f && p.back.contains(a.x, a.y) && r.change) {
                        play_sfx("cursor");
                        r.change(-1);
                        return;
                    }
                    if (p.fwd.w > 0.0f && p.fwd.contains(a.x, a.y) && r.change) {
                        play_sfx("cursor");
                        r.change(1);
                        return;
                    }
                    if (p.track.w > 1.0f && p.track.contains(a.x, a.y) && r.slide) {
                        play_sfx("cursor");
                        r.slide((a.x - p.track.x) / p.track.w);
                        return;
                    }
                    if (!a.finger || was_sel || r.kind == PageRow::Kind::Action) {
                        activate_selected();
                        return;
                    }
                    play_sfx("cursor");
                    return;
                }
            }
        }

        // 2. Gamepad / Keyboard navigation
        if (m.pressed(PadButton::Triangle)) {
            play_sfx("cancel");
            back(app);
            return;
        }
        if (!sub && (m.pressed(PadButton::L1) || m.pressed(PadButton::R1))) {
            play_sfx("cursor");
            turn_to(app, (page_ + (m.pressed(PadButton::R1) ? 1 : tab_count_ - 1)) % tab_count_);
            return;
        }
        if (on_tabs_) {
            if (const int h = m.horizontal()) {
                play_sfx("cursor");
                turn_to(app, (page_ + h + tab_count_) % tab_count_, true);
                return;
            }
            if (m.vertical() > 0 || m.pressed(PadButton::Cross)) {
                play_sfx("cursor");
                on_tabs_ = false;
            }
            return;
        }
        if (const int v = m.vertical()) {
            const int before = rows_.selected;
            gt7_move_selection(v);
            if (rows_.selected == before && v < 0 && !sub) {
                play_sfx("cursor");
                on_tabs_ = true;
            } else if (rows_.selected != before) {
                play_sfx("cursor");
                gt7_need_scroll_ = true;
            }
        } else if (rows_.selected >= 0 && rows_.selected < int(rows_.rows.size())) {
            PageRow& r = rows_.rows[size_t(rows_.selected)];
            if (r.change && m.horizontal()) {
                play_sfx("cursor");
                r.change(m.horizontal());
            } else if (m.pressed(PadButton::Cross)) {
                activate_selected();
            } else if (r.other && m.pressed(PadButton::Square)) {
                play_sfx("ok");
                r.other();
            }
        }

        if (gt7_need_scroll_ || rows_.selected != gt7_last_sel_) {
            gt7_scroll_to_selected();
            gt7_last_sel_ = rows_.selected;
            gt7_need_scroll_ = false;
        }
    }

    void render_gt7_split_deck(App& app, Ui& ui) {
        gt7_ensure_selection_valid();
        SDL_Renderer* r = ui.renderer();
        const float W = ui.width(), H = ui.height();
        const UiRect& S = ui.safe();
        const bool sub = sub_page();

        gt7_places_.clear();
        gt7_lang_btn_ = {};
        gt7_mods_btn_ = {};
        gt7_l1_btn_ = {};
        gt7_r1_btn_ = {};
        gt7_sub_back_btn_ = {};
        gt7_foot_sel_btn_ = {};
        gt7_foot_opt_btn_ = {};
        gt7_foot_back_btn_ = {};
        for (UiRect& t : tabs_) t = {};

        // 1. Moody Paddock Garage Backdrop with light veil so overhead LEDs & concrete floor shine through frosted glass (Photo 5!)
        dspec::draw_paddock_backdrop(r, W, H, 26);

        // Outer margins (full-widescreen aware, respecting display cutout ui.safe())
        const float margin_x = std::max(14.0f, W * 0.022f);
        const float gx0 = S.x + margin_x;
        const float gx1 = S.right() - margin_x;
        const float gw = std::max(320.0f, gx1 - gx0);

        // ------------------------------------------------------------------------
        // 2. Top Frosted-Glass Header Bar (Photos 1, 2, 4, 5)
        // ------------------------------------------------------------------------
        const UiRect hdr{gx0, 8.0f, gw, 30.0f};
        dspec::draw_aa_fill(r, hdr.x, hdr.y, hdr.w, hdr.h, 6.0f, Color{14, 18, 26, 138});
        dspec::draw_grad_v(r, hdr.x + 6.0f, hdr.y + 1.0f, hdr.w - 12.0f, 13.0f, Color{255, 255, 255, 22}, Color{255, 255, 255, 0});
        dspec::draw_aa_frame(r, hdr.x, hdr.y, hdr.w, hdr.h, 6.0f, false, Color{255, 255, 255, 62});

        // Left: Horizontal GT4 D-SPEC 7 motorsport badge + hairline divider + SETTINGS title
        const float badge_h = 22.5f;
        const float badge_x = hdr.x + 12.0f;
        const float badge_y = hdr.y + (hdr.h - badge_h) * 0.5f;
        const float badge_w = dspec::draw_settings_badge(r, badge_x, badge_y, badge_h);
        const float div_x = badge_x + (badge_w > 1.0f ? badge_w + 10.0f : 0.0f);
        if (badge_w > 1.0f) {
            ui.fill(div_x, hdr.y + 7.0f, 1.0f, hdr.h - 14.0f, Color{255, 255, 255, 66});
        }

        // Right clickable frosted status pills (Photo 4): [Globe EN / ID]  [Layers N MODS]
        int active_mods = 0;
        if (app.vfs())
            for (const auto& m : app.vfs()->mods())
                if (m.active()) ++active_mods;
        const std::string mods_txt = std::to_string(active_mods) + (dspec::is_id() ? " MOD" : " MODS");
        const std::string lang_txt = "EN / ID";
        constexpr float pill_h = 18.5f;
        const float pill_y = hdr.y + (hdr.h - pill_h) * 0.5f;
        constexpr float pill_ico = 11.0f;
        const float mods_tw = dspec::font_width(gt3r::FontFace::Title, 9.2f, mods_txt);
        const float mods_pw = std::max(62.0f, 10.0f + pill_ico + 5.0f + mods_tw + 10.0f);
        const float lang_tw = dspec::font_width(gt3r::FontFace::Title, 9.2f, lang_txt);
        const float lang_pw = std::max(60.0f, 10.0f + pill_ico + 5.0f + lang_tw + 10.0f);

        float pill_right = hdr.right() - 10.0f;
        gt7_mods_btn_ = {pill_right - mods_pw, pill_y, mods_pw, pill_h};
        pill_right = gt7_mods_btn_.x - 7.0f;
        gt7_lang_btn_ = {pill_right - lang_pw, pill_y, lang_pw, pill_h};

        const auto draw_header_pill = [&](const UiRect& pr, int col, int row, const std::string& label, bool highlight) {
            dspec::draw_aa_fill(r, pr.x, pr.y, pr.w, pr.h, pr.h * 0.5f,
                                highlight ? Color{44, 54, 70, 156} : Color{26, 32, 44, 118});
            dspec::draw_aa_frame(r, pr.x, pr.y, pr.w, pr.h, pr.h * 0.5f, false,
                                 highlight ? Color{255, 255, 255, 136} : Color{255, 255, 255, 76});
            const float cw = pill_ico + 5.0f + dspec::font_width(gt3r::FontFace::Title, 9.2f, label);
            const float cx = pr.x + (pr.w - cw) * 0.5f;
            dspec::draw_atlas_icon(r, col, row, SDL_FRect{cx, pr.y + (pr.h - pill_ico) * 0.5f, pill_ico, pill_ico},
                                   Color{236, 242, 252, 248});
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.2f, cx + pill_ico + 5.0f,
                             pr.y + (pr.h - dspec::font_cap(gt3r::FontFace::Title, 9.2f)) * 0.5f,
                             label, Color{246, 249, 255, 252});
            ui.touch_first(pr);
        };
        draw_header_pill(gt7_lang_btn_, 14, 3, lang_txt, false);
        draw_header_pill(gt7_mods_btn_, 12, 2, mods_txt, page_ == kMods);

        // Header title text (clipped safely before right pills)
        const float title_x = div_x + 10.0f;
        const float title_max_w = std::max(60.0f, gt7_lang_btn_.x - title_x - 12.0f);
        const std::string hdr_title = sub
            ? (dspec::to_upper_utf8(dspec::t("SETTINGS")) + "  >  " + dspec::to_upper_utf8(dspec::t(page_title_)))
            : dspec::to_upper_utf8(dspec::t("SETTINGS"));
        dspec::font_draw(ui, gt3r::FontFace::Title, 12.8f, title_x,
                         hdr.y + (hdr.h - dspec::font_cap(gt3r::FontFace::Title, 12.8f)) * 0.5f,
                         dspec::font_clip(gt3r::FontFace::Title, 12.8f, hdr_title, title_max_w),
                         Color{250, 252, 255, 255});

        // ------------------------------------------------------------------------
        // 3. Horizontal Category Tab Rail (Photos 1, 4, 5)
        // ------------------------------------------------------------------------
        const float rail_inset = 10.0f;
        const UiRect rail{gx0 + rail_inset, hdr.bottom() + 6.0f, gw - rail_inset * 2.0f, 23.0f};
        dspec::draw_aa_fill(r, rail.x, rail.y, rail.w, rail.h, 5.5f, Color{14, 18, 26, 136});
        dspec::draw_grad_v(r, rail.x + 6.0f, rail.y + 1.0f, rail.w - 12.0f, 9.0f, Color{255, 255, 255, 16}, Color{255, 255, 255, 0});
        dspec::draw_aa_frame(r, rail.x, rail.y, rail.w, rail.h, 5.5f, false, Color{255, 255, 255, 56});

        if (sub) {
            const std::string back_lbl = "< " + dspec::to_upper_utf8(dspec::tr("BACK TO ", "KEMBALI KE ")) + dspec::to_upper_utf8(dspec::t(kNames[page_]));
            const float bw = std::max(78.0f, dspec::font_width(gt3r::FontFace::Title, 8.6f, back_lbl) + 18.0f);
            gt7_sub_back_btn_ = {rail.x + 6.0f, rail.y + 3.0f, bw, rail.h - 6.0f};
            dspec::draw_aa_fill(r, gt7_sub_back_btn_.x, gt7_sub_back_btn_.y, gt7_sub_back_btn_.w, gt7_sub_back_btn_.h, 4.0f, Color{28, 34, 46, 145});
            dspec::draw_aa_frame(r, gt7_sub_back_btn_.x, gt7_sub_back_btn_.y, gt7_sub_back_btn_.w, gt7_sub_back_btn_.h, 4.0f, false, Color{255, 255, 255, 82});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 8.6f, gt7_sub_back_btn_.x, gt7_sub_back_btn_.w,
                                  gt7_sub_back_btn_.y + (gt7_sub_back_btn_.h - dspec::font_cap(gt3r::FontFace::Title, 8.6f)) * 0.5f,
                                  back_lbl, Color{242, 246, 254, 248});
            ui.touch_first(gt7_sub_back_btn_);
            const float stx = gt7_sub_back_btn_.right() + 12.0f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, stx,
                             rail.y + (rail.h - dspec::font_cap(gt3r::FontFace::Title, 9.4f)) * 0.5f,
                             dspec::font_clip(gt3r::FontFace::Title, 9.4f, dspec::to_upper_utf8(dspec::t(page_title_)), std::max(60.0f, rail.right() - stx - 10.0f)),
                             Color{246, 249, 255, 255});
        } else {
            // Measure all uppercase tabs + L1/R1 keycaps and center cleanly inside rail
            constexpr float key_w = 18.0f, key_h = 11.5f;
            float tab_em = 9.5f;
            float tab_pad = 13.0f;
            float tab_gap = 6.0f;
            std::vector<std::string> labels(static_cast<size_t>(tab_count_));
            std::vector<float> tws(static_cast<size_t>(tab_count_));
            auto measure = [&]() -> float {
                float sum = key_w * 2.0f + 16.0f;
                for (int i = 0; i < tab_count_; ++i) {
                    labels[size_t(i)] = dspec::to_upper_utf8(dspec::t(kNames[i]));
                    tws[size_t(i)] = std::ceil(dspec::font_width(gt3r::FontFace::Title, tab_em, labels[size_t(i)])) + tab_pad * 2.0f;
                    sum += tws[size_t(i)] + (i + 1 < tab_count_ ? tab_gap : 0.0f);
                }
                return sum;
            };
            float total_w = measure();
            if (total_w > rail.w - 16.0f) {
                tab_em = 8.4f;
                tab_pad = 8.0f;
                tab_gap = 3.0f;
                total_w = measure();
            }
            const float shrink = (total_w > rail.w - 12.0f) ? ((rail.w - 12.0f) / total_w) : 1.0f;
            float x = rail.x + (rail.w - total_w * shrink) * 0.5f;

            // [L1] outline keycap (Photo 5)
            const float ky = rail.y + (rail.h - key_h) * 0.5f;
            gt7_l1_btn_ = {x - 3.0f, rail.y + 1.0f, key_w + 6.0f, rail.h - 2.0f};
            dspec::draw_aa_frame(r, x, ky, key_w, key_h, 3.0f, false, Color{255, 255, 255, 130});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 7.0f, x, key_w,
                                  ky + (key_h - dspec::font_cap(gt3r::FontFace::Title, 7.0f)) * 0.5f,
                                  "L1", Color{210, 218, 232, 240});
            ui.touch_first(gt7_l1_btn_);
            x += (key_w + 8.0f) * shrink;

            for (int i = 0; i < tab_count_; ++i) {
                const float w = std::floor(tws[size_t(i)] * shrink);
                tabs_[i] = {x, rail.y, w, rail.h};
                const bool active = (i == page_);
                if (active) {
                    // Subtle upward crimson glow + crisp crimson bottom underline bar flush to rail bottom (Photo 5!)
                    dspec::draw_grad_v(r, x + 2.0f, rail.bottom() - 12.0f, std::max(1.0f, w - 4.0f), 10.0f,
                                       Color{232, 36, 54, 0}, Color{232, 36, 54, 54});
                    ui.fill(x + 2.0f, rail.bottom() - 2.2f, std::max(1.0f, w - 4.0f), 2.2f, Color{234, 38, 56, 255});
                    if (on_tabs_) {
                        dspec::draw_aa_frame(r, x + 1.0f, rail.y + 2.0f, std::max(2.0f, w - 2.0f), rail.h - 4.5f, 3.5f, false, Color{246, 249, 255, 175});
                    }
                }
                const Color tc = active ? Color{252, 253, 255, 255} : Color{168, 178, 194, 235};
                dspec::font_center_in(ui, gt3r::FontFace::Title, tab_em, x, w,
                                      rail.y + (rail.h - dspec::font_cap(gt3r::FontFace::Title, tab_em)) * 0.5f,
                                      dspec::font_clip(gt3r::FontFace::Title, tab_em, labels[size_t(i)], std::max(16.0f, w - 4.0f)),
                                      tc);
                ui.touch_first(tabs_[i]);
                x += w + (i + 1 < tab_count_ ? tab_gap * shrink : 0.0f);
            }

            // [R1] outline keycap (Photo 4 & 5)
            x += 8.0f * shrink;
            gt7_r1_btn_ = {x - 3.0f, rail.y + 1.0f, key_w + 6.0f, rail.h - 2.0f};
            dspec::draw_aa_frame(r, x, ky, key_w, key_h, 3.0f, false, Color{255, 255, 255, 130});
            dspec::font_center_in(ui, gt3r::FontFace::Title, 7.0f, x, key_w,
                                  ky + (key_h - dspec::font_cap(gt3r::FontFace::Title, 7.0f)) * 0.5f,
                                  "R1", Color{210, 218, 232, 240});
            ui.touch_first(gt7_r1_btn_);
        }

        // ------------------------------------------------------------------------
        // 4. Main Split-Deck Body (Left 67.5% Settings List | Right 32.5% Context Inspector)
        // ------------------------------------------------------------------------
        constexpr float foot_h = 25.0f;
        const float body_y = rail.bottom() + 8.0f;
        const float body_h = std::max(140.0f, (H - foot_h - 8.0f) - body_y);
        const float col_gap = 10.0f;
        const float left_w = std::floor((gw - col_gap) * 0.675f);
        const float right_w = gw - col_gap - left_w;
        const UiRect lp{gx0, body_y, left_w, body_h};
        const UiRect rp{gx0 + left_w + col_gap, body_y, right_w, body_h};

        // --- 4A. Left Panel: Translucent Frosted-Glass Settings List (Photo 5!) ---
        dspec::draw_aa_fill(r, lp.x, lp.y, lp.w, lp.h, 6.5f, Color{14, 18, 26, 136});
        dspec::draw_grad_v(r, lp.x + 6.0f, lp.y + 1.0f, lp.w - 12.0f, 28.0f, Color{255, 255, 255, 16}, Color{255, 255, 255, 0});
        dspec::draw_aa_frame(r, lp.x, lp.y, lp.w, lp.h, 6.5f, false, Color{255, 255, 255, 58});

        const float sb_w = 2.0f;
        const float list_pad_l = 10.0f, list_pad_r = 12.0f, list_pad_v = 8.0f;
        gt7_list_rect_ = {lp.x + list_pad_l, lp.y + list_pad_v, lp.w - list_pad_l - list_pad_r, lp.h - list_pad_v * 2.0f};

        // Compute total virtual content height
        float content_h = 0.0f;
        for (size_t i = 0; i < rows_.rows.size(); ++i)
            content_h += gt7_row_span(rows_.rows[i], i == 0);
        gt7_scroll_max_ = std::max(0.0f, content_h - gt7_list_rect_.h);
        gt7_scroll_target_ = std::clamp(gt7_scroll_target_, 0.0f, gt7_scroll_max_);
        gt7_scroll_y_ = std::clamp(gt7_scroll_y_, 0.0f, gt7_scroll_max_);

        // Strictly clip rendered rows to left panel viewport
        SDL_Rect prev_clip{};
        const bool had_clip = SDL_GetRenderClipRect(r, &prev_clip) && prev_clip.w > 0;
        const SDL_Rect clip_rc{
            int(std::floor(gt7_list_rect_.x - 2.0f)),
            int(std::floor(gt7_list_rect_.y - 1.0f)),
            int(std::ceil(gt7_list_rect_.w + 4.0f)),
            int(std::ceil(gt7_list_rect_.h + 2.0f)),
        };
        SDL_SetRenderClipRect(r, &clip_rc);

        float cur_y = gt7_list_rect_.y - gt7_scroll_y_;
        for (size_t i = 0; i < rows_.rows.size(); ++i) {
            const PageRow& row = rows_.rows[i];
            const float span = gt7_row_span(row, i == 0);
            const float card_h = gt7_row_card_h(row);
            const float top_off = (row.kind == PageRow::Kind::Heading && i > 0) ? 5.0f : 0.0f;
            const UiRect cr{gt7_list_rect_.x, cur_y + top_off, gt7_list_rect_.w, card_h};
            cur_y += span;

            if (cr.bottom() < gt7_list_rect_.y - 4.0f || cr.y > gt7_list_rect_.bottom() + 4.0f) continue;

            if (row.kind == PageRow::Kind::Heading) {
                const std::string htxt = dspec::to_upper_utf8(dspec::t(row.label));
                dspec::font_draw(ui, gt3r::FontFace::Title, 8.6f, cr.x + 2.0f,
                                 cr.y + (cr.h - dspec::font_cap(gt3r::FontFace::Title, 8.6f)) * 0.5f,
                                 dspec::font_clip(gt3r::FontFace::Title, 8.6f, htxt, cr.w - 4.0f),
                                 Color{178, 188, 204, 240});
                continue;
            }

            const bool is_sel = (!on_tabs_ && int(i) == rows_.selected);
            const bool is_info = (row.kind == PageRow::Kind::Info);

            // Translucent smoked-glass row cards (Photo 5!)
            if (is_sel) {
                dspec::draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 4.5f, Color{88, 100, 118, 132});
                dspec::draw_grad_v(r, cr.x + 4.0f, cr.y + 1.0f, cr.w - 8.0f, cr.h * 0.55f,
                                   Color{255, 255, 255, 34}, Color{255, 255, 255, 0});
                // Sleek crimson left vertical accent bar hugging the rounded corner cleanly + soft rightward glow
                dspec::draw_aa_fill(r, cr.x + 1.2f, cr.y + 2.4f, 2.2f, cr.h - 4.8f, 1.1f, Color{234, 38, 56, 255});
                dspec::draw_grad_h(r, cr.x + 3.4f, cr.y + 2.0f, 20.0f, cr.h - 4.0f,
                                   Color{234, 38, 56, 44}, Color{234, 38, 56, 0});
                dspec::draw_aa_frame(r, cr.x, cr.y, cr.w, cr.h, 4.5f, false, Color{248, 250, 255, 232});
            } else if (is_info) {
                dspec::draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 4.5f, Color{18, 22, 32, 76});
                dspec::draw_aa_frame(r, cr.x, cr.y, cr.w, cr.h, 4.5f, false, Color{255, 255, 255, 24});
            } else {
                dspec::draw_aa_fill(r, cr.x, cr.y, cr.w, cr.h, 4.5f, Color{28, 34, 46, 88});
                dspec::draw_aa_frame(r, cr.x, cr.y, cr.w, cr.h, 4.5f, false, Color{255, 255, 255, 40});
            }

            const Color lbl_col = !row.enabled ? Color{128, 138, 154, 195}
                                : is_sel ? Color{255, 255, 255, 255}
                                : is_info ? Color{176, 186, 202, 236}
                                : Color{234, 240, 248, 248};
            const Color val_col = row.bad ? Color{248, 102, 104, 255}
                                : !row.enabled ? Color{128, 138, 154, 195}
                                : is_sel ? Color{255, 255, 255, 255}
                                : Color{236, 242, 250, 248};

            const std::string lbl = dspec::t(row.label);
            std::string val = dspec::t(row.value);
            if (!dspec::is_id()) {
                if (val.rfind("Used   ", 0) == 0) val = "Used  |  " + val.substr(7);
                else if (val.rfind("Not used   ", 0) == 0) val = "Not used  |  " + val.substr(11);
                else if (val.rfind("For another disc   ", 0) == 0) val = "Other disc  |  " + val.substr(19);
            }
            const float ty_lbl = cr.y + (cr.h - dspec::font_cap(gt3r::FontFace::Body, 9.9f)) * 0.5f;
            const float ty_val = cr.y + (cr.h - dspec::font_cap(gt3r::FontFace::Body, 9.7f)) * 0.5f;

            // Clip hitbox to visible viewport
            const float hy0 = std::max(cr.y, gt7_list_rect_.y);
            const float hy1 = std::min(cr.bottom(), gt7_list_rect_.bottom());
            Gt7RowPlace place{};
            place.index = int(i);
            if (hy1 > hy0 + 4.0f) place.card = {cr.x, hy0, cr.w, hy1 - hy0};

            const float right_zone_x = cr.x + cr.w * 0.45f;
            const float max_lbl_w = std::max(50.0f, (row.value.empty() && row.kind == PageRow::Kind::Info ? (cr.w - 20.0f) : (right_zone_x - cr.x - 16.0f)));
            dspec::font_draw(ui, gt3r::FontFace::Body, 9.9f, cr.x + 10.0f, ty_lbl,
                             dspec::font_clip(gt3r::FontFace::Body, 9.9f, lbl, max_lbl_w), lbl_col);

            if (row.kind == PageRow::Kind::Choice) {
                const bool can_step = row.enabled && row.change;
                constexpr float ch_sz = 10.0f;
                const float ch_y = cr.y + (cr.h - ch_sz) * 0.5f;
                const float back_x = right_zone_x;
                const float fwd_x = cr.right() - 10.0f - ch_sz;
                const Color ch_col = can_step ? (is_sel ? Color{248, 250, 255, 250} : Color{186, 196, 212, 226})
                                              : Color{118, 128, 144, 125};
                if (can_step) {
                    dspec::draw_atlas_icon(r, 14, 2, SDL_FRect{back_x, ch_y, ch_sz, ch_sz}, ch_col);
                    dspec::draw_atlas_icon(r, 15, 2, SDL_FRect{fwd_x, ch_y, ch_sz, ch_sz}, ch_col);
                    if (place.card.h > 0.0f) {
                        place.back = {back_x - 8.0f, place.card.y, ch_sz + 18.0f, place.card.h};
                        place.fwd = {fwd_x - 10.0f, place.card.y, ch_sz + 18.0f, place.card.h};
                    }
                }
                // Optional tag micro-pill (e.g. ANDROID / AFTER A RESTART — Photo 3!)
                float val_right = can_step ? (fwd_x - 6.0f) : (cr.right() - 10.0f);
                if (!row.tag.empty()) {
                    const std::string tag_u = dspec::to_upper_utf8(dspec::t(row.tag));
                    const std::string tag_clip = dspec::font_clip(gt3r::FontFace::Title, 6.8f, tag_u, 76.0f);
                    const float tag_w = std::ceil(dspec::font_width(gt3r::FontFace::Title, 6.8f, tag_clip)) + 10.0f;
                    const float tag_h = 12.0f;
                    const float tag_x = val_right - tag_w;
                    const float tag_y = cr.y + (cr.h - tag_h) * 0.5f;
                    dspec::draw_aa_fill(r, tag_x, tag_y, tag_w, tag_h, 3.0f, Color{16, 20, 28, 145});
                    dspec::draw_aa_frame(r, tag_x, tag_y, tag_w, tag_h, 3.0f, false, Color{255, 255, 255, 76});
                    dspec::font_center_in(ui, gt3r::FontFace::Title, 6.8f, tag_x, tag_w,
                                          tag_y + (tag_h - dspec::font_cap(gt3r::FontFace::Title, 6.8f)) * 0.5f,
                                          tag_clip, Color{198, 208, 224, 238});
                    val_right = tag_x - 6.0f;
                }
                const float val_left = back_x + ch_sz + 6.0f;
                const float val_w = std::max(24.0f, val_right - val_left);
                dspec::font_center_in(ui, gt3r::FontFace::Body, 9.7f, val_left, val_w, ty_val,
                                      dspec::font_clip(gt3r::FontFace::Body, 9.7f, val, val_w), val_col);
            } else if (row.kind == PageRow::Kind::Slider) {
                // Right-aligned value text + sleek track with crimson vertical pill thumb (Photo 1!)
                const std::string vclip = dspec::font_clip(gt3r::FontFace::Title, 9.5f, val, 78.0f);
                const float vw = std::ceil(dspec::font_width(gt3r::FontFace::Title, 9.5f, vclip));
                dspec::font_right(ui, gt3r::FontFace::Title, 9.5f, cr.right() - 10.0f,
                                  cr.y + (cr.h - dspec::font_cap(gt3r::FontFace::Title, 9.5f)) * 0.5f,
                                  vclip, val_col);
                const float tx = right_zone_x;
                const float tw = std::max(36.0f, (cr.right() - 10.0f - vw - 10.0f) - tx);
                constexpr float th = 2.8f;
                const float ty = cr.y + (cr.h - th) * 0.5f;
                dspec::draw_aa_fill(r, tx, ty, tw, th, 1.4f, Color{255, 255, 255, 52});
                const float frac = std::clamp(row.fraction, 0.0f, 1.0f);
                const float fw = tw * frac;
                if (fw > 1.0f) dspec::draw_aa_fill(r, tx, ty, fw, th, 1.4f, Color{226, 232, 244, 242});
                // Crimson rounded vertical pill thumb
                const float thumb_w = 3.4f, thumb_h = 9.5f;
                const float thumb_x = tx + fw - thumb_w * 0.5f;
                const float thumb_y = cr.y + (cr.h - thumb_h) * 0.5f;
                dspec::draw_aa_fill(r, thumb_x, thumb_y, thumb_w, thumb_h, 1.6f, Color{234, 38, 56, 255});
                if (place.card.h > 0.0f) place.track = {tx, place.card.y, tw, place.card.h};
            } else if (row.kind == PageRow::Kind::Action) {
                constexpr float ch_sz = 10.0f;
                const float fwd_x = cr.right() - 10.0f - ch_sz;
                dspec::draw_atlas_icon(r, 15, 2, SDL_FRect{fwd_x, cr.y + (cr.h - ch_sz) * 0.5f, ch_sz, ch_sz},
                                       is_sel ? Color{250, 252, 255, 252} : Color{186, 196, 212, 224});
                if (!val.empty()) {
                    const float vw_max = std::max(24.0f, fwd_x - right_zone_x - 6.0f);
                    dspec::font_right(ui, gt3r::FontFace::Body, 9.5f, fwd_x - 6.0f, ty_val,
                                      dspec::font_clip(gt3r::FontFace::Body, 9.5f, val, vw_max),
                                      row.bad ? Color{248, 102, 104, 255} : Color{198, 208, 222, 240});
                }
            } else if (!val.empty()) {
                const float vw_max = std::max(24.0f, cr.right() - 10.0f - right_zone_x);
                dspec::font_right(ui, gt3r::FontFace::Body, 9.3f, cr.right() - 10.0f, ty_val,
                                  dspec::font_clip(gt3r::FontFace::Body, 9.3f, val, vw_max), val_col);
            }

            if (place.card.h > 0.0f) {
                gt7_places_.push_back(place);
                if (row.selectable()) ui.touch_first(place.card);
            }
        }

        // Soft edge fade at top/bottom when scrollable so partially visible rows melt smoothly
        if (gt7_scroll_y_ > 1.5f) {
            dspec::draw_grad_v(r, gt7_list_rect_.x, gt7_list_rect_.y, gt7_list_rect_.w, 12.0f,
                               Color{12, 16, 23, 155}, Color{12, 16, 23, 0});
        }
        if (gt7_scroll_y_ < gt7_scroll_max_ - 1.5f) {
            dspec::draw_grad_v(r, gt7_list_rect_.x, gt7_list_rect_.bottom() - 14.0f, gt7_list_rect_.w, 14.0f,
                               Color{12, 16, 23, 0}, Color{12, 16, 23, 175});
        }

        SDL_SetRenderClipRect(r, had_clip ? &prev_clip : nullptr);

        // Subtle inset right vertical scrollbar (Photo 5!)
        const float sb_x = lp.right() - 6.0f;
        const float sb_y = gt7_list_rect_.y + 4.0f;
        const float sb_h = std::max(24.0f, gt7_list_rect_.h - 8.0f);
        dspec::draw_aa_fill(r, sb_x, sb_y, sb_w, sb_h, 1.0f, Color{255, 255, 255, 18});
        if (gt7_scroll_max_ > 0.5f && content_h > 1.0f) {
            const float vis_frac = std::clamp(gt7_list_rect_.h / content_h, 0.14f, 1.0f);
            const float thumb_h = std::max(18.0f, sb_h * vis_frac);
            const float ratio = std::clamp(gt7_scroll_y_ / gt7_scroll_max_, 0.0f, 1.0f);
            const float thumb_y = sb_y + (sb_h - thumb_h) * ratio;
            dspec::draw_aa_fill(r, sb_x, thumb_y, sb_w, thumb_h, 1.0f, Color{216, 226, 240, 122});
        } else {
            dspec::draw_aa_fill(r, sb_x, sb_y, sb_w, sb_h, 1.0f, Color{168, 180, 200, 62});
        }

        // --- 4B. Right Panel: Translucent CONTEXT INSPECTOR + 2x2 Profile Telemetry (Photos 1, 3, 4, 5) ---
        dspec::draw_aa_fill(r, rp.x, rp.y, rp.w, rp.h, 6.5f, Color{14, 18, 26, 138});
        dspec::draw_aa_frame(r, rp.x, rp.y, rp.w, rp.h, 6.5f, false, Color{255, 255, 255, 58});

        // Inspector Header Strip (Photo 4)
        constexpr float insp_hdr_h = 25.0f;
        dspec::draw_grad_v(r, rp.x + 4.0f, rp.y + 1.0f, rp.w - 8.0f, insp_hdr_h - 1.0f,
                           Color{255, 255, 255, 24}, Color{255, 255, 255, 8});
        ui.fill(rp.x + 1.0f, rp.y + insp_hdr_h, rp.w - 2.0f, 1.0f, Color{255, 255, 255, 42});
        constexpr float doc_sz = 11.0f;
        dspec::draw_atlas_icon(r, 13, 2, SDL_FRect{rp.x + 11.0f, rp.y + (insp_hdr_h - doc_sz) * 0.5f, doc_sz, doc_sz},
                               Color{236, 242, 252, 246});
        dspec::font_draw(ui, gt3r::FontFace::Title, 10.0f, rp.x + 11.0f + doc_sz + 6.0f,
                         rp.y + (insp_hdr_h - dspec::font_cap(gt3r::FontFace::Title, 10.0f)) * 0.5f,
                         dspec::tr("CONTEXT INSPECTOR", "INSPEKTOR KONTEKS"), Color{250, 252, 255, 255});

        // Bottom 2x2 Profile Grid Geometry
        constexpr float prof_h = 92.0f;
        const float prof_top = rp.bottom() - prof_h;
        ui.fill(rp.x + 10.0f, prof_top, rp.w - 20.0f, 1.0f, Color{255, 255, 255, 36});

        // Upper Description Block (larger, crisper typography matching Photo 5)
        const float desc_x = rp.x + 11.0f;
        const float desc_w = rp.w - 22.0f;
        float dy = rp.y + insp_hdr_h + 11.0f;
        const PageRow* sel = (rows_.selected >= 0 && rows_.selected < int(rows_.rows.size())) ? &rows_.rows[size_t(rows_.selected)] : nullptr;
        const std::string opt_title = sel ? dspec::to_upper_utf8(dspec::t(sel->label)) : dspec::to_upper_utf8(dspec::t(kNames[page_]));
        dspec::font_draw(ui, gt3r::FontFace::Title, 11.0f, desc_x, dy,
                         dspec::font_clip(gt3r::FontFace::Title, 11.0f, opt_title, desc_w), Color{252, 253, 255, 255});
        dy += dspec::font_cap(gt3r::FontFace::Title, 11.0f) + 7.5f;

        const std::string help_s = sel ? gt7_inspector_help(*sel)
                                       : std::string(dspec::tr("Select an option on the left to inspect or adjust its configuration.",
                                                               "Pilih pengaturan di sebelah kiri untuk melihat detail atau mengubahnya."));
        const float max_desc_y = prof_top - (name_field_.active() || !message_.empty() ? 24.0f : 8.0f);
        for (const std::string& line : dspec::font_wrap(gt3r::FontFace::Body, 9.4f, help_s, desc_w)) {
            if (dy + 11.0f > max_desc_y) break;
            dspec::font_draw(ui, gt3r::FontFace::Body, 9.4f, desc_x, dy, line, Color{218, 226, 238, 245});
            dy += 12.6f;
        }
        if (sel && !sel->tag.empty() && dy + 13.0f <= max_desc_y) {
            dy += 3.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, 7.8f, desc_x, dy,
                             dspec::font_clip(gt3r::FontFace::Title, 7.8f,
                                              std::string(dspec::tr("NOTE: ", "CATATAN: ")) + dspec::to_upper_utf8(dspec::t(sel->tag)), desc_w),
                             Color{242, 186, 98, 245});
        }
        if (name_field_.active()) {
            const std::string nf = std::string(dspec::tr("Name: ", "Nama: ")) + name_field_.text + "_";
            dspec::font_draw(ui, gt3r::FontFace::Body, 8.8f, desc_x, prof_top - 16.0f,
                             dspec::font_clip(gt3r::FontFace::Body, 8.8f, nf, desc_w), dspec::pal::kGold);
        } else if (!message_.empty()) {
            dspec::font_draw(ui, gt3r::FontFace::Body, 8.6f, desc_x, prof_top - 16.0f,
                             dspec::font_clip(gt3r::FontFace::Body, 8.6f, message_, desc_w),
                             message_bad_ ? dspec::pal::kBad : dspec::pal::kGood);
        }

        // Bottom 2x2 Profile Telemetry Cards (Photos 1, 3, 5)
        std::string prof_heading;
        std::array<ProfileTile, 4> tiles;
        gt7_profile_cards(app, prof_heading, tiles);
        dspec::font_draw(ui, gt3r::FontFace::Title, 8.2f, desc_x, prof_top + 8.0f,
                         dspec::font_clip(gt3r::FontFace::Title, 8.2f, prof_heading, desc_w), Color{178, 188, 204, 240});

        const float grid_y = prof_top + 21.0f;
        const float grid_gap = 5.0f;
        const float cell_w = (desc_w - grid_gap) * 0.5f;
        const float cell_h = (rp.bottom() - 9.0f - grid_y - grid_gap) * 0.5f;
        for (int k = 0; k < 4; ++k) {
            const int col = k % 2;
            const int row = k / 2;
            const UiRect tc{desc_x + float(col) * (cell_w + grid_gap), grid_y + float(row) * (cell_h + grid_gap), cell_w, cell_h};
            dspec::draw_aa_fill(r, tc.x, tc.y, tc.w, tc.h, 4.5f, Color{30, 36, 48, 102});
            dspec::draw_aa_frame(r, tc.x, tc.y, tc.w, tc.h, 4.5f, false, Color{255, 255, 255, 44});
            dspec::font_draw(ui, gt3r::FontFace::Title, 7.3f, tc.x + 7.5f, tc.y + 5.5f,
                             dspec::font_clip(gt3r::FontFace::Title, 7.3f, tiles[size_t(k)].label, tc.w - 15.0f),
                             Color{168, 178, 194, 236});
            dspec::font_draw(ui, gt3r::FontFace::Title, 10.2f, tc.x + 7.5f, tc.y + 15.5f,
                             dspec::font_clip(gt3r::FontFace::Title, 10.2f, tiles[size_t(k)].value, tc.w - 15.0f),
                             Color{252, 253, 255, 255});
        }

        // ------------------------------------------------------------------------
        // 5. Full-Width Translucent Bottom Footer Dock with Outlined PS Ring Buttons (Photo 3!)
        // ------------------------------------------------------------------------
        const UiRect foot{0.0f, H - foot_h, W, foot_h};
        dspec::draw_grad_v(r, foot.x, foot.y, foot.w, foot.h, Color{10, 14, 21, 148}, Color{6, 9, 14, 184});
        ui.fill(0.0f, foot.y, W, 1.0f, Color{255, 255, 255, 50});

        const std::string sel_lbl = (sel && !sel->press_hint.empty()) ? dspec::to_upper_utf8(dspec::t(sel->press_hint))
                                  : (sel && sel->kind == PageRow::Kind::Choice) ? dspec::tr("CHANGE", "UBAH")
                                  : dspec::tr("SELECT", "PILIH");
        const bool has_opt = (sel && sel->selectable() && sel->other);
        const std::string opt_lbl = has_opt ? (sel->other_hint.empty() ? std::string(dspec::tr("OPTION", "OPSI"))
                                                                       : dspec::to_upper_utf8(dspec::t(sel->other_hint)))
                                            : std::string();
        const std::string back_lbl = dspec::tr("BACK", "KEMBALI");

        constexpr float ico_s = 12.8f;
        constexpr float p_gap = 20.0f;
        const float w_sel = ico_s + 5.0f + dspec::font_width(gt3r::FontFace::Title, 9.4f, sel_lbl);
        const float w_opt = has_opt ? (ico_s + 5.0f + dspec::font_width(gt3r::FontFace::Title, 9.4f, opt_lbl)) : 0.0f;
        const float w_back = ico_s + 5.0f + dspec::font_width(gt3r::FontFace::Title, 9.4f, back_lbl);
        const float total_pw = w_sel + (has_opt ? (p_gap + w_opt) : 0.0f) + p_gap + w_back;
        float px = (W - total_pw) * 0.5f;
        const float py_ico = foot.y + (foot.h - ico_s) * 0.5f;
        const float py_txt = foot.y + (foot.h - dspec::font_cap(gt3r::FontFace::Title, 9.4f)) * 0.5f;

        // Blue (X) SELECT
        dspec::draw_atlas_icon(r, 0, 4, SDL_FRect{px, py_ico, ico_s, ico_s});
        dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, px + ico_s + 5.0f, py_txt, sel_lbl, Color{244, 248, 255, 252});
        gt7_foot_sel_btn_ = {px - 6.0f, foot.y, w_sel + 12.0f, foot.h};
        ui.touch_first(gt7_foot_sel_btn_);
        px += w_sel + p_gap;

        // Pink (Square) OPTION (when row supports Square secondary action)
        if (has_opt) {
            dspec::draw_atlas_icon(r, 1, 4, SDL_FRect{px, py_ico, ico_s, ico_s});
            dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, px + ico_s + 5.0f, py_txt, opt_lbl, Color{244, 248, 255, 252});
            gt7_foot_opt_btn_ = {px - 6.0f, foot.y, w_opt + 12.0f, foot.h};
            ui.touch_first(gt7_foot_opt_btn_);
            px += w_opt + p_gap;
        }

        // Green (Triangle) BACK
        dspec::draw_atlas_icon(r, 2, 4, SDL_FRect{px, py_ico, ico_s, ico_s});
        dspec::font_draw(ui, gt3r::FontFace::Title, 9.4f, px + ico_s + 5.0f, py_txt, back_lbl, Color{244, 248, 255, 252});
        gt7_foot_back_btn_ = {px - 6.0f, foot.y, w_back + 12.0f, foot.h};
        ui.touch_first(gt7_foot_back_btn_);
        app.set_back_button(gt7_foot_back_btn_);
    }

    struct Known {
        std::string path;
        bool there = false;
        std::optional<gt3r::platform::DiscRecord> record;
    };

    bool scripted_ = false;
    int page_ = 0, list_row_ = 0, list_first_ = 0;
    bool on_tabs_ = false, look_again_ = true, discs_known_ = false, message_bad_ = false, previewing_ = false, asked_ = false;
    bool bench_results_ = false, bench_running_ = false; // (the benchmark's results page; a run seen going)
    std::string page_title_, select_label_; // a sub-page's name in the title; the row to select when the page is built next
    bool song_list_ = false, music_picking_ = false, music_refused_ = false; // (Your music)
    PageRows rows_;
    NativePage native_;
    net::BoardQuery board_;
    int board_tune_ = 0;               // net::BoardQuery::Tune
    int board_first_ = 0;              // where the list of tracks was scrolled to, and
    std::string board_back_;           // the track to select in it, for coming back to it
    std::string board_track_name_;     // the track whose times are shown (a sub-page's title)
    int tab_count_ = kPages; // how many of them are shown
    UiRect tabs_[kPages];
    // Opsi 2 GT7 Dark Glass Split-Deck layout & scroll state
    float gt7_scroll_y_ = 0.0f;
    float gt7_scroll_target_ = 0.0f;
    float gt7_scroll_max_ = 0.0f;
    int gt7_last_sel_ = -1;
    bool gt7_need_scroll_ = true;
    int gt7_drag_slider_ = -1;
    UiRect gt7_drag_track_{};
    bool gt7_drag_list_ = false;
    float gt7_drag_last_y_ = -1.0f;
    UiRect gt7_list_rect_{};
    UiRect gt7_lang_btn_{};
    UiRect gt7_mods_btn_{};
    UiRect gt7_l1_btn_{};
    UiRect gt7_r1_btn_{};
    UiRect gt7_sub_back_btn_{};
    UiRect gt7_foot_sel_btn_{};
    UiRect gt7_foot_opt_btn_{};
    UiRect gt7_foot_back_btn_{};
    std::vector<Gt7RowPlace> gt7_places_;
    PageQuestion question_;
    std::vector<Known> discs_;
    FileWindow archive_;
    // The save folder as the page shows it (looked at again when it changes).
    struct SavesView {
        std::string folder, shown;
        bool reachable = true;
    } saves_view_;
    bool save_picking_ = false;
    bool pack_picking_ = false;
    std::unique_ptr<InstallJob> job_;
    TextureDump dump_;
    std::string install_, message_, mod_;
    // Your cameras: the camera whose page is open (0: the list), one to select in the list, a new one the editor may save.
    int camera_page_ = 0, select_camera_ = 0, new_camera_ = 0;
    FileWindow camera_file_;
    bool camera_import_ = false;
    std::vector<gt3r::race::CustomCamera> camera_export_;
    int naming_id_ = 0;
    TextField name_field_;
};

} // namespace

std::unique_ptr<Screen> make_settings_screen(App& app, int page, const std::string& install) { return std::make_unique<SettingsScreen>(app, page, install); }

} // namespace gt4r
