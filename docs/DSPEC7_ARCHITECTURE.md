# GT4 D-Spec 7 — Technical Architecture & Developer Playbook

Panduan teknis lengkap untuk arsitektur **GT4 D-Spec 7 Native HD UI (UI v5)**, alur aset grafis, keputusan rekayasa penting (termasuk jebakan yang sudah pernah diselesaikan), dan prosedur build/verifikasi cepat.

---

## 1. Peta File Utama

| File | Peran |
|---|---|
| `src/gt4r/app/dspec_menu_ui.h` | Deklarasi class `DspecMenuUi`, enum `PageKind` (14 halaman termasuk `QuickTunePopup`), cache tekstur GT4/disk, `SectorMap`, hitboxes, dan state navigasi/fade. |
| `src/gt4r/app/dspec_menu_ui.cpp` | Siklus hidup tekstur (`load_tex`, `release_textures`), SDF 9-slice anti-aliased (`draw_aa_fill`, `draw_aa_frame`), `draw_widget_image` (dengan fallback `MakerRoot` image-pack), transisi dip-to-black + deteksi modal (`SettingPopup`/`QuickTunePopup`), Garage/Online hop, serta implementasi `TopRoot`, `GameRoot`, `CategoryRoot`, `CourseRoot`, dan `ConfirmDialog`. |
| `src/gt4r/app/dspec_menu_ui_v5.cpp` | Implementasi Bab A & B v5: `MakerRoot`, `CarRoot`, `SettingPopup`, `QuickGrid`, `QuickTunePopup`, `OptionRoot`, `ReplayTheaterRoot`, `LobbyRoot`, `HomeRoot`, parser telemetri `SpecDb`, ekstraktor warna cat `collect_specdb_paints`, widget cycler `cycle_popup_widget`, `set_slider_value_live`, dan helper F1 Broadcast (`resolve_tire_badge`, `draw_slanted_quad_v`, `draw_smooth_tire_ring`, `draw_qt_tire_schematic`). |
| `src/gt4r/app/dspec_ui.h` / `dspec_ui.cpp` | Utilitas inti D-Spec 7 / GTD APEX: terjemahan `dspec::tr(en, id)` & `dspec::t()`, font HiDPI Barlow (`font_draw`, `font_center_in`, `font_right`, `font_width`, `font_clip`), gradasi `draw_grad_v`/`draw_grad_h`, SDF 9-slice (`draw_aa_fill`/`draw_aa_frame`), `draw_editorial_hero_backdrop`, `draw_settings_badge_right`, dan `compute_safe_zone(app, ui)`. |
| `src/gt4r/app/screen_hub.cpp` | Beranda / Hub — **Opsi B GT7 Editorial Left-Rail** (Anti-AI-Slop *Museum Minimalism*, 70% sinema Cadillac V-Series.R + 30% lembar kaca frosted kiri + popover `ALAT & UTILITAS`). |
| `src/gt4r/app/screen_settings.cpp` / `settings_help.cpp` | Pengaturan Aplikasi — **Opsi 2 GT7 Dark Glass Split-Deck** (*true translucent frosted glass*, rail tab `[L1]..[R1]`, `INSPEKTOR KONTEKS` 110 entri EN/ID + 4 kartu profil live 2×2). |
| `src/gt4r/app/screen_quick_race.cpp` | Balap Cepat — **Opsi C Polyphony Race Briefing** (38% banner foto sirkuit full-bleed + peta vektor GTCM, 62% pita *true translucent frosted glass*, grid sirkuit `Page::Courses`, dan kolom briefing mobil & AI). |
| `src/gt4r/app/car_icon.h` / `car_picker.cpp` / `car_preview3d.h/.cpp` | Pemilihan mobil & preview 3D showroom: `CarIcon::is_opaque()` untuk membedakan foto mod vs cutout bawaan GT4, strip 7 mobil 2D ringan + 1 panggung 3D penuh, dan `CarPreview3D::release()` untuk mencegah 5 FPS & OOM Android. |
| `src/gt4r/app/menu_cars.h` / `menu_cars.cpp` | Renderer mobil 3D untuk `CarRoot` & `SettingPopup`: `set_hide_stage`, `set_paddock_turntable`, `set_paddock_reflection`, `last_car_yaw()`, serta proyeksi 3D `draw_paddock_turntable` langsung pada bidang `y = 0`. |
| `packaging/make_brand_central_art.py` | Generator deterministik Python (Pillow, 4× supersampled) untuk `brand_central_icons.png` dan `gt4_dspec_badge.png`. |
| `packaging/dspec_ui/*.png` | **14 aset PNG HD** yang di-embed langsung ke biner lewat `CMakeLists.txt` (`gt4r_dspec_art` → `namespace gt4r::dspec_art`). |
| `docs/brand/` | Arsip identitas brand **`GTD APEX`** & **`GTD CORSA`** (`BRAND_GUIDE.md`, master lockup PNG, emblem Corsa 512×512 transparan, dan 3 konsep preview). |
| `AGENTS.md` | Aturan permanen workspace: auto-sync progres ke `Gaming-Station.`, **8 Standar Desain Anti-AI-Slop**, dan disiplin build `-Werror=narrowing` + bersih submodule. |
| `CMakeLists.txt` | Konfigurasi `GT4R_DSPEC_ART_FILES` dan custom command `EmbedFiles.cmake` untuk menghasilkan `generated/dspec_art_data.cpp`. |
| `.github/workflows/offline-android.yml` | Pipeline CI otomatis build APK `arm64-v8a` signed release saat push ke `main` + upload artifact & release `offline-latest`. |

---

## 2. Daftar Aset Embedded (`packaging/dspec_ui/`)

Semua file di bawah ini di-embed ke target `gt4r_dspec_art`. **Penting:** `gt3r::decode_png` hanya mendukung RGB/RGBA PNG — **jangan simpan PNG dalam mode palette (`P`)**.

| File PNG | Simbol C++ (`gt4r::dspec_art`) | Penggunaan |
|---|---|---|
| `title_bg.png` | `kTitleBgPng` | Latar Main Menu (`TopRoot`) |
| `gt4_logo.png` | `kGt4LogoPng` | Logo utama di Main Menu (`TopRoot`) |
| `arcade_bg.png` | `kArcadeBgPng` | Latar blur Arcade Mode (`GameRoot`) |
| `card_garage.png` | `kCardGaragePng` | Kartu Garage di `GameRoot` |
| `card_single.png` | `kCardSinglePng` | Kartu Single Race di `GameRoot` |
| `card_timetrial.png` | `kCardTimeTrialPng` | Kartu Time Trial di `GameRoot` |
| `card_2p.png` | `kCard2PPng` | Kartu 2P Battle di `GameRoot` |
| `card_online.png` | `kCardOnlinePng` | Kartu Online di `GameRoot` |
| `category_bg.png` | `kCategoryBgPng` | Latar full-bleed `CategoryRoot` |
| `world_map_bg.png` | `kWorldMapBgPng` | Peta dunia flat dark `MakerRoot` (Brand Central) |
| `brand_central_icons.png` | `kBrandCentralIconsPng` | Atlas 1024×320 RGBA (16 kolom × 5 baris, 64×64/sel) |
| `paddock_garage_bg.png` | `kPaddockGarageBgPng` | Garasi paddock flat-floor dark concrete (50mm DOF, tanpa garis lantai) |
| `gt4_dspec_badge.png` | `kGt4DspecBadgePng` | Badge motorsport miring `GT4 D-SPEC 7` (256×128 RGBA, 4× SS) |
| `gt4_dspec_settings_badge.png` | `kGt4DspecSettingsBadgePng` | Lockup UI **`GTD APEX \| SPEC II`** (emblem Corsa geometris + crimson slash `#E82438` + `GTD APEX` chevron `A` + `SPEC II` tajam, `761×160` RGBA 4× SS, rasio `4.76:1`) untuk `HubScreen`, `SettingsScreen`, dan footer `QuickRaceScreen` |

### Peta Atlas `brand_central_icons.png` (64×64 per sel)

- **Baris 0 (`y = 0..64`):** 16 bendera bulat (`ALL, USA, JPN, ITA, GER, GBR, FRA, AUS, KOR, SWE, ESP, NED, BEL, CHE, AUT, CAN`).
- **Baris 1 (`y = 64..128`):** 16 bendera persegi panjang mini (urutan sama).
- **Baris 2 (`y = 128..192`):** Ikon UI:
  - `col 0`: Helmet avatar
  - `col 1..4`: Tombol PlayStation berwarna (`Cross` biru, `Triangle` hijau, `Circle` merah, `Square` pink)
  - `col 5`: Chevron Down
  - `col 6..15` *(putih polos — di-tint saat runtime lewat `draw_brand_icon_tinted` / `dspec::draw_atlas_icon`)*:
    - `col 6`: Shifter H-pattern (Transmisi)
    - `col 7`: Setir 3-spoke (Bantuan Kemudi / Arcade Mode)
    - `col 8`: Ban & velg 5-spoke (Ban)
    - `col 9`: Panah loop (Jumlah Lap)
    - `col 10`: Gir 8-gigi (Kesulitan AI)
    - `col 11`: Segitiga Play `▶` (Mulai Balapan / OK)
    - `col 12`: Stacked Layers 3-tier (`MODS` pill)
    - `col 13`: Document/Inspector card (`CONTEXT INSPECTOR`)
    - `col 14`: Chevron Kiri `<`
    - `col 15`: Chevron Kanan `>`
- **Baris 3 (`y = 192..256`):** 16 ikon putih polos 4× SS untuk `OptionRoot` (`0=Flag, 1=Replay, 2=Screen, 3=PictureQuality, 4=Sound, 5=2P Split, 6=LAN, 7=CourseFolder, 8=Camera, 9=Gamepad, 10=WrenchGear, 11=UnitsGauge, 12=AutosaveDisk, 13=OpeningFilm, 14=Globe, 15=DataStorage`).
- **Baris 4 (`y = 256..320`):** 4 tombol PlayStation *outlined dark-glass ring* untuk dock footer `SettingsScreen` Opsi 2 (`0=Cross biru, 1=Square pink, 2=Triangle hijau, 3=Circle merah`).

Untuk meregenerasi `brand_central_icons.png` dan `gt4_dspec_badge.png`:
```bash
python3 packaging/make_brand_central_art.py
```

---

## 3. Keputusan Teknis & Pelajaran Penting (Engineering Notes)

### A. Proyeksi Turntable 3D Asli di `CarRoot` (Mengatasi Rasio Layar 20:9)
- **Masalah lama:** Turntable yang digambar di gambar backdrop 2D (16:9) bergeser ke bawah saat di-crop `draw_cover` pada layar HP 20:9, sehingga roda mobil 3D tampak berdiri di tepi piringan.
- **Solusi permanen:**
  1. `paddock_garage_bg.png` dibuat **flat concrete floor murni** (tanpa lingkaran atau garis lantai tercetak).
  2. `MenuCars::draw_paddock_turntable()` di `src/gt4r/app/menu_cars.cpp` memproyeksikan lingkaran turntable 72-segmen, cincin LED putih dingin, seam radial berputar (`-yaw_rad`), dan bayangan kontak AO langsung pada koordinat dunia **`y = 0`** menggunakan matriks `proj * view` kamera GT4.
  3. Hasilnya selalu 100% terkunci pada roda mobil di segala rasio layar (16:9, 20:9, 21:9, 4:3) + refleksi cermin 3D real-time (`set_paddock_reflection(0.22f)`).

### B. Mekanisme Input `OptionMenu` & `SliderBar` di `SettingPopup` & `QuickTunePopup`
- **Masalah lama:** Mengirim `rt.key(menu::Key::Left/Right)` langsung ke `OptionMenu` yang tertutup **diabaikan** oleh `widget_classes.cpp` (`OptionMenu` hanya menerima `Key::Accept` untuk membuka dropdown, lalu `Up`/`Down`, lalu `Accept`). Hal sama berlaku untuk `SliderBar` dengan mode `popup = 1`.
- **Solusi permanen:**
  - Helper `cycle_popup_widget()` di `src/gt4r/app/dspec_menu_ui_v5.cpp` mengoperasikan siklus lengkap `Accept` → `index` → `Accept` sehingga memicu `onPopupOpen`, `onValueChanged`, `onPopupClosed`, dan suara klik GT4 asli.
  - Untuk slider real-time di `QuickTunePopup` (Power `-20..+20%`, Weight `-10..+10%`, Top Speed), `set_slider_value_live()` memperbarui nilai slider secara langsung (mendukung D-Pad maupun tap/drag di track) dan langsung menyegarkan telemetri HP/KG/KG:HP serta tombol `RESET` ke `0%`.
  - Baik `SettingPopup` maupun `QuickTunePopup` terdaftar sebagai `is_modal` di `tick_transition()` agar muncul mulus di atas layar 3D tanpa flash hitam.

### C. Membaca Spesifikasi & Warna Pabrikan Asli dari `SpecDb`
- **Statistik & kurva dyno (`parse_car_stats`):** Menggunakan `gt4r/formats/db/car_parts.h` (`db::car_parts`, `db::Engine`, `db::Chassis`, `db::Drivetrain`, `db::Gear`) sehingga angka HP, Nm, KG, distribusi bobot F/R, batas RPM, dan bentuk kurva tenaga/torsi akurat untuk seluruh mobil — tidak pernah menampilkan `----`.
- **Warna cat asli (`collect_specdb_paints`):** `ColScroll::SelectBox` di GT4 belum terisi sebelum user menekan `X`. Karena itu warna pabrikan dibaca langsung dari tabel `CAR_VARIATION_<lang>` dan `VARIATION<lang>` (plus `<lang>_StrDB` / `UnistrDB`), sambil menghormati flag hidden-paint GT4 (`GENERIC_CAR` `row[0x12] & 2`) dan `car_color` pada `CarFace`.

### D. Skema Warna Ban F1 Pirelli & Kompatibilitas Compiler Android NDK
- **Prioritas parsing compound (`resolve_tire_badge`):** Cek `RSH`/`RH`/`R1`/`R2` **sebelum** `RS`/`SH` agar `"RSH"` tidak pernah salah cocok ke Soft (`RS`) atau Sports Hard (`SH`). Skema warna F1 autentik: Hard/Super Hard = **Putih Pirelli (`H`)**, Medium = **Kuning Emas (`M`)**, Soft/Super Soft = **Merah (`S`)**, Sports = **Cyan**, Normal = **Silver**, Dirt = **Oranye**, Snow = **Biru Es**.
- **Kapitalisasi UTF-8 (`to_upper_utf8`):** Mendukung huruf beraksen Latin-1 UTF-8 (`0xC3 0xA0..0xBE` → `-0x20`) agar nama sirkuit seperti `NÜRBURGRING` dan `CÔTE D'AZUR` tidak patah jadi `NüRBURGRING`.
- **Hindari `-Wnarrowing` di Clang NDK:** Android NDK Clang memperlakukan penyempitan `int` → `u8` di dalam inisialisasi kurung kurawal `Color{...}` sebagai **hard error** (walau GCC Linux hanya memberi warning). Selalu bungkus ekspresi dinamis dengan `u8(...)` dan uji kompilasi lokal dengan `-DCMAKE_CXX_FLAGS="-Werror=narrowing"`.

### E. Smooth Scroll, Clipping & Touch Drag (`OptionRoot`, `SettingsScreen`, `QuickRaceScreen`)
- **Viewport clipping (`SDL_SetRenderClipRect`):** Daftar yang dapat di-scroll selalu di-clip ketat ke area list (sambil menyimpan & mengembalikan clip rect sebelumnya), dan hitbox tap dipotong ke area terlihat agar item di luar viewport tidak bisa menerima sentuhan.
- **Pemisahan Auto-Scroll Fokus vs Touch Drag:** Auto-scroll untuk mengikuti fokus D-Pad hanya berjalan saat indeks fokus berubah, sehingga geser jari bebas (`PointerInput::Action::Kind::Drag`) tidak tertarik balik ke item fokus.
- **Helper Bahasa:** Gunakan `dspec::is_id()`, `dspec::tr(en, id)`, dan kamus `dspec::t()` di `src/gt4r/app/dspec_ui.cpp`.

### F. Jebakan Kritis Layar Full-Widescreen (`follows_aspect() == true`)
- **Tombol `< Kembali` tidak otomatis aktif:** Di `src/gt4r/app/app.cpp`, `App::update()` hanya mengubah klik pada `back_button_` menjadi `PadButton::Triangle` ketika `!top->follows_aspect()`.
- **Solusi wajib di setiap layar full-widescreen baru:** Simpan rect tombol `< Kembali`, panggil `ui.touch_first(back_rect)`, dan tangani langsung `PointerInput::Action::Kind::Click` pada `back_rect` serta `Action::Kind::Back` di `update()` layar tersebut (seperti pola di `SettingsScreen` dan `QuickRaceScreen`).

### G. Bahaya VRAM & OOM Android pada `CarPreview3D::draw_grid()` (`beb768b`)
- **Masalah lama:** Di `CarPickerScreen::render_maker_cars()`, memanggil `preview_.draw_grid()` untuk 1 panggung + 7 kartu strip bawah membuat **8 `CarFace` sekaligus**, dan masing-masing `CarFace` di `MenuCars::draw()` mengalokasikan `View3D` dengan render target MSAA selebar layar penuh + memuat hingga 8 model 3D showroom sekaligus (bisa >1,5–2 GB RAM/VRAM pada dealer 66 mobil / mod GT3 HD → **5 FPS + Android LMK force close**).
- **Solusi permanen:**
  - Strip thumbnail bawah wajib memakai **`CarIcon` 2D ringan** (`picture(label).draw_scaled()`).
  - Panggung utama merender **hanya 1 mobil 3D** via `preview_.draw()` dengan **`neighbors` kosong di mobile (`gt3r::platform::is_mobile()`)**.
  - Panggil `preview_.release()` saat keluar dari layar 3D kembali ke grid pabrikan agar VRAM langsung bebas.

### H. Aturan Visual, Anti-AI-Slop & Safe-Zone Android
1. **Standar Anti-AI-Slop (`AGENTS.md`):** Terapkan *Ruthless Subtraction*, nol duplikasi informasi, 1 aksi primer dominan (*off-white* solid), larang fat colored left borders / neon glow / card-in-card / eyebrow pills / ikon hiasan, warna semantik saja, dan ruang bernapas luas ala Polyphony Digital.
2. **Touch Safe-Zone:** Selalu hormati `ui.safe()` dan `dspec::compute_safe_zone(app, ui)` agar UI tidak pernah tertutup tombol sentuh Android (`L1`, `SEL`, `D-Pad`, `R1`, `START`, `△□○✕`).
3. **Sudut Melengkung (Rounded Cards):** Gunakan SDF 9-slice `dspec::draw_aa_fill` / `dspec::draw_aa_frame`. Hindari menempelkan `ui.fill(...)` persegi tajam tepat di sudut kartu.
4. **`script::Value`:** Tidak memiliki method `as_int()` — gunakan `int(std::lround(v->value.as_float()))`.

---

## 4. Verifikasi Build Lokal (Headless Linux)

Sebelum melakukan commit/push, kompilasi objek yang diubah secara lokal tanpa perlu paket X11/Wayland/ALSA dengan `-Werror=narrowing`:

```bash
cmake -B build-check -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSDL_UNIX_CONSOLE_BUILD=ON -DSDL_X11=OFF -DSDL_WAYLAND=OFF \
  -DSDL_AUDIO=OFF -DSDL_DBUS=OFF -DSDL_LIBUDEV=OFF \
  -DCMAKE_CXX_FLAGS="-Werror=narrowing"

cmake --build build-check --target libgt4r_dspec_art.a \
  CMakeFiles/gt4r.dir/src/gt4r/app/dspec_ui.cpp.o \
  CMakeFiles/gt4r.dir/src/gt4r/app/screen_quick_race.cpp.o
```

> **Penting sebelum commit:** Proses configure CMake menerapkan `patches/engine/*.patch` ke dalam submodule `engine/gt3r`. Selalu bersihkan direktori build sementara dan reset submodule agar `git status` tetap bersih:
> ```bash
> rm -rf build-check
> git -C engine/gt3r checkout -- . && git -C engine/gt3r clean -fd
> ```
> Untuk commit khusus dokumentasi saja (tanpa mengubah kode/aset APK), tambahkan `[skip ci]` di pesan commit agar GitHub Actions tidak mengulang build APK identik.
