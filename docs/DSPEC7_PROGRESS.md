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
| 10 | `ConfirmDialog` | Modal Konfirmasi Native (Global) | **Selesai** | `efca775` — Menggantikan dialog mentah GT4 secara global |
| 11 | `OptionRoot` | Game Options (`GAME OPTIONS // SYSTEM`) — F1 Pit Wall 3-Column (Opsi 2) | **Selesai (⏳ Siap dites)** | Rombak total 3-kolom (`CATEGORIES` \| `SETTINGS` \| `MODULE DETAIL`), fix smooth auto-scroll + touch drag + `SDL_SetRenderClipRect`, 16 ikon 4× SS baru (Row 3), navigasi `L1`/`R1` & D-Pad, dock crimson glass |
| 12 | `ReplayTheaterRoot` | Replay Theater — Showcase Cards + Tip FPV Drone | **Implementasi Awal** | `34e0694` — Antrean polish preview |
| 13 | `LobbyRoot` | Online Battle Home — 5-Item Left Glass Hub | **Implementasi Awal** | `34e0694` — Antrean polish preview |
| 14 | `HomeRoot` | GT Mode Home / Garage — Minimalist Left Sidebar | **Implementasi Awal** | `34e0694` — Antrean polish preview |

---

## 2. Fitur Unggulan Lain di GT4 D-Spec 7

- **Bahasa English / Bahasa Indonesia (`dspec::tr`)**: Pengalihan bahasa instan dari Settings/Hub untuk seluruh menu native HD.
- **F1 2026 Telemetry HUD**: Indikator ERS / S-Mode / Overtake, dynamic rotating minimap dengan auto-zoom & badge sektor anti-tabrakan, serta stopwatch Fastest Lap (`f59f6ff`, `f1e830a`).
- **Universal Real-Time FPV Cinema Drone Camera**: Kamera drone sinematik di semua replay (`R1` untuk ganti mode, `L1` untuk mematikan) (`4a368d6`).
- **Custom Offline AI Tuning**: Pengaturan pace & grip ban AI offline yang fleksibel.
- **Android Touch Safe-Zone Engine**: Tata letak otomatis menjauhi tombol virtual `L1`, `SEL`, `D-Pad`, `R1`, `START`, dan `△□○✕` pada layar lebar (20:9 / notch).

---

## 3. Kronologi Commit Utama (Terbaru → Terlama)

| Commit | Ringkasan Perubahan |
|---|---|
| *terbaru* | **OptionRoot Opsi 2 F1 Pit Wall Overhaul + Fix Scroll:** Rombak total `OptionRoot` (`GAME OPTIONS // SYSTEM`) menjadi 3 kolom (`CATEGORIES` \| `SETTINGS` \| `MODULE DETAIL`) dengan latar paddock gelap, banner miring `GT4 D-SPEC 7`, 16 ikon 4× supersampled baru di Row 3 `brand_central_icons.png`, smooth auto-scroll + touch drag + `SDL_SetRenderClipRect` + scrollbar, deskripsi & poin `INCLUDES` EN/ID, serta dock crimson glass (`OPEN SETTING ✕` / `BACK △`). |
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

1. **Verifikasi `OptionRoot` (`GAME OPTIONS // SYSTEM`) di HP Android** (cek tampilan 3-kolom F1 Pit Wall, tes ganti kategori via tap / `L1`/`R1` / D-Pad Kiri-Kanan, tes scroll & drag pada `MISCELLANEOUS`, dan buka sub-pengaturan).
2. **Audit & Polish sisa Bab B** (`ReplayTheaterRoot`, `LobbyRoot`, `HomeRoot`) satu per satu berdasarkan hasil tes perangkat asli.
3. **Modernisasi Menu Tambahan & Tag Rilis Permanen (`v1.0`)** setelah seluruh menu yang diinginkan terverifikasi stabil.
