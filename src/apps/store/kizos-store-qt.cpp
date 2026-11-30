// kizos-store-qt — KizOS Store versi Qt: tampilan app store beneran dengan
// ikon aplikasi penuh (pengganti GUI zenity yang tidak bisa menggambar ikon
// di daftar pada GTK4). Katalog sama dengan kizos-store bash: 30 aplikasi
// dikurasi dari linutil Chris Titus Tech (MIT), hanya paket resmi Arch.
// Install/uninstall lewat pacman di QTerminal (progres + sudo terlihat).
// Ditulis untuk KizOS. Lisensi: MIT.

#include <QApplication>
#include <QWidget>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QStackedWidget>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QProcess>
#include <QFile>
#include <QIcon>
#include <QPixmap>
#include <QPainter>
#include <QPainterPath>
#include <QMap>
#include <functional>

struct AppInfo { const char *name, *pkg, *cat, *icon, *desc; };
static const AppInfo CATALOG[] = {
    {"Brave Browser","brave","Browser","brave","Browser bawaan KizOS — cepat & memblokir iklan"},
    {"Chromium","chromium","Browser","chromium","Versi open-source Google Chrome"},
    {"Firefox","firefox","Browser","firefox","Browser Mozilla"},
    {"Vivaldi","vivaldi","Browser","vivaldi","Browser kaya fitur dari tim Opera lama"},
    {"Discord","discord","Komunikasi","discord","Chat komunitas & gaming"},
    {"Telegram","telegram-desktop","Komunikasi","telegram","Aplikasi Telegram desktop"},
    {"Signal","signal-desktop","Komunikasi","signal","Messenger terenkripsi Signal"},
    {"Thunderbird","thunderbird","Komunikasi","thunderbird","Email client Mozilla"},
    {"GIMP","gimp","Desain & Media","gimp","Editor gambar raster"},
    {"Blender","blender","Desain & Media","blender","3D modelling & animasi"},
    {"Krita","krita","Desain & Media","krita","Lukis digital & ilustrasi"},
    {"Inkscape","inkscape","Desain & Media","inkscape","Editor vektor SVG"},
    {"OBS Studio","obs-studio","Desain & Media","com.obsproject.Studio","Rekam layar & streaming"},
    {"Audacity","audacity","Desain & Media","audacity","Editor audio"},
    {"HandBrake","handbrake","Desain & Media","handbrake","Konversi/transcode video"},
    {"Darktable","darktable","Desain & Media","darktable","Pengolah foto RAW"},
    {"VLC","vlc","Desain & Media","vlc","Pemutar media serbaguna"},
    {"Visual Studio Code","code","Developer","vscode","Editor kode (build open-source Arch)"},
    {"Neovim","neovim","Developer","nvim","Editor teks terminal modern"},
    {"Meld","meld","Developer","meld","Bandingkan file & folder visual"},
    {"Git","git","Developer","git","Version control"},
    {"LibreOffice","libreoffice-fresh","Office & PDF","libreoffice-startcenter","Suite office lengkap"},
    {"Evince","evince","Office & PDF","org.gnome.Evince","Pembaca PDF GNOME"},
    {"Okular","okular","Office & PDF","org.kde.okular","Pembaca dokumen KDE"},
    {"Alacritty","alacritty","Terminal","alacritty","Terminal GPU-accelerated"},
    {"Kitty","kitty","Terminal","kitty","Terminal kaya fitur"},
    {"Ghostty","ghostty","Terminal","utilities-terminal","Terminal modern cepat"},
    {"Docker","docker","Utilitas","docker","Container engine"},
    {"Flatpak","flatpak","Utilitas","system-software-install","Pasang aplikasi sandbox Flatpak"},
    {"Fastfetch","fastfetch","Utilitas","computer","Info sistem bergaya neofetch"},
    {"ClamAV Antivirus","clamav","Keamanan","kizos-security","Antivirus open source. Pindai virus Windows dan Linux, database diperbarui freshclam"},
    {"ClamTk","clamtk","Keamanan","kizos-security","Antarmuka grafis ClamAV untuk memindai tanpa terminal"},
    {"Firewall UFW","ufw","Keamanan","network-firewall","Firewall sederhana: tolak koneksi masuk yang tidak diminta"},
    {"GUFW","gufw","Keamanan","network-firewall","Antarmuka grafis untuk mengatur UFW"},
    {"Rootkit Hunter","rkhunter","Keamanan","security-high","Deteksi rootkit dan perubahan sistem yang mencurigakan"},
    {"Lynis","lynis","Keamanan","security-high","Audit keamanan sistem lengkap dengan saran pengerasan"},
};
struct CatInfo { const char *name, *icon; };
struct BundleInfo { const char *name, *desc, *pkgs; };
static const BundleInfo BUNDLES[] = {
    {"Paket Sekolah","LibreOffice, Chromium, dan Evince untuk tugas, presentasi, dan membaca PDF",
     "libreoffice-fresh chromium evince"},
    {"Paket Kreator","GIMP, Inkscape, OBS Studio, Audacity, dan VLC untuk gambar, vektor, rekaman, audio, dan video",
     "gimp inkscape obs-studio audacity vlc"},
    {"Paket Developer","VS Code, Git, Neovim, dan Meld untuk menulis dan mengelola kode",
     "code git neovim meld"},
    {"Paket Kantor","LibreOffice, Thunderbird, dan Okular untuk dokumen, email, dan PDF",
     "libreoffice-fresh thunderbird okular"},
    {"Paket Keamanan Lengkap","Antivirus, firewall, dan audit keamanan lengkap",
     "clamav clamtk ufw gufw rkhunter lynis"},
};
static const CatInfo CATEGORIES[] = {
    {"Semua Aplikasi","system-software-install"},
    {"Bundel","package-x-generic"},
    {"Browser","web-browser"},
    {"Komunikasi","mail-client"},
    {"Desain & Media","applications-graphics"},
    {"Developer","applications-development"},
    {"Office & PDF","applications-office"},
    {"Terminal","utilities-terminal"},
    {"Utilitas","applications-utilities"},
    {"Keamanan","security-high"},
};

// Ubin monogram ala App Store: kotak membulat berwarna + huruf awal nama
// aplikasi. Dipakai bila ikon tema tidak tersedia (mis. tema ikon sesi
// tidak terbaca Qt) supaya kartu TIDAK PERNAH tampil tanpa ikon.
static QPixmap monogramTile(const QString &label, int size) {
    static const QColor palette[] = {
        QColor("#0a84ff"), QColor("#af52de"), QColor("#34c759"), QColor("#ff9500"),
        QColor("#ff6482"), QColor("#64d2ff"), QColor("#bf5af2"), QColor("#30d158"),
        QColor("#ff453a"), QColor("#5e5ce6"),
    };
    uint h = qHash(label);
    QColor c = palette[h % 10];
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    double r = size * 0.24;
    path.addRoundedRect(QRectF(1, 1, size - 2, size - 2), r, r);
    QLinearGradient g(0, 0, size, size);
    g.setColorAt(0, c.lighter(115));
    g.setColorAt(1, c);
    p.fillPath(path, g);
    p.setPen(Qt::white);
    QFont f;
    f.setBold(true);
    f.setPixelSize(int(size * 0.46));
    p.setFont(f);
    QString letter = label.trimmed().isEmpty() ? "?" : label.trimmed().left(1).toUpper();
    p.drawText(pm.rect(), Qt::AlignCenter, letter);
    return pm;
}

static QIcon appIcon(const QString &name, const QString &label = QString()) {
    QIcon ic = QIcon::fromTheme(name);
    if (!ic.isNull() && !ic.pixmap(48, 48).isNull()) return ic;
    static const QMap<QString, QString> alias = {
        {"nvim", "neovim"}, {"vscode", "code"}, {"com.obsproject.Studio", "obs-studio"},
        {"org.gnome.Evince", "evince"}, {"org.kde.okular", "okular"},
    };
    if (alias.contains(name)) {
        QIcon a = QIcon::fromTheme(alias.value(name));
        if (!a.isNull() && !a.pixmap(48, 48).isNull()) return a;
    }
    QIcon fb = QIcon::fromTheme("system-software-install");
    if (!fb.isNull() && !fb.pixmap(48, 48).isNull()) return fb;
    return QIcon(monogramTile(label.isEmpty() ? name : label, 96));
}

static bool isInstalled(const QString &pkg) {
    return QProcess::execute("pacman", {"-Q", pkg}) == 0;
}

// Kartu aplikasi yang bisa diklik (tanpa sinyal Qt — pakai std::function).
class Card : public QFrame {
public:
    std::function<void()> onClick;
    explicit Card(QWidget *parent = nullptr) : QFrame(parent) {
        setCursor(Qt::PointingHandCursor);
    }
protected:
    void mousePressEvent(QMouseEvent *) override { if (onClick) onClick(); }
};

class Store : public QWidget {
public:
    QListWidget *side;
    QStackedWidget *stack;
    QWidget *gridPage, *detailPage;
    QGridLayout *grid;
    QLabel *countLabel, *hintLabel, *dName, *dCat, *dDesc, *dPkg, *dStatus;
    QLabel *dIcon, *dShot, *dMeta;
    QPushButton *dAction;
    QLineEdit *search;
    QString curCat = "Semua Aplikasi";
    QString detailPkg, detailBundle, detailBundlePkgs;
    QMap<QString, bool> instCache;

    Store() {
        setWindowTitle("KizOS Store");
        resize(940, 620);
        setStyleSheet(R"(
            QWidget { background:#ffffff; color:#1d1d1f; font-size:13px; }
            QListWidget { background:#f5f5f7; border:none; border-right:1px solid #e3e3e6;
                          font-size:13px; outline:0; }
            QListWidget::item { padding:9px 12px; border-radius:8px; margin:2px 8px; }
            QListWidget::item:selected { background:#e3e3e8; color:#1d1d1f; font-weight:bold; }
            QListWidget::item:hover { background:#ebebef; }
            QLineEdit { background:#f5f5f7; border:1px solid #e3e3e6; border-radius:8px;
                        padding:7px 12px; }
            QPushButton { background:#f5f5f7; border:none; border-radius:8px;
                          padding:7px 14px; }
            QPushButton:hover { background:#ebebef; }
            QPushButton#accent { background:#0a84ff; color:#ffffff; border:none; border-radius:16px;
                                 font-weight:bold; padding:9px 26px; }
            QPushButton#accent:hover { background:#0060c9; }
            QPushButton#danger { background:#f5f5f7; color:#d70015; border:none; border-radius:16px;
                                 font-weight:bold; padding:9px 26px; }
            QPushButton#get { background:#eef0f3; color:#0a84ff; border:none; border-radius:13px;
                              font-weight:bold; font-size:11px; padding:5px 13px; }
            QPushButton#get:hover { background:#e2e6ec; }
            QPushButton#getDone { background:#eef0f3; color:#86868b; border:none; border-radius:13px;
                              font-weight:bold; font-size:11px; padding:5px 13px; }
            QScrollArea { border:none; background:transparent; }
            QScrollBar:vertical { width:10px; background:transparent; }
            QScrollBar::handle:vertical { background:#c7ccd4; border-radius:5px; }
        )");

        auto *root = new QHBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        side = new QListWidget;
        side->setFixedWidth(208);
        side->setIconSize(QSize(20, 20));
        for (const auto &c : CATEGORIES) {
            auto *it = new QListWidgetItem(appIcon(c.icon, c.name), c.name, side);
            it->setData(Qt::UserRole, QString(c.name));
        }
        side->setCurrentRow(0);
        root->addWidget(side);

        auto *rightCol = new QVBoxLayout;
        rightCol->setContentsMargins(18, 14, 18, 14);
        rightCol->setSpacing(10);

        auto *head = new QHBoxLayout;
        auto *title = new QLabel("<span style='font-size:19px;font-weight:bold'>KizOS Store</span>");
        countLabel = new QLabel;
        countLabel->setStyleSheet("color:#86868b");
        search = new QLineEdit;
        search->setPlaceholderText("Cari aplikasi…");
        search->setFixedWidth(220);
        auto *refresh = new QPushButton("Segarkan");
        head->addWidget(title);
        head->addSpacing(10);
        head->addWidget(countLabel);
        head->addStretch();
        head->addWidget(search);
        head->addWidget(refresh);
        rightCol->addLayout(head);

        hintLabel = new QLabel("Katalog dari linutil Chris Titus Tech — hanya paket resmi Arch Linux. Klik kartu untuk detail, install, atau uninstall.");
        hintLabel->setStyleSheet("color:#86868b");
        hintLabel->setWordWrap(true);
        rightCol->addWidget(hintLabel);

        stack = new QStackedWidget;
        gridPage = new QWidget;
        grid = new QGridLayout(gridPage);
        grid->setSpacing(12);
        grid->setAlignment(Qt::AlignTop);
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setWidget(gridPage);
        stack->addWidget(scroll);

        detailPage = new QWidget;
        buildDetail(detailPage);
        stack->addWidget(detailPage);
        rightCol->addWidget(stack, 1);
        root->addLayout(rightCol, 1);

        connect(side, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *it) {
            if (!it) return;
            curCat = it->data(Qt::UserRole).toString();
            showGrid();
        });
        connect(search, &QLineEdit::textChanged, this, [this] { showGrid(); });
        connect(refresh, &QPushButton::clicked, this, [this] { refreshAll(); });

        refreshAll();
    }

    void buildDetail(QWidget *page) {
        auto *v = new QVBoxLayout(page);
        v->setContentsMargins(26, 22, 26, 22);
        auto *back = new QPushButton("← Kembali");
        back->setFixedWidth(110);
        v->addWidget(back);
        connect(back, &QPushButton::clicked, this, [this] { showGrid(); });

        auto *h = new QHBoxLayout;
        dIcon = new QLabel;
        dIcon->setFixedSize(84, 84);
        auto *tv = new QVBoxLayout;
        dName = new QLabel;
        dName->setStyleSheet("font-size:21px;font-weight:bold;background:transparent");
        dCat = new QLabel;
        dCat->setStyleSheet("color:#2563eb;font-weight:bold;background:transparent");
        tv->addWidget(dName);
        tv->addWidget(dCat);
        tv->addStretch();
        h->addWidget(dIcon);
        h->addSpacing(8);
        h->addLayout(tv);
        h->addStretch();
        v->addLayout(h);

        dDesc = new QLabel;
        dDesc->setWordWrap(true);
        dDesc->setStyleSheet("font-size:14px;background:transparent");
        v->addSpacing(10);
        v->addWidget(dDesc);
        dPkg = new QLabel;
        dPkg->setStyleSheet("color:#86868b;background:transparent");
        v->addWidget(dPkg);
        dStatus = new QLabel;
        dStatus->setStyleSheet("background:transparent");
        v->addWidget(dStatus);
        dMeta = new QLabel;
        dMeta->setStyleSheet("color:#86868b;background:transparent");
        dMeta->setWordWrap(true);
        v->addWidget(dMeta);
        dShot = new QLabel;
        dShot->setStyleSheet("background:transparent");
        v->addSpacing(8);
        v->addWidget(dShot);
        v->addSpacing(14);
        dAction = new QPushButton;
        dAction->setObjectName("accent");
        dAction->setFixedWidth(170);
        v->addWidget(dAction);
        v->addStretch();
        connect(dAction, &QPushButton::clicked, this, [this] {
            if (!detailBundle.isEmpty()) {
                const QStringList ps = detailBundlePkgs.split(' ', Qt::SkipEmptyParts);
                bool all = true;
                for (const QString &p : ps) all = all && instCache.value(p, false);
                runPacman(detailBundlePkgs, !all);
            } else {
                runPacman(detailPkg, !instCache.value(detailPkg, false));
            }
        });
    }

    // Jalankan install/uninstall lewat pacman di QTerminal (ala tombol
    // DAPATKAN App Store: satu klik langsung proses, progres terlihat).
    void runPacman(const QString &pkg, bool install) {
        QString cmd = install
            ? QString("sudo pacman -Sy --needed --noconfirm %1").arg(pkg)
            : QString("sudo pacman -Rns --noconfirm %1").arg(pkg);
        QString full = cmd + "; echo; echo '— Selesai. Tekan Enter untuk menutup —'; read -r _";
        QProcess::startDetached("qterminal", {"-e", "bash", "-c", full});
        hintLabel->setText("Terminal dibuka untuk proses paket. Setelah selesai, klik Segarkan untuk memperbarui status.");
    }

    void refreshAll() {
        instCache.clear();
        int n = 0;
        for (const auto &a : CATALOG)
            if ((instCache[a.pkg] = isInstalled(a.pkg))) n++;
        countLabel->setText(QString("%1 aplikasi • %2 terpasang").arg(int(sizeof(CATALOG)/sizeof(CATALOG[0]))).arg(n));
        if (stack->currentIndex() == 1 && !detailPkg.isEmpty()) showDetail(detailPkg);
        else showGrid();
    }

    void showGrid() {
        stack->setCurrentIndex(0);
        QLayoutItem *child;
        while ((child = grid->takeAt(0)) != nullptr) {
            if (child->widget()) child->widget()->deleteLater();
            delete child;
        }
        QString q = search->text().trimmed();
        int col = 0, row = 0;
        if (curCat == QStringLiteral("Bundel")) {
            for (const auto &b : BUNDLES) {
                if (!q.isEmpty() && !QString(b.name).contains(q, Qt::CaseInsensitive)) continue;
                const QStringList ps = QString(b.pkgs).split(' ', Qt::SkipEmptyParts);
                int have = 0;
                for (const QString &p : ps) if (instCache.value(p, false)) have++;
                const bool all = have == ps.size();
                auto *card = new Card;
                // Kartu bundel lebih tinggi dari kartu aplikasi (96): nama
                // bisa 2 baris dan deskripsi bundel panjang, kontennya butuh
                // sekitar 118 px. Di 96 px label bertumpuk dan terpotong
                // (bug terbukti di v1.2.1, galeri L8).
                card->setFixedSize(300, 118);
                card->setStyleSheet("Card{background:#ffffff;border:1px solid #e8e8ec;border-radius:16px}"
                                    "Card:hover{border:1px solid #c7d7f0}"
                                    "QLabel{border:none;background:transparent}");
                auto *h = new QHBoxLayout(card);
                h->setContentsMargins(12, 10, 12, 10);
                auto *ic = new QLabel;
                ic->setPixmap(appIcon("package-x-generic", b.name).pixmap(46, 46));
                ic->setFixedSize(46, 46);
                ic->setStyleSheet("background:transparent");
                h->addWidget(ic);
                auto *tv = new QVBoxLayout;
                tv->setSpacing(2);
                auto *nm = new QLabel(b.name);
                nm->setStyleSheet("font-weight:bold;font-size:13px;background:transparent");
                // Format pendek "0/3 terpasang" agar muat satu baris di
                // kolom teks sempit; format panjang membungkus 2 baris dan
                // menabrak deskripsi (bug terbukti di v1.2.1).
                auto *st = new QLabel(QString("%1/%2 terpasang").arg(have).arg(ps.size()));
                st->setStyleSheet(QString("background:transparent;font-size:11px;color:%1")
                                      .arg(all ? "#16a34a" : "#9ca3af"));
                auto *ds = new QLabel(b.desc);
                ds->setWordWrap(true);
                ds->setStyleSheet("color:#86868b;font-size:11px;background:transparent");
                // Nama bundel panjang (mis. "Paket Keamanan Lengkap") tidak
                // boleh memaksa kolom teks melebar melewati kartu: lebar
                // label diabaikan dari hitungan layout, teks membungkus
                // mengikuti ruang yang tersedia (bug terbukti di v1.2).
                for (QLabel *lb : {nm, st, ds}) {
                    lb->setWordWrap(true);
                    lb->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
                }
                tv->addWidget(nm);
                tv->addWidget(st);
                tv->addWidget(ds);
                h->addLayout(tv, 1);
                auto *get = new QPushButton(all ? "TERPASANG" : "PASANG");
                get->setObjectName(all ? "getDone" : "get");
                get->setFixedWidth(98);
                get->setCursor(Qt::PointingHandCursor);
                h->addWidget(get, 0, Qt::AlignVCenter);
                const QString bname = b.name, bpkgs = b.pkgs;
                connect(get, &QPushButton::clicked, this, [this, bname, bpkgs, all] {
                    if (all) showBundleDetail(bname);
                    else runPacman(bpkgs, true);
                });
                card->onClick = [this, bname] { showBundleDetail(bname); };
                grid->addWidget(card, row, col);
                if (++col == 2) { col = 0; row++; }
            }
            if (row == 0 && col == 0) {
                auto *none = new QLabel("Tidak ada bundel yang cocok.");
                none->setStyleSheet("color:#86868b;background:transparent");
                grid->addWidget(none, 0, 0);
            }
            return;
        }
        for (const auto &a : CATALOG) {
            if (curCat != "Semua Aplikasi" && curCat != a.cat) continue;
            if (!q.isEmpty() && !QString(a.name).contains(q, Qt::CaseInsensitive)) continue;
            bool inst = instCache.value(a.pkg, false);
            auto *card = new Card;
            card->setFixedSize(300, 96);
            // PENTING: selektor harus "Card", BUKAN "QFrame" — QLabel adalah
            // subclass QFrame, jadi selektor QFrame ikut memberi border pada
            // semua label di dalam kartu (bug terbukti di v0.5 awal).
            card->setStyleSheet("Card{background:#ffffff;border:1px solid #e8e8ec;border-radius:16px}"
                                "Card:hover{border:1px solid #c7d7f0}"
                                "QLabel{border:none;background:transparent}");
            auto *h = new QHBoxLayout(card);
            h->setContentsMargins(12, 10, 12, 10);
            auto *ic = new QLabel;
            ic->setPixmap(appIcon(a.icon, a.name).pixmap(46, 46));
            ic->setFixedSize(46, 46);
            ic->setStyleSheet("background:transparent");
            h->addWidget(ic);
            auto *tv = new QVBoxLayout;
            tv->setSpacing(2);
            auto *nm = new QLabel(a.name);
            nm->setStyleSheet("font-weight:bold;font-size:13px;background:transparent");
            auto *st = new QLabel(inst ? "● Terpasang" : "○ Belum terpasang");
            st->setStyleSheet(QString("background:transparent;font-size:11px;color:%1")
                                  .arg(inst ? "#16a34a" : "#9ca3af"));
            auto *ds = new QLabel(a.desc);
            ds->setWordWrap(true);
            ds->setStyleSheet("color:#86868b;font-size:11px;background:transparent");
            tv->addWidget(nm);
            tv->addWidget(st);
            tv->addWidget(ds);
            h->addLayout(tv, 1);
            // Tombol pil ala App Store macOS: DAPATKAN langsung memasang;
            // aplikasi terpasang membuka detail (untuk uninstall).
            auto *get = new QPushButton(inst ? "TERPASANG" : "DAPATKAN");
            get->setObjectName(inst ? "getDone" : "get");
            get->setFixedWidth(98);
            get->setCursor(Qt::PointingHandCursor);
            h->addWidget(get, 0, Qt::AlignVCenter);
            QString pkg = a.pkg;
            if (inst) connect(get, &QPushButton::clicked, this, [this, pkg] { showDetail(pkg); });
            else connect(get, &QPushButton::clicked, this, [this, pkg] { runPacman(pkg, true); });
            card->onClick = [this, pkg] { showDetail(pkg); };
            grid->addWidget(card, row, col);
            if (++col == 2) { col = 0; row++; }
        }
        if (row == 0 && col == 0) {
            auto *none = new QLabel("Tidak ada aplikasi yang cocok.");
            none->setStyleSheet("color:#86868b;background:transparent");
            grid->addWidget(none, 0, 0);
        }
    }

    // Info versi dan ukuran dari pacman (-Si repo, -Qi bila terpasang).
    QString pacmanMeta(const QString &pkg, bool inst) {
        QProcess p;
        p.start(QStringLiteral("pacman"), {inst ? QStringLiteral("-Qi") : QStringLiteral("-Si"), pkg});
        if (!p.waitForFinished(9000)) return QString();
        const QString out = QString::fromUtf8(p.readAll());
        QString ver, size;
        for (const QString &line : out.split('\n')) {
            if (line.startsWith(QStringLiteral("Version"))) ver = line.section(':', 1).trimmed();
            if (line.startsWith(QStringLiteral("Installed Size"))) size = line.section(':', 1).trimmed();
            if (line.startsWith(QStringLiteral("Download Size"))) size = line.section(':', 1).trimmed();
        }
        if (ver.isEmpty()) return QString();
        return size.isEmpty() ? QString("Versi: %1").arg(ver)
                              : QString("Versi: %1  •  Ukuran: %2").arg(ver, size);
    }

    void showDetail(const QString &pkg) {
        for (const auto &a : CATALOG) {
            if (pkg != a.pkg) continue;
            detailPkg = pkg;
            detailBundle.clear();
            detailBundlePkgs.clear();
            bool inst = instCache.value(pkg, false);
            dIcon->setPixmap(appIcon(a.icon, a.name).pixmap(80, 80));
            dName->setText(a.name);
            dCat->setText(a.cat);
            dDesc->setText(a.desc);
            dPkg->setText(QString("Paket: %1 (repo resmi Arch)").arg(a.pkg));
            dStatus->setText(inst ? "Status: <b style='color:#16a34a'>Terpasang</b>"
                                  : "Status: <b>Belum terpasang</b>");
            const QString meta = pacmanMeta(pkg, inst);
            dMeta->setText(meta.isEmpty()
                ? QStringLiteral("Info versi tampil setelah daftar repo disinkronkan (misalnya lewat Periksa Pembaruan di Settings).")
                : meta);
            const QString shot = QStringLiteral("/usr/share/kizos/store-shots/%1.png").arg(pkg);
            if (QFile::exists(shot)) {
                QPixmap pm(shot);
                dShot->setPixmap(pm.scaledToWidth(520, Qt::SmoothTransformation));
                dShot->show();
            } else dShot->hide();
            dAction->setText(inst ? "Uninstall" : "Install");
            dAction->setObjectName(inst ? "danger" : "accent");
            dAction->style()->unpolish(dAction);
            dAction->style()->polish(dAction);
            stack->setCurrentIndex(1);
            return;
        }
    }

    void showBundleDetail(const QString &name) {
        for (const auto &b : BUNDLES) {
            if (name != b.name) continue;
            detailBundle = name;
            detailBundlePkgs = b.pkgs;
            detailPkg.clear();
            const QStringList ps = detailBundlePkgs.split(' ', Qt::SkipEmptyParts);
            int have = 0;
            QStringList lines;
            for (const QString &p : ps) {
                const bool inst = instCache.value(p, false);
                if (inst) have++;
                QString disp = p;
                for (const auto &a : CATALOG) if (p == a.pkg) disp = a.name;
                lines << QString("%1 %2").arg(inst ? QStringLiteral("●") : QStringLiteral("○"), disp);
            }
            const bool all = have == ps.size();
            dIcon->setPixmap(appIcon("package-x-generic", b.name).pixmap(80, 80));
            dName->setText(b.name);
            dCat->setText("Bundel");
            dDesc->setText(QString("%1\n\nIsi bundel:\n%2").arg(b.desc, lines.join('\n')));
            dPkg->setText(QString("Paket: %1").arg(ps.join(", ")));
            dStatus->setText(QString("Status: <b>%1 dari %2 terpasang</b>").arg(have).arg(ps.size()));
            dMeta->setText("Satu klik memasang semua isi bundel sekaligus lewat pacman. "
                           "Paket yang sudah terpasang dilewati otomatis.");
            dShot->hide();
            dAction->setText(all ? "Uninstall Semua" : "Pasang Semua");
            dAction->setObjectName(all ? "danger" : "accent");
            dAction->style()->unpolish(dAction);
            dAction->style()->polish(dAction);
            stack->setCurrentIndex(1);
            return;
        }
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("KizOS Store");
    Store s;
    s.show();
    return app.exec();
}
