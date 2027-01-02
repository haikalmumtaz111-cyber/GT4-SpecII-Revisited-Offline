#include "gt4r/app/settings_help.h"

#include "gt4r/app/dspec_ui.h"

#include <iterator>

namespace gt4r {

namespace {

struct Help {
    std::string_view label, text, text_id;
};
constexpr Help kHelp[] = {
    // Display
    {"Screen", "Play in a window or on the whole screen.", "Mainkan dalam jendela atau layar penuh."},
    {"Aspect ratio", "The shape of the game's picture. Fill the screen follows the window's own shape.", "Proporsi tampilan gambar game. Penuh layar mengikuti rasio layar perangkat tanpa garis hitam."},
    {"Two-player split", "Where the two halves of a split screen are. Side by side needs a picture of 16:9 or wider.", "Posisi belahan layar untuk mode 2 pemain. Kiri & kanan membutuhkan layar 16:9 atau lebih lebar."},
    {"Game menus", "Let the game's menus use the whole width of a wide screen, or keep them at 4:3.", "Izinkan menu game memenuhi seluruh lebar layar widescreen, atau pertahankan rasio 4:3."},
    {"Stretch images to 16:9", "For mods whose pictures are drawn narrow for a television that stretches them.", "Khusus mod yang gambarnya dirancang sempit untuk TV layar lebar yang meregangkan gambar 4:3."},
    {"VSync", "Lowest input delay shows each picture at once; No tearing waits for the display.", "Delay input terendah menampilkan frame seketika; Tanpa tearing menunggu sinkronisasi layar."},
    {"Frame rate target", "The most pictures a second to draw. Unlimited follows the display.", "Batas maksimum frame per detik. Bebas mengikuti refresh rate layar perangkat."},
    {"Thermal control", "Lowers the frame rate as the device warms up, and raises it again as it cools.", "Menurunkan target FPS secara otomatis saat perangkat panas, lalu menaikkannya kembali saat dingin."},
    {"Race display", "Speed, place, times and map as the disc draws them, in the style of Gran Turismo 7, or as a mod draws them.", "Tampilan HUD balapan (kecepatan, posisi, waktu, minimap): asli GT4, gaya GT7, atau HUD mod kustom."},
    {"Frame rate counter", "Shows the frames a second in a corner of the screen.", "Menampilkan penghitung FPS secara real-time di sudut layar."},
    {"Gamma", "How bright the middle tones of the picture are.", "Mengatur kecerahan nada tengah (midtone) gambar game."},
    {"Performance benchmark", "Measures this device, and sets what Automatic stands for in the settings below.", "Mengukur performa GPU perangkat ini untuk menentukan nilai Otomatis terbaik."},
    {"Anti-aliasing", "Smooths the edges of cars and scenery. More needs a faster GPU.", "Menghaluskan tepi bergerigi pada mobil dan sirkuit. Semakin tinggi butuh GPU lebih kuat."},
    {"Anisotropic filtering", "Keeps the road's surface sharp in the distance.", "Menjaga tekstur permukaan aspal dan lintasan tetap tajam hingga ke kejauhan."},
    {"Texture compression", "Uses less graphics memory for mods' large textures.", "Menghemat memori GPU (VRAM) saat memuat tekstur HD berukuran besar dari mod."},
    {"3D resolution", "The size races are drawn at, compared with the window.", "Resolusi render 3D internal saat balapan dibandingkan dengan ukuran layar."},
    {"Dynamic resolution", "Lowers the 3D resolution for a moment when the GPU cannot keep up.", "Menurunkan resolusi 3D sementara saat beban GPU berat agar FPS tetap stabil."},
    {"Tire smoke quality", "The size tire smoke is drawn at. Reduced is faster.", "Kualitas resolusi asap ban saat drifting atau pengereman keras. Dikurangi lebih ringan."},
    {"Car reflection method", "How the reflections on the cars' paint are worked out.", "Metode perhitungan refleksi cahaya dan lingkungan pada bodi cat mobil."},
    {"Scenery draw order", "Grouped is faster on phones and tablets; the game's order is the console's.", "Terkelompok lebih cepat di HP/tablet; Urutan game mengikuti urutan render asli PS2."},
    {"Weather effects", "Rain, lightning and storm light on the mod courses that have them. From the next race.", "Efek hujan, petir, dan pencahayaan badai pada sirkuit mod yang mendukung. Berlaku mulai balapan berikutnya."},
    {"Cars and prizes in menus", "The size cars and prizes are drawn at in the game's menus.", "Resolusi render model 3D mobil dan hadiah di dalam layar menu showroom."},
    {"Menu car reflections", "The floor's reflection and the backdrop behind cars in the menus.", "Kualitas refleksi lantai dan latar belakang panggung mobil 3D di menu."},
    {"Car detail in races", "Which of its models a car uses in a race. Higher has more triangles.", "Tingkat detail poligon (LOD) mobil saat balapan. Semakin tinggi semakin detail."},
    {"Generate LODs for mod cars", "Makes simpler models for mod cars that have none, for when they are far away.", "Membuat model jarak jauh lebih ringan secara otomatis untuk mobil mod yang belum punya LOD."},
    {"Draw distance in races", "Original leaves out far scenery as the console does; Unlimited draws all of it.", "Asli menyembunyikan objek jauh seperti PS2; Tanpa batas menggambar seluruh pemandangan."},
    {"Showroom wheels in races", "Uses the detailed wheels of the car dealers in races too.", "Menggunakan model velg detail tinggi dari showroom juga saat berada di dalam balapan."},
    {"Lighting & shading", "HDR & bloom adds glow to bright light; Full adds modern lighting to the cars and the course.", "HDR & bloom menambah kilau cahaya terang; Penuh mengaktifkan pencahayaan modern pada mobil & trek."},
    {"Ray tracing", "True shadows and reflections. Needs Full lighting and a fast GPU.", "Bayangan dan refleksi realistis real-time. Membutuhkan Pencahayaan Penuh & GPU kelas atas."},
    {"Tire spray & dust", "Volumetric spray and dust behind the tires, or the game's own.", "Efek cipratan air dan debu volumetrik di belakang ban, atau efek klasik bawaan game."},
    {"Loading pages", "Quick goes on as soon as everything is loaded; Original stays as long as the console's.", "Cepat langsung masuk begitu data selesai dimuat; Asli mempertahankan jeda loading PS2."},
    {"3D renderer", "What draws the 3D picture. Change it only when something is drawn wrong. After a restart.", "Backend grafis yang merender grafis 3D. Ubah hanya jika terjadi glitch visual (perlu restart)."},
    {"Graphics driver", "What draws the picture now.", "Driver grafis yang sedang aktif digunakan oleh aplikasi saat ini."},
    // Audio
    {"Output device", "Where the sound is played.", "Perangkat output tempat suara game diputar."},
    {"Music volume", "How loud the music is, over the game's own setting.", "Volume master musik latar di atas pengaturan bawaan game."},
    {"Effects volume", "How loud engines, tires and the menus are, over the game's own setting.", "Volume master suara mesin, decit ban, dan efek klik menu."},
    {"Sounds behind you", "How sounds behind the car are sent. A surround decoder can place them.", "Cara pemrosesan suara dari belakang mobil (stereo biasa atau surround decoder)."},
    {"Sample interpolation", "How sounds are played at another pitch. PS2 sounds like the console, Sinc the clearest.", "Metode interpolasi nada audio. PS2 terasa klasik, sedangkan Sinc paling jernih."},
    {"Sounds at once", "How many sounds can play together. More keeps every car's engine in a full grid.", "Jumlah kanal suara maksimal bersamaan agar semua suara mesin lawan di grid tetap terdengar."},
    {"Race songs", "The music in races: the game's, your own files, or both.", "Sumber lagu saat balapan: bawaan game, koleksi lagu Anda sendiri, atau keduanya."},
    {"Next race starts with", "Whether the next race goes on in the list or plays the same song again.", "Menentukan apakah balapan berikutnya lanjut ke lagu selanjutnya atau mengulang lagu yang sama."},
    {"Music folder", "Where your songs are looked for.", "Lokasi folder penyimpanan file musik kustom Anda (MP3/FLAC/WAV/Ogg)."},
    {"Open the music folder", "Opens the folder, to copy songs into it.", "Membuka folder musik agar Anda bisa menyalin file lagu ke dalamnya."},
    {"Allow music access", "Android has to let the game read your music files.", "Memberikan izin penyimpanan Android agar game dapat membaca file musik Anda."},
    {"Songs", "How many songs were found. Choose it to look again.", "Jumlah lagu kustom yang terdeteksi. Pilih untuk melihat daftar atau memindai ulang."},
    {"Song on the race's pause", "Shows the song's title on the pause menu, and lets you skip it there.", "Menampilkan judul lagu aktif di menu jeda balapan beserta tombol lewati lagu."},
    // Controls
    {"Player 1's controls", "Which device player 1 drives with, and what every button does.", "Mengatur perangkat kontrol dan pemetaan tombol untuk Pemain 1."},
    {"Player 2's controls", "Which device player 2 drives with, and what every button does.", "Mengatur perangkat kontrol dan pemetaan tombol untuk Pemain 2."},
    {"Another window in front", "Whether controllers still work while another window is in front.", "Menentukan apakah gamepad tetap merespons saat jendela lain berada di depan."},
    {"Xbox controllers", "How Xbox controllers are read. Change it if yours does not work.", "Metode pembacaan kontroler Xbox (XInput atau Raw Input)."},
    {"Layout", "Move and size the on-screen controls.", "Atur posisi, ukuran, dan visibilitas setiap tombol sentuh di layar."},
    {"On-screen controls", "When the controls on the touch screen are shown.", "Menentukan kapan tombol virtual layar sentuh ditampilkan."},
    {"Steering", "How you steer on the touch screen.", "Metode kemudi layar sentuh: geser kiri, miringkan HP (tilt), atau tombol kiri/kanan."},
    {"Pedals", "How a pedal on the touch screen knows how hard it is pressed.", "Cara pedal layar sentuh membaca tekanan gas dan rem."},
    {"Steering drag for full lock", "How far a finger moves to turn the wheel all the way.", "Jarak geseran jari yang dibutuhkan untuk membelokkan setir hingga penuh."},
    {"Tilt for full lock", "How far the device is tilted to turn the wheel all the way.", "Sudut kemiringan HP yang dibutuhkan untuk belok penuh."},
    {"Look around", "Look to the sides by dragging on the open part of the screen.", "Menggeser area kosong layar untuk menengok ke samping saat balapan."},
    {"Controls' opacity", "How clearly the on-screen controls are seen.", "Tingkat transparansi tombol virtual di layar sentuh."},
    {"Controls' size", "How large the on-screen controls are.", "Skala ukuran tombol virtual pada layar sentuh."},
    {"Pedals on the", "Which side of the screen has the pedals.", "Menentukan sisi layar tempat pedal gas/rem berada (kiri atau kanan)."},
    {"Phone vibration", "Lets the phone or handheld itself vibrate when its own controls have no motor.", "Mengaktifkan getaran haptic HP saat kontroler tidak memiliki motor getar."},
    // Views & replays
    {"Views", "Which views the view button goes through in a race.", "Daftar sudut kamera yang digilir saat menekan tombol ganti kamera di balapan."},
    {"In-car camera", "Whether the view from inside the car shakes with the road.", "Menentukan apakah kamera kokpit ikut bergetar mengikuti kontur jalan."},
    {"New camera", "Makes a view of your own, on a car of your choice.", "Membuat sudut kamera balap kustom baru pada mobil pilihan Anda."},
    {"Import cameras", "Adds the cameras of a file.", "Mengimpor preset kamera kustom dari file .ini."},
    {"Export all cameras", "Saves your cameras to a file, to share them or keep them.", "Menyimpan semua kamera kustom ke file .ini untuk dicadangkan atau dibagikan."},
    {"Status", "Whether this camera is among a race's views.", "Menentukan apakah kamera kustom ini aktif dalam urutan kamera balapan."},
    {"Edit the view", "Place this camera on a car.", "Atur posisi, sudut, dan FOV kamera ini langsung di atas mobil."},
    {"Order", "The camera's place among your views.", "Urutan kemunculan kamera ini saat mengganti tampilan di balapan."},
    {"Duplicate", "Makes a copy of this camera.", "Membuat salinan dari kamera kustom ini."},
    {"GT4 photo pause", "What the pause of a replay opens: the game's own photo page, or ours with the video export.", "Memilih menu jeda replay: mode foto bawaan GT4, atau mode foto modern dengan ekspor video."},
    {"Heat haze", "The shimmering air over a hot road in replays.", "Efek fatamorgana udara panas di atas aspal saat memutar replay."},
    {"Vignette", "The darker corners of the picture in replays.", "Efek penggelapan sinematik di sudut-sudut gambar saat replay."},
    {"Motion blur", "Shutter blur follows the movement as a film camera does; Original trail is the console's.", "Shutter blur meniru blur kamera film modern; Jejak asli mengikuti efek klasik PS2."},
    {"Depth of field", "Blurs what the replay's camera is not focused on.", "Efek bokeh blur latar belakang di luar titik fokus kamera replay."},
    // Disc & saves
    {"Open a disc image", "Choose another disc image to play.", "Pilih file ISO atau CHD Gran Turismo 4 lain untuk dimainkan."},
    {"Save folder", "Where games, replays and photos are kept. A folder a sync app shares keeps several devices the same.", "Lokasi folder penyimpanan data save, replay, dan foto."},
    {"Open the save folder", "Opens the folder with your saved games.", "Membuka folder tempat file save game Anda disimpan."},
    {"Saved games", "Load, start, delete or move your games.", "Kelola data save game: muat, buat baru, hapus, atau pindahkan."},
    {"Internet server", "The server that races over the internet meet through.", "Alamat server relay untuk menghubungkan balapan online lewat internet."},
    {"Upload best laps", "Asks after a race whether your best lap goes to the online scoreboard.", "Menanyakan apakah waktu lap terbaik Anda diunggah ke papan skor online."},
    {"See the times", "The fastest laps on every track.", "Melihat catatan waktu lap tercepat di setiap sirkuit."},
    {"Check for updates", "Whether a new version is looked for when the game starts.", "Memeriksa apakah ada versi baru secara otomatis saat aplikasi dibuka."},
    {"Online version check", "Whether the version online play needs is looked up when the game starts.", "Memeriksa kecocokan versi untuk fitur balapan online saat aplikasi dibuka."},
    {"Check now", "Looks for a new version.", "Periksa ketersediaan pembaruan aplikasi sekarang."},
    {"Download update", "Opens the update that is ready.", "Buka halaman unduhan untuk pembaruan yang tersedia."},
    {"Release notes", "What is new in the latest version.", "Lihat daftar perubahan dan fitur baru pada versi terbaru."},
    {"Show what you're playing", "Your friends on Discord see what you are doing in the game.", "Menampilkan aktivitas balapan Anda di status Discord Rich Presence."},
    {"Show the join code", "Friends on Discord can join your online race with its code.", "Menampilkan kode ruang balapan agar teman Discord dapat bergabung."},
    {"Starts in", "What opens first: the game itself, or this menu.", "Menentukan layar pertama saat aplikasi dibuka: langsung masuk game atau layar Hub."},
    {"Data folder", "Where the settings, the mods and the logs are.", "Folder penyimpanan file konfigurasi, mod, dan log aplikasi."},
    {"Screenshots (F12)", "Opens the folder with your screenshots.", "Membuka folder tempat tangkapan layar disimpan."},
    {"Log of this session", "What the game has written down since it started, for a problem report.", "Catatan log teknis dari sesi saat ini untuk membantu pelacakan bug."},
    {"Log of the session before", "The log of the last time the game ran, for a crash report.", "Catatan log dari sesi sebelumnya untuk analisis jika terjadi crash."},
    {"Copy both logs", "Puts both logs on the clipboard, to paste into a problem report.", "Menyalin kedua log ke clipboard agar mudah ditempel saat melapor bug."},
    // Mods
    {"Install a mod", "Choose a mod's .zip file. It can also be dropped on the window.", "Pilih file mod (.zip) dari penyimpanan HP untuk langsung dipasang ke game."},
    {"Mods folder", "Where the mods are. Each has a folder of its own.", "Lokasi folder instalasi semua mod. Setiap mod memiliki foldernya sendiri."},
    {"Texture packs", "Whether the mods' larger pictures are used.", "Mengaktifkan atau mematikan tekstur resolusi tinggi (HD) dari mod yang terpasang."},
    {"Save the game's textures", "Writes the disc's textures to files, to make a texture pack from.", "Mengekstrak tekstur asli game menjadi file PNG sebagai bahan pembuatan texture pack."},
    {"Add a PCSX2 texture pack", "Uses a folder of replacement textures made for PCSX2.", "Menambahkan folder atau file ZIP texture pack pengganti berformat PCSX2."},
    {"In the game", "Whether this mod is used.", "Mengaktifkan atau menonaktifkan mod ini di dalam game."},
    {"For the discs", "Which discs this mod is used with.", "Menentukan versi disc GT4 mana saja yang dapat memakai mod ini."},
    {"Move up", "A mod higher in the list wins where two change the same file.", "Naikkan prioritas mod. Mod di posisi lebih atas menang jika ada file yang bentrok."},
    {"Move down", "A mod higher in the list wins where two change the same file.", "Turunkan prioritas mod. Mod di posisi lebih atas menang jika ada file yang bentrok."},
    {"Its folder", "Opens this mod's folder.", "Membuka direktori folder milik mod ini."},
    {"Remove", "Deletes this mod's folder.", "Menghapus folder mod ini secara permanen dari perangkat."},
    // Leaderboard
    {"Cars", "Which cars' times are shown.", "Memilih kelas atau kategori mobil yang catatan waktunya ditampilkan."},
    {"See it on the web", "Opens the leaderboard's page in your browser.", "Membuka halaman papan skor lengkap di browser perangkat."},
};

} // namespace

std::string_view settings_help(std::string_view label) {
    const bool id = dspec::is_id();
    for (const Help& h : kHelp)
        if (h.label == label) return (id && !h.text_id.empty()) ? h.text_id : h.text;
    return {};
}

} // namespace gt4r
