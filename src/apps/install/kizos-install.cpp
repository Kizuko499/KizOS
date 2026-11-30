// KizOS Install (kizos-install) — wizard pemasangan KizOS ke disk,
// ditulis orisinal untuk KizOS (Qt6, MIT). Berjalan sebagai root lewat
// pkexec dari ikon desktop "Install KizOS" di sesi live.
// Cakupan yang jujur: SATU disk penuh (seluruh isi disk terpilih dihapus,
// tanpa partisi manual dan tanpa dual boot). Mendukung UEFI dan BIOS.
// Pilihan keamanan saat install: paket keamanan yang tertanam di citra
// live dipertahankan (dan UFW diaktifkan) atau dihapus dari hasil
// pemasangan, sesuai pilihan pengguna, tanpa unduhan tambahan.
#include <QApplication>
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QCheckBox>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include <QTextCursor>
#include <QProgressBar>
#include <QMessageBox>
#include <QProcess>
#include <QFile>
#include <QDir>
#include <QRegularExpression>
#include <unistd.h>

static QString runCapture(const QString &prog, const QStringList &args, int timeoutMs = 5000) {
    QProcess p;
    p.start(prog, args);
    p.waitForFinished(timeoutMs);
    return QString::fromUtf8(p.readAllStandardOutput());
}

struct DiskInfo {
    QString name;   // /dev/vda
    qint64 size = 0;
    QString model;
    QString label() const {
        return QStringLiteral("%1 · %2 GB%3").arg(name).arg(size / 1000000000).arg(model.isEmpty() ? QString() : QStringLiteral(" · ") + model);
    }
};

class Install : public QWidget {
    Q_OBJECT
public:
    QStackedWidget *stack;
    QPushButton *btnBack;
    QPushButton *btnNext;
    QListWidget *diskList;
    QLabel *diskWarn;
    QLineEdit *edHost;
    QLineEdit *edUser;
    QLineEdit *edPass;
    QLineEdit *edPass2;
    QLabel *userWarn;
    QRadioButton *rbSecYes;
    QRadioButton *rbSecNo;
    QLabel *summary;
    QCheckBox *cbAgree;
    QPlainTextEdit *logView;
    QProgressBar *prog;
    QLabel *doneInfo;
    QVector<DiskInfo> disks;
    int selDisk = -1;
    bool installing = false;
    bool installOk = false;

    Install() {
        setWindowTitle(QStringLiteral("Install KizOS"));
        setWindowIcon(QIcon::fromTheme(QStringLiteral("kizos-logo")));
        resize(720, 560);
        setStyleSheet(QStringLiteral(
            "QWidget{background:#f5f5f7;color:#1d1d1f;font-size:13px;}"
            "QPushButton{background:#0a84ff;color:white;border:none;border-radius:9px;padding:9px 18px;font-weight:600;}"
            "QPushButton:hover{background:#0077ed;}"
            "QPushButton:disabled{background:#b9d9fb;}"
            "QPushButton.ghost{background:#e9e9ee;color:#1d1d1f;font-weight:500;}"
            "QPushButton.ghost:hover{background:#dedee5;}"
            "QPushButton.danger{background:#ff3b30;}"
            "QPushButton.danger:disabled{background:#f3b8b4;}"
            "QLineEdit{background:white;border:1px solid #d2d2d7;border-radius:8px;padding:8px 10px;}"
            "QListWidget{background:white;border:1px solid #e3e3e8;border-radius:10px;padding:6px;}"
            "QListWidget::item{padding:10px;border-radius:8px;}"
            "QListWidget::item:selected{background:#0a84ff;color:white;}"
            "QPlainTextEdit{background:#1d1d1f;color:#d6d6da;border-radius:10px;font-family:monospace;font-size:11px;padding:8px;}"));
        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(26, 22, 26, 22);
        root->setSpacing(14);
        auto *title = new QLabel(QStringLiteral("Install KizOS"));
        title->setStyleSheet(QStringLiteral("font-size:24px;font-weight:700;"));
        root->addWidget(title);
        stack = new QStackedWidget;
        root->addWidget(stack, 1);
        stack->addWidget(pageWelcome());
        stack->addWidget(pageDisk());
        stack->addWidget(pageUser());
        stack->addWidget(pageSecurity());
        stack->addWidget(pageSummary());
        stack->addWidget(pageProcess());
        stack->addWidget(pageDone());
        auto *nav = new QHBoxLayout;
        btnBack = new QPushButton(QStringLiteral("‹ Kembali"));
        btnBack->setProperty("class", "ghost");
        btnNext = new QPushButton(QStringLiteral("Lanjut ›"));
        connect(btnBack, &QPushButton::clicked, this, [this] {
            if (stack->currentIndex() > 0 && !installing) {
                stack->setCurrentIndex(stack->currentIndex() - 1);
                syncNav();
            }
        });
        connect(btnNext, &QPushButton::clicked, this, &Install::onNext);
        nav->addWidget(btnBack);
        nav->addStretch();
        nav->addWidget(btnNext);
        root->addLayout(nav);
        syncNav();
    }

    QWidget *mkPage() {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 4, 0, 0);
        v->setSpacing(12);
        w->setProperty("lay", QVariant::fromValue<void *>(v));
        return w;
    }
    QVBoxLayout *lay(QWidget *w) { return static_cast<QVBoxLayout *>(w->property("lay").value<void *>()); }
    QLabel *h2(const QString &t) {
        auto *l = new QLabel(t);
        l->setStyleSheet(QStringLiteral("font-size:17px;font-weight:700;"));
        return l;
    }
    QLabel *note(const QString &t) {
        auto *l = new QLabel(t);
        l->setWordWrap(true);
        l->setStyleSheet(QStringLiteral("color:#55555c;"));
        return l;
    }

    QWidget *pageWelcome() {
        auto *w = mkPage();
        auto *v = lay(w);
        v->addWidget(h2(QStringLiteral("Selamat datang di pemasangan KizOS")));
        v->addWidget(note(QStringLiteral(
            "Wizard ini memasang KizOS secara permanen ke satu disk di komputer ini. "
            "Seluruh isi disk yang kamu pilih akan DIHAPUS, termasuk sistem operasi lain di disk itu. "
            "Wizard ini tidak menyediakan partisi manual atau dual boot.\n\n"
            "Yang dibutuhkan: disk kosong atau siap dihapus berukuran minimal 16 GB, dan laptop tersambung "
            "ke daya bila memasang di baterai. Pemasangan tidak butuh internet karena semua paket sudah ada di citra live.\n\n"
            "Di tengah wizard ada pilihan keamanan: KizOS bisa dipasang dengan paket keamanan lengkap "
            "(antivirus ClamAV dan firewall UFW) atau tanpa paket itu agar lebih ringan. Pilihan sepenuhnya di tanganmu.")));
        v->addStretch();
        return w;
    }

    QWidget *pageDisk() {
        auto *w = mkPage();
        auto *v = lay(w);
        v->addWidget(h2(QStringLiteral("Pilih disk tujuan")));
        v->addWidget(note(QStringLiteral("Semua data di disk terpilih akan dihapus total. Media tempat sesi live berjalan tidak ditampilkan.")));
        diskList = new QListWidget;
        connect(diskList, &QListWidget::currentRowChanged, this, [this](int row) {
            selDisk = row;
            syncNav();
        });
        v->addWidget(diskList, 1);
        auto *refresh = new QPushButton(QStringLiteral("Segarkan Daftar"));
        refresh->setProperty("class", "ghost");
        connect(refresh, &QPushButton::clicked, this, &Install::loadDisks);
        auto *r = new QHBoxLayout; r->addWidget(refresh); r->addStretch();
        v->addLayout(r);
        diskWarn = new QLabel;
        diskWarn->setStyleSheet(QStringLiteral("color:#b3261e;"));
        v->addWidget(diskWarn);
        return w;
    }

    QWidget *pageUser() {
        auto *w = mkPage();
        auto *v = lay(w);
        v->addWidget(h2(QStringLiteral("Buat pengguna utama")));
        v->addWidget(note(QStringLiteral("Pengguna ini menjadi administrator (sudo) di sistem yang terpasang. Pengguna live sementara akan dihapus.")));
        auto *f = new QVBoxLayout;
        f->setSpacing(8);
        edHost = new QLineEdit(QStringLiteral("kizos-pc"));
        edUser = new QLineEdit;
        edUser->setPlaceholderText(QStringLiteral("huruf kecil, contoh: fikri"));
        edPass = new QLineEdit; edPass->setEchoMode(QLineEdit::Password);
        edPass2 = new QLineEdit; edPass2->setEchoMode(QLineEdit::Password);
        auto addRow = [&f](const QString &label, QLineEdit *ed) {
            auto *l = new QLabel(label);
            l->setStyleSheet(QStringLiteral("font-weight:600;"));
            f->addWidget(l);
            f->addWidget(ed);
        };
        addRow(QStringLiteral("Nama komputer (hostname)"), edHost);
        addRow(QStringLiteral("Nama pengguna"), edUser);
        addRow(QStringLiteral("Kata sandi"), edPass);
        addRow(QStringLiteral("Ulangi kata sandi"), edPass2);
        v->addLayout(f);
        userWarn = new QLabel;
        userWarn->setStyleSheet(QStringLiteral("color:#b3261e;"));
        v->addWidget(userWarn);
        for (QLineEdit *ed : {edHost, edUser, edPass, edPass2})
            connect(ed, &QLineEdit::textChanged, this, &Install::syncNav);
        v->addStretch();
        return w;
    }

    QWidget *pageSecurity() {
        auto *w = mkPage();
        auto *v = lay(w);
        v->addWidget(h2(QStringLiteral("Pilihan keamanan")));
        v->addWidget(note(QStringLiteral("Paket keamanan sudah tertanam di citra KizOS, jadi pilihan ini tidak butuh unduhan apa pun.")));
        rbSecYes = new QRadioButton(QStringLiteral("Dengan Keamanan (disarankan)"));
        rbSecYes->setChecked(true);
        auto *d1 = note(QStringLiteral("Antivirus ClamAV + ClamTk, firewall UFW (diaktifkan, menolak koneksi masuk yang tidak diminta), Rootkit Hunter, dan Lynis tetap terpasang."));
        d1->setContentsMargins(24, 0, 0, 0);
        rbSecNo = new QRadioButton(QStringLiteral("Standar, tanpa paket keamanan"));
        auto *d2 = note(QStringLiteral("Keenam paket keamanan dihapus dari hasil pemasangan. Sistem lebih ringan, perlindungan bawaan lebih sedikit. Kamu selalu bisa memasangnya lagi nanti dari KizOS Store."));
        d2->setContentsMargins(24, 0, 0, 0);
        v->addWidget(rbSecYes);
        v->addWidget(d1);
        v->addWidget(rbSecNo);
        v->addWidget(d2);
        v->addStretch();
        return w;
    }

    QWidget *pageSummary() {
        auto *w = mkPage();
        auto *v = lay(w);
        v->addWidget(h2(QStringLiteral("Ringkasan pemasangan")));
        summary = new QLabel;
        summary->setWordWrap(true);
        summary->setStyleSheet(QStringLiteral("background:white;border:1px solid #e3e3e8;border-radius:12px;padding:14px;"));
        v->addWidget(summary);
        cbAgree = new QCheckBox(QStringLiteral("Saya paham seluruh isi disk tujuan akan dihapus dan tidak bisa dikembalikan."));
        connect(cbAgree, &QCheckBox::toggled, this, &Install::syncNav);
        v->addWidget(cbAgree);
        v->addStretch();
        return w;
    }

    QWidget *pageProcess() {
        auto *w = mkPage();
        auto *v = lay(w);
        v->addWidget(h2(QStringLiteral("Memasang KizOS")));
        v->addWidget(note(QStringLiteral("Jangan matikan komputer selama proses ini berjalan.")));
        prog = new QProgressBar;
        prog->setRange(0, 0);
        v->addWidget(prog);
        logView = new QPlainTextEdit;
        logView->setReadOnly(true);
        v->addWidget(logView, 1);
        return w;
    }

    QWidget *pageDone() {
        auto *w = mkPage();
        auto *v = lay(w);
        v->addWidget(h2(QStringLiteral("Pemasangan selesai")));
        doneInfo = new QLabel;
        doneInfo->setWordWrap(true);
        v->addWidget(doneInfo);
        auto *reboot = new QPushButton(QStringLiteral("Mulai Ulang Sekarang"));
        connect(reboot, &QPushButton::clicked, this, [] {
            QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("reboot")});
        });
        auto *r = new QHBoxLayout; r->addWidget(reboot); r->addStretch();
        v->addLayout(r);
        v->addWidget(note(QStringLiteral("Cabut media live (USB/ISO) saat komputer mulai ulang agar masuk ke KizOS yang terpasang.")));
        v->addStretch();
        return w;
    }

    void loadDisks() {
        disks.clear();
        diskList->clear();
        selDisk = -1;
        // Disk yang memuat media live tidak boleh jadi tujuan.
        QString bootSrc = runCapture(QStringLiteral("findmnt"), {QStringLiteral("-no"), QStringLiteral("SOURCE"), QStringLiteral("/run/archiso/bootmnt")}).trimmed();
        QString bootDisk;
        if (!bootSrc.isEmpty())
            bootDisk = runCapture(QStringLiteral("lsblk"), {QStringLiteral("-no"), QStringLiteral("PKNAME"), bootSrc}).trimmed();
        const QString out = runCapture(QStringLiteral("lsblk"), {QStringLiteral("-dpbno"), QStringLiteral("NAME,SIZE,MODEL,TYPE")});
        for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
            const QStringList parts = line.simplified().split(' ');
            if (parts.size() < 3) continue;
            const QString name = parts.at(0);
            const QString type = parts.at(parts.size() - 1);
            if (type != QStringLiteral("disk")) continue;
            if (name.startsWith(QStringLiteral("/dev/loop")) || name.startsWith(QStringLiteral("/dev/sr")) || name.startsWith(QStringLiteral("/dev/fd"))) continue;
            if (!bootDisk.isEmpty() && name == QStringLiteral("/dev/") + bootDisk) continue;
            if (name == bootSrc) continue;
            DiskInfo d;
            d.name = name;
            d.size = parts.at(1).toLongLong();
            d.model = parts.mid(2, parts.size() - 3).join(' ');
            disks << d;
            diskList->addItem(d.label());
        }
        diskWarn->setText(disks.isEmpty()
            ? QStringLiteral("Tidak ada disk tujuan yang cocok. Pasang disk lain lalu segarkan daftar.")
            : QString());
        syncNav();
    }

    bool userValid(QString *why) {
        const QString u = edUser->text().trimmed();
        if (!QRegularExpression(QStringLiteral("^[a-z][a-z0-9_-]*$")).match(u).hasMatch()) {
            *why = QStringLiteral("Nama pengguna harus huruf kecil, diawali huruf, tanpa spasi.");
            return false;
        }
        if (u == QStringLiteral("liveuser") || u == QStringLiteral("root")) {
            *why = QStringLiteral("Nama pengguna itu dicadangkan sistem.");
            return false;
        }
        if (edHost->text().trimmed().isEmpty()) {
            *why = QStringLiteral("Nama komputer tidak boleh kosong.");
            return false;
        }
        if (edPass->text().size() < 6) {
            *why = QStringLiteral("Kata sandi minimal 6 karakter.");
            return false;
        }
        if (edPass->text() != edPass2->text()) {
            *why = QStringLiteral("Kata sandi dan ulangannya tidak sama.");
            return false;
        }
        *why = QString();
        return true;
    }

    void syncNav() {
        const int idx = stack->currentIndex();
        btnBack->setVisible(idx > 0 && idx < 5);
        btnBack->setEnabled(!installing);
        if (idx == 5) { btnNext->setVisible(false); btnBack->setVisible(false); return; }
        if (idx == 6) { btnNext->setText(QStringLiteral("Tutup")); btnNext->setVisible(true); btnNext->setEnabled(true); return; }
        btnNext->setVisible(true);
        if (idx == 4) {
            btnNext->setText(QStringLiteral("Pasang Sekarang"));
            btnNext->setProperty("class", "danger");
            btnNext->setStyleSheet(btnNext->styleSheet());
            btnNext->setEnabled(cbAgree->isChecked());
            return;
        }
        btnNext->setText(QStringLiteral("Lanjut ›"));
        btnNext->setProperty("class", "");
        if (idx == 1) btnNext->setEnabled(selDisk >= 0 && selDisk < disks.size() && disks.at(selDisk).size >= 16000000000LL);
        else if (idx == 2) { QString why; const bool ok = userValid(&why); userWarn->setText(why); btnNext->setEnabled(ok); }
        else btnNext->setEnabled(true);
    }

    void fillSummary() {
        const DiskInfo &d = disks.at(selDisk);
        summary->setText(QStringLiteral(
            "Disk tujuan: %1 (%2 GB), SELURUH ISINYA DIHAPUS\n"
            "Mode boot: %3\n"
            "Nama komputer: %4\n"
            "Pengguna: %5 (administrator)\n"
            "Keamanan: %6\n"
            "Zona waktu: Asia/Jakarta")
            .arg(d.name).arg(d.size / 1000000000)
            .arg(QFile::exists(QStringLiteral("/sys/firmware/efi")) ? QStringLiteral("UEFI") : QStringLiteral("BIOS"))
            .arg(edHost->text().trimmed(), edUser->text().trimmed(),
                 rbSecYes->isChecked() ? QStringLiteral("Dengan Keamanan (ClamAV + UFW aktif)") : QStringLiteral("Standar (paket keamanan dihapus)")));
    }

    void onNext() {
        const int idx = stack->currentIndex();
        if (idx == 6) { close(); return; }
        if (idx == 0) loadDisks();
        if (idx == 3) fillSummary();
        if (idx == 4) { startInstall(); return; }
        stack->setCurrentIndex(idx + 1);
        syncNav();
    }

    QString buildScript() {
        return QStringLiteral(R"SCRIPT(#!/bin/bash
exec 2>&1
step() { echo ""; echo "== $1"; }
fail() { echo "KIZOS_INSTALL_GAGAL: $1"; exit 1; }
DISK="$KIZOS_DISK"
[ -b "$DISK" ] || fail "disk $DISK tidak ditemukan"
if [[ "$DISK" =~ [0-9]$ ]]; then P="${DISK}p"; else P="$DISK"; fi
TGT=/mnt/kizos-target
mkdir -p "$TGT"
step "Menyiapkan partisi di $DISK (seluruh isi dihapus)"
sgdisk --zap-all "$DISK" || fail "gagal membersihkan tabel partisi"
if [ -d /sys/firmware/efi ]; then
  sgdisk -n1:0:+512M -t1:ef00 -c1:EFI -n2:0:0 -t2:8300 -c2:KizOS "$DISK" || fail "gagal membuat partisi"
  ROOTP="${P}2"; ESPP="${P}1"
else
  sgdisk -n1:0:+2M -t1:ef02 -n2:0:0 -t2:8300 -c2:KizOS "$DISK" || fail "gagal membuat partisi"
  ROOTP="${P}2"; ESPP=""
fi
partprobe "$DISK" 2>/dev/null
udevadm settle 2>/dev/null
sleep 2
step "Memformat partisi"
if [ -n "$ESPP" ]; then mkfs.vfat -F 32 -n EFI "$ESPP" || fail "gagal format partisi EFI"; fi
mkfs.ext4 -F -L KizOS "$ROOTP" || fail "gagal format partisi utama"
step "Memasang partisi tujuan"
mount "$ROOTP" "$TGT" || fail "gagal mount partisi utama"
if [ -n "$ESPP" ]; then mkdir -p "$TGT/boot"; mount "$ESPP" "$TGT/boot" || fail "gagal mount partisi EFI"; fi
step "Menyalin sistem KizOS (bagian terlama, beberapa menit)"
SFS=$(find /run/archiso/bootmnt -name airootfs.sfs 2>/dev/null | head -1)
[ -n "$SFS" ] || fail "airootfs.sfs tidak ditemukan di media live"
mkdir -p /mnt/kizos-sfs
mount -o loop,ro "$SFS" /mnt/kizos-sfs || fail "gagal mount citra sistem"
rsync -aHAX /mnt/kizos-sfs/ "$TGT/" || fail "gagal menyalin sistem"
umount /mnt/kizos-sfs || true
step "Menyalin kernel dari media live"
VMLINUZ=$(find /run/archiso/bootmnt -name 'vmlinuz-*' 2>/dev/null | head -1)
[ -n "$VMLINUZ" ] || fail "vmlinuz tidak ditemukan di media live"
cp "$VMLINUZ" "$TGT/boot/" || fail "gagal menyalin kernel"
cp "$(dirname "$VMLINUZ")"/*-ucode.img "$TGT/boot/" 2>/dev/null || true
step "Menulis fstab"
ROOTUUID=$(blkid -s UUID -o value "$ROOTP")
{
  echo "UUID=$ROOTUUID / ext4 defaults 0 1"
  if [ -n "$ESPP" ]; then ESPUUID=$(blkid -s UUID -o value "$ESPP"); echo "UUID=$ESPUUID /boot vfat defaults 0 2"; fi
} > "$TGT/etc/fstab"
step "Mengatur pengguna, boot, dan pilihan keamanan"
echo "$KIZOS_HOST" > "$TGT/etc/hostname"
printf '%s:%s\n' "$KIZOS_USER" "$KIZOS_NEWPASS" > "$TGT/root/.newpass"
chmod 600 "$TGT/root/.newpass"
rm -f "$TGT/etc/mkinitcpio.conf.d/archiso.conf"
cat > "$TGT/etc/mkinitcpio.conf.d/kizos.conf" <<'KCONF'
MODULES=(bochs simpledrm virtio_gpu i915)
HOOKS=(base udev plymouth microcode modconf block filesystems keyboard fsck)
KCONF
export KIZOS_USER KIZOS_DISK KIZOS_SEC
arch-chroot "$TGT" /bin/bash <<'CHROOT' || fail "gagal konfigurasi sistem terpasang"
set -e
useradd -m -G wheel,audio,video,storage -s /bin/bash "$KIZOS_USER"
chpasswd < /root/.newpass
rm -f /root/.newpass
userdel -r liveuser || true
rm -f /etc/sddm.conf.d/autologin.conf
mkdir -p /var/lib/sddm
printf '[Last]\nUser=%s\nSession=/usr/share/xsessions/lxqt.desktop\n' "$KIZOS_USER" > /var/lib/sddm/state.conf
rm -f "/home/$KIZOS_USER/Desktop/Install-KizOS.desktop"
printf '%%wheel ALL=(ALL:ALL) ALL\n' > /etc/sudoers.d/g_wheel
ln -sf /usr/share/zoneinfo/Asia/Jakarta /etc/localtime
systemctl disable choose-mirror.service livecd-talk.service pacman-init.service livecd-alsa-unmuter.service 2>/dev/null || true
rm -f /etc/systemd/system/multi-user.target.wants/choose-mirror.service /etc/systemd/system/multi-user.target.wants/livecd-talk.service /etc/systemd/system/multi-user.target.wants/pacman-init.service
if [ "$KIZOS_SEC" = "1" ]; then
  systemctl enable ufw.service clamav-daemon.service clamav-freshclam.service 2>/dev/null || true
else
  pacman -Rns --noconfirm clamav clamtk ufw gufw rkhunter lynis || echo "CATATAN: sebagian paket keamanan tidak terhapus, pemasangan tetap lanjut"
fi
mkinitcpio -P
if [ -d /sys/firmware/efi ]; then
  grub-install --target=x86_64-efi --efi-directory=/boot --bootloader-id=KizOS
  mkdir -p /boot/EFI/BOOT
  cp /boot/EFI/KizOS/grubx64.efi /boot/EFI/BOOT/BOOTX64.EFI
else
  grub-install --target=i386-pc "$KIZOS_DISK"
fi
grub-mkconfig -o /boot/grub/grub.cfg
CHROOT
step "Membersihkan"
sync
umount -R "$TGT" || true
echo ""
echo "KIZOS_INSTALL_SELESAI"
)SCRIPT");
    }

    void startInstall() {
        installing = true;
        stack->setCurrentIndex(5);
        syncNav();
        logView->clear();
        const QString scriptPath = QStringLiteral("/tmp/kizos-install-run.sh");
        QFile f(scriptPath);
        if (!f.open(QIODevice::WriteOnly)) {
            logView->appendPlainText(QStringLiteral("KIZOS_INSTALL_GAGAL: tidak bisa menulis skrip pemasangan"));
            installing = false;
            return;
        }
        f.write(buildScript().toUtf8());
        f.close();
        QFile::setPermissions(scriptPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("KIZOS_DISK"), disks.at(selDisk).name);
        env.insert(QStringLiteral("KIZOS_USER"), edUser->text().trimmed());
        env.insert(QStringLiteral("KIZOS_HOST"), edHost->text().trimmed());
        env.insert(QStringLiteral("KIZOS_NEWPASS"), edPass->text());
        env.insert(QStringLiteral("KIZOS_SEC"), rbSecYes->isChecked() ? QStringLiteral("1") : QStringLiteral("0"));
        p->setProcessEnvironment(env);
        connect(p, &QProcess::readyRead, this, [this, p] {
            const QString chunk = QString::fromUtf8(p->readAll());
            logView->appendPlainText(chunk.trimmed());
            logView->moveCursor(QTextCursor::End);
            if (chunk.contains(QStringLiteral("KIZOS_INSTALL_SELESAI"))) installOk = true;
        });
        connect(p, &QProcess::finished, this, [this, p](int code) {
            p->deleteLater();
            installing = false;
            prog->hide();
            if (installOk && code == 0) {
                doneInfo->setText(QStringLiteral(
                    "KizOS sudah terpasang di %1 untuk pengguna %2. Mulai ulang sekarang, cabut media live, "
                    "lalu masuk dengan kata sandi yang baru kamu buat.")
                    .arg(disks.at(selDisk).name, edUser->text().trimmed()));
                stack->setCurrentIndex(6);
                btnBack->setVisible(false);
                btnNext->setText(QStringLiteral("Tutup"));
                btnNext->setVisible(true);
                btnNext->setEnabled(true);
                return;
            } else {
                logView->appendPlainText(QStringLiteral("\nPemasangan BERHENTI (kode %1). Baca baris KIZOS_INSTALL_GAGAL di atas untuk langkah yang gagal. Disk tujuan mungkin sudah terformat sebagian; jalankan wizard lagi untuk mengulang.").arg(code));
                btnNext->setText(QStringLiteral("Tutup"));
                btnNext->setVisible(true);
                btnNext->setEnabled(true);
                disconnect(btnNext, &QPushButton::clicked, this, &Install::onNext);
                connect(btnNext, &QPushButton::clicked, this, [this] { close(); });
            }
        });
        p->start(QStringLiteral("/bin/bash"), {scriptPath});
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kizos-install"));
    const QStringList args = app.arguments();
    if (::geteuid() != 0) {
        if (args.contains(QStringLiteral("--elevated"))) {
            QMessageBox::critical(nullptr, QStringLiteral("Install KizOS"),
                QStringLiteral("Wizard harus berjalan sebagai root, tetapi peningkatan hak gagal. Jalankan dari ikon desktop Install KizOS."));
            return 1;
        }
        const bool ok = QProcess::startDetached(QStringLiteral("pkexec"),
            {QStringLiteral("/usr/local/bin/kizos-install"), QStringLiteral("--elevated")});
        if (!ok) {
            QMessageBox::critical(nullptr, QStringLiteral("Install KizOS"),
                QStringLiteral("Tidak bisa meminta hak admin (pkexec). Pemasangan dibatalkan."));
            return 1;
        }
        return 0;
    }
    Install w;
    w.show();
    return app.exec();
}
#include "kizos-install.moc"
