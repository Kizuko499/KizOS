# KizOS

![Version](https://img.shields.io/badge/version-1.6.1-blue)
![Status](https://img.shields.io/badge/status-final%20project-brightgreen)
![Base](https://img.shields.io/badge/base-Arch%20Linux-1793D1?logo=arch-linux&logoColor=white)
![Desktop](https://img.shields.io/badge/desktop-LXQt-50BEF9)
![Toolkit](https://img.shields.io/badge/apps-Qt6%20%2F%20C%2B%2B-41CD52?logo=qt&logoColor=white)
![Architecture](https://img.shields.io/badge/arch-x86__64-lightgrey)

**KizOS** is a desktop operating system based on Arch Linux. It pairs the lightweight LXQt desktop with a real Liquid Glass look, a Dynamic Island at the top of the screen, a full set of original Qt6 applications, a snapshot and recovery system that works even when the desktop cannot start, and a Windows app runner built on Wine.

KizOS was designed, built, and tested end to end by **Ahmad Fikri** ([Kizuko499](https://github.com/Kizuko499)), a student at MAN 2 Rembang, Indonesia, as a final project.

**Final version in this repository: v1.6.1 (29 November 2026).**

---

## Table of contents

- [Why KizOS](#why-kizos)
- [Feature overview](#feature-overview)
- [How it works](#how-it-works)
  - [Dynamic Island](#1-dynamic-island)
  - [Liquid Glass](#2-liquid-glass)
  - [Theme system](#3-theme-system)
  - [Snapshots and Recovery Boot](#4-snapshots-and-recovery-boot)
  - [KizRun, running Windows programs](#5-kizrun-running-windows-programs)
  - [Installer wizard](#6-installer-wizard)
  - [GPU auto setup](#7-gpu-auto-setup)
  - [Voluntary updates](#8-voluntary-updates)
- [Support and compatibility](#support-and-compatibility)
- [System requirements](#system-requirements)
- [Installation guide](#installation-guide)
- [Building from source](#building-from-source)
- [Repository structure](#repository-structure)
- [Project status and known limitations](#project-status-and-known-limitations)
- [Credits](#credits)

---

## Why KizOS

Most lightweight Linux desktops look dated, and most pretty ones are heavy. KizOS tries to be both light and beautiful, and it adds safety nets that beginner friendly systems usually lack:

- **Light, but not bare.** The live desktop idles at about 550 MB of RAM while still offering glass blur, a dock, a launcher, a notification center, and 14 custom applications.
- **Original software, not a reskin.** The Dynamic Island, Store, Settings, Control Center, Task Manager, Launchpad, Spotlight search, Screen Recorder, Clipboard manager, Notification Center, Cleaner, KizRun, the installer wizard, and the recovery tools were all written for KizOS in Qt6 and C++.
- **Recovery that does not depend on the desktop.** If an update or a mistake breaks the system, a dedicated GRUB boot entry restores the latest snapshot before the desktop ever starts.
- **Respect for the user.** Updates are fully voluntary. Nothing auto installs, nothing forces a reboot, nothing nags.
- **Honest engineering.** Limitations are documented, not hidden. See [Project status and known limitations](#project-status-and-known-limitations).

---

## Feature overview

| Area | What you get |
|---|---|
| Desktop | LXQt with Openbox, glass top panel, white glass dock (Plank), light and dark modes |
| Dynamic Island | 6 tabs: AI Agent, System, Focus (Pomodoro), Music, Shortcuts, Weather |
| AI Agent | ChatGPT, Claude, or Gemini. Your own API keys, stored locally with 600 permissions. The Island only shows remaining quota and task status |
| Music control | Controls the media player **you** choose in Settings: Spotify, VLC, mpv, Brave, Chromium, Chrome, Audacious, Rhythmbox, Lollypop, Strawberry, Elisa, Tauon, or DeaDBeeF, plus an automatic mode |
| Themes | 5 built in templates, plus download, edit, and import your own theme as JSON |
| Store | Curated apps and 5 one click bundles (School, Creator, Developer, Office, Security) from the official Arch repositories |
| Security | ClamAV and ClamTk antivirus, UFW and GUFW firewall, rkhunter, lynis, all preinstalled |
| Snapshots | Full system snapshots (home folder excluded by design), restore from Settings or from the GRUB boot menu |
| Home backup | Separate dated backups of Documents, Pictures, Videos, Music, Downloads, and Desktop, to any destination |
| Windows apps | KizRun runs .exe and .msi files through Wine, installed on first use, with crash diagnosis |
| Installer | Original wizard, UEFI and BIOS, with an optional security package |
| Settings | 16 pages, including Startup manager, Display and Night Light, Battery and Power, Keyboard Shortcuts (including fully custom shortcuts), Storage, Applications, Updates, Recovery, and Backup |

---

## How it works

### 1. Dynamic Island

The Island is a single Qt6 widget that lives at the top center of the screen. In its closed state it is a capsule that hugs its content. Clicking it springs it open into a panel with 6 tabs. Only 3 tabs fit at once, so the tab bar scrolls with the `<` and `>` buttons, the mouse wheel, or a horizontal drag.

```mermaid
flowchart LR
    A[Pill, capsule state] -->|click| B[Panel, 6 tabs]
    B --> C[AI Agent]
    B --> D[System monitor]
    B --> E[Focus / Pomodoro]
    B --> F[Music]
    B --> G[Shortcuts]
    B --> H[Weather]
```

Key mechanisms:

- **True capsule shape.** The window paints a rounded shape and also sets an X11 shape mask (`setMask`) from the same path, so the compositor never draws a rectangular shadow or square corners behind the pill. The panel corner radius is 34 px.
- **Music over MPRIS.** Every 2 seconds the Island lists D-Bus session names, finds the MPRIS service of the player chosen in Settings (or the first running player in automatic mode), and reads `PlaybackStatus` and `Metadata` through an explicit `org.freedesktop.DBus.Properties.GetAll` call. If the chosen player is not running, the tab says so honestly, for example "VLC is not running", instead of silently controlling a different player.
- **Weather without an API key.** The Weather tab calls the Open-Meteo API (forecast plus geocoding for changing the city), caches the last response in QSettings, and refreshes every 30 minutes. The default city is Rembang, Indonesia.
- **Pomodoro with a progress ring.** While a focus timer runs, the closed pill shows the countdown and a ring around its badge, drawn in the current theme accent color.
- **Theme aware.** The active tab, the Pomodoro ring, and key buttons follow the accent color stored by the theme system (see below), re-read once per second with no restart.

### 2. Liquid Glass

The glass is real compositor blur, not a translucent PNG trick:

- picom runs with the `dual_kawase` blur method (strength 12) and `blur-background = true`.
- The top panel renders at 75% opacity, terminals at 88%, windows get a 12 px corner radius and soft shadows.
- A helper (`kizos-fx`) switches between glass and lite presets. The lite preset turns blur off for weak GPUs.
- The dock uses a Plank theme with a white translucent fill (alpha 165 to 130) and 14 px top roundness, so it reads as frosted white glass over the wallpaper.

### 3. Theme system

Settings ships 5 built in themes: Kaca Aurora (light), Kaca Gelap (dark), Nebula Ungu (dark), Senja Tropis (light), and Hutan Zamrud (dark). A theme is a small JSON file:

```json
{
  "name": "Nebula Ungu",
  "mode": "dark",
  "wallpaper": ["#2b1055", "#7b2ff7", "#ff6ec7"],
  "accent": "#a855f7",
  "dockStart": [88, 28, 135, 150],
  "dockEnd": [88, 28, 135, 110]
}
```

Applying a theme runs four steps in order:

```mermaid
flowchart TD
    A[User clicks Apply] --> B[Run light or dark mode script<br/>GTK, Kvantum, LXQt, Openbox]
    B --> C[Generate gradient wallpaper PNG<br/>from the theme colors]
    C --> D[Restart the desktop surface<br/>so the new wallpaper really paints]
    D --> E[Write a custom Plank theme<br/>and point dconf at it, restart dock]
    E --> F[Store the accent color<br/>Dynamic Island picks it up live]
```

Step D exists because of a bug found during testing: a running pcmanfm-qt desktop instance does not reliably repaint a wallpaper set by another process. The fix turns the desktop surface off, waits until the old process has truly exited, and only then starts it again. Fixed delays and fire and forget restarts both failed in testing; waiting for the process to disappear is what works.

Anyone can make a theme: Settings offers **Download Template**, which copies an example JSON plus a guide (`CARA-PAKAI.txt`) into Documents. Edit the colors, then use **Import Theme** and your theme appears as your own card next to the built in ones.

### 4. Snapshots and Recovery Boot

Snapshots protect the system, never your personal files:

- `kizos-snapshot create` copies the root filesystem with rsync into `/.snapshots/<date-time>/`, excluding `/.snapshots` itself, `/proc`, `/sys`, `/dev`, `/run`, `/tmp`, and **`/home`**. Your documents are never inside a snapshot and never touched by a restore. Home has its own separate backup tool.
- The Settings **Recovery** page lists snapshots and can create, restore, or delete them, and the Updates page can take a snapshot automatically before installing updates (on by default, can be turned off).
- **Recovery Boot** closes the last hole: what if the system cannot reach the desktop at all?

```mermaid
flowchart TD
    A[GRUB menu] --> B[Entry: KizOS, Recovery Snapshot<br/>adds kizos.recovery to the kernel line]
    B --> C[systemd unit with<br/>ConditionKernelCommandLine=kizos.recovery]
    C --> D[kizos-recovery-boot runs early in boot]
    D --> E{Latest snapshot exists?}
    E -->|yes| F[rsync snapshot back to /]
    F --> G[Log RECOVERY_OK, reboot]
    G --> H[Recovered system boots normally]
    E -->|no| I[Do nothing, boot normally]
```

The GRUB entry is generated by `/etc/grub.d/41_kizos_recovery`. Two real bugs were found by testing on an installed disk and are fixed in the shipped script: it must still emit an entry when `/boot` has no initramfs file, and in that case it must use `root=<device>` instead of `root=UUID=`, because without an initramfs the kernel cannot resolve a UUID and panics. The full cycle was proven on a test disk: a marker file was deliberately changed after a snapshot, the machine was booted through the recovery entry, and the marker came back with its original content.

### 5. KizRun, running Windows programs

KizRun is the Windows compatibility front end. Wine is not in the ISO; the first time you open KizRun it offers to install Wine, wine-mono, and winetricks for you (about 200 MB download, internet needed once).

- **Before running**, KizRun inspects the file's PE headers: architecture, subsystem, and whether it is a .NET program (CLR header). ARM Windows apps are blocked with a clear explanation instead of a cryptic Wine error, and .NET apps get a dialog explaining what they need.
- **Isolated prefix.** Everything runs in `~/.local/share/kizos/winrun/prefix`, separate from any default Wine setup, with one click repair and reset.
- **Run options:** virtual desktop (1280x800), software graphics (llvmpipe) for broken GPU drivers, and a diagnosis mode with `WINEDEBUG` logging.
- **Crash help.** Every run is logged. If a program crashes, KizRun reads the log, matches known missing DLL patterns, and suggests the exact winetricks component, for example `vcrun2022` for `MSVCP140.dll`, `d3dcompiler_47`, `dotnet48`, and more.
- **Components page** installs common runtimes in one click: core fonts, Visual C++ runtimes, DirectX pieces, XInput, and .NET Framework 4.8.

> [!NOTE]
> No compatibility layer runs every Windows program. Games with kernel level anti-cheat, Microsoft Store apps, and programs that need real Windows drivers will not work. KizRun tells you this up front instead of promising magic.

### 6. Installer wizard

Calamares is not available in the Arch repositories, so KizOS ships its own installer (`kizos-install`, Qt6). It installs to a whole disk only.

1. **Welcome**, which states plainly that the target disk will be erased.
2. **Disk**, listing real disks from `lsblk` (loop devices and the live media itself are excluded). Minimum size 16 GB.
3. **User**: hostname, username, and password (minimum 6 characters, `liveuser` and `root` are rejected).
4. **Security choice**: keep the security bundle and enable its services, or remove it from the installed system.
5. **Summary** with a mandatory confirmation checkbox.
6. **Install**, with a live log, then **Done**.

Under the hood it partitions with sgdisk (UEFI: 512 MB ESP plus root; BIOS: 2 MB BIOS boot partition plus root), formats, copies the live system with rsync, generates an fstab from UUIDs, creates the user in a chroot, removes the live account and autologin, restores password protected sudo, and installs GRUB for UEFI (with a fallback `BOOTX64.EFI` copy) or BIOS.

Two details that testing proved essential:

- The live ISO's filesystem has an **empty `/boot`**; the kernel and microcode live on the boot media. The installer copies `vmlinuz` and the microcode images into the target `/boot` before running `grub-mkconfig`, otherwise GRUB ends up with no entries at all.
- The greeter would preselect a Plasma Wayland session because plasma-workspace ships in the image, so the installer writes the SDDM state file preselecting the LXQt session for the new user.

### 7. GPU auto setup

A first boot systemd service inspects the graphics hardware and prepares the right driver:

- NVIDIA RTX and GTX 16 series and newer: installs the `nvidia-open` driver.
- NVIDIA GTX 9 and 10 series: stays on the open Nouveau driver, because current NVIDIA drivers no longer support those cards well.
- Hybrid graphics: a `prime-run` helper runs individual apps on the discrete GPU.
- In the live session the service only writes a report to `/var/lib/kizos/gpu-report.txt` and changes nothing.

> [!WARNING]
> The NVIDIA path is implemented and reviewed, but it has **not yet been verified on physical NVIDIA hardware**. The test machines were virtual. Treat it as beta.

### 8. Voluntary updates

The Updates page in Settings states the policy in the app itself: updating KizOS is entirely the user's decision.

- Nothing checks, downloads, or installs updates automatically.
- **Check** uses `checkupdates` and only lists what is available.
- **Install Now** appears after a check, asks for confirmation, and by default takes a recovery snapshot first (on installed systems).
- **Later** changes nothing at all.

---

## Support and compatibility

| Question | Answer |
|---|---|
| Boot from a USB flash drive? | **Yes.** The ISO is a hybrid image. Write it to a flash drive and boot the live system |
| UEFI? | **Yes** |
| Legacy BIOS? | **Yes** |
| Virtual machines? | **Yes.** Extensively tested in QEMU/KVM. The live ISO also runs in VirtualBox and VMware |
| Dual boot? | **No, not with the KizOS installer.** The installer erases one whole disk and offers no manual partitioning. Do not install onto a disk that holds a system or data you still need |
| Secure Boot? | **No.** Disable Secure Boot in your firmware before booting |
| Architectures | x86_64 only |
| NVIDIA GPUs | Driver selected automatically at first boot (see [GPU auto setup](#7-gpu-auto-setup)). Not yet verified on physical NVIDIA hardware |
| Interface language | Indonesian (the system and its custom apps) |

---

## System requirements

- 64 bit x86_64 CPU.
- RAM: 2 GB minimum, 4 GB recommended. The live desktop itself uses about 550 MB.
- Disk: at least 16 GB for a permanent installation.
- A USB flash drive of at least 4 GB for installation media.
- Internet is only needed for installing Wine through KizRun, installing apps from the Store, and weather data. The base system works fully offline.

---

## Installation guide

### Step 1: Write the ISO to a USB flash drive

> [!NOTE]
> The ISO is about 2.5 GB, which exceeds GitHub's 2 GB per file limit for release assets, so the ISO is not attached to this repository. This repository contains the complete source code and build profile to build the ISO yourself (see [Building from source](#building-from-source)).

- **Windows:** use Rufus or balenaEtcher, pick the ISO file, pick your flash drive, write.
- **Linux:** use balenaEtcher, or `dd` with great care:

```bash
sudo dd if=kizos-v1.6.1-2026.11.29.iso of=/dev/sdX bs=4M status=progress oflag=sync
```

Replace `/dev/sdX` with your flash drive's device name. This erases the flash drive.

### Step 2: Boot from the flash drive

1. Plug in the flash drive, reboot, and open the boot menu (often F12, F8, Esc, or F2, depending on the brand).
2. Disable Secure Boot first if it is enabled.
3. Pick the flash drive, in UEFI or Legacy mode. Both work.
4. KizOS boots straight into the live desktop. Live account: user `liveuser`, password `liveuser`.

In the live session you can try everything without installing anything. System snapshots are not available in the live session, because the live root is an overlay.

### Step 3: Install with the wizard

1. Click the **Install KizOS** icon on the desktop.
2. Read the welcome page, then choose the target disk.

> [!WARNING]
> **The chosen disk is completely erased.** The KizOS installer does not support dual boot and has no manual partitioning.

3. Enter a computer name, a username, and a password (at least 6 characters).
4. Choose the security option:
   - **With Security**: antivirus, firewall, and audit tools stay installed, and the firewall and antivirus services are enabled.
   - **Standard**: the security bundle is removed from the installed system.
5. Review the summary, tick the agreement checkbox, and click Install.
6. When it finishes, reboot and remove the flash drive. The login screen appears with the LXQt session preselected.

### Running in a virtual machine

Create a 64 bit virtual machine (UEFI or BIOS firmware), give it 4 GB of RAM if you can, attach the ISO as a virtual CD/DVD, and boot. Every installation step above works the same way.

---

## Building from source

This repository contains:

- `src/island/` — Dynamic Island source.
- `src/apps/` — the 13 Qt applications (store, taskman, settings, cc, shot, clip, clean, notif, launch, kizrun, spot, rec, install).
- `scripts/` — helper programs installed to `/usr/local/bin` (snapshot, recovery boot, night light, themes, wallpaper, GPU setup, and more).
- `systemd/` and `grub.d/` — the recovery service, its timer companions, and the GRUB recovery entry generator.
- `share/kizos/` — built in theme data and the theme template with its guide.
- `profile/` — the archiso profile configuration (`profiledef.sh`, `packages.x86_64`, `pacman.conf`).
- `docs/` — development documentation.

Building the ISO, in outline (on an Arch Linux host with the `archiso` package):

1. Assemble a full archiso profile from `profile/` plus an `airootfs` tree: compiled applications go to `usr/local/bin`, helpers from `scripts/`, data from `share/`, units from `systemd/` and `grub.d/`.
2. Compile each application in its source folder: `qmake6 *.pro && make`.
3. Build: `mkarchiso -v -w work -o out profile/`.

---

## Repository structure

```text
KizOS/
├── README.md                  This file
├── THIRD-PARTY-NOTICES.txt    Attribution for design inspiration and assets
├── src/
│   ├── island/                Dynamic Island (Qt6, C++)
│   └── apps/                  Store, Settings, KizRun, installer, and 10 more apps
├── scripts/                   Snapshot, recovery, theme, GPU, and wallpaper helpers
├── systemd/                   Recovery boot service and night light units
├── grub.d/                    GRUB recovery entry generator
├── share/kizos/
│   ├── themes/                5 built in theme JSON files
│   └── theme-template/        Example theme plus the how to guide
├── profile/                   archiso profile configuration
└── docs/                      Development documentation
```

---

## Project status and known limitations

KizOS v1.6.1 is the final version of this project. Everything described above was built and boot tested from the ISO in virtual machines, including a full installation to a test disk, a snapshot restore proven with a marker file, a Recovery Boot cycle from the GRUB menu, a theme applied end to end in one click, and the Island's music tab controlling a real playing track in Brave (track title shown, pause button pausing the browser).

Known limitations, stated honestly:

- The NVIDIA driver path has not been tested on physical NVIDIA hardware yet.
- The installer erases a whole disk. No dual boot, no manual partitioning.
- Installations on a wide range of real hardware have not been tested beyond the development machines.
- Some flows are verified by their file level results rather than by clicking every button in a virtual machine; the development notes in `docs/` record exactly what was and was not exercised.

---

## Credits

- Created by **Ahmad Fikri** ([Kizuko499](https://github.com/Kizuko499)), MAN 2 Rembang, Indonesia.
- Built on Arch Linux, LXQt, Openbox, picom, Plank, and open source packages from the official Arch repositories.
- Early design tokens for the Dynamic Island and several layouts were inspired by [LordOS](https://github.com/lordbasex/LordOS) (MIT). Full attribution is in `THIRD-PARTY-NOTICES.txt`.
- Visual themes use WhiteSur and McMojave (GPL, themes only, an explicit exception for this project) plus a custom KizOS icon set created for this project.
