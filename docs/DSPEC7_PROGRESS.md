# GT4 D-Spec 7 — Progress Log & Roadmap

Catatan progres pengembangan **GT4 D-Spec 7** (fork Android offline dari GT4 R-Spec / Gran Turismo 4 Spec II Revisited) dengan fokus rombak antarmuka **Native HD UI v5 (GT7 Dark Glass & AC EVO Paddock)**, dukungan penuh kontrol sentuh Android, bahasa **English / Bahasa Indonesia**, serta fitur balap & kamera modern.

- **Package ID Android:** `org.gt4revisited.gt4r.specii.offline` (side-by-side, tidak bentrok dengan build upstream)
- **Launcher Label:** `GT4 D-Spec 7`
- **Signing:** Release permanen via GitHub Actions secret (`offline-android.yml`)
- **Direct Download APK:** Release tag [`offline-latest`](https://github.com/haikalmumtaz111-cyber/GT4-SpecII-Revisited-Offline/releases/tag/offline-latest) (`GT4-D-Spec-7-arm64.apk`)
- **Panduan Teknis & Arsitektur:** [`docs/DSPEC7_ARCHITECTURE.md`](DSPEC7_ARCHITECTURE.md)

---

## 1. Status Menu Native HD UI v5

Semua menu utama berjalan di atas **script, audio, save state, database SpecDb, dan renderer 3D asli GT4** (zero perubahan perilaku core game), dengan tampilan HD native melalui `DspecMenuUi`.

### Bab A — Core Racing Flow

| # | Halaman GT4 | Konsep Desain | Status | Verifikasi di HP Android | Catatan & Commit Kunci |
|---|---|---|---|---|---|
| 1 | `TopRoot` | Main Menu — Asymmetric Left Glass Panel (Opsi B) | **Selesai** | ✅ Terverifikasi | `67d11f2`, `4288ab7`, `efca775` — HiDPI Barlow, safe-zone, smooth dip-to-black |
| 2 | `GameRoot` | Arcade Mode — Forza 5-Card Grid + Garage/Online Hops | **Selesai** | ✅ Terverifikasi | `67d11f2`, `85533cd`, `4288ab7` — Hop aman Arcade ↔ GT Mode Garage & Online |
| 3 | `CategoryRoot` | Track Category — Ide 3 Full-Bleed Asymmetric List | **Selesai** | ✅ Terverifikasi | `41579fd`, `efca775` — Judul mode dinamis, SDF anti-aliased frame |
| 4 | `CourseRoot` | Circuit Select — GT7 World Circuits + Real RNW4 Sector Map | **Selesai** | ✅ Terverifikasi | `41579fd` — Peta sirkuit real S1/S2/S3 dari data RNW4 + Normal/Reverse |
| 5 | `MakerRoot` | Dealer / Brand Central — World Map + Circular Flag Rail | **Selesai** | ✅ Terverifikasi | `f1d04a9` — Peta dunia flat dark, atlas bendera 4× SS, `ArcadeProject::MakerData` & `CarData`, corner-bracket focus |
| 6 | `CarRoot` | Car Showroom — AC EVO Paddock 3D Showroom | **Selesai** | ✅ Terverifikasi | `c6b0aab`, `c00fc47`, `76e8f07`, `7971f8f` — True 3D `y=0` turntable berputar + refleksi lantai 3D real-time, SpecDb dyno/paints asli, badge `GT4 D-SPEC 7`, header kaca transparan |
| 7 | `SettingPopup` | Driving Options (`OPSI MENGEMUDI`) — Frosted Glass Modal | **Selesai** | ✅ Terverifikasi | `7971f8f` — Fix input `OptionMenu`/`SliderBar` (Kiri/Kanan/`X`/Tap), label & ikon 4× SS, latar 3D mobil bersih |
| 8 | `QuickGrid` | Pre-Race Starting Grid — F1 Broadcast Grid | **Selesai** | ✅ Terverifikasi | `7d5fea2` — Rombak total F1 Broadcast: banner miring `GT4 D-SPEC 7` + bendera negara sirkuit, tabel HiDPI Barlow + `HP`/`KG` asli `SpecDb`, corner slash `01..06`, cincin ban F1 smooth, dock crimson glass |
| 9 | `QuickTunePopup` | Quick Tune-up (`QUICK TUNE // CAR SETUP`) — F1 Pit Wall (Opsi 2) | **Selesai** | ✅ Terverifikasi | `89f87a0` — Banner miring `GT4 D-SPEC 7` + sub-banner nama mobil, slider zero-center Power/Weight/Top Speed + Driving Aids/Transmission, Live Telemetry delta HP/KG/KG:HP real-time, Tire Strategy + skematik 4-roda live (Hard = Putih F1, Medium = Kuning, Soft = Merah), dock crimson glass |

### Bab B — Supporting Menus & Dialog Global

| # | Halaman GT4 | Konsep Desain | Status | Catatan |
|---|---|---|---|---|
| 10 | `ConfirmDialog` | Modal Konfirmasi Native (Global) | **Selesai** | ✅ Terverifikasi (`efca775`) — Menggantikan dialog mentah GT4 secara global |
| 11 | `OptionRoot` | Game Options (`GAME OPTIONS // SYSTEM`) — F1 Pit Wall 3-Column (Opsi 2) | **Selesai** | ✅ Terverifikasi (`0e3d71d`) — 3 kolom (`KATEGORI` \| `PENGATURAN` \| `DETAIL MODUL`), seluruh 6 kategori Spec II muat rapi, smooth auto-scroll + touch drag + `SDL_SetRenderClipRect`, 16 ikon 4× SS (Row 3), `L1`/`R1` & D-Pad, dock crimson glass |
| 12 | `ReplayTheaterRoot` | Replay Theater — Showcase Cards + Tip FPV Drone | **Implementasi Awal** | `34e0694` — Antrean audit & polish preview |
| 13 | `LobbyRoot` | Online Battle Home — 5-Item Left Glass Hub | **Implementasi Awal** | `34e0694` — Antrean audit & polish preview |
| 14 | `HomeRoot` | GT Mode Home / Garage — Minimalist Left Sidebar | **Implementasi Awal** | `34e0694` — Antrean audit & polish preview |

**Ringkasan Cakupan Menu In-Game:** **11 / 14 halaman selesai & terverifikasi di HP Android** (Bab A **9/9 = 100%**, Bab B **2/5**).

### Layar Aplikasi (`src/gt4r/app/screen_*.cpp` & `car_picker.cpp`)

| # | Layar / File | Konsep Desain | Status | Verifikasi di HP | Catatan |
|---|---|---|---|---|---|
| 1 | `HubScreen` (`screen_hub.cpp`) | Opsi B — GT7 Editorial Left-Rail *(Museum Minimalism)* | **Selesai** | ✅ Terverifikasi | `a3c8896` — 70% sinema Cadillac V-Series.R + 30% lembar kaca frosted + popover `ALAT & UTILITAS` |
| 2 | `SettingsScreen` (`screen_settings.cpp`, `settings_help.cpp`) | Opsi 2 — GT7 Dark Glass Split-Deck | **Selesai** | ✅ Terverifikasi | `f4180f5` → `a512729` — True frosted glass, 110 entri `INSPEKTOR KONTEKS` EN/ID, 4 kartu profil live 2×2 |
| 3 | `QuickRaceScreen` (`screen_quick_race.cpp`) | Opsi C — Polyphony Race Briefing | **Selesai** | ✅ Terverifikasi | `05395ff` → `beb768b` — 38% hero sirkuit + 62% *true frosted glass*, 100% EN/ID, `< Kembali` & logo `GTD APEX` tajam |
| 4 | `CarPickerScreen` (`car_picker.cpp`) | Performa & VRAM Fix *(Visual masih 16:9 klasik)* | **Fix Performa** | ✅ Terverifikasi | `beb768b` — Fix 5 FPS & Android OOM (strip 7 mobil 2D + 1 mobil 3D + `release()`); antre rombak UI 22:9 |
| 5 | `SavesScreen` (`screen_saves.cpp`, `screen_earlier_saves.cpp`) | Belum dirombak *(Prioritas Tinggi)* | **Belum** | — | Masih `PageRows` / `NativePage` klasik, English-only |
| 6 | `ControlsScreen` (`screen_controls.cpp`, `screen_touch_editor.cpp`) | Belum dirombak *(Prioritas Tinggi)* | **Belum** | — | Mapping gamepad & touch layout masih klasik |
| 7 | `EventCreatorScreen` (`screen_event_creator.cpp`) | Belum dirombak *(Prioritas Tinggi)* | **Belum** | — | Pembuat event kustom masih klasik |
| 8 | `DatabaseScreen` / `SaveEditorScreen` / `SuspendedScreen` | Belum dirombak *(Prioritas Menengah)* | **Belum** | — | Database mobil, Editor Save, & Lanjut Balap masih klasik |
| 9 | Developer / Online / Model Viewer / Asset Browser | Belum dirombak *(Prioritas Rendah)* | **Belum** | — | Utilitas lanjutan (`developer_`, `screen_online*`, `screen_model_viewer`, `screen_browser`, `screen_wheel_choice`) |

- **Panduan Brand & Arsip Logo (`GTD APEX` & `GTD CORSA`):** [`docs/brand/BRAND_GUIDE.md`](brand/BRAND_GUIDE.md)
- **Aturan Workspace & Standar Anti-AI-Slop:** [`AGENTS.md`](../AGENTS.md)

---

## 2. Ringkasan Progres per Aspek

### A. Aspek UI, Visual & Anti-AI-Slop
- **Identitas Visual Terpadu (GT7 Dark Glass × AC EVO Paddock × F1 Pit Wall):** Header miring `GT4 D-SPEC 7` + garis atas merah crimson, panel kaca obsidian semi-transparan dengan kurva SDF anti-aliased (`draw_aa_fill`/`draw_aa_frame`), dock aksi bawah yang konsisten di seluruh alur balap & sistem, serta **`D-Spec 7 Settings` (`SettingsScreen`, Opsi 2 GT7 Dark Glass Split-Deck)** full-widescreen dengan lockup horizontal `GT4 D-SPEC 7`, pill interaktif `EN / ID` & `N MODS`, rail tab horizontal `[L1]..[R1]` bergaris merah, list kartu kaca smooth-scroll + slider thumb merah, dan `CONTEXT INSPECTOR` 2×2 profil live.
- **Tipografi HiDPI Barlow & UTF-8:** Seluruh layar baru memakai font Barlow Condensed/Body tajam (`dspec::font_*`) dengan dukungan huruf kapital UTF-8 Latin-1 (`NÜRBURGRING`, `CÔTE D'AZUR`).
- **Aset 4× Supersampled Deterministik:** 14 file PNG embedded (`packaging/dspec_ui/`), termasuk atlas `brand_central_icons.png` (`1024×320`, 16×5 sel 64×64) berisi 16 bendera bulat, 16 bendera mini, tombol PlayStation berwarna & *outlined dark-glass ring* (Row 4), ikon opsi balap + layers/inspector/chevrons, dan **16 ikon sistem `OptionRoot` (Row 3)**, serta lockup `gt4_dspec_badge.png` & `gt4_dspec_settings_badge.png`.
- **Zero Fake Data:** Tidak ada tombol Xbox palsu, jam/cuaca palsu, atau angka fiktif — seluruh HP, KG, rasio KG/HP, kurva dyno, warna cat pabrikan, panjang trek RNW4, jumlah mobil per negara, profil live `SettingsScreen`, dan daftar modul `OptionRoot` ditarik langsung dari engine & database GT4.

### B. Aspek 3D Showroom & Integrasi Engine GT4
- **True 3D `y=0` Spinning Turntable (`CarRoot`):** Piringan putar 72-segmen + cincin LED + seam radial berputar sinkron `yaw` mobil + bayangan kontak AO diproyeksikan langsung via matriks `proj * view` GT4 di atas garasi flat-floor, bebas pergeseran rasio 20:9, ditambah refleksi lantai 3D real-time (`set_paddock_reflection`).
- **Data `SpecDb` & RNW4 Asli:** Kurva dyno & spesifikasi (`db::car_parts`), warna pabrikan (`CAR_VARIATION_*`/`VARIATION*` + filter hidden-paint bit `row[0x12] & 2`), serta peta sirkuit S1/S2/S3 & panjang lintasan asli RNW4.
- **Skema Ban F1 Pirelli Autentik (`resolve_tire_badge`):** Hard/Super Hard (`RSH`/`RH`/`R1`/`R2`) = **Putih Pirelli (`H`)**, Medium (`RM`/`R3`) = **Kuning Emas (`M`)**, Soft/Super Soft (`RS`/`RSS`/`R4`/`R5`) = **Merah (`S`)**, Sports = **Cyan**, Normal = **Silver**, Dirt = **Oranye**, Snow = **Biru Es**.

### C. Aspek Kontrol, Input & Android Touch UX
- **Touch Safe-Zone Engine (`compute_safe_zone`):** Tata letak otomatis menjauhi tombol virtual Android (`L1`, `SEL`, `D-Pad`, `R1`, `START`, `△□○✕`) pada layar lebar 20:9.
- **Input Widget GT4 Native:** `cycle_popup_widget` untuk `OptionMenu`/`SliderBar` di `SettingPopup`, `set_slider_value_live` (D-Pad + tap/drag track + `RESET` ke `0%`) di `QuickTunePopup`, navigasi 3-kolom + `L1`/`R1` + smooth auto-scroll + touch drag + `SDL_SetRenderClipRect` di `OptionRoot`, serta full-widescreen Split-Deck touch/drag/slider/chevron + shortcut pill `EN / ID` & `MODS` di `SettingsScreen`.
- **Transisi Modal Bebas Flash:** `SettingPopup` & `QuickTunePopup` terdaftar sebagai modal (`is_modal`) agar muncul mulus di atas layar 3D tanpa kedipan hitam.

### D. Aspek Lokalisasi & Fitur Balap/Kamera
- **Dwibahasa English / Bahasa Indonesia (`dspec::tr`, `dspec::is_id()`):** Pengalihan bahasa instan untuk judul, label opsi, deskripsi modul `OptionRoot`, telemetri, dan tombol aksi.
- **F1 2026 Telemetry HUD:** Indikator ERS / S-Mode / Overtake, dynamic rotating minimap auto-zoom + badge sektor anti-tabrakan, dan stopwatch Fastest Lap (`f59f6ff`, `f1e830a`).
- **Universal Real-Time FPV Cinema Drone Camera:** Kamera drone sinematik di semua replay (`R1` ganti mode, `L1` matikan) (`4a368d6`).
- **Custom Offline AI Tuning:** Pengaturan pace & grip ban AI offline fleksibel.

### E. Aspek Build, CI/CD & Rilis Android
- **Pipeline Otomatis (`.github/workflows/offline-android.yml`):** Setiap push ke `main` mem-build APK `arm64-v8a` signed release permanen (`ccache` + Gradle cache), menyimpan arsip di **Actions Artifacts (30 hari)**, dan menimpa langsung rilis [`offline-latest`](https://github.com/haikalmumtaz111-cyber/GT4-SpecII-Revisited-Offline/releases/tag/offline-latest).
- **Kompatibilitas Clang Android NDK:** Verifikasi kompilasi lokal headless CMake/Ninja sebelum push + aturan ketat cast `u8(...)` di `Color{...}` untuk mencegah error `-Wnarrowing`.
- **Status Rilis Permanen (`v1.0`):** Sengaja ditunda sampai seluruh halaman tersisa selesai digarap & dites.

---

## 3. Kronologi Commit Utama (Terbaru → Terlama)

| Commit | Ringkasan Perubahan |
|---|---|
| `beb768b` | **Fix Kritis `CarPickerScreen` (5 FPS & OOM Force Close) + Fix `< Kembali` & 7 Polish `QuickRaceScreen` Opsi C + Badge `GTD APEX` Lebih Tajam (✅ Terverifikasi di HP Android):** (1) bereskan bug fatal `CarPickerScreen` (`car_picker.cpp` + `car_preview3d.h/.cpp`) yang me-render 8 full-screen MSAA 3D framebuffer sekaligus (strip 7 mobil bawah diganti `CarIcon` 2D ringan instan, panggung utama fokus 1 mobil 3D penuh, nol preload 3D tetangga di mobile, plus `CarPreview3D::release()` saat kembali ke grid pabrikan — dealer 66 mobil Toyota terverifikasi mulus tanpa crash); (2) fix tombol sentuh `< Kembali` di seluruh subhalaman `QuickRaceScreen` (termasuk `Page::Courses`); (3) polish 7 titik Opsi C: panel bawah 62% *true translucent frosted glass* menembus foto sirkuit penuh, deteksi `CarIcon::is_opaque()` untuk framing vignette halus pada foto mod car & ground-shadow pada cutout bawaan GT4, `Page::Top` bebas duplikasi heading (`MULAI CEPAT`) + mobil & tombol CTA kanan sinkron, lokalisasi Bahasa Indonesia 100% (seluruh kategori Event/Lisensi/Misi + `Ke-1 (Pole)`/`Ke-10`), hapus garis vertikal dobel scrollbar `\| \|`, scrim kanan atas peta vektor, serta pertebal `SPEC II` & crimson slash di `gt4_dspec_settings_badge.png` + footer `26px` (`badge_h 18.5px`). |
| `05395ff` | **Logo UI Baru `GTD APEX \| SPEC II` + `QuickRaceScreen` (Balap Cepat) Opsi C Polyphony Race Briefing:** ganti badge UI 4× SS (`packaging/dspec_ui/gt4_dspec_settings_badge.png`) ke emblem monogram apex/chicane geometris Corsa + garis miring merah tipis + wordmark **`GTD APEX`** (chevron `A`) + `SPEC II`, tambah `dspec::draw_settings_badge_right`, dan rombak penuh `screen_quick_race.cpp` ke full-widescreen 22:9 (`follows_aspect`) Anti-AI-Slop: top 38% banner foto sirkuit full-bleed live + peta vektor GTCM melayang bersih tanpa kotak + `< Kembali \| BALAP CEPAT` + judul sirkuit & metadata real; lower 62% pita kaca gelap terpadu dengan daftar smooth-scroll tipografis berbar *off-white* solid (grid foto sirkuit tanpa badge pelangi di `Page::Courses`), kolom briefing mobil & AI kanan (spek monokrom + tombol primer lebar `MULAI BALAP`), serta footer berlogo `GTD APEX`. |
| `a3c8896` | **`HubScreen` (Beranda GT4 D-Spec 7) Opsi B GT7 Editorial Left-Rail — Anti-AI-Slop Museum Minimalism (✅ Terverifikasi di HP Android):** rombak penuh `screen_hub.cpp` + helper `dspec::draw_editorial_hero_backdrop` di `dspec_ui.h/.cpp` mengikuti standar Anti-AI-Slop: 70% kanan layar 100% sinema murni Cadillac V-Series.R Hypercar (framing bergeser halus agar sayap belakang bebas dari panel kiri + kelanjutan motion-blur mulus tanpa sambungan, nol kotak/chip kanan, hanya `ID \| 19:26` tenang di kanan atas & prompt `{Arrows} pilih  {Cross} buka` di kanan bawah), 30% kiri 1 lembar kaca frosted gelap transparan (`alpha 154`) tanpa kotak-di-dalam-kotak berisi lockup 4× SS `GT4 D-SPEC 7 / SPEC II REVISITED`, metadata disc singkat (`SCUS-97436 • Spec II v1.10`), daftar aksi primer tipografis dengan sorot bar *off-white* solid (`MAIN GT4`, `BALAP CEPAT`, `KEMBALI KE GAME`, opsional `LANJUT BALAP`), indeks utilitas 2 kolom terbuka (`MOD (N)`, `PENGATURAN`, `KONTROL` \| `DATA SAVE`, `BUAT EVENT`, `LAINNYA...`), deskripsi konteks bawah, dan popover kaca frosted `ALAT & UTILITAS` yang serasi di sebelah kanan rail. |
| `7984073` | **Standar Desain Anti-AI-Slop (`AGENTS.md`):** menanam aturan disiplin desain Anti-AI-Slop (Ruthless Subtraction, nol duplikasi info, hierarki tegas, larang klise dekorasi AI, warna semantik, breathing room Polyphony Digital, real states, & self-critique) permanen di repo. |
| `be07617` | **Auto-Sync Rules (`AGENTS.md`):** menambahkan aturan sinkronisasi progres otomatis ke `Gaming-Station.` dan mencatat verifikasi `SettingsScreen` (`a512729`). |
| `a512729` | **`SettingsScreen` Polish & Verifikasi HP Android (✅):** upgrade ke *true translucent frosted glass* (`vignette_alpha = 26`, panel `alpha 136–138`, baris `alpha 88`, strip merah kiri ramping `2.2px`), 100% lokalisasi Bahasa Indonesia di `settings_help.cpp` (110 entri) & `dspec_ui.cpp` (tab Mod, prompt footer, status mod `Aktif \| ...`), badge `gt4_dspec_settings_badge.png` lebih tegas, chevron & ikon pill lebih besar, soft scroll edge fade, scrollbar ramping inset, dan proporsi `INSPEKTOR KONTEKS` 2×2 seimbang. |
| `f4180f5` | **`SettingsScreen` (`D-Spec 7 Settings`) Opsi 2 GT7 Dark Glass Split-Deck Overhaul:** rombak total layar pengaturan aplikasi ke full-widescreen (`follows_aspect`) dengan backdrop garasi paddock, header kaca frosted + lockup 4× SS baru `gt4_dspec_settings_badge.png` + pill interaktif `EN / ID` & `N MODS`, rail tab horizontal `[L1]..[R1]` bergaris merah aktif, panel kiri 67.5% kartu kaca smooth-scroll + clipping + fokus aksen merah kiri + slider thumb merah + tag `ANDROID`, panel kanan `CONTEXT INSPECTOR` + 4 kartu profil live 2×2 per tab, dan dock footer penuh dengan ikon tombol PlayStation *outlined ring* 4× SS. |
| `0e3d71d` | **OptionRoot Opsi 2 F1 Pit Wall Overhaul + Fix Scroll:** Rombak total `OptionRoot` (`GAME OPTIONS // SYSTEM`) menjadi 3 kolom (`CATEGORIES` \| `SETTINGS` \| `MODULE DETAIL`) dengan latar paddock gelap, banner miring `GT4 D-SPEC 7`, 16 ikon 4× supersampled baru di Row 3 `brand_central_icons.png`, smooth auto-scroll + touch drag + `SDL_SetRenderClipRect` + scrollbar, deskripsi & poin `INCLUDES` EN/ID, serta dock crimson glass (`OPEN SETTING ✕` / `BACK △`). |
| `cb6429e` | **Sinkronisasi Dokumentasi:** Update `docs/DSPEC7_ARCHITECTURE.md` & `docs/DSPEC7_PROGRESS.md` pasca selesai Bab A. |
| `a6836a9` | **Fix Warna Badge Ban Hard (`RSH`/`RH`):** Mengubah warna ring/kapsul ban Racing Hard & Super Hard menjadi Putih Pirelli F1 (bukan merah Soft) agar kontras jelas di `QuickTunePopup` & `QuickGrid`. |
| `89f87a0` | **QuickTunePopup F1 Pit Wall Overhaul (Opsi 2):** Rombak total `QuickTunePopup` (`QUICK TUNE // CAR SETUP`) dengan header miring `GT4 D-SPEC 7`, slider zero-center interaktif Power/Weight/Top Speed + selector Driving Aids/Transmission, kartu Live Telemetry HP/KG/KG:HP dengan badge delta hijau/merah + bar stock-vs-tuned, kartu Tire Strategy lengkap dengan skematik sasis 4-roda live, serta dock crimson glass (`APPLY SETUP / RESET / CANCEL`) dengan dukungan penuh D-Pad, `X`/`△`, dan tap/drag sentuh. |
| `7d5fea2` | **QuickGrid F1 Broadcast Overhaul:** Banner miring `GT4 D-SPEC 7` + bendera negara sirkuit, tabel HiDPI Barlow + `HP`/`KG` asli `SpecDb`, corner slash `01..06`, cincin ban F1 smooth 32-segmen + fix prioritas warna `RSH`/`RH` sebelum `RS`, support huruf kapital UTF-8 Latin-1 (`NÜRBURGRING`), dan dock crimson glass. |
| `25e952b` | **Dokumentasi & Rapih Repo:** Menambahkan `docs/DSPEC7_PROGRESS.md`, `docs/DSPEC7_ARCHITECTURE.md`, dan ringkasan fork di `README.md`. |
| `7971f8f` | **CarRoot 5-point polish & SettingPopup overhaul + input fix:** Badge motorsport `GT4 D-SPEC 7` 4× SS, header kaca transparan + gradasi garis merah halus, warna asli langsung dari `SpecDb` (`CAR_VARIATION_*`/`VARIATION*`), hapus bug garis merah nongol di kartu telemetri; perbaiki bug input `OptionMenu`/`SliderBar` di `SettingPopup` via `cycle_popup_widget` + rombak visual modal frosted glass + ikon opsi 4× SS. |
| `76e8f07` | **True 3D `y=0` Spinning Turntable:** Proyeksi piringan putar 3D 72-segmen + cincin LED + seam radial yang berputar sinkron dengan `yaw` mobil dan bayangan kontak AO langsung dari matriks kamera `proj * view` GT4 di atas garasi flat-floor (mengatasi ketidakcocokan perspektif 2D di layar 20:9). |
| `c00fc47` | **CarRoot Realism Upgrade:** Refleksi lantai 3D real-time (`set_paddock_reflection`), paralaks latar sinkron `last_car_yaw()`, cache emblem pabrikan (`maker_logo_cache_`) + fallback image-pack `MakerRoot`. |
| `c6b0aab` | **CarRoot AC EVO Paddock Overhaul:** Garasi paddock HD, `MenuCars::set_hide_stage(true)`, telemetri dyno real dari `db::car_parts` (`Engine`, `Chassis`, `Drivetrain`, `Gear`), sinkronisasi highlight filmstrip dengan `current_car_code`. |
| `f1d04a9` | **MakerRoot Brand Central Overhaul:** Peta dunia dark flat, atlas bendera bulat & mini 4× SS (`brand_central_icons.png`), data negara & jumlah mobil dari VM `ArcadeProject::MakerData`/`CarData`, kartu fokus corner-bracket glowing. |
| `efca775` | **UI v5 Tahap 1:** Pembersihan aset anti-AI-slop, tipografi HiDPI Barlow, sistem `TouchSafeZone`, dan `ConfirmDialog` native. |
| `34e0694` | **UI v5 Fondasi Bab A & B:** Kerangka lengkap 12 halaman flagship native HD UI. |
| `4a368d6` | **FPV Cinema Drone Camera:** Kamera drone real-time universal untuk replay. |
| `41579fd` | **UI v4:** Kurva SDF anti-aliased 9-slice, `CategoryRoot` Ide 3, `CourseRoot` dengan peta sektor RNW4 S1/S2/S3. |
| `4288ab7` | **UI v3:** Main Menu asimetris kiri, transisi fade halus antar halaman, touch-safe margins. |
| `67d11f2` | **UI v1/v2:** Rombak awal Main Menu, Forza 5-Card Arcade Mode, dan 4-Wing Category Select. |
| `6741c90` | **Rilis Awal GT4 D-Spec 7:** Tema GT7 Dark Glass, switch EN/ID, ikon & hero art baru, serta release signing permanen Android. |

---

## 4. Rencana Berikutnya (Next Up)

1. **Rombak layar aplikasi tersisa** (`Data Save`, `Kontrol`, `Buat Event`, `Database Mobil`, `Editor Save`, `Lanjut Balap`, serta rombak visual `CarPickerScreen` bila diinginkan).
2. **Audit & Rombak Sisa Bab B** satu per satu berdasarkan screenshot perangkat asli & persetujuan preview:
   - `ReplayTheaterRoot` (Replay Theater)
   - `LobbyRoot` (Online Battle Home)
   - `HomeRoot` (GT Mode Home / Garage)
3. **Rebranding Penuh ke `GTD APEX` (Garapan Selanjutnya):** ganti ikon aplikasi Android (`packaging/icon.png` + `mipmap-*` memakai emblem geometris Corsa), nama launcher HP (`GT4 D-Spec 7` → `GTD APEX`), dan badge in-game (`gt4_dspec_badge.png` / `gt4_logo.png`).
4. **Polish Opsional & Tag Rilis Permanen (`v1.0`):** Setelah seluruh menu target terverifikasi stabil di HP, kunci rilis permanen terpisah (`v1.0`) di GitHub Releases agar tidak tertimpa update `offline-latest`.
