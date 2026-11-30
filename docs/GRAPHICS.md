# KizOS — Subsistem Grafis: Deteksi GPU Otomatis, Brave, Liquid Glass

Keputusan arsitektur (user, 23 Nov 2026): **ISO tetap ramping** — tidak ada driver
proprietary di dalam ISO. GPU dideteksi otomatis; driver dipasang pada boot
pertama *setelah instalasi* (butuh internet). Di Live session hanya deteksi +
laporan.

## 1. Kurasi source, driver & repository

| Komponen | Sumber | Fungsi | Lisensi |
|---|---|---|---|
| `kizos-gpu-setup` (script orisinal KizOS) | Ditulis untuk proyek ini | Deteksi GPU via `lspci`, klasifikasi generasi NVIDIA, pemasangan driver first-boot | Proyek sendiri |
| nvidia-open 620.73.04 | Repo resmi Arch `extra` | Modul kernel terbuka NVIDIA untuk Turing+ (RTX 20/30/40/50, GTX 16xx) | Modul kernel: GPL/MIT ganda; dipasang dari repo Arch saat first-boot, bukan ditanam di ISO |
| nvidia-utils / nvidia-settings 620.73.04 | Repo resmi Arch `extra` | Userspace driver NVIDIA (337 MB — alasan utama tidak ditanam di ISO) | Proprietary NVIDIA; hanya diunduh ke mesin pengguna saat first-boot bila GPU-nya NVIDIA modern |
| prime-run (skrip orisinal KizOS) | Ditulis untuk proyek ini | PRIME Render Offload untuk laptop hybrid (paket nvidia-prime Arch sengaja TIDAK dipakai: ia menarik dependensi nvidia-utils 337 MB) | Proyek sendiri |
| mesa 26.3.1 | Repo resmi Arch | Driver open-source Intel/AMD/VM (modesetting + GL/Vulkan dasar) | MIT |
| vulkan-intel, vulkan-radeon, intel-media-driver | Repo resmi Arch (tertanam di ISO) | Vulkan + akselerasi video iGPU Intel/AMD sejak Live | MIT |
| Nouveau | Kernel Linux (bawaan) | Fallback aman semua NVIDIA sebelum driver proprietary terpasang | GPL (bagian kernel) |
| Brave Browser 1.100.58 | Rilisan resmi GitHub brave/brave-browser (.deb resmi, sha256 diverifikasi: 2d9d1e66…) | Browser bawaan menggantikan Firefox; dikemas ulang jadi paket pacman lokal oleh KizOS | MPL-2.0 + lisensi kustom Brave |
| picom | Repo resmi Arch | Compositor: blur Liquid Glass (GLX dual_kawase), fading, shadow, rounded corner | MIT/MPL |
| zenity + dconf | Repo resmi Arch | GUI KizOS Settings + penyimpanan setelan dock | LGPL/GPL (perkakas sistem) |

Catatan legacy: NVIDIA Maxwell/Pascal (GTX 9xx/10xx) **tidak** dipasangi driver
otomatis — cabang proprietary terakhirnya (580xx) hanya ada di AUR, dan build
DKMS tanpa pengawasan rawan gagal. GPU ini tetap berjalan aman di Nouveau, dan
laporan deteksi mencatat panduan manualnya (AUR `nvidia-580xx-dkms`).

## 2. Detail modifikasi & konfigurasi

### Deteksi & pemasangan — `/usr/local/bin/kizos-gpu-setup`
- Membaca `lspci -nn`, memfilter kelas VGA/3D/Display (0300/0302/0380).
- Vendor dari PCI ID: `10de` NVIDIA, `8086` Intel, `1002` AMD.
- Generasi NVIDIA dari nama perangkat (RTX/GTX 16xx → modern; GTX 9xx/10xx →
  legacy), dengan cadangan rentang device-ID PCI per arsitektur.
- Live session (`/run/archiso` ada / root overlay) → **mode laporan saja**.
- Sistem terinstal: service `kizos-gpu-setup.service` jalan sekali
  (`ConditionPathExists=!/var/lib/kizos/gpu-setup.done`), menunggu
  `NetworkManager-wait-online`, lalu `pacman -Sy nvidia-open nvidia-utils
  nvidia-settings` (+ `lib32-nvidia-utils` bila multilib aktif).
- Setelah install sukses, barulah menulis:
  - `/etc/modprobe.d/kizos-nvidia.conf` → `options nvidia-drm modeset=1 fbdev=1`
  - `/etc/modprobe.d/kizos-blacklist-nouveau.conf` → blacklist nouveau
  - `MODULES=(... nvidia nvidia_modeset nvidia_uvm nvidia_drm)` di mkinitcpio.conf
    lalu `mkinitcpio -P`.
- **Fail-safe**: kegagalan di langkah mana pun → konfigurasi NVIDIA dibatalkan
  (rollback), stamp tidak ditulis, dicoba lagi boot berikutnya; sistem tidak
  pernah ditinggalkan tanpa driver tampil (Nouveau tetap aktif).
- Laporan selalu tersedia: `/var/lib/kizos/gpu-report.txt`, log di
  `/var/log/kizos-gpu-setup.log`, atau `kizos-gpu-setup --report`.

### Hybrid graphics (Optimus)
iGPU Intel/AMD menangani layar (Mesa), dGPU NVIDIA dipakai per-aplikasi:
`prime-run <aplikasi>` (skrip orisinal KizOS tertanam). Tidak ada konfigurasi
Xorg manual — `nvidia-utils` menyediakan OutputClass DRM-nya sendiri.

### Liquid Glass & animasi — `kizos-fx` + KizOS Settings
- Dua profil picom yang digenerate `kizos-fx` ke `~/.config/picom/picom.conf`:
  - **Glass** (bawaan): backend GLX, blur `dual_kawase` strength 7, panel
    opacity 85% (frosted glass), corner-radius 10, shadow, fading halus 0.05.
  - **Lite**: backend xrender, tanpa blur, panel opacity 92% — untuk hardware
    lemah/VM.
- Animasi: fading picom (buka/tutup jendela) + zoom ikon dock Plank 150% saat
  kursor melintas (magnifikasi ala macOS). Panel atas LXQt tidak punya API
  animasi hover per-item — efek hover halus ada di dock; panel mendapat
  tampilan frosted-glass + transisi fade.
- Toggle pengguna: aplikasi **KizOS Settings** (menu aplikasi & ikon gear di
  dock) — Tema Gelap/Terang, Liquid Glass on/off, Animasi on/off, Mode Ringan
  (semua efek mati), Info GPU. Keadaan tersimpan di `~/.config/kizos/fx.conf`,
  diterapkan seketika (picom direstart, dock diperbarui via dconf).

### Brave sebagai browser bawaan
- Firefox dicabut dari `packages.x86_64`.
- Paket lokal `brave` 1.100.58-1 dibangun dari .deb resmi Brave (checksum
  cocok dengan .sha256 resmi), dipasang saat build ISO oleh
  `customize_airootfs.sh` lalu berkas .pkg dihapus dari image.
- Default browser: `~/.config/mimeapps.list` (http/https/html → Brave),
  ikon dock Plank → `brave-browser.desktop`.

## 3. Langkah mastering, build & verifikasi

Build: `mkarchiso` dari profile `archiso/` seperti biasa (paket tertanam baru:
zenity, dconf, vulkan-intel, vulkan-radeon, intel-media-driver,
libcups, vulkan-icd-loader, at-spi2-core; total daftar 181 paket).

Verifikasi yang dilakukan:
- Logika deteksi: 8/8 kasus contoh lspci lulus (RTX 4070 Mobile hybrid,
  RTX 5090, GTX 1660 SUPER, GTX 1050 Ti, GTX 980, Intel-only, AMD 780M, QEMU).
- Paket Brave: terpasang bersih di chroot, `ldd` 0 library hilang.
- Boot QEMU ISO final (build ke-9, 23 Nov 2026, `kizos-v0.3-2026.11.23.iso`,
  2,0 GB, sha256 diawali `6280b230b61d5c94`): **boot sampai desktop LXQt**
  (galeri `gallery/10-v03-desktop.png` — wallpaper, dock Plank berisi ikon
  Brave, panel atas tampil).
- Service GPU di sesi live: `systemctl is-active` → active, `is-enabled` →
  enabled; `/var/lib/kizos/gpu-report.txt` terisi benar untuk QEMU
  (VGA 1234:1111 → "fallback modesetting generik (VM / GPU tak dikenal)").
- Brave di sistem live: `pacman -Q brave` → `brave 1.100.58-1`; Firefox
  tidak ada di image.
- RAM desktop idle terukur di QEMU (VM 2 GB): **607 MB used** (`free -m`),
  naik dari 482 MB di v0.1 (picom GLX + tumpukan GTK4 dari zenity).

Catatan build (jebakan terbukti selama mastering v0.3):
- Paket `nvidia-prime` resmi Arch menarik dependensi `nvidia-utils` (337 MB)
  → diganti skrip `prime-run` orisinal tanpa dependensi.
- `pacman -U` di dalam chroot bertingkat archiso gagal "not enough free disk
  space" karena pacman tidak bisa menentukan mount point root →
  `CheckSpace` dimatikan khusus di `customize_airootfs.sh`.
- systemd 262 dari repo: `systemd-nsresourced.service` gagal start lalu
  restart tanpa henti sampai boot macet total, dan `systemd-time-wait-sync`
  menunggu NTP yang tidak terjangkau → keduanya di-mask di profil
  (`airootfs/etc/systemd/system/*.service → /dev/null`).

## v0.3.1 (23 Nov 2026) — dua bug v0.3 DIPERBAIKI & terverifikasi boot

ISO: `out/kizos-v0.3.1-2026.11.23.iso` (2,2 GB, sha256 `7a0c98f7c01999ab…`).

1. **Panel atas ~360 px — SELESAI.** Akar masalah dari binary lxqt-panel
   2.5.1 sendiri (`strings` UTF-16): kunci geometri versi ini adalah
   `width` (= PANJANG panel sepanjang sumbunya) + `width-percent`, dan
   ketebalan = `panelSize`. Konfigurasi lama menulis `width=28` (maksud
   hati: ketebalan 28 px) yang terbaca sebagai "panjang 28% layar" =
   358 px. `length`/`lengthInPercentage` adalah kunci mati di versi ini.
   Perbaikan di `etc/skel/.config/lxqt/panel.conf`: `width=100`,
   `width-percent=true`, `panelSize=28`. Terverifikasi visual: panel
   membentang penuh, jam di ujung kanan (galeri `12-v031-desktop.png`).
2. **Tema SDDM WhiteSur gagal dimuat — SELESAI.** Tema ini basis Plasma 5;
   di stack Plasma 6 sekarang perlu rantai perbaikan berikut (semua sudah
   diterapkan):
   - Paket ditambah: `kirigami`, `plasma-workspace` (menyediakan
     `org.kde.breeze.components`), `plasma5support`
     (`org.kde.plasma.plasma5support`), `qt6-5compat`
     (`Qt5Compat.GraphicalEffects`).
   - `background.jpeg` + `preview.jpeg` resmi WhiteSur (varian light)
     dipasang ke folder tema — dulu hilang karena install.sh memasangnya
     terpisah dari isi folder tema.
   - `VirtualKeyboardLoader.qml` ditulis sendiri (komponen kompatibilitas
     KizOS): tipe itu dihapus di Plasma 6, tapi Main.qml WhiteSur masih
     memakainya. Implementasi memakai `QtQuick.VirtualKeyboard`
     `InputPanel` dengan interface persis yang diminta tema
     (`keyboardActive`, `showHide()`).
   - API drift di `Main.qml` tema: `fontSize:` pada ActionButton →
     `font.pointSize:` (8×), dan `iconSource:` → `icon.source:` (8×).
     (Battery/UserList Plasma 6 masih punya `fontSize` — tidak disentuh.)
   Terverifikasi visual: greeter WhiteSur tampil penuh — wallpaper,
   jam besar, avatar, kolom password, tombol Sleep/Restart/Shut Down —
   tanpa teks error (galeri `13-v031-sddm-whitesur.png`).
   Biaya: ISO naik 2,0 → 2,2 GB (stack Plasma untuk komponen greeter).

Verifikasi di hardware NVIDIA asli (nvidia-smi, prime-run) **belum** dilakukan —
lingkungan build tidak memiliki GPU NVIDIA; itu langkah uji di perangkat
pengguna/laptop target.

---

## v0.4 — Polesan greeter (login) (23 Nov 2026)

- **Foto profil liveuser:** avatar PNG 512×512 buatan sendiri (gradasi biru
  #2563EB → ungu #9333EA, huruf "K" putih tebal, aksen highlight lembut) dipasang
  di tiga tempat: `/etc/skel/.face`, `/var/lib/AccountsService/icons/liveuser`,
  dan `/var/lib/AccountsService/users/liveuser` (`Icon=...`). Greeter SDDM kini
  menampilkan avatar "K" dalam lingkaran, bukan siluet generik.
- **Tombol aksi greeter berikon:** di tema WhiteSur `Main.qml`, 8 baris tombol
  (Sleep/Restart/Shut Down/Other ×2 blok) diganti dari `icon.source` (aset svgz
  tema yang tidak ter-render di v0.3.1 — tombol tampil teks saja) menjadi
  `icon.name` Breeze: `system-suspend`, `system-reboot`, `system-shutdown`,
  `system-switch-user`. Keempat ikon kini tampil di atas labelnya.
- Terverifikasi visual QEMU: `gallery/16-v04-greeter-polished.png`.

## v0.4.1–v0.4.2 — Gear daya, Dynamic Island, wallpaper, perbaikan panel

- **Menu daya gerigi (greeter)**: kedua blok `actionItems` di Main.qml tema
  WhiteSur dikosongkan; diganti Item `powerMenu` di pojok kanan bawah —
  ToolButton gerigi (`configure`, berputar 90° saat terbuka) + `expandBox`
  ter-clip yang melebar ke kiri (300 ms OutCubic) berisi 4 ActionButton yang
  sama persis handler-nya (Sleep/Restart/Shut Down/Other…). Terverifikasi:
  `gallery/35-v042-greeter-gear.png`, `36-v042-greeter-gear-open.png`.
- **Panel hitam saat boot segar — akar masalah**: skel `lxqt.conf` tidak punya
  kunci `theme=` → tema bawaan LXQt = panel hitam teks gelap. Perbaikan:
  `theme=light` di skel; `kizos-theme-dark/light` kini ikut menukar nilai ini.
- **Worldclock format khusus**: nilai `formatType` yang diterima lxqt-panel
  2.5.1 adalah `custom`/`custom-timeonly`/`full`/`long`/`medium`/`short`/
  `short-timeonly` → panel.conf memakai `formatType=custom` +
  `dateFormatType=custom` (hasil: "Mon Nov 23 5:42 AM").
- **Dynamic Island v2** (Qt6, `kizos-island`): pil di tengah atas; mode
  Idle/Music (MPRIS)/Notice (Bluetooth BlueZ)/Panel AI. Panel AI memakai API
  key MILIK USER dari `~/.config/kizos/ai-keys.conf` (diisi lewat KizOS
  Settings, chmod 600; provider ChatGPT/Claude/Gemini) dan SESUAI ATURAN USER
  hanya menampilkan SISA TOKEN/limit (header rate-limit) + status tugas
  selesai/belum — jawaban disimpan ke `~/hasil-agen-ai-<provider>.txt`.
  Tanpa key, status berbunyi "API key belum diisi — isi dulu di KizOS
  Settings" (terverifikasi visual `gallery/32-v042-island-nokey.png`).
  RAM island terukur hanya 10,3 MB (qps, `gallery/18-v041-taskman.png`).
- **Wallpaper** (`kizos-wallpaper`): galeri 3 gambar PIL + video bawaan.
  Statis WAJIB `pcmanfm-qt --profile=lxqt --set-wallpaper` (tanpa `--profile`
  menulis ke profil `default` yang tidak dipakai sesi — terbukti).
  Live memakai aturan Openbox `<application name="mpv">` (tanpa dekor, layer
  below, maximized, semua desktop) yang disisipkan/dicabut skrip + mpv polos;
  xwinwrap GAGAL total di uji (jendela mpv berdekor, offset) dan dibuang.
  Terukur: desktop 551 MB; live wallpaper 704 MB (+±153 MB mpv).

## v0.5 — Task Manager Win11, Settings macOS, Island dipoles

Permintaan user 23 Nov 2026 13:50–13:54 ("task manager seperti Windows 11",
"dynamic island dipoles", "settings diperluas + poles mendekati macOS",
riset GitHub untuk fitur berguna). Semua aplikasi Qt6 orisinal (MIT):

- **Task Manager** (`kizos-taskman`, menggantikan `qps` — paket qps dicabut):
  rel kiri Proses/Performa ala Windows 11. Proses: tabel Nama/PID/CPU %/
  Memori/Pengguna dari /proc, pencarian, tombol Akhiri Tugas (konfirmasi →
  SIGTERM), 90 proses teratas per CPU, refresh 1 detik. Performa: ubin
  CPU/Memori/Disk/Jaringan + grafik garis bergradasi isi (60 sampel) dengan
  autoscale untuk jaringan; footer model CPU, core, uptime, jumlah proses.
  Inspirasi tampilan: Mission Center (Rust/GTK4) — **GPL-3.0, hanya
  inspirasi, TIDAK ada kode yang diambil** (aturan lisensi permisif).
- **KizOS Settings Qt** (`kizos-settings-qt`, menggantikan GUI zenity):
  gaya System Settings macOS — sidebar profil (avatar gradien K) + ikon
  kotak warna per kategori, grup kartu membulat di latar #f5f5f7, saklar
  gaya iOS (QPainter). Halaman: Tampilan (tema Terang/Gelap via
  kizos-theme-*, Liquid Glass + Animasi via `kizos-fx status`, Mode Ringan,
  dock auto-hide via dconf Plank), Wallpaper (galeri 3 thumbnail + pilih
  foto/video + status live dari file state), Dynamic Island (autostart
  on/off, maskot, kata pil, mulai ulang), Agen AI (3 field API key →
  ai-keys.conf chmod 600 + base URL OpenAI kustom), Sistem (update, bersih
  cache, luncurkan Task Manager/Store, laporan GPU), Tentang (versi,
  kernel nyata dari uname, kredit lisensi).
- **Dynamic Island dipoles**: akar masalah "posisi tidak sesuai" = lebar
  pil Idle tetap 280px dengan isi menempel kiri. Sekarang lebar pil
  MENGIKUTI ISI (lencana 28 + celah 10 + lebar teks terukur + padding 36,
  clamp 150–360; Notice clamp 240–520), geometri dianimasikan ulang saat
  maskot/kata berganti, pusat vertikal = setengah tinggi jendela, radius
  kapsul penuh (tinggi/2 − 1), warna hitam pekat (5,5,8,242). Panel AI
  tidak berubah secara fungsi (radius 26).
- Ide dari riset GitHub (belum diterapkan, menunggu pilihan user): kartu
  statistik sistem (CPU/RAM) di island, timer fokus/Pomodoro di island
  (pola DynamicNotch/NexNotch — keduanya bukan kode yang diambil).

## v0.5.1 — Island: tab Sistem + Pomodoro

Persetujuan user 23 Nov 2026 17:26 (opsi galeri laporan v0.5). Panel island
menjadi 3 tab (tombol pil di bawah header; panel 440×300):

- **Sistem**: bar CPU (biru, % dari delta /proc/stat), RAM (ungu,
  terpakai/total GB dari /proc/meminfo), Disk (oranye, statvfs /), baris
  info "Uptime … • N proses berjalan". Refresh 1 detik hanya saat tab
  terbuka. Tanpa dependensi luar (murni /proc).
- **Fokus (Pomodoro)**: preset Fokus 25 / Istirahat 5 / Santai 15, tombol
  Mulai/Jeda/Lanjut + Atur Ulang. Saat sesi berjalan dan panel ditutup,
  **pil menampilkan hitung mundur** ("Fokus 24:45") menggantikan kata
  maskot — lebar pil mengikuti teks seperti mode lain. Selesai → mode
  Notice otomatis ("Fokus selesai — waktunya istirahat", 6 detik).
- Terverifikasi visual QEMU (galeri 49–52): tab Agen AI + baris tab, tab
  Sistem dengan data live (CPU 10%, RAM 0,6/1,9 GB, uptime + 140 proses),
  tab Fokus 25:00, pil hitung mundur 24:45.
- Catatan sesi: frame beku antar-klik di VM terbukti berasal dari picom
  GLX di llvmpipe — `pkill picom` di guest menstabilkan frame (klik tab
  langsung bekerja setelahnya). Pil tampil kotak tanpa picom; di boot
  normal (picom aktif) tetap kapsul.

## v0.5.2 — Liquid Glass SUNGGUHAN (blur kaca)

Permintaan user 23 Nov 2026 19:36 ("tambahkan effect liquid glass blur
kaca"). **Temuan audit: efek glass v0.3–v0.5.1 tidak pernah benar-benar
blur** — picom.conf mengatur blur-method/strength tetapi opsi
`blur-background` tidak pernah ditulis; default picom = false, jadi yang
tampil hanya panel datar 85%.

Perbaikan:
- `kizos-fx` preset glass: `blur-background = true`, dual_kawase strength
  7 → 12, panel lxqt 85 → 75, tambah opacity-rule QTerminal 88 (terminal
  ikut kaca), corner-radius 12. Skel picom.conf ditulis ulang sesuai
  preset baru (boot pertama langsung glass).
- Island digambar ulang sebagai kaca: isi alpha 200 (pil) / 215 (panel),
  kilau sheen gradasi putih di paruh atas, bingkai highlight 1px
  rgba(255,255,255,52) — blur picom menembus dari belakang jendela.
- Terverifikasi QEMU (galeri 53–55): pil kaca di desktop, panel island di
  atas Store+terminal — warna panel menyesuaikan isi di belakangnya
  (tanda translucency+blur aktif), sheen & bingkai terlihat. Log picom
  bersih dari error blur (satu-satunya error: vsync llvmpipe, tidak
  relevan di hardware asli). Catatan VM: picom autostart sempat menggambar
  hitam di llvmpipe sampai di-restart manual — pola lama VM, bukan produk.

## v0.6 — Control Center + Screenshot + Clipboard (23 Nov 2026)

Pilihan user dari daftar usulan (22:11–22:17): dikerjakan berurutan.
Tiga aplikasi Qt6 orisinal baru (sumber ~/archbuild/qt-apps/):

- **Control Center** `kizos-cc` — kartu kaca di pojok kanan atas (Qt::Popup,
  toggle via pidfile). Ubin: WiFi (nmcli), Bluetooth (bluetoothctl), Mode
  Gelap (kizos-theme), Liquid Glass (kizos-fx). Slider kecerahan
  (brightnessctl) dan volume (wpctl). Tombol bawah: Screenshot, Clipboard,
  Settings, Keluar. Akses: Super+C, ikon dock Plank, menu aplikasi.
- **Screenshot** `kizos-shot` — pemilih kaca: Layar Penuh / Pilih Area
  (overlay layar beku, seret untuk memilih) / Jendela Aktif (xprop+xwininfo).
  Hasil ke ~/Pictures/Screenshots/ + clipboard + toast pratinjau. Tombol Print.
- **Clipboard** `kizos-clip` — daemon autostart mencatat riwayat teks+gambar
  (maks 25 berkas di ~/.cache/kizos/clip), jendela riwayat kaca Super+V
  dengan pencarian; klik item menyalin ulang.

ISO v0.6: kizos-v0.6-2026.11.23.iso, sha256 df4b7faa5c276c55…
Verifikasi visual QEMU ketiga aplikasi tertunda (sesi VM terputus) dan
digabung ke putaran verifikasi v0.6.3; biner terverifikasi ada di sfs.

## v0.6.1–v0.6.3 — Set ikon hasil generate + tema ikon KizOS (23–24 Nov 2026)

Permintaan user: ganti semua ikon, generate dengan tools yang ada, folder
logo diganti, terapkan juga ke yang belum punya ikon.

- **16 ikon digenerate** (sumber ~/workspace/kizos/icons-src/, 1600×1600):
  8 aplikasi via generate icon (Store tas belanja, Settings gir+slider,
  Task Manager grafik denyut, Island kapsul robot, Control Center saklar,
  Screenshot bidikan kamera, Clipboard papan klip, logo huruf K) dan
  8 folder gaya macOS glossy via generate image (folder, folder terbuka,
  home, documents, download, music, pictures, videos).
- Diproses process_icons.py (sudut membulat untuk aplikasi, white-key
  flood berbasis scipy untuk folder) ke 256/128/64/48 px, dibangun jadi
  **tema ikon "KizOS"** (/usr/share/icons/KizOS, Inherits=WhiteSur,hicolor),
  dipilih di lxqt.conf + GTK settings. Avatar liveuser (skel .face +
  AccountsService) diganti logo K. Desktop file semua aplikasi KizOS kini
  menunjuk ikon barunya.

### Diagnosis panjang (pelajaran mahal)

GTK (Plank, menu) langsung memakai tema KizOS dengan benar. Aplikasi Qt
(pcmanfm-qt, panel) tidak: probe Qt di dalam guest membuktikan
`QIcon::themeName()` sesi = **"oxygen"** (default generik Qt; plugin
lxqt-qtplugin termuat tetapi nama tema tidak terpropagasi di lingkungan
ini), sehingga ikon bernama khusus (kizos-*) tidak ketemu dan folder
jatuh ke fallback WhiteSur/oxygen. Dua jebakan tambahan: cache
icon-theme.cache WhiteSur kedaluwarsa menyembunyikan direktori override,
dan path /usr/share/icons/oxygen DIMILIKI paket oxygen-icons sehingga
tidak bisa ditimpa lewat airootfs (konflik pacman saat pacstrap).

### Perbaikan final v0.6.3 (terverifikasi)

- `customize_airootfs.sh` (berjalan setelah paket terpasang): isi
  /usr/share/icons/oxygen diganti salinan tema KizOS, dan icon-theme.cache
  WhiteSur dihapus. Qt kini menemukan seluruh set ikon lewat nama tema
  yang memang dipakainya; GTK tetap lewat tema KizOS.
- Terverifikasi QEMU pada ISO final: file manager menampilkan folder
  glossy baru (Documents/Downloads/Music/Pictures), dock menampilkan ikon
  Control Center + Store baru (galeri 59–61). Catatan: instance pcmanfm
  yang start otomatis di awal sesi live sempat memuat ikon lama; aplikasi
  yang dibuka setelahnya langsung memakai ikon baru.
- ISO v0.6.3: kizos-v0.6.3-2026.11.24.iso, 2.284.716.032 byte (mengecil
  ±38 MB karena tema oxygen-icons diganti set PNG ringkas), sha256
  e9c96fc7510421f8…

## v0.7 — Bahasa desain LordOS (navbar + token) + Cleaner + Notification Center (24 Nov 2026)

Permintaan user: ambil source & UI dari github.com/lordbasex/LordOS supaya navbar dan fitur KizOS sama, lebih bagus dan teroptimasi. Audit: lisensi LordOS **MIT** (legal diambil dengan atribusi). Tetapi stack LordOS = Debian + compositor Wayland C milik sendiri + UI React di atas QuickJS, jadi kodenya TIDAK bisa jalan di KizOS (LXQt/Openbox). Keputusan user (24 Nov 11.00): ubah KizOS mencontek tampilan & fiturnya, implementasi tetap native. Token resmi diambil dari `themes/default/tokens.js` LordOS: aksen `#0a84ff`, teks `#1d1d1f`, textDim `rgba(60,60,67,0.6)`, sidebar `#f3f3f6`, panelBg `rgba(246,246,248,0.78)`, dockBg `rgba(255,255,255,0.38)`, blur 24, menuBg `rgba(250,250,252,0.55)`.

- **Navbar (panel LXQt)**: opacity 88 → **78** (alpha panelBg LordOS); jam worldclock format `ddd MMM d h:mm AP` (sudah sama dengan format LordOS "Tue Oct 27 5:11 PM", terbukti tampil "Tue Nov 24 4:37 AM" UTC di galeri 62). `[fancymenu] icon=kizos-logo` ditulis di panel.conf + alias ikon `start-here` di tema, TETAPI tombol menu panel tetap menampilkan ikon bawaan plugin di sesi live (galeri 62), jadi klaim logo K di panel BELUM terbukti. Area quicklaunch panel juga masih menampilkan teks "Drop application icons here" (sisa isu v0.6).
- **Token ke aplikasi Qt**: Settings `#9333ea`/`#3b82f6` → `#0a84ff`; Store `#0071e3` → `#0a84ff`, `#6b7280` → `#86868b`; TaskMan `#0067c0` → `#0a84ff` (layout tetap Win11); Island `#2563eb` → `#0a84ff`. CC/Clip/Shot sudah `#0a84ff` sejak awal. Semua 9 biner dikompilasi ulang.
- **Cleaner `kizos-clean`** (89.856 B, `~/archbuild/qt-apps/clean/`): konsep LordOS Cleaner ditulis ulang Qt6. Prinsipnya sama: pindai hanya membaca, tidak ada yang berubah sampai pengguna meninjau + mengonfirmasi rencana. Kategori: Cache aplikasi (~/.cache, subdirektori kizos dikecualikan), Sampah, Cache Brave, Cache paket pacman (root, `pacman -Sc`), Log jurnal (root, `journalctl --vacuum-time=7d`, ukuran dari `journalctl --disk-usage`). Ikon sapu generate bawaan.
- **Notification Center `kizos-notif`** (101.336 B, `~/archbuild/qt-apps/notif/`): server `org.freedesktop.Notifications` sendiri (QtDBus) + toast kaca kanan atas + panel riwayat (Super+N / `kizos-notif --toggle`) + Jangan Ganggu + riwayat JSON `~/.cache/kizos/notif/history.json` maks 50. Autostart `--daemon` dari skel; `lxqt-notifications` bawaan dimatikan lewat override `Hidden=true` di skel autostart (nama berkas yang benar: lxqt-notifications.desktop). Ikon lonceng generate bawaan.
- **Atribusi**: `/usr/share/kizos/THIRD-PARTY-NOTICES.txt` di ISO (MIT LordOS + catatan tidak ada kode LordOS yang dipakai, semua implementasi ulang native).
- **ISO v0.7**: `~/workspace/kizos/out/kizos-v0.7-2026.11.24.iso`, 2.165.899.264 byte, sha256 `290258a43c69e0a9…` (lebih kecil ±119 MB dari v0.6.3, selisih dari pembaruan paket Arch).
- **Verifikasi QEMU (galeri 62-64)**: daemon notif autostart jalan (PID 882), lxqt-notificationd tidak jalan; `GetServerInformation` menjawab ('KizOS Notification Center','KizOS','1.0','1.2'); `Notify` via gdbus diterima (uint32); panel riwayat menampilkan notif uji + notif asli sesi (lxqt-config-monitor, lxqt-powermanagement) → server benar-benar menjadi penangkap notifikasi sistem. Cleaner tampil penuh (5 kategori, tombol Pindai/Bersihkan, status). **Batas verifikasi: klik sintetis QMP tidak menembus jendela Cleaner di VM ini (sama seperti batas lama), jadi aksi Pindai Cleaner belum terverifikasi klik; logika pindainya kode Qt standar yang sama polanya dengan aplikasi terverifikasi lain.**

## v0.7.1 — Bar atas dibersihkan (24 Nov 2026)
Permintaan user dari screenshot HP: teks "Drop application icons here" di bar atas mengganggu dan tidak sesuai teks bar. Akar masalah: plugin quicklaunch panel dari eksperimen v0.6 tidak pernah merender ikon CC, hanya area drop kosong berteks. Perbaikan: plugin `quicklaunch` dibuang total dari panel.conf skel (CC tetap bisa diakses via Super+C dan ikon dock). Hasil terverifikasi QEMU (galeri 65-66): bar atas bersih, kiri ikon menu, kanan indikator status + jam "Tue Nov 24 5:55 AM". ISO `kizos-v0.7.1-2026.11.24.iso`, 2.284.716.032 byte, sha256 `12b82998c8e0641b…`.

## v0.8 — Launchpad + animasi boot Plymouth dari video user (24 Nov 2026)
Dua fitur dalam satu build. (1) **Launchpad `kizos-launch`** (97.776 byte, sumber ~/archbuild/qt-apps/launch/): grid aplikasi layar penuh gaya macOS Launchpad, pilihan user dari daftar saran v0.7.1. Memindai semua .desktop (skip NoDisplay/Hidden, dedupe, urut abjad), kolom pencarian "Cari aplikasi" dengan filter langsung, Enter menjalankan hasil pertama, Esc menutup, klik area kosong menutup, toggle via pidfile ~/.cache/kizos/launch.pid. Akses: Super+A (keybind Openbox), ikon paling kanan di dock Plank, entri menu. Ikon digenerate (ubin perak + 9 kotak warna). Perbaikan dari uji pertama (galeri 68-69): rumus kolom awal membuat grid melebar keluar layar (scrollbar horizontal); diganti (width-138)/136 = 8 kolom @1280, scrollbar horizontal dimatikan, dan sel yang ikon temanya tidak punya pixmap kini memakai ubin monogram berwarna seperti Store (galeri 72: grid penuh, semua sel berikon). (2) **Animasi boot Plymouth**: video boot yang dibuat user dari prompt asisten (10 dtk, 1280x720) dipecah jadi 120 frame 960x540 @12fps, dikuantisasi palet 256 warna (total 10 MB), tema script `kizos` di /usr/share/plymouth/themes/kizos (kizos.plymouth + kizos.script; frame diputar sekali lalu berhenti di frame terakhir). Paket plymouth ditambah, hook `plymouth` sesudah `udev`, `quiet splash` di entri syslinux utama + systemd-boot 01.
- **Dua jebakan terbukti (build 38 gagal, 39 setengah, 40 lolos)**: (a) mkinitcpio pertama berjalan saat pacstrap (hook alpm kernel), ketika /etc/plymouth/plymouthd.conf masih bawaan paket (semua komentar), jadi yang tertanam tema spinner. plymouthd.conf tidak bisa dikirim via airootfs (path milik paket). Fix: customize_airootfs.sh menulis plymouthd.conf lalu menjalankan `mkinitcpio -P` ulang di akhir customize. (b) Tanpa modul DRM di initramfs, plymouth jatuh ke plugin teks (tiga titik) di QEMU maupun hardware. Fix: `MODULES=(bochs simpledrm virtio_gpu i915)` di mkinitcpio.conf.d/archiso.conf. amdgpu/nouveau sengaja tidak dimasukkan (firmware besar; mesin UEFI tertutup simpledrm).
- **ISO v0.8**: ~/workspace/kizos/out/kizos-v0.8-2026.11.24.iso, 2.339.078.144 byte, sha256 ccd63e9f48fd82d3...
- **Verifikasi QEMU (galeri 67, 70-72)**: animasi boot TERLIHAT ASLI (galeri 70 frame tengah: logo K kaca + sapuan cahaya; galeri 71 frame terakhir: aurora + teks KizOS + bar gradasi penuh, bertahan sampai boot selesai); isi initramfs diverifikasi manual (120 frame + script.so + Theme=kizos + modul DRM + firmware i915). Launchpad final (galeri 72): 8 kolom pas layar, tanpa scrollbar horizontal, semua sel berikon (ikon tema asli atau ubin monogram), pencarian terverifikasi mengetik "brave" tersaring 1 hasil (galeri 69, build uji). Desktop final galeri 67 (ikon Launchpad di dock kanan). Batas: banding palet 256 warna terlihat di gradasi frame boot (gaya dither, masih wajar); klik dock Launchpad tidak terverifikasi (klik sintetis VM), pembukaan terverifikasi via terminal sesi + Super+A mengikuti pola keybind yang sama dengan Super+C/V/N yang sudah terbukti.

## v0.9 — WinRun (Wine) + polesan Launchpad + halaman Perangkat & Driver (24 Nov 2026)
Permintaan user: software bawaan untuk menjalankan aplikasi Windows di Linux dengan lancar, diuji dulu sebelum dirilis, ambil referensi dari internet, plus polesan Launchpad dan penanganan driver ala control center brand laptop (dengan ikon untuk keduanya). Perbandingan kandidat yang disampaikan ke user: Wine (fondasi, repo resmi Arch), Proton (terikat Steam, terlalu besar), Bottles/Lutris (manajer GUI di atas Wine, AUR/Flatpak, berat), CrossOver (berbayar, ditolak). Pilihan user: **WinRun buatan sendiri di atas Wine, Wine diunduh otomatis saat pertama dipakai** (ISO tetap ramping). Batas jujur yang disampaikan sejak awal: "tanpa kendala sama sekali" tidak bisa dijanjikan tool apa pun; game anti-cheat kernel, aplikasi Microsoft Store, dan aplikasi yang butuh driver Windows tetap gagal secara teknis.
- **WinRun `kizos-winrun`** (100.432 byte, sumber ~/archbuild/qt-apps/winrun/): dua keadaan. Wine belum ada → halaman setup (penjelasan + tombol "Pasang Wine Sekarang" → `pkexec pacman -Sy --needed --noconfirm wine wine-mono wine-gecko winetricks`, log mengalir di jendela, lalu `wineboot --init` pada prefix khusus). Wine ada → halaman utama: tombol pilih berkas .exe/.msi + drag-and-drop, label versi Wine + path prefix, daftar Terakhir dijalankan (QSettings kizos/winrun, maks 12). Prefix khusus: `~/.local/share/kizos/winrun/prefix`. Setiap aplikasi yang dijalankan otomatis dibuatkan shortcut `~/.local/share/applications/winrun-<slug>.desktop` (Exec `kizos-winrun --run "<path>"`, Icon kizos-winrun) sehingga muncul di menu dan Launchpad. mimeapps skel: .exe/.msi default dibuka WinRun. Ikon gelas anggur merah digenerate bawaan.
- **Polesan Launchpad**: sel diganti widget khusus (ikon 72 px, nama 2 baris membungkus penuh, tidak ada lagi nama kepotong), hover highlight lembut, rumus kolom (width-104)/140 = 8 kolom @1280. Biner 103.296 byte.
- **Halaman "Perangkat & Driver" di Settings** (menu "Perangkat dan Driver" membuka `kizos-settings-qt --page perangkat`, ikon laptop+gir digenerate): grup Laptop Ini (merek dari DMI dengan pemetaan brand Lenovo/ASUS/HP/Dell/MSI/Acer/Apple/QEMU, model, kernel, driver platform aktif dari /proc/modules), Firmware fwupd (tombol `fwupdmgr get-devices`, catatan jujur soal LVFS), Audio & Mikrofon (`wpctl status` + arahkan ke Control Center), Kamera (nama dari /sys/class/video4linux), Baterai (level/status/kesehatan + atur batas cas bila `charge_control_end_threshold` tersedia, lewat pkexec). Paket `fwupd` ditambah; repo `[multilib]` diaktifkan di customize (syarat paket Wine modern sebenarnya tidak lagi wajib, tapi tetap berguna); ikon aplikasi KizOS juga didaftarkan ke tema hicolor sebagai fallback freedesktop.
- **ISO v0.9**: ~/workspace/kizos/out/kizos-v0.9-2026.11.24.iso, 2.365.374.464 byte, sha256 6501f21fe6c002da… Build bersih (0 error EPERM) setelah perbaikan loop build (lihat catatan jebakan di bawah).
- **Verifikasi QEMU (galeri 73-80)**: boot fullscreen terbukti (galeri 73 frame tengah animasi memenuhi layar 1280x800 tanpa bar hitam, galeri 74 frame sapuan cahaya; sisi terpotong ±71 px di layar 16:10 adalah konsekuensi cover, di layar 16:9 pas persis). Desktop galeri 75, Launchpad baru galeri 76 (nama 2 baris, entri Perangkat dan Driver + Pembersih tampil), WinRun halaman setup galeri 77, Settings Perangkat galeri 78 (merek terbaca "Mesin Virtual (QEMU/KVM)", driver generik, jujur tanpa baterai), WinRun halaman utama galeri 79 (chip "Wine siap", Versi: wine-11.22, path prefix benar), dan **Notepad++ portable berjalan penuh di desktop KizOS (galeri 80)** setelah diunduh di dalam guest dan dijalankan lewat `kizos-winrun --run`.
- **Rangkaian uji Wine di guest (jujur, berliku)**: guest live tidak punya internet langsung; untuk pengujian, pacman guest diarahkan ke proxy host lewat XferCommand curl (adaptasi khusus uji, bukan bagian produk). Tombol Pasang Wine di GUI terverifikasi memanggil pkexec dengan perintah yang persis benar (klik sintetis kedua berhasil; autentikasi pkexec di sesi TTY gagal, jalur sudo NOPASSWD dipakai untuk menyelesaikan instalasi). Instalasi Wine dua kali gagal "Write failed" bukan karena Wine: **cowspace archiso bawaan hanya 256 MB dan penuh 100%** (bukti df), file hasil ekstraksi gagal juga sempat mengotori sistem (ntdll.so korup "invalid ELF header", lalu konflik "exists in filesystem"; sembuh dengan remount cowspace 2G + `pacman -S --overwrite '*'`). Wine final yang terbukti jalan: wine-11.22 (paket Arch kini WoW64 murni: unduhan hanya 203,72 MB, terpasang ±1.020 MB, tanpa tumpukan lib32).

## v0.9.1 — Perbaikan dari temuan uji v0.9 (24 Nov 2026)
Tiga perbaikan kecil dari bukti uji v0.9, satu build:
1. **Bug prefix WinRun**: `runWindowsFile()` menyiapkan QProcessEnvironment (WINEPREFIX + WINEDEBUG) tetapi memanggil `QProcess::startDetached` STATIS yang mengabaikan environment itu, jadi aplikasi berjalan di prefix bawaan ~/.wine (terbukti dari dialog Wine saat uji Notepad++). Diperbaiki memakai instance QProcess dengan setProcessEnvironment. Jalur wineboot pasca-instal ternyata sudah benar sejak awal (memakai instance).
2. **Jalur --run kini mencatat riwayat + shortcut** (helper rememberPath), menyamai jalur GUI; sebelumnya --run hanya menjalankan berkas.
3. **cow_spacesize=50%** ditambahkan ke semua entri boot utama + speech (syslinux dan systemd-boot): ruang tulis sesi live naik dari 256 MB menjadi 50% RAM, sehingga pemasangan Wine (dan perangkat lunak besar lain) dari sesi live tidak lagi mentok. Teks halaman setup WinRun dikoreksi: "unduhan sekitar 200 MB, terpasang sekitar 1 GB".
- Biner WinRun baru 100.616 byte. **ISO v0.9.1**: ~/workspace/kizos/out/kizos-v0.9.1-2026.11.24.iso, 2.365.374.464 byte, sha256 72fb13d458f8ae6d… Isi terverifikasi dari ISO langsung: entri boot mengandung cow_spacesize=50%, biner WinRun 100.616 byte di sfs.
- **Jebakan build baru (terbukti 24 Nov 2026 malam)**: mesin asisten diganti diam-diam ±18.25; lapisan penyimpanannya menolak penulisan secara acak dalam jendela pendek (file tercipta 0 byte). Gejala khas: mkarchiso mati di baris 1753 `printf: invalid number` karena berkas kecil `work/build_date` kosong (mkarchiso membaca SOURCE_DATE_EPOCH darinya dan tidak pernah menimpanya). Obatnya `~/archbuild/build-loop.sh`: build_date ditulis dengan verifikasi baca-balik sebelum tiap percobaan, mkarchiso diulang sampai sukses (resume via penanda), dan airootfs dipaksa pasang ulang bila fase paket tercemar error EPERM. Build v0.9 dan v0.9.1 sama-sama lolos di percobaan pertama loop v2 dengan log 0 EPERM. Mesin juga bisa diganti di tengah sesi (uptime ke-reset, paket apt dan /tmp hilang): peralatan QEMU dipasang ulang lewat apt, dan berkas penting jangan disimpan di /tmp.

## v0.9.2. Koreksi perbaikan prefix WinRun (24 Nov 2026 malam)

Uji guest v0.9.1 membuktikan perbaikan prefix pada v0.9.1 BELUM bekerja: dialog Wine tetap menunjukkan prefix bawaan /home/liveuser/.wine, dan log guest menegaskan "wine: created the configuration directory '/home/liveuser/.wine'". Penyebabnya dibuktikan dengan program uji kecil di chroot: startDetached(program, args), baik versi statis maupun member QProcess, TIDAK meneruskan environment dari setProcessEnvironment (variabel uji hilang di proses anak). Pola yang terbukti meneruskan environment: setProgram + setArguments + setProcessEnvironment lalu startDetached() tanpa argumen (variabel uji sampai utuh). runWindowsFile() di kizos-winrun.cpp diganti ke pola itu, binary 100.760 byte.

Bukti guest untuk binary baru (diunduh ke guest v0.9.1 lewat HTTP dari host, dijalankan sebagai /tmp/winrun2): dialog Wine menampilkan "The Wine configuration in /home/liveuser/.local/share/kizos/winrun/prefix is being updated" (galeri 82), isi prefix terisi (dosdevices, drive_c, system.reg, user.reg, userdef.reg), shortcut winrun-notepad.desktop tercipta di ~/.local/share/applications, recents tercatat di ~/.config/kizos/winrun.conf, dan Wine Notepad terbuka penuh di desktop dari prefix WinRun (galeri 83). Tiga perbaikan v0.9.1 lainnya tetap berlaku: shortcut dan recents dari jalur --run (terbukti pada uji yang sama), cow_spacesize=50% (terbukti: overlay live 2,0 GB dan pemasangan Wine bersih sekali jalan di guest v0.9.1), teks ukuran setup yang dikoreksi.

ISO v0.9.2: ~/workspace/kizos/out/kizos-v0.9.2-2026.11.24.iso, 2.365.374.464 byte, sha256 8b6328b761ee9ed437e2e39872f11e87a951849f5d722cd78502fff994afb8b5. Isi terverifikasi dari ISO: APPEND memuat cow_spacesize=50%, kizos-winrun 100.760 byte (persis binary yang teruji di guest), kizos-launch 103.296 byte. Catatan uji: unduhan Notepad++ di dalam guest v0.9.1 malam itu macet di rantai proxy (0 byte selama 3 menit), jadi regresi aplikasi pihak ketiga memakai Notepad bawaan Wine; Notepad++ sendiri sudah terbukti jalan pada uji v0.9 (galeri 80).

## v1.0. KizRun, Spotlight, Perekam Layar, Pembaruan sukarela, paket keamanan (25 Nov 2026)

Permintaan user 25 Nov 2026: kerjakan saran nomor 1, 2, 4, 5 (installer, Spotlight, perekam layar, updater), dengan syarat updater sepenuhnya keputusan pengguna tanpa paksaan, opsi keamanan saat install, dan aplikasi keamanan yang bagus untuk Store. Ditambah pengembangan lapisan Wine: nama dan logo baru, serta memburu celah penyebab aplikasi Windows crash.

**KizRun** (penerus WinRun, binary `kizrun` 160.040 byte, ikon baru ungu jendela-plus-play): prefix lama dipertahankan (~/.local/share/kizos/winrun/prefix) agar aplikasi yang sudah terpasang tidak hilang; symlink kizos-winrun -> kizrun menjaga shortcut lama. Lapisan tahan crash: (1) inspeksi header PE sebelum jalan (arsitektur x64/x86/ARM, deteksi .NET lewat direktori CLR, subsistem konsol); aplikasi ARM diblokir dengan penjelasan, aplikasi .NET diberi peringatan konteks. (2) Semua proses Wine menulis log ke ~/.cache/kizos/kizrun/logs; bila proses berakhir tidak normal, log dianalisis dan dialog menampilkan saran konkret: DLL hilang dipetakan ke verb winetricks yang tepat (MSVCP140/VCRUNTIME/api-ms-win-crt ke vcrun2022, d3dx9, d3dcompiler_47, xinput, xact, openal, physx, mscoree ke dotnet48), page fault diarahkan ke Desktop Virtual + Grafis Software, galat Vulkan diarahkan ke driver/GL software. (3) Panel Komponen Tambahan: pasang corefonts, vcrun2022, d3dx9, d3dcompiler_47, xinput, dotnet48 lewat winetricks pada prefix yang sama, plus Perbaiki Prefix (wineserver -k + wineboot --update) dan Reset Prefix (konfirmasi, buat ulang). (4) Toggle Desktop Virtual (explorer /desktop), Grafis Software (LIBGL_ALWAYS_SOFTWARE + llvmpipe), Mode Diagnosis (WINEDEBUG normal menggantikan -all). (5) WINEDLLOVERRIDES winemenubuilder.exe=d selalu aktif. Setup memasang wine + wine-mono + winetricks + ntsync-autoload (wine-gecko tidak lagi paket terpisah di repo saat ini).

**Spotlight** (`kizos-spot` 112.584 byte, Super+Space, toggle pidfile): panel kaca melayang, indeks aplikasi dari berkas .desktop dan berkas di folder rumah (maks 6000, lewati tersembunyi), kalkulator aritmetika bawaan (parser sendiri, Enter menyalin hasil), Esc tutup.

**Perekam Layar** (`kizos-rec` 83.424 byte, Super+Shift+R): ffmpeg x11grab 30 fps + PulseAudio opsional, mode layar penuh atau pilih area (overlay seret), jendela berubah jadi status merekam berisi timer, berhenti lewat SIGINT agar MP4 tertutup rapi, hasil di ~/Videos/Recordings. Pipeline yang sama persis diuji manual di guest dan menghasilkan MP4 valid. Perbaikan v1.0.1: ambang sukses laporan rekaman diturunkan dari >10 KB menjadi kode keluar 0 + berkas tidak kosong, karena rekaman layar statis yang sah bisa berukuran sangat kecil.

**Pembaruan sukarela** (halaman baru di Settings, baris sidebar "Pembaruan"): teks kebijakan eksplisit di halaman: KizOS tidak pernah memeriksa, mengunduh, atau memasang pembaruan secara otomatis. Periksa Pembaruan menjalankan checkupdates (pacman-contrib) dan hanya menampilkan daftar. Pasang Sekarang butuh konfirmasi dialog lalu pkexec pacman -Syu dengan log tampil. Nanti Saja membersihkan daftar tanpa perubahan apa pun. Tidak ada pemeriksaan latar, tidak ada lencana paksa, tidak ada hitung mundur.

**Paket keamanan** (kurasi: ClamAV menang sebagai antivirus utama karena satu-satunya antivirus open source matang di repo resmi Arch, database freshclam, pemindai on-demand clamscan + daemon clamd; ClamTk untuk antarmuka; UFW + GUFW untuk firewall; rkhunter dan lynis pelengkap audit): paket clamav, clamtk, ufw, gufw, rkhunter, lynis kini tertanam di ISO dan keenamnya tersedia juga di KizOS Store kategori baru "Keamanan". Entri desktop "Keamanan" (ikon perisai baru) membuka ClamTk.

**Installer (nomor 1) BELUM masuk v1.0**: Calamares tidak tersedia di repo resmi Arch (terverifikasi pacman -Si setelah -Sy). Jalur AUR tersandung persetujuan yang kedaluwarsa saat menyiapkan user build di chroot (useradd gagal menulis /etc/passwd di rootfs ini; jalur alternatif user nobody + sudoers khusus menunggu persetujuan user). grub dan efibootmgr sudah ada di ISO. Opsi "install dengan keamanan atau tidak" dirancang untuk halaman pilihan installer: paket keamanan sudah tertanam di citra live, jadi pilihan itu tinggal mempertahankan atau menghapusnya saat pemasangan, tanpa unduhan tambahan.

Verifikasi QEMU v1.0 (galeri 84-89): boot fullscreen tetap utuh, desktop bersih, Spotlight terbuka berisi daftar aplikasi termasuk ClamTk (ketikan sintetis VM tidak menembus fokus kolom cari, batas alat uji yang sama seperti versi sebelumnya; filter dan kalkulator belum terverifikasi lewat ketikan di VM, baru peninjauan kode), jendela Perekam Layar tampil penuh, halaman Pembaruan tampil dengan teks kebijakan dan tiga tombol keputusan, halaman setup KizRun tampil dengan merek baru. Isi ISO terverifikasi per berkas (ukuran binary persis, symlink kompatibilitas, ikon hicolor, biner clamav/ffmpeg/checkupdates/ufw hadir).

ISO final v1.0.1: ~/workspace/kizos/out/kizos-v1.0.1-2026.11.25.iso, 2.472.574.976 byte, sha256 e6c65d30a784f8a61... (v1.0: c0f131a70b5fce2b...). Isi v1.0.1 terverifikasi dari ISO: md5 kizos-rec di dalam sfs sama persis dengan binary hasil kompilasi perbaikan ambang.

## v1.1 dan v1.1.1. Wizard installer buatan sendiri, Spotlight Win+S, perekam per aplikasi, halaman Aplikasi (25 Nov 2026)

Keputusan user 25 Nov 2026: installer dibuat sebagai wizard buatan sendiri, bukan Calamares dari AUR. Ditambah permintaan poles Spotlight mengikuti tombol keyboard Windows dan perekam layar mode satu aplikasi, lalu halaman daftar aplikasi di Settings.

**Wizard installer `kizos-install`** (120.720 byte, Qt6 asli): cakupan jujur di halaman sambutannya, hanya mode hapus seluruh disk, tanpa partisi manual dan tanpa dual boot, UEFI dan BIOS ditangani, disk minimum 16 GB, tanpa internet. Halaman: Sambutan, Disk (dari lsblk, disk media live dikeluarkan dari daftar), Pengguna (hostname, username tervalidasi, password minimal 6 karakter dan harus cocok), Keamanan (radio Dengan Keamanan mempertahankan clamav, clamtk, ufw, gufw, rkhunter, lynis dan mengaktifkan ufw + clamav; Standar menghapus keenamnya di target), Ringkasan dengan kotak persetujuan wajib, Proses (log mengalir), Selesai. Elevasi diri lewat pkexec. Pintasan "Install KizOS" ada di Desktop sesi live dan dihapus dari Desktop pengguna hasil install. Langkah pemasangan: sgdisk zap + partisi (UEFI: ESP 512 MB + root; BIOS: partisi bios-boot 2 MB + root), mkfs vfat/ext4, rsync isi airootfs.sfs, salin kernel dan microcode dari media live, fstab dari UUID, useradd + chpasswd, liveuser dihapus, sudo hasil install wajib password, zona waktu Asia/Jakarta, mkinitcpio tanpa hook archiso, grub-install + grub-mkconfig.

**Dua bug installer yang ketemu dari uji boot disk dan sudah diperbaiki di wizard:** (1) Folder /boot di dalam airootfs.sfs kosong; kernel dan microcode hidup di media boot ISO, bukan di sfs. Wizard v1.1 awal tidak menyalinnya, sehingga grub-mkconfig tidak menemukan kernel dan sistem terpasang boot ke prompt grub tanpa menu. Wizard sekarang menyalin vmlinuz dan berkas ucode dari /run/archiso/bootmnt sebelum grub-mkconfig. (2) Greeter SDDM hasil install memilih sesi Plasma (Wayland) karena plasma-workspace ikut di citra. Wizard sekarang menulis /var/lib/sddm/state.conf dengan Session=/usr/share/xsessions/lxqt.desktop untuk pengguna baru.

**Spotlight Win+S**: keybind Openbox diganti dari W-space menjadi W-s mengikuti tombol Search keyboard Windows. **Perekam per aplikasi**: radio ketiga "Satu Aplikasi (klik jendelanya setelah ini)"; jendela target dipilih dengan xwininfo lalu ffmpeg merekam dengan -window_id, hanya jendela itu yang terekam.

**Halaman Aplikasi di Settings** (baris sidebar "Aplikasi", Settings menjadi 235.200 byte): daftar semua aplikasi dari berkas .desktop dengan ikon, kolom pencarian, label jumlah, panel info berisi paket pemilik + versi, kategori, perintah Exec, jalur berkas desktop, dan keluaran lengkap pacman -Qi. Tombol Copot Aplikasi menjalankan pkexec pacman -Rns dengan konfirmasi; paket inti dilindungi daftar blokir (base, linux, systemd, pacman, glibc, sddm, networkmanager, mesa, xorg-server, pipewire, sudo, grub, mkinitcpio, dbus, polkit, qt6-base, lxqt-session, openbox, dan kawanannya) dan tidak bisa dicopot dari halaman ini. Pintasan lokal non-paket hanya menghapus berkas .desktop-nya.

**Perbaikan build v1.1**: profil pacman.conf kini memuat DisableDownloadTimeout karena unduhan mirror berulang kali mati dengan galat "Operation too slow". Setelah mesin asisten diganti 25 Nov siang, loop build berbasis nohup deterministik gagal di pacstrap (penulisan berkas sementara pacman ditolak EPERM), sedangkan mkarchiso yang dijalankan langsung lewat exec tool berhasil. Repo lokal file:// dibangun dari cache chroot (953 paket) agar pacstrap tidak tergantung jaringan.

**Verifikasi QEMU**: halaman-halaman wizard terbukti (galeri 90-96). Jalur wizard pertama terputus di tengah rsync karena mesin host diganti; pemasangan diselesaikan manual dengan langkah-langkah wizard yang sama persis (nilai uji yang sama), lalu boot dari disk membuktikan bug kernel (diperbaiki manual dan di wizard), greeter user fikri (galeri 97), dan desktop LXQt hasil install (galeri 98). ISO v1.1.1 diverifikasi visual langsung: desktop live (galeri 99), Wine 11.22 terpasang di guest dan **Notepad++ berjalan penuh lewat KizRun** dengan prefix KizRun yang benar (galeri 100), halaman Aplikasi Settings menampilkan 107 aplikasi terpasang dan jendela utama KizRun berstatus "Wine siap" dalam satu bingkai (galeri 101), jendela Perekam Layar dengan radio Satu Aplikasi (galeri 102). Klik Copot Aplikasi belum diuji klik di VM (batas klik sintetis yang sama), dan mode Satu Aplikasi belum direkam sampai selesai di VM; kemampuan ffmpeg -window_id terverifikasi di chroot.

ISO v1.1.1: ~/workspace/kizos/out/kizos-v1.1.1-2026.11.25.iso, 2.472.574.976 byte, sha256 b266d90922503e18fb7a6c00124885f59307ca71fb071007616f8f5d3102f07b. (v1.1: 5ad50bb3d6e1b6f56d7e0c7eb02889a709357369c14ad5f61d7dbfe70c2e4ace.)

## v1.2 sampai v1.2.4. Snapshot dan Pemulihan + Store naik kelas (26 Nov 2026)

Keputusan user 26 Nov 2026: v1.2 mengerjakan dua saran sekaligus, Snapshot dan Pemulihan, plus Store naik kelas.

**Snapshot dan Pemulihan.** Helper bash `kizos-snapshot` (2.404 byte, di /usr/local/bin, dijalankan root lewat pkexec dari GUI): subcommand create, list, restore, delete. Snapshot adalah rsync -aHAX seluruh root ke /.snapshots/<timestamp>/ dengan pengecualian /.snapshots, /proc, /sys, /dev, /run, /tmp, /mnt, /media, /var/tmp, /swapfile, dan **/home**: data pengguna tidak pernah masuk snapshot dan tidak pernah disentuh pemulihan. Helper menolak berjalan di sesi live (root berjenis overlay) dengan pesan jelas. Halaman baru "Pemulihan" di Settings (baris sidebar Sn, Settings menjadi 262.776 byte): penjelasan kebijakan /home, status (jumlah snapshot + ruang kosong, atau catatan sesi live), daftar snapshot, log, dan tombol Buat Snapshot Sekarang, Pulihkan Snapshot Terpilih (konfirmasi), Hapus Snapshot, Segarkan. Halaman Pembaruan mendapat kotak centang "Buat snapshot pemulihan sebelum memasang" (tersimpan di QSettings, bawaan aktif): saat Pasang Sekarang ditekan di sistem terpasang, snapshot dibuat dulu lewat pkexec sebelum pacman -Syu. Pintasan desktop "Pemulihan Sistem" membuka Settings langsung di halaman ini, ikon baru kizos-snap.

**Store naik kelas** (Store menjadi 124.080 byte). Kategori sidebar baru "Bundel" berisi 5 paket sekali klik: Paket Sekolah (libreoffice-fresh, chromium, evince), Paket Kreator (gimp, inkscape, obs-studio, audacity, vlc), Paket Developer (code, git, neovim, meld), Paket Kantor (libreoffice-fresh, thunderbird, okular), Paket Keamanan Lengkap (clamav, clamtk, ufw, gufw, rkhunter, lynis). Kartu bundel menampilkan jumlah terpasang per paket; halaman detail bundel berisi daftar anggota dengan status masing-masing dan tombol Pasang Semua atau Uninstall Semua. Halaman detail aplikasi kini menampilkan versi dan ukuran unduh/terpasang dari pacman -Si atau -Qi, plus area pratinjau screenshot dari /usr/share/kizos/store-shots/<pkg>.png bila berkasnya ada. Baru dua aplikasi yang punya screenshot bawaan: Brave dan ClamTk, keduanya ditangkap dari jendela asli di guest.

**Bug yang ketemu saat verifikasi dan sudah diperbaiki:** (1) Kartu bundel v1.2 meluber horizontal karena label nama dan deskripsi panjang memaksa kolom teks melebar. Perbaikan v1.2.1: label membungkus dan lebarnya diabaikan dari hitungan layout. (2) Di v1.2.1 teks kartu bundel bertumpuk vertikal karena tinggi kartu tetap 96 px dan status "0 dari 3 aplikasi terpasang" membungkus dua baris. Perbaikan v1.2.3: tinggi kartu bundel 118 px dan status dipendekkan menjadi "0/3 terpasang". (3) Label tanggal snapshot di halaman Pemulihan tampil kacau ("Snam448oWIB...") karena kata "Snapshot" di format QDateTime tidak dikutip sehingga hurufnya dibaca sebagai kode format. Perbaikan: format menjadi 'Snapshot' dd MMM yyyy, HH:mm dengan kata terkurung kutip. (4) Deskripsi Paket Keamanan Lengkap masih terpotong sebaris di kartu tertinggi; dipendekkan menjadi "Antivirus, firewall, dan audit keamanan lengkap" di v1.2.4.

**Insiden kuota disk 26 Nov 2026:** folder out/ menumpuk 54 GB ISO lama sampai kuota proyek habis (tulis berkas gagal EDQUOT, dan guest ikut kena EIO sampai root remount read-only di tengah uji snapshot). out/ dipangkas; aturan ke depan: simpan paling banyak dua versi ISO terakhir. Kejadian lain: build v1.2.4 pertama mati OOM di mksquashfs; resume dengan -processors 2 sementara berhasil, opsi itu sudah dikembalikan seperti semula di profiledef.sh.

**Verifikasi QEMU.** Live v1.2: desktop (galeri 103), detail bundel Paket Sekolah lengkap dengan status per anggota (104), detail Brave berisi versi dan ukuran asli dari pacman -Qi plus pratinjau screenshot jendela asli (105), halaman Pemulihan di sesi live dengan status penjelasan sesi live (107). Di sistem terpasang pada disk uji (user fikri): snapshot pertama gagal karena insiden kuota (bukan bug helper, root guest remount read-only), snapshot kedua terputus karena mesin host diganti di tengah rsync, lalu diselesaikan dengan resume rsync yang semantiknya sama persis dengan helper. Setelah itu jalur helper sendiri terbukti penuh: delete membersihkan snapshot parsial (SNAP_DELETED), list menampilkan snapshot 20261126-085144 sebesar 6.4G, dan **restore terbukti end-to-end**: berkas penanda /etc/kizos-marker.txt yang diubah setelah snapshot kembali ke isi sebelum snapshot sesudah restore (SNAP_RESTORE_OK, galeri 108), dan sistem hasil restore boot lagi ke greeter dengan sesi LXQt terpilih. Halaman Pemulihan di sistem terpasang menampilkan snapshot yang ada dengan label tanggal yang sudah diperbaiki (galeri 109). Grid Bundel final v1.2.4 bersih, semua kartu utuh di dalam bingkainya (galeri 110). Batas jujur: create snapshot belum pernah selesai dalam satu jalan utuh tanpa gangguan host di VM ini (dua kali terputus oleh kegagalan mesin, bukan oleh kode); tombol PASANG bundel belum dijalankan lewat klik di guest, jalurnya memakai alur runPacman terminal yang sama dengan pemasangan aplikasi sejak v0.5.

ISO final v1.2.4: ~/workspace/kizos/out/kizos-v1.2.4-2026.11.26.iso, 2.473.295.872 byte, sha256 031fb6928575143edac3edd10f0940d4afd123a7d1e4343a8e27b013be7fbce9. Isi terverifikasi dari sfs: md5 kizos-store-qt dan kizos-settings-qt sama persis dengan binary hasil kompilasi perbaikan, kizos-snapshot 2.404 byte, store-shots brave.png dan clamtk.png hadir. (v1.2: 60cd26d454cb2a0a..., v1.2.1: d6b32137dd94be08..., v1.2.2: b3db83cfdc11009a..., v1.2.3: 8a44a6c9da4045d55..., semuanya sudah dipangkas dari out/.)

## v1.2.5 sampai v1.2.7. Dock kaca putih + perbaikan Dynamic Island (26-27 Nov 2026)

Permintaan user 26 Nov 2026: bar dock hitam diganti efek Liquid Glass kaca putih, dan bug kotak-kotak di belakang Dynamic Island diperbaiki.

**Dynamic Island (selesai di v1.2.5, terbukti lagi di v1.2.7).** Akar masalah: picom menggambar bayangan dan pembulatan sudut untuk RECTANGLE penuh jendela island, karena jendela transparan itu tidak punya XShape. Perbaikan di sumber kizos-island.cpp: updateMask() membangun QBitmap dari path rounded-rect yang sama dengan paintEvent (radius height/2-1, atau 26 di mode Panel) lalu setMask(QRegion), dipanggil dari resizeEvent; main() kini setApplicationName("kizos-island") agar WM_CLASS deterministik. Picom: class_g 'kizos-island' ditambah ke shadow-exclude dan rounded-corners-exclude di picom.conf skel DAN di template generator di dalam kizos-fx (kizos-fx menulis ulang picom.conf pengguna, dua-duanya wajib). Island menjadi 170.608 byte. Zoom 3x pil di guest: kapsul bersih tanpa kotak dan tanpa halo (galeri 112).

**Dock Plank, tiga lapisan masalah.** (1) Format tema plank-reloaded berbeda dari Plank klasik: warna memakai pemisah titik koma GANDA (41;;41;;41;;255) dan warna ada di seksi [PlankTheme]; tema v1.2.5 pertama (pemisah tunggal, warna di [PlankDockTheme]) tidak valid sehingga plank diam-diam jatuh ke tema Default yang gelap. (2) Plank membaca pilihan tema dari **dconf** (/net/launchpad/plank/docks/dock1/theme), BUKAN dari ~/.config/plank/dock1/settings; bukti: log plank membaca tema Default saat berkas settings berisi KizOS, dan dconf read kosong. Perbaikan produk: airootfs etc/dconf/profile/user + etc/dconf/db/local.d/00-kizos-plank berisi theme='KizOS', dan customize_airootfs.sh menjalankan dconf update (db terkompilasi 312 byte terverifikasi di sfs). Rantai dibuktikan di guest: dconf write + restart membuat strip dock berubah MERAH saat FillStartColor diisi merah opak. (3) **Yang paling menentukan, ketemu 27 Nov:** tema Default dan turunan KizOS memakai TopPadding=-11 dan BottomPadding=2.5. Di plank-reloaded 0.11.89-6, tinggi bar = IconSize x (1 + (TopPadding+BottomPadding)/10); dengan IconSize 48 hasilnya sekitar 10 px, jadi bar menyusut jadi strip tipis di tepi bawah layar dan ikon terlihat melayang tanpa bar. Komentar di berkas tema ("tenths of a percent") menyesatkan; satuan efektifnya persepuluh IconSize. Tema Matte resmi (TopPadding=1.5, BottomPadding=2) memberi bar 65 px penuh, terukur pas dengan rumus yang sama. Tema KizOS final: turunan Default dengan HANYA TopRoundness 14, FillStartColor 255;;255;;255;;165, FillEndColor 255;;255;;255;;130, OuterStrokeColor 100;;100;;120;;70, InnerStrokeColor 255;;255;;255;;140, dan TopPadding=1.5, BottomPadding=2. Disimpan di dua tempat: /usr/share/plank/themes/KizOS/ dan skel ~/.local/share/plank/themes/KizOS/ (md5 keduanya sama).

**Verifikasi.** Nilai padding baru diuji dulu di salinan tema pengguna di guest v1.2.6: bar kaca putih langsung tampil penuh di belakang ikon. ISO v1.2.7 kemudian diboot SEGAR (autostart, bukan restart manual): dock kaca putih membulat di belakang 8 ikon bawaan dan island bersih (galeri 111 desktop penuh, galeri 112 zoom dock + island). Catatan testbed: plank yang direstart manual dari shell TTY bisa menampilkan ikon ekstra dan posisi strip yang menyesatkan; penilaian geometri dock hanya sah dari boot autostart segar. Jendela dock plank sendiri terukur 1280x140 di y=660 (xwininfo), jadi bug murni di tinggi fill tema, bukan di posisi jendela.

**ISO.** v1.2.5: sha256 244dd01075c2c14807ed75795a2574a4ccf9fd77d9ae52fa9a7e1a410725e1a8 (island fixed, dock masih gelap, format tema salah). v1.2.6: sha256 8ae5375f7762f91a407a4bf61c0b3e30462f77b8dcf8925cc7108748e90f0200 (tema format benar + dconf, bar masih strip 10 px). v1.2.7 FINAL: ~/workspace/kizos/out/kizos-v1.2.7-2026.11.27.iso, 2.473.295.872 byte, sha256 d54ddc69662b70efeed23937a3b38498dabbf99e6649d931493ecff507b1b93b. Isi terverifikasi dari sfs: kedua salinan tema berisi padding baru dan warna kaca putih, kizos-island 170.608 byte, db dconf terkompilasi 312 byte. Build v1.2.7 dua kali terputus oleh penggantian mesin host (sekali di tengah mksquashfs) dan diselesaikan lewat resume mkarchiso pada work dir yang sama. out/ kini hanya menyimpan v1.2.6 dan v1.2.7.

## v1.2.8. Polesan Dynamic Island + tab Musik dan Pintasan (27 Nov 2026)

Dua permintaan user: tampilan Dynamic Island dipoles lagi, lalu menunya ditambah dan bar tabnya bisa digeser dengan tombol < dan >.

**Polesan visual (disetujui user setelah pratinjau di guest, galeri 113 sampai 115).** Kaca pil dan panel digambar ulang: gradasi vertikal tiga tingkat, pita gloss diagonal, bayang di bagian bawah, bingkai ganda (garis luar putih lembut plus highlight inset). Animasi buka panel menjadi pegas 430 ms OutBack, font aplikasi Inter, tab dan tombol panel berbentuk pil, bar statistik lebih ramping, chip notif lingkaran hijau centang untuk kabar selesai, tombol x penutup panel, ring progres Pomodoro hijau mengelilingi badge K di pil, dan bingkai pil menyala saat kursor di atasnya.

**Tab baru: Musik dan Pintasan (total 5 tab).** Tab Musik adalah kontrol MPRIS: judul dan artis lagu, tombol prev, play/pause, next yang memanggil metode Player lewat D-Bus, dan keadaan kosong yang menjelaskan cara memakainya. Tab Pintasan berisi 6 tombol membuka aplikasi KizOS (Screenshot, Perekam, Pusat Kontrol, Clipboard, Store, Pengaturan); satu klik membuka aplikasi dan panel ikut tertutup. Bar tab kini menampilkan 3 tab sekaligus di antara tombol < (lokal 10,52,30,30) dan > (lokal 400,52,30,30); slot tab di x=48+slot*118 lebar 108. shiftTabs menggeser jendela tab satu langkah (offset 0 sampai 2), panah meredup saat mentok, selectTab menggeser otomatis agar tab terpilih selalu terlihat, dan geser juga bisa lewat roda mouse serta seret di area bar tab (eventFilter di panelBox). Island menjadi 193.544 byte, md5 2e04793c4daee8b4b087d52319c1e188.

**Verifikasi boot segar QEMU.** Desktop v1.2.8 dengan picom hidup: pil bersih dan dock kaca putih seperti v1.2.7 (galeri 116). Panel terbuka di tab Agen AI dengan bar tab dan kedua panah terlihat (117). Klik > terbukti dua langkah: offset 1 menampilkan Sistem, Fokus, Musik; offset 2 menampilkan Fokus, Musik, Pintasan dan panah > meredup. Tab Pintasan tampil penuh dengan 6 tombol berikon (118). Tab Musik tampil dengan keadaan kosong dan tiga tombol transport (119). Catatan testbed: di tengah sesi picom membeku (frame byte-identik, jam panel berhenti), dipulihkan lewat login TTY3 + pkill picom + chvt kembali ke X. Karena picom mati setelah itu, foto panel 117 sampai 119 tidak punya blur latar dan sudut panel tampil persegi; di pemakaian normal picom hidup dan kaca panel blur seperti di desktop 116. Klik > pertama sempat meleset karena mendarat di x=815, tepat di kiri rect tombol (820..850); pusat tombol yang benar (835,103). Batas jujur: tombol transport Musik belum dijalankan melawan pemutar yang sedang memutar (di guest tidak ada pemutar aktif); tab ini memakai polling MPRIS yang sama dengan mode Musik di pil. Geser roda mouse dan seret lolos kompilasi dan code review, yang terbukti klik adalah tombol < dan >.

**ISO final v1.2.8:** ~/workspace/kizos/out/kizos-v1.2.8-2026.11.27.iso, 2.473.295.872 byte, sha256 02c7a8008254c37602ab3991e29d56d797a279dfec79b267260214fd3a901ae2. Isi terverifikasi dari sfs: md5 kizos-island sama persis dengan binary baru, tema Plank tidak berubah (TopPadding=1.5, BottomPadding=2, fill putih 255;;255;;255;;165), db dconf 312 byte. out/ dipangkas menjadi v1.2.7 dan v1.2.8.

## v1.3.0 dan v1.3.1. Recovery Boot, Backup Beranda, tab Cuaca (27 Nov 2026)

User memilih tiga saran fitur: nomor 1 Recovery Boot, nomor 2 Backup Beranda, nomor 5 tab Cuaca di Dynamic Island. KizShare dan Koneksi HP tidak dipilih, tetap belum dibangun.

**Tab Cuaca (tab ke-6 di island).** Data dari Open-Meteo (gratis, tanpa API key): suhu dan kondisi saat ini, kelembapan dan angin, plus prakiraan 3 hari. Kota bawaan Rembang (lat -6.7063, lon 111.3417); tombol Ganti Kota mencari koordinat lewat geocoding Open-Meteo. Hasil terakhir disimpan sebagai cache di pengaturan island dan ditampilkan lagi saat panel dibuka, penyegaran otomatis tiap 30 menit. Island menjadi 221.864 byte, md5 ef5b8b08cec5f1f80483662d379ca20f. Terbukti dengan data langsung di guest: 29 derajat, Hujan ringan, "Lembap 89% • Angin 6 km/j", kartu prakiraan Besok, Sabtu, Minggu, dan cap "Diperbarui pukul 13.37" (galeri 121). Catatan testbed: guest butuh CA proxy egress dipasang ke trust anchor-nya dulu karena proxy testbed memotong TLS dengan CA sendiri; di jaringan normal sertifikat asli Open-Meteo valid tanpa itu. Batas jujur: alur Ganti Kota belum dijalankan lewat klik di guest, yang terbukti adalah jalur data kota bawaan.

**Backup Beranda (halaman baru Pengaturan, baris 9).** Snapshot hanya menyentuh sistem dan tidak pernah menyentuh /home, jadi halaman ini menutup celah itu: pengguna memilih folder tujuan, enam folder beranda (Dokumen, Gambar, Video, Musik, Unduhan, Desktop) disalin dengan rsync menjadi set bertanggal di <tujuan>/KizOS-Backup/<tanggal-jam>/ lengkap dengan berkas KIZOS-BACKUP-INFO. Set bisa dipulihkan kembali ke beranda (menimpa nama yang sama, tidak menghapus apa pun) atau dihapus. Jalan sebagai pengguna biasa tanpa root. Pengaturan menjadi 294.496 byte. Terbukti end-to-end untuk membuat backup: set "Backup 27 Nov 2026, 13:39" sebesar 64K muncul di daftar dengan log "Selesai." (galeri 122). Batas jujur: pulihkan dan hapus set belum dijalankan lewat klik.

**Recovery Boot.** Tiga komponen baru di airootfs: /usr/local/bin/kizos-recovery-boot (1.941 byte, rsync snapshot terakhir kembali ke / dengan daftar exclude yang sama persis dengan kizos-snapshot, /home tidak pernah disentuh, lalu reboot sendiri), kizos-recovery.service (jalan di awal boot hanya bila parameter kernel kizos.recovery ada), dan /etc/grub.d/41_kizos_recovery yang menulis entri menu "KizOS (Pemulihan Snapshot)". Halaman Pemulihan di Pengaturan kini juga menjelaskan jalur ini. Uji end-to-end di disk terpasang menemukan DUA bug di skrip grub.d versi pertama: (1) disk uji lama tidak punya berkas initramfs sama sekali di /boot, dan skrip pertama keluar diam-diam saat initrd tidak ketemu sehingga entrinya tidak pernah dibuat; (2) setelah itu diperbaiki, boot pemulihan panik "VFS: Unable to mount root fs" karena tanpa initramfs kernel tidak bisa menerjemahkan root=UUID=, penerjemahan itu pekerjaan initramfs. Skrip final (1.757 byte): baris initrd hanya ditulis bila berkas initramfs memang ada, dan tanpa initramfs argumen root memakai nama perangkat dari findmnt. Dengan skrip final, uji lulus penuh: penanda /etc/kizos-marker.txt yang diubah menjadi RUSAK-SETELAH-SNAPSHOT kembali menjadi ISI-SEBELUM-SNAPSHOT, log memuat "RECOVERY_OK 20261126-085144 2026-11-27 21:22:10", dan mesin menyala ulang sendiri ke greeter (galeri 123). Batas jujur: pembuatan entri di sistem hasil install wizard segar (yang punya initramfs di /boot) belum diuji; jalur tanpa initramfs yang terbukti di disk uji.

**ISO.** v1.3.0 pertama (sha256 aa8d49e95b5d41bbed3d644e09ce299bc177b5b6737f4685333fee1f6397cea7) masih memuat skrip grub.d versi pertama yang cacat, jadi ISO dibangun ulang sebagai **v1.3.1** dengan skrip final dan v1.3.0 dihapus dari out/. ISO final v1.3.1: ~/workspace/kizos/out/kizos-v1.3.1-2026.11.27.iso, 2.473.295.872 byte, sha256 82a78ab9dc1367d691e3d364f893f75ae8639f2391881ac92051ff0a46a73290. Isi terverifikasi dari sfs: 41_kizos_recovery 1.757 byte, kizos-recovery-boot 1.941 byte, kizos-recovery.service hadir, kizos-island 221.864 byte, kizos-settings-qt 294.496 byte. Boot segar v1.3.1 terbukti sampai desktop penuh dengan jam panel "Fri Nov 27 3:04 PM" (galeri 124; di foto itu picom sudah dimatikan untuk memulihkan frame beku testbed, jadi bar kaca dock tampil polos, pola yang sama dengan galeri 117 sampai 119). out/ kini menyimpan v1.2.8 dan v1.3.1.

## v1.4.0 (28 Nov 2026) — Lima halaman Pengaturan baru

User memilih kelima saran fitur Pengaturan sekaligus (28 Nov 2026): Aplikasi Startup, Night Light dan Layar, Baterai dan Daya, Pintasan Keyboard, Penyimpanan. Sidebar Pengaturan kini 16 baris (baris baru 10 sampai 14 sebelum Tentang), subjudul profil "KizOS v1.4", binary Pengaturan 436.360 byte (md5 bb4d44fe47645b558d2714be240277da).

**Aplikasi Startup (baris 10).** Memindai /etc/xdg/autostart dan ~/.config/autostart (entri pengguna menang atas nama berkas yang sama), menampilkan nama, asal (Bawaan sistem / Pengaturan pengguna), dan saklar per aplikasi. Mematikan aplikasi menulis salinan override di folder autostart pengguna dengan Hidden=true, berkas sistem tidak pernah diubah; menyalakan lagi menghapus Hidden dari override. Ada tombol Tambah Aplikasi (menyalin.desktop dari /usr/share/applications ke folder pengguna) dan Segarkan. Terbukti penuh di tamu: daftar membaca 11 aplikasi mulai otomatis, 10 aktif; saklar Plank diklik mati dan status berubah menjadi "Perubahan berlaku mulai login berikutnya."; berkas ~/.config/autostart/plank.desktop terbukti memuat Hidden=true (galeri 125).

**Layar (baris 11).** Tiga grup. Kecerahan: slider yang memakai brightnessctl bila ada, dan menyimpan nilai di QSettings. Resolusi: daftar mode dari xrandr untuk keluaran utama plus tombol Terapkan. Night Light: saklar, slider kehangatan 0 sampai 100, dan jadwal otomatis (jam mulai dan selesai) yang ditulis ke ~/.config/kizos/nightlight.conf dan diterapkan oleh helper baru /usr/local/bin/kizos-nightlight (1.835 byte) lewat gamma xrandr (g = 1 dikurangi 0,30 kali kehangatan, b = 1 dikurangi 0,55 kali kehangatan); jadwal dijaga unit systemd user kizos-nightlight.service dan.timer yang hanya aktif bila pengguna menyalakan jadwal. Halaman terbukti membaca keluaran "Virtual-1" dan mode 1280x800 dari xrandr asli (galeri 126). Night Light terbukti end-to-end: saklar diklik menyala, berkas conf terbukti berisi enabled=1 warmth=60 sched=0 from=19:00 to=06:00, dan xrandr --verbose membaca kembali Gamma 1.0:1.2:1.5, yaitu kebalikan persis dari gamma terapan 1:0,82:0,67 untuk kehangatan 60 (xrandr memang melaporkan nilai kebalikannya). Catatan jujur: tangkapan layar QEMU tidak menampilkan rona hangatnya karena screendump membaca framebuffer sebelum rampa gamma keluaran, jadi bukti gamma diambil dari pembacaan xrandr. Slider kecerahan terbukti bergerak dan tersimpan (58 persen), tetapi di mesin uji tidak ada perangkat backlight sehingga brightnessctl tidak mengubah apa pun dan tidak ada jalur cadangan xrandr untuk kasus brightnessctl ada tetapi gagal; di laptop asli brightnessctl menggerakkan backlight sungguhan. Tombol Terapkan resolusi tidak diklik di tamu.

**Baterai dan Daya (baris 12).** Membaca /sys/class/power_supply: isi, status, kesehatan (charge_full dibanding charge_full_design), siklus, dan perkiraan sisa waktu, plus status adaptor. Batas pengisian memakai charge_control_end_threshold lewat pkexec bila perangkat mendukungnya. Layar mati otomatis memakai xset dan ditulis sebagai berkas autostart pengguna supaya bertahan setelah login ulang. Di mesin uji yang memang tidak punya baterai, halaman tampil jujur: "Tidak ada baterai terdeteksi pada perangkat ini", "Adaptor tidak terdeteksi", kontrol batas pengisian nonaktif dengan catatan perangkat tidak mendukung, dan pilihan layar mati di 10 menit (galeri 127). Paket xorg-xset ditambahkan untuk halaman ini.

**Pintasan Keyboard (baris 13).** Tujuh pintasan aplikasi KizOS dibaca langsung dari rc.xml Openbox yang berlaku (berkas pengguna bila ada, kalau tidak berkas skel): Spotlight Win+S, Pusat Kontrol Win+C, Clipboard Win+V, Screenshot Print Screen, Pusat Notifikasi Win+N, Launchpad Win+A, Perekam Layar Win+Shift+R. Tombol Ubah membuka dialog penangkap kombinasi (QKeySequenceEdit), hasil ditulis kembali ke rc.xml pengguna dan openbox --reconfigure dijalankan; ada tombol Kembalikan Semua ke Bawaan. Ketujuh nilai terbukti tampil persis seperti di berkas (galeri 128). Batas jujur: dialog Ubah belum dijalankan lewat klik di tamu.

**Penyimpanan (baris 14).** Bar pemakaian disk sistem dari QStorageInfo plus daftar pemakaian per folder yang dipindai asinkron dengan du (folder beranda, cache pengguna, data aplikasi, cache paket, log, snapshot), terurut dari terbesar. Ada tombol Segarkan dan Buka Pembersih (kizos-clean). Terbukti terisi data asli di sesi live: disk sistem 5 MB terpakai dari 1,9 GB (ruang cow sesi live), Cache pengguna 2 MB, Log sistem 66 KB, Data aplikasi 36 KB (galeri 129).

**Paket baru.** xorg-xrandr 1.5.4 dan xorg-xset 1.2.6 ditambahkan ke packages.x86_64. Keduanya tidak ada di repo lokal build, jadi diunduh sekali dari mirror Arch lalu dimasukkan ke repo lokal dengan repo-add ke kizos.db.tar.gz (database asli yang dibaca pacstrap lewat symlink core/extra; repo-add ke nama lain membuat database yatim dan pacstrap gagal target not found, pelajaran ini juga dicatat di AGENTS.md).

**ISO.** ~/workspace/kizos/out/kizos-v1.4.0-2026.11.28.iso, 2.473.295.872 byte, sha256 b7f484f5e2a0ff60d6b378498c333da42f818545589acd7d17c3acb767e1099b. Isi terverifikasi dari sfs: kizos-settings-qt 436.360 byte md5 cocok dengan hasil kompilasi, kizos-nightlight 1.835 byte executable, kedua unit systemd user hadir, /usr/bin/xrandr dan /usr/bin/xset hadir. Boot segar terbukti sampai desktop (galeri 130; picom dimatikan untuk memulihkan frame beku testbed, jadi bar dock tampil polos seperti pola galeri 117 sampai 119 dan 124). Verifikasi tamu memakai snapshot QEMU (savevm desk1 ke berkas vessel qcow2) sebagai jaring pengaman karena host sempat mematikan QEMU dua kali di tengah boot. out/ kini menyimpan v1.3.1 dan v1.4.0.

## v1.4.1 (28 Nov 2026) — Pintasan custom

Atas permintaan pengguna ("Tambahin juga kita bisa bikin shortcut custom"), halaman Pintasan Keyboard mendapat grup **Pintasan Buatanmu** di bawah tujuh pintasan bawaan KizOS. Pengguna bisa membuat pintasan sendiri untuk perintah apa pun: dialog Tambah Pintasan berisi nama bebas, perintah bebas (mis. qterminal, brave, pcmanfm-qt), dan kotak tangkap kombinasi tombol (QKeySequenceEdit). Ada tombol Ubah dan Hapus per pintasan, validasi isian lengkap, dan cek bentrok kombinasi melawan tujuh pintasan bawaan (dibaca langsung dari rc.xml) dan melawan pintasan custom lain.

**Cara simpan.** Semua pintasan custom hidup di satu blok terkelola di rc.xml pengguna (~/.config/openbox/rc.xml), di antara penanda komentar KIZOS-CUSTOM-BEGIN dan KIZOS-CUSTOM-END di dalam <keyboard>. Nama tiap pintasan disimpan sebagai komentar KZNAMA tepat sebelum keybind-nya. Setiap perubahan menulis ulang blok itu utuh, keybind lain tidak pernah disentuh, lalu openbox --reconfigure membuat perubahan langsung berlaku tanpa login ulang. Pengaturan kini 471.256 byte (md5 6ffcc2e34825a3d6d00b9f285c917fa1); label versi di Pengaturan menjadi v1.4.1.

**Bukti end-to-end (galeri 131, 132, 133).** Di boot segar v1.4.1, dialog Tambah Pintasan dibuka lewat klik, nama "Terminal Cepat" dan perintah "qterminal" diketik, kombinasi ditangkap sebagai Ctrl+T, lalu disimpan. Pintasan muncul di daftar dengan tombol Ubah dan Hapus (galeri 131). Isi rc.xml di tamu terbukti berisi blok KIZOS-CUSTOM dengan keybind C-t menjalankan qterminal (galeri 133). Menekan Ctrl+T di desktop membuka jendela QTerminal baru (galeri 132). Jadi rantai dialog, simpan, rc.xml, reconfigure, dan tombol beneran jalan semua terbukti, bukan cuma tampil.

**Catatan input sintetis.** Di testbed QEMU, modifier Win (Meta) tidak membawa status modifier ke QKeySequenceEdit, kombinasi Win+T tercatat sebagai T saja, sedangkan Ctrl dan Alt terbawa normal. Ini keanehan input sintetis QEMU, bukan logika aplikasi; pemetaan Meta ke W di seqToOpenbox sama dengan yang dipakai dialog Ubah pintasan bawaan. Ctrl+Alt+T juga tidak bisa dipakai contoh karena sudah menjadi keybind bawaan Openbox untuk qterminal (terbukti membuka terminal sendiri saat dicoba). Tombol Ubah dan Hapus pintasan custom terkumpul dari kode yang sama dengan jalur Tambah yang terbukti, tetapi belum diklik di tamu.

**ISO.** ~/workspace/kizos/out/kizos-v1.4.1-2026.11.28.iso, 2.473.295.872 byte, sha256 09da36dbd7a9ac57a921d1005d2a80fb32846bd15cf4e01909df4b80ba053cf9. Isi terverifikasi dari sfs: kizos-settings-qt 471.256 byte md5 cocok. out/ kini menyimpan v1.4.0 dan v1.4.1.

## v1.5.0 sampai v1.5.4 (28 Nov 2026) — Sistem tema, island lebih oval, perbaikan wallpaper

Permintaan pengguna (28 Nov 2026): oval Dynamic Island jangan terlihat kotak, efek Liquid Glass harus benar benar terasa, ada perubahan tema dengan template di Pengaturan, dan pengguna bisa mengunduh template tema, merombaknya sendiri, lalu mengimpor tema buatannya. Konteks jujur untuk dua keluhan pertama: tangkapan layar yang dikeluhkan pengguna berasal dari sesi uji yang compositornya (picom) dimatikan saat memulihkan frame beku, jadi sudut tampil kotak dan kaca hilang; di boot normal picom hidup dan kaca berlaku (galeri 116, 120, 111). Tetap diperkuat: radius sudut panel Dynamic Island diperbesar dari 26 menjadi 34 di masker bentuk dan di gambar panelnya, pil tetap kapsul penuh.

**Format tema.** Berkas JSON: name, mode (light atau dark), wallpaper (2 sampai 3 warna hex untuk gradasi), accent (hex), dockStart dan dockEnd (susunan [r,g,b,a]). Lima template bawaan di /usr/share/kizos/themes: Kaca Aurora (terang), Kaca Gelap (gelap), Nebula Ungu (gelap, aksen #a855f7), Senja Tropis (terang), Hutan Zamrud (gelap). Template untuk pengguna di /usr/share/kizos/theme-template: tema-contoh.json plus CARA-PAKAI.txt yang menjelaskan tiap kunci; tema impor disimpan di ~/.local/share/kizos/themes dan menang atas bawaan bila slug sama.

**Halaman Tampilan.** Grup Template Tema berisi kisi kartu tema (pratinjau gradasi 168x96, nama, label Terang/Gelap dan Bawaan/Buatanmu, tombol Terapkan), tombol Impor Tema dan Unduh Template Tema, dan label status. Menerapkan tema berjalan empat langkah: skrip mode kizos-theme-dark atau kizos-theme-light dijalankan serial sampai selesai, gradasi wallpaper digambar 1920x1080 ke ~/Pictures/Wallpapers/kizos-tema-<slug>.png dan dipasang lewat kizos-wallpaper, warna dock ditulis ke tema Plank KizOS-Custom milik pengguna lalu dconf diarahkan ke sana dan Plank dimulai ulang, terakhir aksen disimpan ke QSettings kizos/theme. Dynamic Island membaca aksen itu tiap detik: tab aktif, ring kemajuan Pomodoro, tombol putar Musik, dan tombol simpan Cuaca mengikuti aksen; tombol penyedia AI tetap biru bawaan. Galeri 134 menunjukkan panel island terbuka dengan picom hidup (blur kaca, bayangan lembut, sudut oval radius 34), galeri 135 kisi lima kartu tema, galeri 137 kartu keenam "Tema Buatanku, Gelap, Buatanmu" hasil impor. Batas jujur: jalur dialog berkas Impor Tema dan klik tombol Unduh Template belum diklik di tamu; hasil berkas persis yang dilakukan kedua tombol itu diproduksi manual di tamu dan kartu impornya terbukti tampil dan terdaftar.

**Bug wallpaper dan perbaikannya (empat versi).** Di uji v1.5.0 ketahuan konfigurasi wallpaper sudah menunjuk berkas tema baru tetapi desktop live tetap menggambar wallpaper lama; instans desktop pcmanfm yang berjalan tidak menggambar ulang. v1.5.1 menambahkan matikan dan nyalakan lagi permukaan desktop saat tema diterapkan, gagal: perintah desktop-off tanpa bendera --profile=lxqt tidak pernah mencapai instans desktop sesi (PID lama tetap hidup). v1.5.2 menambahkan bendera itu, tetap gagal dengan PID lama yang sama; akar masalahnya terukur langsung di tamu: perintah pcmanfm --desktop-off butuh 4,38 detik untuk selesai, sedangkan runCapture di Pengaturan membunuh proses anak setelah 4 detik pas. v1.5.3 melepas perintah tanpa ditunggu plus jeda tetap 5 detik, gagal setengah: desktop berhasil mati (latar hitam, proses lama hilang) tetapi perintah menyalakan datang selagi instans lama masih menutup diri, diteruskan ke instans yang sedang mati itu, lalu hilang bersamanya. v1.5.4 membungkus urutannya dalam satu skrip shell lepas: matikan desktop, tunggu sampai proses pcmanfm benar benar hilang dari daftar proses (putaran pgrep, maksimal sekitar 60 detik), tidur 1 detik, nyalakan desktop. Terbukti end-to-end di boot segar v1.5.4: satu klik Terapkan pada Nebula Ungu mengubah wallpaper menjadi gradasi ungu penuh, dock menjadi ungu kaca, dan mode menjadi gelap, tanpa sentuhan manual apa pun (galeri 138). Pelajaran pcmanfm ini juga dicatat di AGENTS.md.

**ISO.** v1.5.0 sha256 94837254d449531f9d415c282179955f49bd6703d23f31daecc15e22fe70ee63 (Pengaturan 514.160 byte md5 8bb8dfa9c8426a44060946cc417345d6, island 222.320 byte md5 81ccb8e91d64f5d15784eeb24c28815e). v1.5.1 sha256 e0e0df3a0337b0988979e3e767b0a60677397deb21df25256664026648e1c7ec. v1.5.2 sha256 8ec73739c9fa9da9f06a08c6292d226424c8134c1f626679d01646a3a90fe78b (Pengaturan md5 71685df2f0eb1a2dd23ba33f9b16a708). v1.5.3 sha256 24ad1ef207996b7557930e02cf30d4cb471b5f3fe6d15679f8b4874c326911ba (Pengaturan md5 7b6e4ae9e58d3e9cb482d0e647e8f8fe). **v1.5.4 FINAL: ~/workspace/kizos/out/kizos-v1.5.4-2026.11.28.iso, 2.473.295.872 byte, sha256 ec4b75e0f757270d1c4f64fd2e77abfaee728de21ff095e4ae7f498bd4ed83e3, Pengaturan 514.160 byte md5 1c8e55468abaf9c47baa61195f86765c.** Semua isi terverifikasi dari sfs. out/ kini menyimpan v1.5.3 dan v1.5.4. Catatan boot v1.5.4: sesi grafis mendarat di VT1 pada boot itu (Xorg vt1), bukan VT2 seperti biasanya; cek pgrep -a Xorg sebelum chvt.

## v1.6.0 dan v1.6.1 (29 Nov 2026) — Pilihan pemutar musik Dynamic Island

**Fitur (permintaan user 29 Nov 2026).** Pemutar musik untuk tab Musik di Dynamic Island kini bisa dipilih di Pengaturan > Dynamic Island, grup baru "Pemutar Musik". Pilihan disimpan sebagai music/player (fragmen nama bus MPRIS) dan music/playerName di ~/.config/kizos/island.ini, penyimpanan yang sama dengan maskot dan kata pil. Island membaca ulang pilihan itu setiap polling 2 detik, jadi berlaku langsung tanpa memulai ulang island. Pilihan bersifat tegas: bila pemutar yang dipilih tidak berjalan, tab Musik menampilkan "<Nama> tidak berjalan" beserta petunjuk membuka pemutarnya atau mengganti pilihan, bukan diam-diam pindah ke pemutar lain. Mode Otomatis mempertahankan perilaku lama, pemutar MPRIS mana pun yang pertama ditemukan.

**Daftar pilihan.** Otomatis, Spotify, VLC, mpv, Brave, Chromium / Chrome, Audacious, Rhythmbox, Lollypop, Strawberry, Elisa, Tauon, DeaDBeeF. Di v1.6.0 Brave dan Chromium masih satu entri berfragmen "chromium"; uji tamu membuktikan nama layanan MPRIS Brave adalah org.mpris.MediaPlayer2.brave.instanceNNNN, jadi entri gabungan itu tidak pernah cocok untuk Brave. v1.6.1 memisahnya menjadi Brave (fragmen "brave") dan Chromium / Chrome (fragmen "chromium").

**Bug laten tab Musik yang ketahuan dan diperbaiki.** Judul lagu tidak pernah tampil untuk pemutar asli karena pollMpris membaca properti lewat QDBusInterface::property(), yang mengembalikan nilai kosong untuk PlaybackStatus dan Metadata. gdbus di tamu yang sama membaca data Brave dengan benar (xesam:title "lagu.mp3", status Playing, mpris:length 90000000). Perbaikan: ambil semua properti lewat panggilan org.freedesktop.DBus.Properties.GetAll secara eksplisit, dengan qdbus_cast untuk Metadata dan xesam:artist bila nilainya masih terbungkus QDBusArgument.

**Bukti tamu.** v1.6.0 boot segar: halaman Pengaturan dengan grup Pemutar Musik (galeri 139), memilih VLC tersimpan ke island.ini ([music] player=vlc, playerName=VLC), tab Musik menampilkan "VLC tidak berjalan" (galeri 140). Binary island hasil perbaikan ditukar masuk ke tamu v1.6.0 yang sama: Brave memutar lagu uji, tab Musik menampilkan judul "lagu.mp3" dengan tombol jeda (galeri 141), klik tombol jeda di island menjeda Brave, progres Brave berhenti di 0:04 dan tombol island berbalik menjadi putar (galeri 142). v1.6.1 boot segar: Pengaturan berlabel v1.6.1, dropdown berisi 13 pilihan dengan Brave terpisah, memilih Brave tersimpan dengan status "Tersimpan: tab Musik sekarang mengontrol Brave." (galeri 143, 144). Batas jujur: di boot v1.6.1 panel island tidak terbuka oleh klik sintetis setelah picom mati di tengah pemulihan bingkai beku; binary island di ISO itu identik byte per byte (md5 sama) dengan yang terbukti live di tamu v1.6.0. Tombol sebelumnya/berikutnya di tab Musik belum diklik di tamu; jalur panggilannya sama dengan tombol putar/jeda yang terbukti. Catatan data: untuk berkas mp3 lokal, Brave mengirim xesam:artist berisi satu string kosong, jadi island menampilkan "Artis tidak dikenal".

**ISO.** v1.6.0: ~/workspace/kizos/out/kizos-v1.6.0-2026.11.29.iso, 2.473.295.872 byte, sha256 1885dbd2fd790d86bfa6c83c9959fc7504897e940dfb4d75a2aa9b2cf6196cc8 (island 226.736 byte md5 024d79d5867d72ef4f992a0b24ca644a, Pengaturan 518.520 byte md5 648e0976015bfe58958378cfad45477a). **v1.6.1 FINAL: ~/workspace/kizos/out/kizos-v1.6.1-2026.11.29.iso, 2.473.295.872 byte, sha256 3393a18154644d136d78a6a800b89aaf53a7bcf13d325ef6ce9365e71febd726 (island 235.080 byte md5 7f9e59f467c056425224f22e70df5b95, Pengaturan 518.520 byte md5 40ba25a9ec90790d79bc2393ae9c1bb6).** Semua isi terverifikasi dari sfs. out/ kini menyimpan v1.6.0 dan v1.6.1. Catatan lingkungan uji 29 Nov: VM host sempat diganti di tengah verifikasi v1.6.0 (paket qemu dan server berkas hilang, dipulihkan lewat apt), dan peluncuran aplikasi GUI dari TTY3 gagal otorisasi X walau memakai nilai lingkungan sesi yang persis sama dari /proc; jalur yang terbukti adalah meluncurkan dari QTerminal di dalam sesi.
