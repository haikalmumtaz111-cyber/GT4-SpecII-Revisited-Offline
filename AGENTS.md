---
description: GT4 D-Spec 7 workspace rules — automatic progress doc sync to Gaming-Station., build verification, and UI design guardrails.
---

# GT4 D-Spec 7 — Workspace Rules (`AGENTS.md`)

## 1. Sinkronisasi Progres Otomatis (WAJIB)
Setiap kali selesai menggarap fitur, rombak UI, perbaikan penting, atau setelah fitur diverifikasi di HP Android pada repo `GT4-SpecII-Revisited-Offline`:
1. **Update dokumentasi repo ini:**
   - Perbarui `docs/DSPEC7_PROGRESS.md` (tabel status layar, progres per aspek, dan kronologi commit terbaru dengan hash commit asli).
   - Perbarui `docs/DSPEC7_ARCHITECTURE.md` jika ada aset baru (`packaging/dspec_ui/`), helper baru, atau perubahan arsitektur.
2. **Langsung sinkronkan ke repo `Gaming-Station.` tanpa perlu diminta ulang:**
   - Jika repo `Gaming-Station.` ter-mount di workspace (mis. `/home/antigravity/haikalmumtaz111-cyber/Gaming-Station.`), **langsung** perbarui:
     - `README.md`
     - `gt4-specii-revisited/GT7_DARK_UI.md`
     - `gt4-specii-revisited/FORK_AND_BUILD.md`
     - `gt4-specii-revisited/MODS.md`
   - Commit dan push perubahan dokumentasi ke `origin/main` di `Gaming-Station.` agar catatan kedua repo selalu 100% sinkron.

## 2. Alur Desain & Kualitas UI (`GT4 D-Spec 7`)
- **Preview dulu untuk rombak layar baru:** Berikan opsi desain dan/atau preview visual sebelum mengubah layar besar yang belum punya spesifikasi pasti.
- **Identitas Visual:** Pertahankan estetika **GT7 Dark Glass × AC EVO Paddock × F1 Pit Wall** — kaca gelap *translucent frosted glass* (latar paddock/scene tetap terlihat lembut di balik panel), kurva SDF 9-slice (`dspec::draw_aa_fill` / `dspec::draw_aa_frame`), tipografi HiDPI Barlow (`dspec::font_*`), aset 4× supersampled deterministik, dan **zero fake data** (semua statistik/profil ditarik langsung dari engine & SpecDb).
- **Dwibahasa Penuh (EN / ID):** Setiap layar baru/dirombak wajib konsisten mendukung English & Bahasa Indonesia (`dspec::tr`, `dspec::t`, `settings_help.cpp`) tanpa teks campur bahasa.
- **Android Ultrawide (`20:9`/`22:9`):** Hormati `ui.safe()` dan `dspec::compute_safe_zone` (untuk layar dengan tombol sentuh virtual), serta aktifkan `follows_aspect()` untuk layar full-widescreen.

### Standar Desain Anti-AI-Slop (WAJIB)
*Anti-Slop adalah filter disiplin desain, bukan sekadar tema baru. Tujuan akhirnya adalah UI yang terasa dirancang oleh manusia / Polyphony Digital — tenang, presisi, berkarakter — bukan rata-rata template AI generik.*

1. **Kurangi dulu sebelum menambah (*Ruthless Subtraction*):** Setiap kotak, garis, ikon, chip, atau label wajib punya fungsi nyata. Jika sebuah elemen dihapus dan layar tidak kehilangan kejelasan → **hapus**.
2. **Nol duplikasi informasi:** Jangan mengulang data yang sama di dua tempat berbeda pada satu layar (mis. `15 MOD` atau `SCUS-97436` cukup tampil sekali di lokasi paling tepat).
3. **Hierarki tegas, anti "Uniform Everything":** Jangan bikin semua tombol/kartu berukuran, berkontras, dan berbentuk sama rata. Setiap layar wajib punya **1 aksi/fokus primer** yang dominan secara elegan, sementara aksi sekunder & utilitas mundur lebih tenang (*quiet UI*).
4. **Larang keras klise dekorasi AI (*AI Tells*):**
   - **Dilarang** garis vertikal warna tebal/pelangi di sisi kiri kartu (*fat colored left border*).
   - **Dilarang** gradasi neon ungu-biru/cyan atau *glow* dekoratif tanpa makna.
   - **Dilarang** kotak-di-dalam-kotak berlebihan (*card fatigue*) atau memaksa Bento Grid tanpa alasan fungsional.
   - **Dilarang** *eyebrow pill*, titik status menyala palsu, nomor dekoratif (`01/02/03`), atau *em dash* (`—`) berlebihan pada copy UI.
   - **Dilarang** menaruh ikon di setiap baris/tombol hanya karena bisa — gunakan ikon hanya jika mempercepat pemindaian visual.
5. **Warna bersifat semantik, bukan hiasan:** Warna (putih fokus, biru GT primer, merah peringatan/brand, hijau aktif) hanya dipakai untuk menandakan fungsi atau status — selebihnya jaga nuansa monokrom gelap & kaca transparan yang tenang.
6. **Hormati DNA Polyphony Digital (*Breathing Room*):** Ruang kosong (*negative space*) di sekitar mobil, sirkuit, dan fotografi adalah fitur utama UI — jangan pernah menjejalkan panel ke area kosong hanya supaya layar terlihat "penuh".
7. **Rancang untuk kondisi nyata (*Real States*), bukan cuma screenshot ideal:** Pastikan layout tetap rapi saat `0 mod` vs banyak mod, ada/tidaknya `Resume race` atau `Go back`, teks Bahasa Indonesia yang lebih panjang dari English, error state, serta kontrol sentuh vs gamepad.
8. **Self-Critique wajib sebelum preview/kode:** Sebelum mengajukan preview atau menulis kode UI, evaluasi diri terlebih dahulu: *"Mana 2–3 elemen yang paling layak DIHAPUS atau disederhanakan agar layar ini tidak terasa seperti template AI?"*

## 3. Verifikasi Build Sebelum Push
- Sebelum commit/push kode C++, selalu verifikasi kompilasi lokal headless CMake/Ninja dengan `-DCMAKE_CXX_FLAGS="-Werror=narrowing"` (agar kompatibel dengan Android NDK Clang).
- Setelah verifikasi lokal, **selalu hapus** direktori build sementara (`build-check`) dan reset submodule `engine/gt3r` (`git -C engine/gt3r checkout -- . && git -C engine/gt3r clean -fd`) agar `git status` bersih sebelum commit.
