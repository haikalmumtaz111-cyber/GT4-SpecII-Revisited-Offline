// The home screen with a disc open, and its Developer tools: the cars and courses by name, the menu
// pages, the asset browser.

#include "gt4r/app/app.h"
#include "gt4r/app/dspec_ui.h"
#include "gt4r/app/suspend_resume.h"
#include "gt4r/settings/wheel_choice.h"
#include "gt4r/app/screen_saves.h"
#include "gt4r/app/page.h"
#include "gt4r/app/rspec_face.h"
#include "gt4r/race/suspend_ux.h"

#include "base/log.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/rspec_page.h"
#include "gt4r/net/identity.h"
#include "gt4r_version.h"

#include <algorithm>

namespace gt4r {

namespace {

// The 3D viewer over the database's cars: each car's showroom model (car/menu/<model>), else its
// race model (car/lod/<model>).
std::unique_ptr<Screen> make_cars_screen(App& app) {
    std::vector<db::CarEntry> cars = app.db()->cars();
    std::vector<std::string> items;
    for (const db::CarEntry& c : cars) items.push_back(c.name.empty() ? c.label : c.name);
    return make_model_viewer("Cars", std::move(items), [cars](App& a, size_t i) {
        const db::CarEntry& c = cars[i];
        // The showroom model (its paints inside), else the race model with its paint file.
        for (const char* folder : {"car/menu/", "car/lod/"}) {
            const std::optional<Bytes> data = a.vfs()->read(folder + c.model);
            if (!data || !car::CarFile::is_car(*data)) continue;
            const std::optional<Bytes> pat = a.vfs()->read(folder + c.model + ".pat");
            db::SpecDb::WheelLayout l;
            car::Wheels w;
            if (a.db()->car_wheels(c.label, l)) {
                w.wheelbase = l.wheelbase;
                for (int k = 0; k < 2; ++k) w.outer_width[k] = l.outer_width[k], w.tire_diameter[k] = l.tire_diameter[k], w.tire_width[k] = l.tire_width[k];
            }
            return car::build_car(*data, pat ? ByteSpan(*pat) : ByteSpan{}, &w, car::Options{}, c.label);
        }
        throw FormatError("This car has no model on the disc (" + c.model + ").");
    });
}

// The same over the courses that have a file (crs/<label>).
std::unique_ptr<Screen> make_courses_screen(App& app) {
    std::vector<db::CourseEntry> courses;
    for (db::CourseEntry& c : app.db()->courses())
        if (app.vfs()->exists("crs/" + c.label)) courses.push_back(std::move(c));
    std::vector<std::string> items;
    for (const db::CourseEntry& c : courses) items.push_back(c.name.empty() || c.name == c.label ? c.label : c.name + "  (" + c.label + ")");
    return make_model_viewer("Courses", std::move(items), [courses](App& a, size_t i) {
        const std::optional<Bytes> data = a.vfs()->read("crs/" + courses[i].label);
        if (!data) throw FormatError("Could not read crs/" + courses[i].label);
        course::ModelOptions o;
        o.sky = true;
        return course::build_course_model(*data, o, courses[i].label);
    });
}

// The home screen, GT4 D-Spec 7's own menu (developer_ false): the game, Quick race, Online battle, its saves, the settings, the controls, the mods, the
// save editor, the disc library, Quit; Developer tools (developer_ true): the disc's cars, courses and
// menu pages, the asset browser and a race set up by hand.
class HubScreen : public Screen {
public:
    explicit HubScreen(bool developer) : developer_(developer) {}

    bool menu_input_any_device() const override { return true; } // (a way to Settings whatever the controllers are set to)
    bool update_prompts() const override { return true; }      // (the update dialog at startup: app/updates.h)
    bool follows_aspect() const override { return NativePage::on(); }
    bool holds_dynamic_resolution() const override { return NativePage::on(); }

    void update(App& app, double dt) override {
        dspec::sync(app);
        const MenuInput& m = app.menu();
        // (The suspended races' files looked at twice a second, and at once when this page is back.)
        const Uint64 now = SDL_GetTicks();
        std::string stamp = suspend_stamp_;
        if (disc_ != app.disc() || now - suspend_seen_ > 400 || now >= suspend_next_) {
            stamp = !developer_ && app.disc() ? suspend_saves_of(app).stamp() : std::string();
            suspend_next_ = now + 500;
        }
        suspend_seen_ = now;
        if (items_.empty() || disc_ != app.disc() || stamp != suspend_stamp_) {
            suspend_stamp_ = stamp;
            build(app);
        }
        if (NativePage::ready(app)) {
            const int press = developer_ ? native_list(app, dt) : native_menu(app, dt);
            if (NativePage::on()) {
                if (press >= 0) open(app, press);
                return;
            }
        }
        if (!developer_ && dspec::gt7_theme()) {
            update_gt7_hub(app, m);
            return;
        }
        sel_ = std::clamp(sel_ + m.vertical(), 0, int(items_.size()) - 1);
        bool press = m.pressed(PadButton::Cross);
        for (const RowPointer::Hit& h : mouse_.read(app)) sel_ = h.row, press = press || h.click;
        if (developer_ && m.pressed(PadButton::Triangle)) return app.pop();
        if (press) open(app, items_[size_t(sel_)].action);
    }

    void render(App& app, Ui& ui) override {
        if (NativePage::on()) return native_.render(app, ui);
        if (!developer_ && dspec::gt7_theme()) {
            render_gt7_hub(app, ui);
            return;
        }
        if (developer_) page_header(app, ui, "DEVELOPER TOOLS", GT4R_VERSION);
        else ui.header("GT4 D-SPEC 7", GT4R_VERSION); // (the bottom of the app: nothing to go back to)
        const DiscInfo& d = app.disc()->info();
        const bool gt7 = dspec::gt7_theme();
        ui.text(24, 34, d.description, gt7 ? dspec::pal::kBlue : colors::kAccent);
        ui.text(24, 46, disc_line(d), gt7 ? dspec::pal::kDim : colors::kDim);
        const float row = items_.size() > 11 ? 20.0f : 22.0f;
        mouse_.begin();
        for (size_t i = 0; i < items_.size(); ++i) {
            const float y = 78 + float(i) * row;
            const bool on = int(i) == sel_;
            if (gt7) {
                dspec::draw_card(ui, {20, y - 4, 300, row - 3}, on, dspec::pal::kBlue, 4.0f);
                ui.text(30, y + 1, dspec::t(items_[i].label), on ? dspec::pal::kText : dspec::pal::kDim);
                ui.text_right(312, y + 1, Ui::elide(dspec::t(items_[i].note), 190), dspec::pal::kDim);
            } else {
                ui.fill_round(20, y - 4, 300, row - 3, 4, on ? colors::kHighlight : colors::kPanel);
                ui.text(30, y + 1, items_[i].label, on ? colors::kText : colors::kDim);
                ui.text_right(312, y + 1, Ui::elide(items_[i].note, 190), colors::kDim);
            }
        }
        mouse_.rows(0, 0, int(items_.size()), 20, 74, 300, row);
        float y = 82;
        if (gt7) dspec::draw_card(ui, {332, 74, 290, 240}, false, dspec::pal::kBlue, 6.0f);
        if (!items_.empty())
            for (const std::string& line : Ui::wrap(items_[size_t(std::clamp(sel_, 0, int(items_.size()) - 1))].help, 272)) ui.text(344, y, line, gt7 ? dspec::pal::kText : colors::kText), y += 12;
        y += 10;
        if (!developer_)
            for (const std::string& line : Ui::wrap(way_back(app), 272))
                ui.text(344, y, line, gt7 ? dspec::pal::kDim : colors::kDim), y += 12;
        y += 8;
        if (!d.problem.empty())
            for (const std::string& line : Ui::wrap(d.problem, 272)) ui.text(344, y, line, colors::kBad), y += 12;
        const std::string error = error_.empty() ? app.last_error() : error_; // (or the disc image that could not be opened)
        for (const std::string& line : Ui::wrap(error, 272)) ui.text(344, y + 8, line, colors::kBad), y += 12;
        if (gt7) dspec::draw_footer_bar(ui, developer_ ? dspec::tr("{Up/Down}: select  {Cross}: open  {Triangle}: back", "{Up/Down}: pilih  {Cross}: buka  {Triangle}: kembali") : dspec::tr("{Up/Down}: select  {Cross}: open", "{Up/Down}: pilih  {Cross}: buka"));
        else ui.footer(developer_ ? "{Up/Down}: select  {Cross}: open  {Triangle}: back" : "{Up/Down}: select  {Cross}: open");
    }

private:
    // Does what an item says.
    void open(App& app, int action) {
        try {
            switch (action) {
            case 0: app.push(make_cars_screen(app)); break;
            case 1: app.push(make_courses_screen(app)); break;
            case 2: app.push(make_browser_screen()); break;
            case 29: app.push(make_wheel_choice_screen()); break;
            case 31: { // Resolution beside the frame rate: on / off
                settings::Video v = app.video();
                v.fps_resolution = !v.fps_resolution;
                app.set_video(v);
                break;
            }
            case 3: app.show_open_dialog(); break;
            case 5: app.push(make_menu_viewer(app)); break;
            case 6: app.push(make_race_screen(app)); break;
            case 7: app.push(make_game_screen(app)); break;
            case 33: app.push(make_game_screen_at(app, app.left_game_at())); break;
            case 32: app.push(make_suspended_screen(app)); break;
            case 26: app.push(make_quick_race_screen(app)); break;
            case 30: app.push(make_event_creator_screen(app)); break;
            case 28: app.push(make_online_game_screen(app)); break;
            case 8: app.push(make_controls_screen(app)); break;
            case 9: app.push(make_saves_screen(app)); break;
            case 22: app.push(make_save_editor(app)); break;
            case 27: app.push(make_database_screen(app)); break;
            case 20: app.push(make_settings_screen(app)); break;
            case 21: app.push(make_settings_screen(app, kModsPage)); break;
            case 23: app.push(make_hub_screen(true)); break;
            case 25: app.push(make_settings_screen(app, kDiscPage)); break;
            case 24: app.pop(); return;
            default: app.quit(); break;
            }
            error_.clear();
            items_.clear(); // (the notes as they are when this page is back)
        } catch (const std::exception& e) {
            error_ = e.what();
            LOG_WARN("Home screen: %s", e.what());
        }
    }

    // ---- The game's own pages (app/rspec_face.h): what was chosen, -1 nothing.

    // The home screen as the Options' first page: a tile for each item, in three groups.
    int native_menu(App& app, double dt) {
        struct Tile {
            int action, group;
            const char* icon; // a picture of the disc's
            int width = 99;   // drawn 45 high, as Options' own are; the home map's are taller pictures
        };
        static constexpr Tile kTiles[] = {
            {7, 0, "image/option/Misc.png"},           {32, 0, "image/option/Steering.png"},   {26, 0, "image/option/Race.png"},
            {30, 0, "image/gtmode/home/diary.png", 48},    {28, 0, "image/option/Language.png"},       {9, 1, "image/gtmode/home/save.png", 49},
            {22, 1, "image/gtmode/home/status.png", 45},   {27, 1, "image/gtmode/home/garage.png", 48},    {25, 1, "image/gtmode/home/trade.png", 49},
            {20, 2, "image/gtmode/home/option.png", 48}, {8, 2, "image/option/JP/Controller.png"}, {21, 2, "image/gtmode/home/oil_icon.png", 26},
            {23, 2, "image/option/Unit.png"},
        };
        const DiscInfo& d = app.disc()->info();
        menu::LobbyView v;
        v.text["page"] = "menu", v.text["place"] = "menu";
        v.text["title"] = "D-Spec 7 Menu", v.text["version"] = "GT4 D-Spec 7 " GT4R_VERSION, v.text["disc"] = d.description;
        v.text["group0"] = "Race", v.text["group1"] = "Garage & saved games", v.text["group2"] = "Setup";
        menu::LobbyRows groups[3];
        std::vector<int> actions[3];
        for (const Item& item : items_) {
            if (item.action == 4) {
                v.number["exit"] = 1, v.text["exit_tip"] = "Exit Game";
                continue;
            }
            if (item.action == 33) {
                v.number["back"] = 1, v.text["back_tip"] = "Go Back";
                continue;
            }
            for (const Tile& t : kTiles) {
                if (t.action != item.action) continue;
                menu::LobbyRow& r = groups[t.group].emplace_back();
                r.label = item.label, r.image = t.icon, r.state = t.width;
                r.note = (item.note.empty() ? std::string() : item.note + ".   ") + item.help;
                if (item.action == 7) r.note += "   " + plain_prompts(way_back(app));
                if (item.action == 25) r.note = disc_line(d) + ".   " + r.note;
                actions[t.group].push_back(item.action);
            }
        }
        for (int g = 0; g < 3; ++g) v.list("tiles" + std::to_string(g), std::move(groups[g]));
        const std::string error = !error_.empty() ? error_ : !app.last_error().empty() ? app.last_error() : d.problem;
        v.text["message"] = error, v.number["message_bad"] = 1;
        for (const RspecFace::Act& a : native_.update(app, dt, std::move(v))) {
            if (a.verb == "exit") return 4;
            if (a.verb == "return") return 33;
            const int g = a.list.size() == 6 && a.list.rfind("tiles", 0) == 0 ? a.list[5] - '0' : -1;
            if (g >= 0 && g < 3 && a.index >= 0 && size_t(a.index) < actions[g].size()) return actions[g][size_t(a.index)];
        }
        return -1;
    }

    // Developer tools as a page of rows.
    int native_list(App& app, double dt) {
        int chosen = -1;
        rows_.rows.clear();
        for (const Item& item : items_) {
            if (item.action == 24) continue; // (the page has its own way back)
            const auto choose = [&chosen, action = item.action] { chosen = action; };
            PageRow& r = item.action == 31 ? rows_.choice(item.label, {"Off", "On"}, item.note == "On", [choose](size_t) { choose(); })
                                           : rows_.action(item.label, item.note, "open", choose);
            r.help = item.help;
        }
        NativePage::Look look;
        look.place = "developer", look.title = "Developer Tools", look.window = "The disc's cars, courses, pages and files", look.side = "GT4 R-Spec " GT4R_VERSION;
        look.message = error_, look.bad = true;
        const NativePage::Did did = native_.update(app, dt, look, rows_);
        rows_.rows.clear();
        return did.back ? 24 : chosen;
    }

    static std::string disc_line(const DiscInfo& d) {
        return (d.serial.empty() ? std::string() : d.specii ? d.key : d.key + "  v" + d.version) + (d.verified ? "" : d.modified ? "  (a modified copy)" : "  (not a tested release: some things may not work)");
    }
    // How to come back here from the game.
    static std::string way_back(App& app) {
        if (app.disc()->info().game == Game::Prologue)
            return app.touch_ui() ? "In the game, tap R-Spec on the title to come back here."
                                  : "In the game, press {Select} on the title, or click R-Spec at its top left, to come back here.";
        return app.touch_ui() ? "In the game, tap R-Spec on the title or Gran Turismo mode's map to come back here."
                              : "In the game, press {Select} on the title or Gran Turismo mode's map, or click R-Spec at their top left, to come back here.";
    }

    struct Item {
        std::string label, note, help;
        int action;
    };
    void build(App& app) {
        items_.clear();
        disc_ = app.disc();
        if (!developer_) {
            const bool prologue = app.disc()->info().game == Game::Prologue;
            // GT3 Revisited's main menu's order and words for what this app has; Saved games and Controls are this app's own.
            items_.push_back({"Play", "", prologue ? "Gran Turismo 4 Prologue from the start: the opening movie, then the title." : "Gran Turismo 4 from the start: the opening movie, then the title.", 7});
            if (!prologue) {
                const std::vector<race::suspend::SuspendedRun> runs = suspend_saves_of(app).runs();
                if (!runs.empty())
                    items_.push_back({"Resume race", race::suspend::run_title(runs.front()),
                                      "Continue a suspended race.", 32});
            }
            if (prologue) items_.push_back({"Quick race", "", "Arcade's single race on any of its courses with any of its cars. Nothing is saved to your game.", 26});
            else items_.push_back({"Quick race", "", "Any event of the game with any car: Gran Turismo mode's races, the license tests, the missions and Arcade's single race. Nothing is unlocked and nothing is saved to your game.", 26});
            if (!prologue) items_.push_back({"Event creator", "", "Make your own Gran Turismo mode events: courses, opponents, prizes and a picture for each.", 30});
            // The online lobby at once, as Arcade's Online Battle opens it (Prologue has none).
            if (net::online_disc(app.disc()->info()))
                items_.push_back({"Online battle", "", "Race over the local network or internet: create a session, join by code, browse public lobbies, or find a LAN lobby.", 28});
            items_.push_back({"Saved games", "", "Your games: load one, start a new one beside the others, delete one, or move one to or from a PlayStation 2 memory card image.", 9});
            items_.push_back({"Settings", "", "Display, sound, both players' controls, views and replays, the disc and the save folder.", 20});
            items_.push_back({"Controls", app.touch_ui() && app.input().device_name(0) == "Keyboard" ? std::string("Touch screen") : app.input().device_name(0), "Which controller drives, the race controls and your own bindings, steering, rumble, triggers and a wheel's force feedback.", 8});
            items_.push_back({"Mods", app.vfs()->mods().empty() ? std::string() : std::to_string(app.vfs()->mods().size()), "Install mods and texture packs, and choose which are used.", 21});
            items_.push_back({"Car database", "", "Every car of the disc: its specifications, power and torque, the tune shops' parts and the events it may enter.", 27});
            items_.push_back({"Save editor", "", "Change a saved game: credits, the garage, licenses, events and more. The save as it was is kept.", 22});
            items_.push_back({"Discs...", "", "Your disc library: switch to another disc, or add one.", 25});
            items_.push_back({"Developer tools", "", "Viewers for the disc's cars, courses, menu pages and files, and a race set up by hand.", 23});
            if (!app.left_game_at().empty())
                items_.push_back({"Go back", "", app.left_game_at() == "gtmode" ? "Back to Gran Turismo mode's map." : "Back to the game's title.", 33});
#if !defined(SDL_PLATFORM_IOS) // (iOS apps do not quit themselves: the app switcher closes them)
            items_.push_back({"Quit", "", "Leave GT4 D-Spec 7.", 4});
#endif
            return;
        }
        size_t cars = 0, courses = 0;
        try {
            if (db::SpecDb* sdb = app.db()) {
                cars = sdb->cars().size();
                for (const db::CourseEntry& c : sdb->courses()) courses += app.vfs()->exists("crs/" + c.label);
            }
        } catch (const std::exception& e) {
            error_ = e.what();
        }
        if (cars) items_.push_back({"Cars", std::to_string(cars), "Every car of the disc in 3D, with its paints.", 0});
        if (courses) items_.push_back({"Courses", std::to_string(courses), "Every course of the disc in 3D.", 1});
        if (cars && courses && app.gpu()) items_.push_back({"Drive", "", "A race set up by hand: any course, any car, the computer's cars, the view.", 6});
        if (const size_t menus = menu::list_projects([&app](const std::string& f) { return app.vfs()->list_dir(f); }).size())
            items_.push_back({"Menu pages", std::to_string(menus) + " projects", "The game's menu projects, one at a time, with what their scripts do.", 5});
        items_.push_back({"Asset browser", std::to_string(app.disc()->files().size()) + " files", "The disc's files: pictures, models, sounds and tables.", 2});
        if (cars) {
            const size_t own = settings::load_wheel_choice(app.save_dir()).size();
            items_.push_back({"Car wheel texture choice", own ? std::to_string(own) + " kept" : std::string(),
                              "The cars whose showroom wheels keep their own texture in races; every other car's takes its race wheel's colors.", 29});
        }
        items_.push_back({"Resolution beside the frame rate", app.video().fps_resolution ? "On" : "Off",
                          "The frame rate counter (Settings > Display) shows the 3D resolution too: the dynamic resolution's now, or the 3D resolution's.", 31});
        items_.push_back({"Back", "", "Back to the home screen.", 24});
    }

    // ---- GT4 D-Spec 7: GT7 Dark Glass Title & Pavilion Hub ----
    static bool is_primary_action(int action) {
        return action == 7 || action == 26 || action == 32 || action == 33;
    }
    static Color action_accent(int action) {
        switch (action) {
        case 7: return dspec::pal::kBlue;
        case 26: return dspec::pal::kRed;
        case 32: return dspec::pal::kGood;
        case 33: return dspec::pal::kGold;
        case 21: return dspec::pal::kRed;
        case 20: return dspec::pal::kBlue;
        case 8: return dspec::pal::kGood;
        case 9: return dspec::pal::kGood;
        case 30: case 28: return dspec::pal::kBlue;
        case 27: case 22: case 25: case 23: return dspec::pal::kGold;
        case 4: return dspec::pal::kBad;
        default: return dspec::pal::kBlue;
        }
    }
    static std::string action_tagline(const Item& it) {
        if (!it.note.empty()) {
            if (it.action == 21) return it.note + (dspec::is_id() ? " terpasang" : " installed");
            return dspec::t(it.note);
        }
        switch (it.action) {
        case 21: return dspec::tr("Manage tracks, cars & HUD", "Kelola trek, mobil & HUD");
        case 20: return dspec::tr("Theme, language, GPU & AI", "Tema, bahasa, GPU & AI");
        case 8: return dspec::tr("Touch & gamepad layout", "Tata letak sentuh & stik");
        case 9: return dspec::tr("Load & backup saves", "Muat & cadangkan save");
        case 30: return dspec::tr("Build custom races", "Buat event balap sendiri");
        case 28: return dspec::tr("LAN & online lobbies", "Lobi LAN & online");
        case 27: return dspec::tr("Specs & performance", "Spek & performa mobil");
        case 22: return dspec::tr("Credits, garage & tuning", "Kredit, garasi & tuning");
        case 25: return dspec::tr("Switch or add ISO", "Ganti atau tambah ISO");
        case 23: return dspec::tr("3D viewers & files", "Penampil 3D & file");
        case 4: return dspec::tr("Close application", "Tutup aplikasi");
        default: return "";
        }
    }
    static std::string action_help(const Item& it, App& app) {
        if (!dspec::is_id()) return it.help;
        switch (it.action) {
        case 7: return "Masuk ke Gran Turismo 4 Spec II dari awal (opening movie & menu GT Mode).";
        case 32: return "Lanjutkan balapan yang sebelumnya di-suspend.";
        case 26: return "Balapan cepat di sirkuit & mobil apa saja termasuk balap kustom, AI Grip & AI Pace.";
        case 30: return "Buat event balapan Gran Turismo sendiri (sirkuit, lawan, hadiah, & foto).";
        case 28: return "Balap lewat jaringan lokal (LAN) atau lobi internet.";
        case 9: return "Kelola data save game dan memory card PS2.";
        case 20: return "Atur gaya menu GT7, bahasa EN/ID, grafik Vulkan, audio, AI, dan folder save.";
        case 8: return "Atur tombol layar sentuh, gamepad, kemudi, dan getar.";
        case 21: return "Pasang & aktifkan mod sirkuit, mobil, texture pack, serta Custom HUD (.zip).";
        case 27: return "Lihat daftar semua mobil di disc lengkap dengan tenaga, torsi, & spek.";
        case 22: return "Ubah kredit, isi garasi, lisensi, dan progres pada save game.";
        case 25: return "Kelola daftar ISO disc GT4 dan ganti disc aktif.";
        case 23: return "Penampil 3D mobil & sirkuit, halaman menu, dan penjelajah aset disc.";
        case 33: return app.left_game_at() == "gtmode" ? "Kembali langsung ke peta Gran Turismo Mode." : "Kembali ke layar judul game.";
        case 4: return "Keluar dari GT4 D-Spec 7.";
        default: return it.help;
        }
    }

    void partition_gt7_items(std::vector<int>& primary, std::vector<int>& cards) const {
        primary.clear();
        cards.clear();
        for (int i = 0; i < int(items_.size()); ++i) {
            if (is_primary_action(items_[size_t(i)].action)) primary.push_back(i);
            else cards.push_back(i);
        }
    }

    void update_gt7_hub(App& app, const MenuInput& m) {
        if (items_.empty()) return;
        sel_ = std::clamp(sel_, 0, int(items_.size()) - 1);

        // Pointer / touch hits (pills, pavilion cards, and quick EN/ID language button)
        for (const gt3r::PointerInput::Action& a : app.pointer()) {
            if (a.kind != gt3r::PointerInput::Action::Kind::Hover && a.kind != gt3r::PointerInput::Action::Kind::Click) continue;
            if (a.kind == gt3r::PointerInput::Action::Kind::Click && lang_pill_.contains(a.x, a.y)) {
                dspec::set_language(app, !dspec::is_id());
                return;
            }
            if (const gt3r::HitArea* h = hub_hits_.at(a.x, a.y)) {
                if (h->id >= 0 && h->id < int(items_.size())) {
                    sel_ = h->id;
                    if (a.kind == gt3r::PointerInput::Action::Kind::Click) {
                        open(app, items_[size_t(sel_)].action);
                        return;
                    }
                }
            }
        }

        // Smooth 2D D-pad navigation across Primary Pill row and 4-column Pavilion Grid
        std::vector<int> primary, cards;
        partition_gt7_items(primary, cards);
        const int cols = 4;
        const int dh = m.horizontal();
        const int dv = m.vertical();
        if (dh != 0 || dv != 0) {
            const auto pit = std::find(primary.begin(), primary.end(), sel_);
            if (pit != primary.end()) {
                const int pi = int(pit - primary.begin());
                if (dh != 0 && !primary.empty()) {
                    sel_ = primary[size_t(std::clamp(pi + dh, 0, int(primary.size()) - 1))];
                } else if (dv > 0 && !cards.empty()) {
                    const int target_col = std::clamp(pi, 0, std::min(cols - 1, int(cards.size()) - 1));
                    sel_ = cards[size_t(target_col)];
                }
            } else {
                const auto cit = std::find(cards.begin(), cards.end(), sel_);
                if (cit != cards.end()) {
                    const int ci = int(cit - cards.begin());
                    const int r = ci / cols, c = ci % cols;
                    if (dh != 0) {
                        const int next = std::clamp(ci + dh, 0, int(cards.size()) - 1);
                        sel_ = cards[size_t(next)];
                    } else if (dv < 0) {
                        if (r == 0 && !primary.empty()) {
                            sel_ = primary[size_t(std::clamp(c, 0, int(primary.size()) - 1))];
                        } else if (r > 0) {
                            sel_ = cards[size_t((r - 1) * cols + c)];
                        }
                    } else if (dv > 0) {
                        const int next = (r + 1) * cols + c;
                        if (next < int(cards.size())) sel_ = cards[size_t(next)];
                        else if ((r + 1) * cols < int(cards.size())) sel_ = cards.back();
                    }
                }
            }
        }
        if (m.pressed(PadButton::Cross)) open(app, items_[size_t(sel_)].action);
    }

    void render_gt7_hub(App& app, Ui& ui) {
        hub_hits_.clear();
        dspec::draw_backdrop(app, ui, true);

        const DiscInfo& d = app.disc()->info();
        const gt3r::UiRect& S = ui.safe();
        dspec::draw_top_bar(app, ui, "GT4 D-SPEC 7", d.description, false);

        // Hero Brand Block (upper left, clean over studio car backdrop)
        const float lx = S.x + 18.0f;
        dspec::draw_icon(app, lx, 33.0f, 44.0f);
        ui.text_big(lx + 54.0f, 36.0f, "GT4 D-SPEC 7", 2, dspec::pal::kText);
        dspec::draw_grad_h(ui.renderer(), lx + 54.0f, 54.0f, 92.0f, 1.5f, dspec::pal::kBlue, dspec::pal::kRed);
        const std::string sub = std::string("GT7 Dark Glass  •  ") + disc_line(d);
        ui.text(lx + 54.0f, 60.0f, Ui::elide(sub, std::max(120.0f, S.w - 190.0f)), dspec::pal::kDim);

        // Quick Language Switch Pill (top right under header)
        const std::string lang_lbl = dspec::is_id() ? "ID | Bahasa" : "EN | English";
        const float lw = Ui::text_width(lang_lbl) + 20.0f;
        lang_pill_ = {S.right() - 18.0f - lw, 38.0f, lw, 18.0f};
        float mx = 0, my = 0;
        const bool lhov = app.mouse_at(mx, my) && lang_pill_.contains(mx, my);
        dspec::draw_pill(ui, lang_pill_, lang_lbl, false, lhov, dspec::pal::kBlue);

        std::vector<int> primary, cards;
        partition_gt7_items(primary, cards);

        // Primary Oval Pill Row (GT7 Title Screen style)
        const float area_w = S.w - 36.0f;
        if (!primary.empty()) {
            const float gap = 10.0f;
            const int pn = int(primary.size());
            const float pw = std::min(168.0f, (area_w - gap * float(pn - 1)) / float(pn));
            float px = lx;
            const float py = 90.0f;
            for (int idx : primary) {
                const Item& it = items_[size_t(idx)];
                const bool on = idx == sel_;
                const gt3r::UiRect r{px, py, pw, 26.0f};
                std::string lbl = it.action == 7 ? std::string(dspec::tr("PLAY GT4", "MAIN GT4")) : dspec::t(it.label);
                dspec::draw_pill(ui, r, lbl, true, on, action_accent(it.action));
                hub_hits_.add(r, idx);
                px += pw + gap;
            }
        }

        // Pavilion Dark Glass Card Grid (4 columns x up to 3 rows)
        if (!cards.empty()) {
            const int cols = 4;
            const float gap_x = 8.0f, gap_y = 7.0f;
            const float cw = (area_w - gap_x * float(cols - 1)) / float(cols);
            const int rows_n = (int(cards.size()) + cols - 1) / cols;
            const float ch = rows_n >= 3 ? 46.0f : 56.0f;
            const float gy = 130.0f;
            for (int k = 0; k < int(cards.size()); ++k) {
                const int idx = cards[size_t(k)];
                const Item& it = items_[size_t(idx)];
                const bool on = idx == sel_;
                const int rr = k / cols, cc = k % cols;
                const gt3r::UiRect r{lx + float(cc) * (cw + gap_x), gy + float(rr) * (ch + gap_y), cw, ch};
                const Color acc = action_accent(it.action);
                dspec::draw_card(ui, r, on, acc, 6.0f);
                // Top-left colored indicator bar
                ui.fill_round(r.x + 10.0f, r.y + 8.0f, 18.0f, 2.5f, 1.2f, acc);
                ui.text(r.x + 10.0f, r.y + 15.0f, Ui::clip(dspec::t(it.label), r.w - 18.0f), on ? dspec::pal::kText : gt3r::Color{225, 232, 245, 255});
                const std::string tag = action_tagline(it);
                if (!tag.empty()) {
                    ui.text(r.x + 10.0f, r.y + 29.0f, Ui::clip(tag, r.w - 18.0f), on ? dspec::pal::kGold : dspec::pal::kDim);
                }
                hub_hits_.add(r, idx);
            }
        }

        // Bottom Context Help / Warning Glass Bar
        const gt3r::UiRect info_r{lx, 300.0f, area_w, 34.0f};
        ui.fill_round(info_r.x, info_r.y, info_r.w, info_r.h, 6.0f, dspec::pal::kGlassSub);
        ui.frame_round(info_r.x, info_r.y, info_r.w, info_r.h, 6.0f, 0.8f, dspec::pal::kBorder);
        const std::string err = !error_.empty() ? error_ : !app.last_error().empty() ? app.last_error() : d.problem;
        if (!err.empty()) {
            ui.text(info_r.x + 10.0f, info_r.y + 7.0f, Ui::elide(err, info_r.w - 20.0f), dspec::pal::kBad);
            if (!items_.empty()) {
                const std::string h = action_help(items_[size_t(std::clamp(sel_, 0, int(items_.size()) - 1))], app);
                ui.text(info_r.x + 10.0f, info_r.y + 20.0f, Ui::elide(h, info_r.w - 20.0f), dspec::pal::kDim);
            }
        } else if (!items_.empty()) {
            const Item& cur = items_[size_t(std::clamp(sel_, 0, int(items_.size()) - 1))];
            const auto lines = Ui::wrap(action_help(cur, app), info_r.w - 20.0f);
            for (size_t li = 0; li < lines.size() && li < 2; ++li) {
                ui.text(info_r.x + 10.0f, info_r.y + 6.0f + float(li) * 12.0f, lines[li], li == 0 ? dspec::pal::kText : dspec::pal::kDim);
            }
        }

        dspec::draw_footer_bar(ui, dspec::tr("{Arrows}: select  {Cross}: open  •  Tap any tile", "{Arrows}: pilih  {Cross}: buka  •  Ketuk kartu mana saja"));
    }

    bool developer_ = false;
    std::vector<Item> items_;
    const Disc* disc_ = nullptr;
    std::string suspend_stamp_;
    Uint64 suspend_seen_ = 0, suspend_next_ = 0; // (ms: the last update, and when the files are looked at again)
    RowPointer mouse_;
    gt3r::HitList hub_hits_;
    gt3r::UiRect lang_pill_{};
    NativePage native_;
    PageRows rows_; // (Developer tools on the game's page)
    int sel_ = 0;
    std::string error_;
};

} // namespace

std::unique_ptr<Screen> make_hub_screen(bool developer) { return std::make_unique<HubScreen>(developer); }

} // namespace gt4r
