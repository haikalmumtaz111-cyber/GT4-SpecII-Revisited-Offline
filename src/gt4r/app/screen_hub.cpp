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
    bool follows_aspect() const override { return NativePage::on() || (!developer_ && dspec::gt7_theme()); }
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

    // ---- GT4 D-Spec 7: GT7 Editorial Left-Rail (Museum Minimalism) ----
    static constexpr int kMoreToggleId = -100;

    static bool is_primary_action(int action) {
        return action == 7 || action == 26 || action == 32 || action == 33;
    }
    static bool is_dock_action(int action) {
        return action == 21 || action == 20 || action == 8 || action == 9 || action == 30;
    }
    static std::string disc_short_meta(const DiscInfo& d) {
        std::string head = !d.key.empty() ? d.key : d.serial;
        std::string tail;
        if (d.specii) {
            const std::size_t pos = d.description.find("Spec II");
            if (pos != std::string::npos) {
                std::size_t end = d.description.find(" with ", pos);
                if (end == std::string::npos) end = d.description.size();
                tail = d.description.substr(pos, end - pos);
            } else {
                tail = "Spec II";
            }
        } else if (d.game == Game::Prologue) {
            tail = "GT4 Prologue";
        } else if (!d.version.empty()) {
            tail = "v" + d.version;
        }
        if (head.empty()) return tail;
        if (tail.empty()) return head;
        return head + "  •  " + tail;
    }
    static std::string primary_subtitle(const Item& it, App& app) {
        switch (it.action) {
        case 7:
            return app.disc()->info().game == Game::Prologue
                       ? dspec::tr("Title, Arcade & Driving School", "Layar judul, Arcade & Sekolah Mengemudi")
                       : dspec::tr("Arcade & Gran Turismo Mode", "Arcade & Gran Turismo Mode");
        case 32:
            return !it.note.empty() ? it.note : std::string(dspec::tr("Continue suspended race", "Lanjutkan balapan tersimpan"));
        case 26:
            return dspec::tr("Instant & custom races", "Balap instan & kustom");
        case 33:
            return app.left_game_at() == "gtmode"
                       ? dspec::tr("Back to GT Mode map", "Kembali ke peta GT Mode")
                       : dspec::tr("Back to title screen", "Kembali ke layar judul");
        default:
            return dspec::t(it.note);
        }
    }
    static std::string action_tagline(const Item& it) {
        if (!it.note.empty()) {
            if (it.action == 21) return it.note + (dspec::is_id() ? " aktif" : " active");
            return dspec::t(it.note);
        }
        switch (it.action) {
        case 21: return dspec::tr("Tracks, cars & UI", "Trek, mobil & UI");
        case 20: return dspec::tr("Display, audio & AI", "Layar, audio & AI");
        case 8: return dspec::tr("Touch & gamepad", "Sentuh & stik");
        case 9: return dspec::tr("Memory cards", "Kartu memori");
        case 30: return dspec::tr("Custom events", "Balap kustom");
        case 28: return dspec::tr("LAN & online", "Lobi LAN & online");
        case 27: return dspec::tr("Car specs", "Spek mobil");
        case 22: return dspec::tr("Garage & credits", "Garasi & kredit");
        case 25: return dspec::tr("Manage ISOs", "Kelola ISO");
        case 23: return dspec::tr("3D viewers", "Penampil 3D");
        case 4: return dspec::tr("Exit app", "Tutup aplikasi");
        default: return "";
        }
    }
    static std::string action_help(const Item& it, App& app) {
        if (!dspec::is_id()) return it.help;
        switch (it.action) {
        case 7: return "Masuk ke Gran Turismo 4 Spec II dari awal (Title Screen, Arcade & GT Mode).";
        case 32: return "Lanjutkan balapan yang sebelumnya di-suspend.";
        case 26: return "Balapan cepat di sirkuit & mobil apa saja termasuk balap kustom, AI Grip & AI Pace.";
        case 30: return "Buat event balapan Gran Turismo sendiri (sirkuit, lawan, hadiah, & foto).";
        case 28: return "Balap lewat jaringan lokal (LAN) atau lobi internet.";
        case 9: return "Kelola data save game dan memory card PS2.";
        case 20: return "Atur gaya menu GT7, bahasa EN/ID, grafik Vulkan, audio, AI, dan folder save.";
        case 8: return "Atur tombol layar sentuh, gamepad, kemudi, dan getar.";
        case 21: return "Pasang & aktifkan mod sirkuit, mobil, GT7 Dark UI, serta Custom HUD (.zip).";
        case 27: return "Lihat daftar semua mobil di disc lengkap dengan tenaga, torsi, & spek.";
        case 22: return "Ubah kredit, isi garasi, lisensi, dan progres pada save game.";
        case 25: return "Kelola daftar ISO disc GT4 dan ganti disc aktif.";
        case 23: return "Penampil 3D mobil & sirkuit, halaman menu, dan penjelajah aset disc.";
        case 33: return app.left_game_at() == "gtmode" ? "Kembali langsung ke peta Gran Turismo Mode." : "Kembali ke layar judul game.";
        case 4: return "Keluar dari GT4 D-Spec 7.";
        default: return it.help;
        }
    }
    static int active_mod_count(App& app) {
        if (!app.vfs()) return 0;
        int n = 0;
        for (const auto& m : app.vfs()->mods())
            if (m.active()) ++n;
        return n;
    }

    void partition_gt7_items(std::vector<int>& primary, std::vector<int>& dock, std::vector<int>& drawer) const {
        primary.clear();
        dock.clear();
        drawer.clear();
        // Column-major 2x3 utility order:
        // Left col: Mods, Settings, Controls | Right col: Saved games, Event creator, More...
        const int dock_order[] = {21, 20, 8, 9, 30};
        for (int i = 0; i < int(items_.size()); ++i) {
            if (is_primary_action(items_[size_t(i)].action)) primary.push_back(i);
        }
        for (int want : dock_order) {
            for (int i = 0; i < int(items_.size()); ++i)
                if (items_[size_t(i)].action == want) dock.push_back(i);
        }
        for (int i = 0; i < int(items_.size()); ++i) {
            const int act = items_[size_t(i)].action;
            if (!is_primary_action(act) && !is_dock_action(act)) drawer.push_back(i);
        }
        if (!drawer.empty()) dock.push_back(kMoreToggleId);
    }

    void update_gt7_hub(App& app, const MenuInput& m) {
        if (items_.empty()) return;
        std::vector<int> primary, dock, drawer;
        partition_gt7_items(primary, dock, drawer);
        if (sel_ != kMoreToggleId) sel_ = std::clamp(sel_, 0, int(items_.size()) - 1);

        // Pointer / touch input
        for (const gt3r::PointerInput::Action& a : app.pointer()) {
            if (a.kind != gt3r::PointerInput::Action::Kind::Hover && a.kind != gt3r::PointerInput::Action::Kind::Click) continue;
            if (a.kind == gt3r::PointerInput::Action::Kind::Click && lang_pill_.contains(a.x, a.y)) {
                dspec::set_language(app, !dspec::is_id());
                return;
            }
            if (const gt3r::HitArea* h = hub_hits_.at(a.x, a.y)) {
                if (h->id == kMoreToggleId) {
                    if (a.kind == gt3r::PointerInput::Action::Kind::Click) {
                        more_open_ = !more_open_;
                        if (more_open_ && !drawer.empty()) sel_ = drawer[0];
                        else sel_ = kMoreToggleId;
                        return;
                    }
                    if (!more_open_) sel_ = kMoreToggleId;
                    continue;
                }
                if (h->id >= 0 && h->id < int(items_.size())) {
                    const bool in_drawer = std::find(drawer.begin(), drawer.end(), h->id) != drawer.end();
                    if (more_open_ && !in_drawer && a.kind == gt3r::PointerInput::Action::Kind::Hover) continue;
                    sel_ = h->id;
                    if (a.kind == gt3r::PointerInput::Action::Kind::Click) {
                        more_open_ = false;
                        open(app, items_[size_t(sel_)].action);
                        return;
                    }
                }
            } else if (more_open_ && a.kind == gt3r::PointerInput::Action::Kind::Click && !drawer_rect_.contains(a.x, a.y)) {
                more_open_ = false;
                sel_ = kMoreToggleId;
                return;
            }
        }

        if (more_open_) {
            if (m.pressed(PadButton::Triangle)) {
                more_open_ = false;
                sel_ = kMoreToggleId;
                return;
            }
            const auto dit = std::find(drawer.begin(), drawer.end(), sel_);
            int di = dit != drawer.end() ? int(dit - drawer.begin()) : 0;
            const int dv = m.vertical();
            if (!drawer.empty() && dv != 0) {
                di = std::clamp(di + dv, 0, int(drawer.size()) - 1);
                sel_ = drawer[size_t(di)];
            }
            if (m.pressed(PadButton::Cross) && sel_ >= 0 && sel_ < int(items_.size())) {
                more_open_ = false;
                open(app, items_[size_t(sel_)].action);
            }
            return;
        }

        const int dh = m.horizontal(), dv = m.vertical();
        if (dh != 0 || dv != 0) {
            const auto pit = std::find(primary.begin(), primary.end(), sel_);
            const auto dit = std::find(dock.begin(), dock.end(), sel_);
            const int dn = int(dock.size());
            const int rows_u = std::max(1, (dn + 1) / 2);
            if (pit != primary.end()) {
                const int pi = int(pit - primary.begin());
                if (dv > 0) {
                    if (pi + 1 < int(primary.size())) sel_ = primary[size_t(pi + 1)];
                    else if (!dock.empty()) sel_ = dock[0];
                } else if (dv < 0 && pi > 0) {
                    sel_ = primary[size_t(pi - 1)];
                }
            } else if (dit != dock.end()) {
                const int di = int(dit - dock.begin());
                const int col = di / rows_u;
                const int row = di % rows_u;
                if (dh != 0) {
                    const int ncol = std::clamp(col + dh, 0, 1);
                    const int cand = ncol * rows_u + row;
                    if (cand >= 0 && cand < dn) sel_ = dock[size_t(cand)];
                    else if (ncol == 1 && dn > rows_u) sel_ = dock[size_t(dn - 1)];
                } else if (dv < 0) {
                    if (row > 0) sel_ = dock[size_t(di - 1)];
                    else if (!primary.empty()) sel_ = primary.back();
                } else if (dv > 0) {
                    const int cand = col * rows_u + row + 1;
                    if (row + 1 < rows_u && cand < dn) sel_ = dock[size_t(cand)];
                }
            } else if (!primary.empty()) {
                sel_ = primary[0];
            }
        }
        if (m.pressed(PadButton::Cross)) {
            if (sel_ == kMoreToggleId) {
                more_open_ = true;
                if (!drawer.empty()) sel_ = drawer[0];
            } else if (sel_ >= 0 && sel_ < int(items_.size())) {
                open(app, items_[size_t(sel_)].action);
            }
        }
    }

    void render_gt7_hub(App& app, Ui& ui) {
        hub_hits_.clear();
        drawer_rect_ = {};

        SDL_Renderer* r = ui.renderer();
        const DiscInfo& d = app.disc()->info();
        const gt3r::UiRect& S = ui.safe();
        const float W = ui.width(), H = ui.height();

        // Editorial left frosted glass sheet geometry (respects Android cutout via ui.safe())
        const float margin_y = 13.0f;
        const float rail_x = S.x + 14.0f;
        const float rail_y = margin_y;
        const float rail_w = std::clamp(S.w * 0.305f, 184.0f, 224.0f);
        const float rail_h = H - margin_y * 2.0f;
        const gt3r::UiRect rail{rail_x, rail_y, rail_w, rail_h};

        // Full-bleed Cadillac V-Series.R Hypercar hero framed cleanly in the open right 68-72% stage
        dspec::draw_editorial_hero_backdrop(r, W, H, rail.right());

        float mx = 0.0f, my = 0.0f;
        const bool has_mouse = app.mouse_at(mx, my);

        // Single floating translucent dark frosted glass sheet (zero nested cards)
        dspec::draw_aa_fill(r, rail.x, rail.y, rail.w, rail.h, 8.5f, gt3r::Color{14, 18, 26, 154});
        dspec::draw_grad_v(r, rail.x + 4.0f, rail.y + 1.0f, rail.w - 8.0f, 30.0f,
                           gt3r::Color{255, 255, 255, 14}, gt3r::Color{255, 255, 255, 0});
        dspec::draw_aa_frame(r, rail.x, rail.y, rail.w, rail.h, 8.5f, false, gt3r::Color{255, 255, 255, 58});

        const float pad_x = 16.0f;
        const float inner_x = rail.x + pad_x;
        const float inner_w = rail.w - pad_x * 2.0f;

        // 1) Crisp 4x SS horizontal GT4 D-SPEC 7 | SPEC II REVISITED badge + quiet 1-line disc metadata
        const float badge_h = std::clamp(inner_w / 3.72f, 35.0f, 43.0f);
        const float badge_y = rail.y + 16.0f;
        dspec::draw_settings_badge(r, inner_x - 2.0f, badge_y, badge_h);

        const float meta_y = badge_y + badge_h + 10.0f;
        const std::string meta = disc_short_meta(d);
        dspec::font_draw(ui, gt3r::FontFace::Body, 9.5f, inner_x, meta_y,
                         dspec::font_clip(gt3r::FontFace::Body, 9.5f, meta, inner_w),
                         gt3r::Color{168, 178, 194, 214});

        const float div1_y = meta_y + 19.0f;
        ui.fill(inner_x, div1_y, inner_w, 1.0f, gt3r::Color{255, 255, 255, 34});

        std::vector<int> primary, dock, drawer;
        partition_gt7_items(primary, dock, drawer);

        // 2) Primary vertical typographic list (solid off-white focal pill for selection, open quiet typography for rest)
        const int pn = int(primary.size());
        const bool compact_p = pn >= 4;
        const float p_row_h = compact_p ? 28.5f : 35.0f;
        const float p_gap = compact_p ? 4.0f : 5.5f;
        const float p_start_y = div1_y + 10.0f;

        for (int k = 0; k < pn; ++k) {
            const int idx = primary[size_t(k)];
            const Item& it = items_[size_t(idx)];
            const float py = p_start_y + float(k) * (p_row_h + p_gap);
            const gt3r::UiRect hit_r{rail.x + 10.0f, py, rail.w - 20.0f, p_row_h};
            const bool on = !more_open_ && idx == sel_;
            const bool hov = !more_open_ && has_mouse && hit_r.contains(mx, my);

            if (on) {
                dspec::draw_aa_fill(r, hit_r.x, hit_r.y, hit_r.w, hit_r.h, 5.5f, gt3r::Color{238, 241, 246, 248});
            } else if (hov) {
                dspec::draw_aa_fill(r, hit_r.x, hit_r.y, hit_r.w, hit_r.h, 5.5f, gt3r::Color{255, 255, 255, 18});
            }

            const std::string title = it.action == 7 ? std::string(dspec::tr("PLAY GT4", "MAIN GT4"))
                                                     : dspec::to_upper_utf8(dspec::t(it.label));
            const std::string sub = primary_subtitle(it, app);
            const float title_em = compact_p ? 13.5f : 14.5f;
            const float sub_em = 9.3f;
            const float text_x = inner_x + 2.0f;
            const float text_max_w = inner_w - 4.0f;

            dspec::font_draw(ui, gt3r::FontFace::Title, title_em, text_x, py + (compact_p ? 4.0f : 6.0f),
                             dspec::font_clip(gt3r::FontFace::Title, title_em, title, text_max_w),
                             on ? gt3r::Color{18, 22, 30, 255} : gt3r::Color{242, 245, 250, 245});
            if (!sub.empty()) {
                dspec::font_draw(ui, gt3r::FontFace::Body, sub_em, text_x, py + (compact_p ? 17.0f : 21.5f),
                                 dspec::font_clip(gt3r::FontFace::Body, sub_em, sub, text_max_w),
                                 on ? gt3r::Color{66, 74, 88, 245} : gt3r::Color{154, 164, 180, 215});
            }

            hub_hits_.add(hit_r, idx);
            ui.touch_first(hit_r);
        }

        const float p_bottom = p_start_y + (pn > 0 ? float(pn) * p_row_h + float(pn - 1) * p_gap : 0.0f);
        const float div2_y = p_bottom + (compact_p ? 7.0f : 10.0f);
        ui.fill(inner_x, div2_y, inner_w, 1.0f, gt3r::Color{255, 255, 255, 34});

        // 3) Clean 2-column open typographic utility index (zero individual boxes)
        const int dn = int(dock.size());
        const int rows_u = std::max(1, (dn + 1) / 2);
        const float u_col_gap = 8.0f;
        const float u_col_w = (inner_w - u_col_gap) * 0.5f;
        const float u_row_h = compact_p ? 18.5f : 20.5f;
        const float u_start_y = div2_y + (compact_p ? 7.0f : 9.0f);
        const int active_mods = active_mod_count(app);

        for (int k = 0; k < dn; ++k) {
            const int id = dock[size_t(k)];
            const int col = k / rows_u;
            const int row = k % rows_u;
            const float ux = inner_x + float(col) * (u_col_w + u_col_gap);
            const float uy = u_start_y + float(row) * u_row_h;
            const gt3r::UiRect hit_r{ux - 5.0f, uy - 1.5f, u_col_w + 8.0f, u_row_h - 1.5f};
            const bool on = (!more_open_ && id == sel_) || (more_open_ && id == kMoreToggleId);
            const bool hov = !more_open_ && has_mouse && hit_r.contains(mx, my);

            if (on) {
                dspec::draw_aa_fill(r, hit_r.x, hit_r.y, hit_r.w, hit_r.h, 4.0f, gt3r::Color{238, 241, 246, 245});
            } else if (hov) {
                dspec::draw_aa_fill(r, hit_r.x, hit_r.y, hit_r.w, hit_r.h, 4.0f, gt3r::Color{255, 255, 255, 18});
            }

            std::string lbl;
            if (id == kMoreToggleId) {
                lbl = more_open_ ? dspec::tr("CLOSE", "TUTUP") : dspec::tr("MORE...", "LAINNYA...");
            } else {
                const Item& it = items_[size_t(id)];
                lbl = dspec::to_upper_utf8(dspec::t(it.label));
                if (it.action == 21 && active_mods > 0) lbl += " (" + std::to_string(active_mods) + ")";
            }

            const float em = 11.2f;
            const float ty = hit_r.y + (hit_r.h - dspec::font_cap(gt3r::FontFace::Title, em)) * 0.5f;
            dspec::font_draw(ui, gt3r::FontFace::Title, em, ux, ty,
                             dspec::font_clip(gt3r::FontFace::Title, em, lbl, u_col_w),
                             on ? gt3r::Color{18, 22, 30, 255} : gt3r::Color{228, 234, 244, 235});

            hub_hits_.add(hit_r, id);
            ui.touch_first(hit_r);
        }

        // 4) Quiet context description at bottom of the left glass sheet (or semantic red error if present)
        const float cap_y = u_start_y + float(rows_u) * u_row_h + 7.0f;
        const float cap_room = (rail.bottom() - 9.0f) - cap_y;
        const std::string err = !error_.empty() ? error_ : !app.last_error().empty() ? app.last_error() : d.problem;
        std::string caption;
        gt3r::Color cap_col{158, 168, 184, 218};
        if (!err.empty()) {
            caption = err;
            cap_col = dspec::pal::kBad;
        } else if (sel_ == kMoreToggleId) {
            caption = dspec::tr("Online Battle, Car Database, Save Editor, Disc Library, Developer Tools & Quit.",
                                "Balap Online, Database Mobil, Editor Save, Daftar Disc, Alat Pengembang & Keluar.");
        } else if (sel_ >= 0 && sel_ < int(items_.size())) {
            caption = action_help(items_[size_t(sel_)], app);
        }
        if (!caption.empty() && cap_room >= 11.0f) {
            const float cap_em = 9.2f;
            const float line_h = 11.5f;
            const int max_lines = std::clamp(int(cap_room / line_h), 1, 3);
            std::vector<std::string> lines = dspec::font_wrap(gt3r::FontFace::Body, cap_em, caption, inner_w);
            for (int li = 0; li < int(lines.size()) && li < max_lines; ++li) {
                std::string line = lines[size_t(li)];
                if (li == max_lines - 1 && int(lines.size()) > max_lines) {
                    line = dspec::font_clip(gt3r::FontFace::Body, cap_em, line + " " + lines[size_t(li + 1)], inner_w);
                }
                dspec::font_draw(ui, gt3r::FontFace::Body, cap_em, inner_x, cap_y + float(li) * line_h, line, cap_col);
            }
        }

        // 5) Right 70% pure cinema: ultra-quiet top-right "ID  |  19:26" and bottom-right prompt glyphs only
        const float right_x = S.right() - 18.0f;
        const float top_y = 16.0f;
        const float top_em = 12.2f;
        const std::string clk = dspec::local_clock_hhmm();
        const float clk_w = dspec::font_width(gt3r::FontFace::Body, top_em, clk);
        dspec::font_right(ui, gt3r::FontFace::Body, top_em, right_x, top_y, clk, gt3r::Color{228, 234, 244, 224}, true);

        const float sep_x = right_x - clk_w - 11.0f;
        ui.fill(sep_x, top_y + 1.0f, 1.0f, 10.5f, gt3r::Color{255, 255, 255, 62});

        const std::string lang_lbl = dspec::is_id() ? "ID" : "EN";
        const float lang_w = dspec::font_width(gt3r::FontFace::Body, top_em, lang_lbl);
        const float lang_right = sep_x - 11.0f;
        lang_pill_ = {lang_right - lang_w - 10.0f, top_y - 6.0f, lang_w + 20.0f, 23.0f};
        const bool lhov = has_mouse && lang_pill_.contains(mx, my);
        if (lhov) {
            dspec::draw_aa_fill(r, lang_pill_.x, lang_pill_.y, lang_pill_.w, lang_pill_.h, 4.5f, gt3r::Color{255, 255, 255, 24});
        }
        dspec::font_right(ui, gt3r::FontFace::Body, top_em, lang_right, top_y, lang_lbl,
                          lhov ? gt3r::Color{255, 255, 255, 255} : gt3r::Color{228, 234, 244, 224}, true);
        ui.touch_first(lang_pill_);

        const std::string hint = more_open_
                                     ? dspec::tr("{Arrows} select   {Cross} open   {Triangle} close",
                                                 "{Arrows} pilih   {Cross} buka   {Triangle} tutup")
                                     : dspec::tr("{Arrows} select   {Cross} open", "{Arrows} pilih   {Cross} buka");
        dspec::font_right(ui, gt3r::FontFace::Body, 11.5f, right_x, H - 23.0f, hint,
                          gt3r::Color{212, 220, 232, 214}, true);

        // 6) Matching translucent Tools & Utilities popover sheet (appears cleanly to the right of the left rail)
        if (more_open_ && !drawer.empty()) {
            const float dx = rail.right() + 12.0f;
            const float dw = std::min(S.right() - dx - 16.0f, 220.0f);
            const float dpad = 14.0f;
            const float hdr_h = 26.0f;
            const float d_row_h = 29.0f;
            const float d_gap = 3.0f;
            const float dh = hdr_h + float(drawer.size()) * d_row_h + float(drawer.size() - 1) * d_gap + dpad * 2.0f;
            const float dy = std::max(rail.y, rail.bottom() - dh);
            drawer_rect_ = {dx, dy, dw, dh};

            dspec::draw_aa_fill(r, dx, dy, dw, dh, 8.5f, gt3r::Color{14, 18, 26, 188});
            dspec::draw_grad_v(r, dx + 4.0f, dy + 1.0f, dw - 8.0f, 24.0f,
                               gt3r::Color{255, 255, 255, 14}, gt3r::Color{255, 255, 255, 0});
            dspec::draw_aa_frame(r, dx, dy, dw, dh, 8.5f, false, gt3r::Color{255, 255, 255, 64});

            dspec::font_draw(ui, gt3r::FontFace::Title, 11.5f, dx + dpad, dy + 11.0f,
                             dspec::tr("TOOLS & UTILITIES", "ALAT & UTILITAS"), gt3r::Color{178, 188, 204, 228});
            dspec::font_right(ui, gt3r::FontFace::Body, 9.5f, dx + dw - dpad, dy + 12.0f,
                              dspec::tr("{Triangle} close", "{Triangle} tutup"), gt3r::Color{148, 158, 174, 200});
            ui.fill(dx + dpad, dy + hdr_h + 2.0f, dw - dpad * 2.0f, 1.0f, gt3r::Color{255, 255, 255, 32});

            for (int k = 0; k < int(drawer.size()); ++k) {
                const int idx = drawer[size_t(k)];
                const Item& it = items_[size_t(idx)];
                const float ry = dy + hdr_h + 10.0f + float(k) * (d_row_h + d_gap);
                const gt3r::UiRect hr{dx + 8.0f, ry, dw - 16.0f, d_row_h};
                const bool on = idx == sel_;
                const bool hov = has_mouse && hr.contains(mx, my);

                if (on) {
                    dspec::draw_aa_fill(r, hr.x, hr.y, hr.w, hr.h, 5.0f, gt3r::Color{238, 241, 246, 248});
                } else if (hov) {
                    dspec::draw_aa_fill(r, hr.x, hr.y, hr.w, hr.h, 5.0f, gt3r::Color{255, 255, 255, 18});
                }

                const std::string tlbl = dspec::to_upper_utf8(dspec::t(it.label));
                const std::string tag = action_tagline(it);
                const float tx = dx + dpad;
                const float tw = dw - dpad * 2.0f;
                dspec::font_draw(ui, gt3r::FontFace::Title, 12.5f, tx, ry + 4.0f,
                                 dspec::font_clip(gt3r::FontFace::Title, 12.5f, tlbl, tw),
                                 on ? gt3r::Color{18, 22, 30, 255} : gt3r::Color{238, 242, 248, 242});
                if (!tag.empty()) {
                    dspec::font_draw(ui, gt3r::FontFace::Body, 9.0f, tx, ry + 16.5f,
                                     dspec::font_clip(gt3r::FontFace::Body, 9.0f, tag, tw),
                                     on ? gt3r::Color{68, 76, 90, 242} : gt3r::Color{152, 162, 178, 212});
                }
                hub_hits_.add(hr, idx);
                ui.touch_first(hr);
            }
        }
    }

    bool developer_ = false;
    bool more_open_ = false;
    std::vector<Item> items_;
    const Disc* disc_ = nullptr;
    std::string suspend_stamp_;
    Uint64 suspend_seen_ = 0, suspend_next_ = 0; // (ms: the last update, and when the files are looked at again)
    RowPointer mouse_;
    gt3r::HitList hub_hits_;
    gt3r::UiRect lang_pill_{};
    gt3r::UiRect drawer_rect_{};
    NativePage native_;
    PageRows rows_; // (Developer tools on the game's page)
    int sel_ = 0;
    std::string error_;
};

} // namespace

std::unique_ptr<Screen> make_hub_screen(bool developer) { return std::make_unique<HubScreen>(developer); }

} // namespace gt4r
