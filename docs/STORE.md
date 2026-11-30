# KizOS Store (v0.4)

App-store sederhana di dalam KizOS untuk install/uninstall software kebutuhan umum.

## Cara kerja
- Aplikasi: `/usr/local/bin/kizos-store` (bash + zenity, gaya sama dengan `kizos-settings`).
- Daftar aplikasi tampil dengan status **Terpasang/Belum** (dicek via `pacman -Q`).
- Pilih aplikasi → dialog Install/Uninstall → aksi jalan di QTerminal:
  - Install: `sudo pacman -Sy --needed --noconfirm <paket>`
  - Uninstall: `sudo pacman -Rns --noconfirm <paket>`
- Setelah aksi selesai, daftar menyegarkan diri (status terbaru).
- Terdaftar di menu aplikasi (`kizos-store.desktop`) dan di Plank dock.

## Katalog — kurasi dari linutil Chris Titus
Daftar mengikuti **Chris Titus Tech — linutil** (github.com/ChrisTitusTech/linutil,
tab Applications: browsers, communication-apps, design-tools, developer-tools,
office-suites, pdf-suites, utilities), lalu **dikurasi hanya paket resmi Arch Linux**
agar install/uninstall bersih lewat pacman.

30 aplikasi: Brave, Chromium, Firefox, Vivaldi, Discord, Telegram, Signal,
Thunderbird, GIMP, Blender, Krita, Inkscape, OBS Studio, Audacity, HandBrake,
Darktable, VLC, VS Code (code), Neovim, Meld, Git, LibreOffice (libreoffice-fresh),
Evince, Okular, Alacritty, Kitty, Ghostty, Docker, Flatpak, Fastfetch.

**Sengaja TIDAK dimasukkan** (AUR/pihak ketiga — tidak bisa dijamin pacman resmi):
LibreWolf, VSCodium, OnlyOffice, Slack, Zoom, Spotify, dll.

## Catatan renderer (bug v0.4, sudah diperbaiki)
Zenity 4 memakai GTK4. Renderer GL bawaan GTK4 (GSK) bisa gagal menggambar isi
jendela pada GPU lemah/render software (jendela tampil sebagai panel kaca kosong —
terbukti di QEMU/llvmpipe saat verifikasi v0.4). Perbaikan: `kizos-store` dan
`kizos-settings` mengeset `GSK_RENDERER="${GSK_RENDERER:-cairo}"` di kepala skrip.
Dialog sederhana tidak butuh GL; cairo selalu bisa menggambar.

## v0.4.1–v0.4.2 — Kategori + pelajaran ikon zenity 4

- Alur diperluas: **Beranda kategori** (Semua Aplikasi, Browser, Komunikasi,
  Desain & Media, Developer, Office & PDF, Terminal, Utilitas; tiap baris
  "N aplikasi • M terpasang") → daftar per kategori (Aplikasi | Status |
  Deskripsi) → dialog detail (ikon via `--icon-name`, tombol Install/
  Uninstall atau Kembali) → navigasi kembali berputar.
- **Pelajaran terbukti (screenshot `gallery/31-v042-store-pathbug.png`):
  zenity 4 (GTK4) TIDAK bisa menampilkan gambar di kolom `--list`.** Fitur
  kolom pixbuf zenity 3 hilang: nama ikon tema tampil sebagai teks, dan path
  berkas SVG pun tampil sebagai teks path mentah. Upaya menerjemahkan nama
  ikon → path berkas WhiteSur (resolver `icon_path`) terbukti jalan di level
  data (argv zenity memuat path yang benar) tetapi tetap dirender sebagai
  teks. Keputusan v0.4.2: kolom ikon DICABUT dari kedua daftar — daftar teks
  bersih; ikon hanya di dialog detail. Store berikon penuh butuh GUI sendiri
  (rencana: aplikasi Qt seperti `kizos-island`).
- Terverifikasi visual: Beranda + hitungan kategori (argv proses di guest),
  daftar bersih `gallery/34-v042-store-clean.png`.

## v0.5 — Store versi Qt berikon penuh (pengganti zenity)

Persetujuan user 23 Nov 2026 13:50. `kizos-store-qt` (Qt6 Widgets, orisinal,
MIT) menggantikan alur zenity sebagai aplikasi utama (skrip bash tetap ada
sebagai cadangan). Desain mengikuti App Store macOS:

- Sidebar kategori berikon (8 kategori sama) + kolom pencarian + tombol
  Segarkan; hitungan "30 aplikasi • N terpasang" dari cache `pacman -Q`.
- Grid kartu 300×96: ikon 46px, nama, status (● Terpasang hijau / ○ Belum
  terpasang abu), deskripsi, dan tombol pil: **DAPATKAN** (langsung membuka
  QTerminal berisi `sudo pacman -Sy --needed` untuk paket itu) atau
  **TERPASANG** (membuka halaman detail). Klik kartu → halaman detail
  (ikon 80px, kategori, paket, status, tombol Install/Uninstall).
- Ikon: `QIcon::fromTheme` + peta alias (nvim→neovim, vscode→code, dst).
  **Fallback ubin monogram**: bila ikon tema tidak terbaca (terbukti di sesi
  VM: semua `fromTheme` mengembalikan pixmap kosong), kartu memakai ubin
  kotak membulat berwarna (palet 10 warna, dipilih stabil dari hash nama)
  dengan huruf awal aplikasi — kartu tidak pernah tampil tanpa ikon.

**Bug terbukti v0.5 (perilaku stylesheet Qt):** selektor `QFrame{...}` pada
stylesheet kartu ikut menimpa SEMUA QLabel di dalam kartu, karena **QLabel
adalah subclass QFrame** — setiap label mendapat border + radius 16 (bukti:
`gallery/38` versi awal). Perbaikan: selektor kelas persis `Card{...}` +
`QLabel{border:none;background:transparent}` sebagai pengaman, kartu
diperlebar 272→300px dan tombol DAPATKAN lebar tetap 98px (teks status
sempat terpotong di 272px).
