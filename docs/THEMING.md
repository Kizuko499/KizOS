# KizOS v0.2 — Dokumentasi Tema macOS

Referensi tampilan: macOS Sequoia/Sonoma (Light + Dark). Basis: Arch Linux, LXQt + Openbox (X11), toolkit Qt6.

## 1. Kurasi sumber (semua diverifikasi dari repo resmi vinceliuice / repo Arch)

| Komponen | Sumber | Lisensi | Dipakai untuk |
|---|---|---|---|
| WhiteSur GTK theme (release tarball Light/Dark) | github.com/vinceliuice/WhiteSur-gtk-theme | GPLv3* | Tema aplikasi GTK (Firefox dll.) |
| WhiteSur icon theme (install.sh, varian WhiteSur + WhiteSur-dark) | github.com/vinceliuice/WhiteSur-icon-theme | GPLv3* | Ikon sistem ala macOS |
| WhiteSur Kvantum (WhiteSur + WhiteSurDark .kvconfig/.svg) | github.com/vinceliuice/WhiteSur-kde | GPLv3* | Tema aplikasi Qt via Kvantum |
| WhiteSur SDDM 6.0 (Qt6) | github.com/vinceliuice/WhiteSur-kde | GPLv3* | Layar login |
| McMojave cursors (dist prebuilt) | github.com/vinceliuice/McMojave-cursors | GPLv3* | Kursor |
| Kvantum | Paket Arch `kvantum` (tsujan) | GPLv3* | Engine tema Qt |
| Plank | Paket Arch `plank` | GPLv3* | Dock bawah (zoom 150%, ikon 48) |
| picom | Paket Arch `picom` | MIT/MPL | Compositor: rounded corner, shadow, transparansi |
| Inter | Paket Arch `inter-font` | OFL 1.1 | Font UI (pengganti SF Pro yang proprietary) |
| KizMac / KizMac-Dark | Buatan sendiri (themerc + pixmap XBM lingkaran) | — | Tema Openbox: tombol traffic-light |
| Wallpaper kizos-light.jpg / kizos-dark.jpg | Buatan sendiri (gradasi PIL, bukan aset Apple) | — | Wallpaper Light/Dark |

\* GPL dipakai **khusus tema** atas persetujuan user 22 Nov 2026 21:33 WIB (pengecualian dari aturan lisensi permisif proyek ini).

## 2. Modifikasi & integrasi

- Paket ditambah ke profile: `kvantum plank picom inter-font` (ISO tetap 1,9 GB).
- Tema ditanam di airootfs: `/usr/share/themes` (WhiteSur-Light/Dark, KizMac, KizMac-Dark), `/usr/share/icons` (WhiteSur, WhiteSur-dark, McMojave-cursors), `/usr/share/Kvantum`, `/usr/share/sddm/themes/WhiteSur`, `/usr/share/backgrounds`.
- Config default user di `/etc/skel/.config`:
  - `lxqt/lxqt.conf` — icon_theme=WhiteSur, style=kvantum, cursor McMojave.
  - `lxqt/session.conf` — window_manager=openbox, QT_STYLE_OVERRIDE=kvantum, XCURSOR_THEME/SIZE.
  - `lxqt/panel.conf` — panel di ATAS (position=Top): fancymenu kiri, jam kanan (format resmi LXQt: `panels=panel1` + `position=Top`).
  - `openbox/rc.xml` — tema KizMac, `<titleLayout>CIML</titleLayout>` (tombol di kiri), font Inter.
  - `gtk-3.0` + `gtk-4.0` settings.ini — WhiteSur-Light, ikon WhiteSur, font Inter 11.
  - `Kvantum/kvantum.kvconfig` — theme=WhiteSur.
  - `picom/picom.conf` — backend **xrender** (GLX terbukti berat di GPU software), corner-radius 10, shadow, panel opacity 92%.
  - `plank/dock1` — dock bawah tengah, ZoomEnabled 150%, tema Transparent, launcher: PCManFM-Qt, Firefox, QTerminal, FeatherPad, LXQt Config.
  - `autostart` — plank + picom.
  - `pcmanfm-qt` — wallpaper kizos-light.jpg.
- Font sistem: `/etc/fonts/local.conf` — sans-serif → Inter.
- SDDM: `/etc/sddm.conf.d/theme.conf` — Current=WhiteSur (autologin liveuser tetap).
- Script ganti tema terpasang: `kizos-theme-dark` / `kizos-theme-light` di `/usr/local/bin` (menukar Kvantum, GTK, ikon, tema Openbox, wallpaper sekaligus).

## 3. Status pengujian (QEMU, 22 Nov 2026)

Terbukti tampil: wallpaper gradasi, dock Plank + ikon WhiteSur, tombol traffic-light merah/kuning/hijau di kiri titlebar, rounded corner + shadow jendela, kursor McMojave, layar login lolos autologin ke desktop.

Isu terbuka (jujur, belum selesai):
1. ~~**Panel atas tampil pendek** (~360 px)~~ — **SELESAI di v0.3.1 (23 Nov 2026).** Akar masalah: di lxqt-panel 2.5.1, `width` adalah PANJANG panel (dengan `width-percent=true` sebagai persen) dan ketebalan adalah `panelSize`; nilai lama `width=28` terbaca sebagai panjang 28% layar. `length`/`lengthInPercentage` adalah kunci mati. Konfigurasi benar: `width=100`, `width-percent=true`, `panelSize=28`. Detail lengkap di GRAPHICS.md bagian v0.3.1.
2. **Opsi picom `glx-no-stencil`** sudah tidak dikenal picom baru → dihapus (sempat memunculkan dialog peringatan saat boot pertama).
3. Sesi foto lanjutan (mode Dark, file manager, menu terbuka) belum berhasil diambil: input sintetis QEMU (klik/ketik) tidak sampai ke aplikasi X pada sesi uji, padahal konsol TTY menerima input normal — perlu sesi uji terpisah.
4. RAM idle v0.2 belum terukur ulang (target ≤ 600 MB; basis v0.1 = 482 MB).
