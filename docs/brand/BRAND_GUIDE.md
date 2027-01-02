# GTD APEX & GTD CORSA — Brand Identity & Rebranding Guide

Arsip resmi identitas visual **GTD APEX** (aktif di UI aplikasi sejak commit `05395ff` → `beb768b`) beserta konsep cadangan **GTD CORSA** dan **GTD EVO** agar seluruh aset logo, spesifikasi warna, tipografi, dan checklist rebranding penuh tersimpan permanen di Git.

---

## 1. Identitas Aktif: `GTD APEX | SPEC II`

User memilih kombinasi terbaik dari eksplorasi brand:
- **Nama Brand Aktif:** **`GTD APEX`** *(sub-label: **`SPEC II`**)*
- **Emblem:** **Monogram geometris pita tunggal *apex/chicane* `GTD CORSA`** (putih bersih, tajam, minimalis)
- **Aksen Pemisah:** Garis miring merah motorsport tipis (`#E82438`)
- **Wordmark:** **`GTD`** (putih solid tebal `#FAFCFF`) + **`APEX`** (platinum perak `#D6DEEA` dengan potongan *chevron* khusus pada huruf **`A`**)
- **Subjudul:** **`S P E C   I I`** rata bawah sejajar alas emblem (`#D0D8E6`, dipertebal agar tetap terbaca tajam di footer `18.5px`)

### Arsip File Aset di Folder Ini (`docs/brand/`)

| File | Spesifikasi | Kegunaan |
|---|---|---|
| [`gtd_apex_lockup_master.png`](gtd_apex_lockup_master.png) | `761×160` RGBA transparan (4× SS, rasio `4.76:1`) | Master lockup aktif — identik dengan `packaging/dspec_ui/gt4_dspec_settings_badge.png` (dipakai di `HubScreen`, `SettingsScreen`, `QuickRaceScreen`) |
| [`gtd_corsa_emblem_standalone.png`](gtd_corsa_emblem_standalone.png) | `512×512` RGBA transparan | Emblem tunggal *apex/chicane* Corsa — siap pakai sebagai dasar ikon launcher Android (`packaging/icon.png` + `mipmap-*`) pada tahap Rebranding Penuh |
| [`preview_gtd_apex_concept.jpg`](preview_gtd_apex_concept.jpg) | Referensi konsep `GTD APEX` | Referensi wordmark `GTD APEX` (potongan chevron `A`) & garis merah tipis |
| [`preview_gtd_corsa_concept.jpg`](preview_gtd_corsa_concept.jpg) | Referensi konsep `GTD CORSA` | Referensi emblem geometris Corsa + **identitas cadangan** bila suatu saat ingin beralih ke `GTD CORSA` |
| [`preview_gtd_evo_concept.jpg`](preview_gtd_evo_concept.jpg) | Referensi konsep `GTD EVO` | Arsip eksplorasi alternatif |

---

## 2. Token Visual & Standar Desain (Anti-AI-Slop)

| Elemen | Nilai / Aturan |
|---|---|
| **Emblem / Teks Primer** | `#F6F9FE` – `#FAFCFF` (putih bersih, nol neon) |
| **Teks Sekunder (`APEX` / `SPEC II`)** | `#D6DEEA` / `#D0D8E6` |
| **Aksen Motorsport (Semantik)** | `#E82438` (crimson tipis — hanya untuk identitas slash, tab aktif, dan peringatan) |
| **Kaca Gelap Translucent** | Obsidian `#0D121B` – `#090D14`, alpha `154–218` di atas foto/paddock asli (selalu tembus lembut, jangan pekat mati) |
| **Fokus Primer** | Bar / tombol *off-white* solid (`#EEF1F6`) dengan teks gelap (`#12161E`) |
| **Tipografi UI** | `BarlowCondensed-SemiBold` (judul) & `BarlowSemiCondensed-Medium` (isi) via `dspec::font_*` |
| **Aturan Anti-AI-Slop** | Tertanam permanen di [`AGENTS.md`](../../AGENTS.md): *Ruthless Subtraction*, nol duplikasi data, 1 fokus primer per layar, dilarang fat colored left border / neon glow / card-in-card / eyebrow pill / ikon berlebihan, hormati ruang kosong Polyphony Digital |

---

## 3. Rencana Tahap Selanjutnya: Rebranding Penuh ke `GTD APEX` *(Dikeep sesuai instruksi user)*

Saat ini baru **badge UI aplikasi** (`gt4_dspec_settings_badge.png`) yang diganti ke **`GTD APEX | SPEC II`**, sedangkan nama launcher HP dan ikon aplikasi sengaja **masih dipertahankan `GT4 D-Spec 7`**.

Ketika siap mengerjakan **Rebranding Penuh ke `GTD APEX`**, checklist file yang perlu diperbarui:
1. **Ikon Launcher Android & Desktop:**
   - `packaging/icon.png` (buat ikon gelap elegan dengan [`gtd_corsa_emblem_standalone.png`](gtd_corsa_emblem_standalone.png) + aksen crimson halus)
   - `android/app/src/main/res/mipmap-{mdpi,hdpi,xhdpi,xxhdpi,xxxhdpi}/ic_launcher.png`
2. **Nama Launcher & Identitas Aplikasi:**
   - `android/app/src/*/res/values/strings.xml` (`GT4 D-Spec 7` → `GTD APEX`)
   - `src/gt4r/app/app_identity.h` & `src/gt4r/app/app_words.h` (`D-Spec 7 Settings` → `GTD APEX Settings` jika diinginkan)
   - `.github/workflows/offline-android.yml` (update cek `aapt2` `application-label` dan nama artefak APK jika diinginkan; **pertahankan Package ID** `org.gt4revisited.gt4r.specii.offline` & signing keystore agar tetap bisa update in-place tanpa uninstall!)
3. **Badge In-Game Native HD UI v5:**
   - `packaging/dspec_ui/gt4_dspec_badge.png` (banner miring `CarRoot` / `QuickGrid` / `QuickTunePopup` / `OptionRoot`)
   - `packaging/dspec_ui/gt4_logo.png` (logo di `TopRoot` Main Menu)
