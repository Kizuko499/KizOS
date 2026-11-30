// kizos-settings-qt — KizOS Settings versi Qt, didesain mengikuti
// System Settings macOS: sidebar berkategori dengan ikon kotak warna,
// panel kanan berisi grup kartu membulat (inset grouped), dan saklar
// (switch) gaya iOS/macOS. Menggantikan GUI zenity yang sempit.
// Semua aksi memanggil mekanisme KizOS yang sudah ada (kizos-fx,
// kizos-theme-*, kizos-wallpaper, kizos-gpu-setup) — tanpa logika ganda.
// Ditulis untuk KizOS. Lisensi: MIT.

#include <QApplication>
#include <QWidget>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QComboBox>
#include <QListWidget>
#include <QStackedWidget>
#include <QScrollArea>
#include <QTextEdit>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QProcess>
#include <QSettings>
#include <QFile>
#include <QDir>
#include <QPainter>
#include <QPainterPath>
#include <QAbstractButton>
#include <QMessageBox>
#include <QCheckBox>
#include <QSlider>
#include <QTimeEdit>
#include <QProgressBar>
#include <QKeySequenceEdit>
#include <QDialog>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSignalBlocker>
#include <QStorageInfo>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <algorithm>

static QString home(const QString &p) { return QDir::homePath() + p; }

static QPixmap badgePixmap(const QString &letter, int size, const QColor &c1, const QColor &c2) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 0, size, size);
    g.setColorAt(0, c1); g.setColorAt(1, c2);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(0, 0, size, size);
    p.setPen(Qt::white);
    QFont f; f.setBold(true); f.setPixelSize(int(size * 0.52));
    p.setFont(f);
    p.drawText(pm.rect(), Qt::AlignCenter, letter);
    return pm;
}

static QPixmap sideIcon(const QColor &c, const QString &letter) {
    QPixmap pm(28, 28);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(1, 1, 26, 26), 7, 7);
    p.fillPath(path, c);
    p.setPen(Qt::white);
    QFont f; f.setBold(true); f.setPixelSize(letter.size() > 1 ? 10 : 14);
    p.setFont(f);
    p.drawText(pm.rect(), Qt::AlignCenter, letter);
    return pm;
}

// Satu aplikasi dari berkas .desktop, dipetakan ke paket pacman pemiliknya.
struct AppEntry {
    QString name, comment, exec, icon, categories, desktopPath, package, version;
    bool localOnly = false;
};

// Saklar gaya macOS/iOS: pil hijau saat aktif, abu saat mati, knob putih.
class Switch : public QAbstractButton {
public:
    explicit Switch(QWidget *parent = nullptr) : QAbstractButton(parent) {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(46, 28);
        connect(this, &QAbstractButton::toggled, this, [this] { update(); });
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor bg = isChecked() ? QColor(52, 199, 89) : QColor("#d8d8de");
        QPainterPath path;
        path.addRoundedRect(QRectF(1, 2, 44, 24), 12, 12);
        p.fillPath(path, bg);
        p.setPen(QColor(0, 0, 0, 30));
        p.setBrush(Qt::white);
        int kx = isChecked() ? 24 : 4;
        p.drawEllipse(QRectF(kx, 4, 20, 20));
    }
};

class Settings : public QWidget {
public:
    QListWidget *side;
    QStackedWidget *stack;
    QSettings islandCfg;
    QLabel *wpStatus, *gpuText;
    QLineEdit *keyOpenAI, *keyAnthropic, *keyGemini, *baseUrl;
    QMap<QString, bool> keyExists;
    QList<AppEntry> appEntries;
    QListWidget *appList = nullptr;
    QTextEdit *appInfo = nullptr;
    QLabel *appCount = nullptr;
    QPushButton *btnUnins = nullptr;
    bool appsLoaded = false;
    int appSel = -1;
    QListWidget *snapList = nullptr;
    QTextEdit *snapLog = nullptr;
    QLabel *snapStatus = nullptr;
    bool snapsLoaded = false;
    bool snapBusy = false;
    // backup beranda
    QListWidget *bakList = nullptr;
    QTextEdit *bakLog = nullptr;
    QLabel *bakStatus = nullptr;
    QLineEdit *bakDest = nullptr;
    QCheckBox *bakFolders[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    bool bakBusy = false;
    // aplikasi startup
    QListWidget *startList = nullptr;
    QLabel *startStatus = nullptr;
    // layar dan night light
    QSlider *brightSlider = nullptr;
    QLabel *brightVal = nullptr;
    Switch *nlOn = nullptr;
    QSlider *nlWarm = nullptr;
    QLabel *nlWarmVal = nullptr;
    Switch *nlSched = nullptr;
    QTimeEdit *nlFrom = nullptr, *nlTo = nullptr;
    QComboBox *resCombo = nullptr;
    QLabel *layStatus = nullptr;
    // baterai dan daya
    QLabel *batInfo = nullptr, *acInfo = nullptr, *thrInfo = nullptr;
    QSlider *thrSlider = nullptr;
    QLabel *thrVal = nullptr;
    QString batPath;
    QComboBox *scrTimeout = nullptr;
    // pintasan keyboard
    QList<QLabel *> keyLabels;
    QListWidget *custList = nullptr;
    QList<QStringList> custDefs; // {nama, tombol format Openbox, perintah}
    // penyimpanan
    QListWidget *storList = nullptr;
    QProgressBar *storBar = nullptr;
    QLabel *storText = nullptr;
    QGridLayout *themeGrid = nullptr;
    QLabel *themeStatus = nullptr;
    bool storBusy = false;

    Settings() : islandCfg(QSettings::IniFormat, QSettings::UserScope, "kizos", "island") {
        setWindowTitle("KizOS Settings");
        resize(900, 600);
        setStyleSheet(R"(
            QWidget { background:#f5f5f7; color:#1d1d1f; font-size:13px; }
            QListWidget { background:#ececf0; border:none; border-right:1px solid #dcdce0; outline:0; }
            QListWidget::item { padding:8px 12px; border-radius:8px; margin:1px 8px; }
            QListWidget::item:selected { background:#d8d8de; color:#1d1d1f; }
            QFrame#group { background:#ffffff; border:1px solid #e3e3e6; border-radius:14px; }
            QLabel#groupTitle { color:#6e6e73; font-size:11px; font-weight:bold; background:transparent; }
            QLabel#rowLabel { background:transparent; }
            QLineEdit { background:#ffffff; border:1px solid #d2d2d7; border-radius:8px; padding:6px 10px; }
            QComboBox { background:#ffffff; border:1px solid #d2d2d7; border-radius:8px; padding:5px 10px; }
            QPushButton { background:#ffffff; border:1px solid #d2d2d7; border-radius:8px; padding:6px 14px; }
            QPushButton:hover { background:#f5f5f7; }
            QPushButton#accent { background:#0071e3; color:#ffffff; border:none; font-weight:bold; }
            QPushButton#accent:hover { background:#0060c9; }
            QPushButton#seg { border-radius:8px; padding:6px 18px; }
            QPushButton#segOn { background:#ffffff; border:1px solid #c7c7cc; border-radius:8px;
                                padding:6px 18px; font-weight:bold; }
            QScrollArea { border:none; background:transparent; }
            QTextEdit { background:#ffffff; border:1px solid #e3e3e6; border-radius:10px; }
            QScrollBar:vertical { width:10px; background:transparent; }
            QScrollBar::handle:vertical { background:#c7ccd4; border-radius:5px; }
        )");

        auto *root = new QHBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        auto *sideWrap = new QVBoxLayout;
        side = new QListWidget;
        side->setIconSize(QSize(28, 28));
        struct Item { const char *label; QColor color; const char *letter; };
        const Item items[] = {
            {"Tampilan", QColor(10, 132, 255), "T"},
            {"Wallpaper", QColor(191, 90, 242), "W"},
            {"Dynamic Island", QColor(29, 29, 31), "D"},
            {"Agen AI", QColor(255, 159, 10), "AI"},
            {"Sistem", QColor(142, 142, 147), "S"},
            {"Perangkat", QColor(50, 173, 230), "P"},
            {"Pembaruan", QColor(52, 199, 89), "B"},
            {"Aplikasi", QColor(175, 82, 222), "Ap"},
            {"Pemulihan", QColor(48, 209, 88), "Sn"},
            {"Backup", QColor(255, 204, 0), "Bk"},
            {"Startup", QColor(64, 200, 180), "St"},
            {"Layar", QColor(94, 92, 230), "Ly"},
            {"Baterai", QColor(140, 210, 70), "Bt"},
            {"Pintasan", QColor(255, 110, 90), "Pi"},
            {"Penyimpanan", QColor(175, 125, 70), "Dk"},
            {"Tentang", QColor(100, 210, 255), "i"},
        };
        for (const auto &it : items)
            new QListWidgetItem(QIcon(sideIcon(it.color, it.letter)), it.label, side);
        side->setCurrentRow(0);

        auto *profile = new QWidget;
        profile->setStyleSheet("background:#ececf0");
        auto *ph = new QHBoxLayout(profile);
        ph->setContentsMargins(16, 14, 12, 10);
        auto *ava = new QLabel;
        ava->setPixmap(badgePixmap("K", 44, QColor("#0a84ff"), QColor("#0a84ff")));
        auto *pv = new QVBoxLayout;
        auto *pn = new QLabel("Pengaturan KizOS");
        pn->setStyleSheet("font-weight:bold;font-size:14px;background:transparent");
        auto *ps = new QLabel("liveuser • KizOS v1.6.1");
        ps->setStyleSheet("color:#6e6e73;font-size:11px;background:transparent");
        pv->addWidget(pn);
        pv->addWidget(ps);
        ph->addWidget(ava);
        ph->addLayout(pv);
        ph->addStretch();

        auto *sideCol = new QWidget;
        sideCol->setFixedWidth(232);
        sideCol->setStyleSheet("background:#ececf0");
        auto *sv = new QVBoxLayout(sideCol);
        sv->setContentsMargins(0, 0, 0, 0);
        sv->setSpacing(0);
        sv->addWidget(profile);
        sv->addWidget(side, 1);
        root->addWidget(sideCol);

        stack = new QStackedWidget;
        stack->addWidget(wrapPage(pageTampilan()));
        stack->addWidget(wrapPage(pageWallpaper()));
        stack->addWidget(wrapPage(pageIsland()));
        stack->addWidget(wrapPage(pageAi()));
        stack->addWidget(wrapPage(pageSistem()));
        stack->addWidget(wrapPage(pagePerangkat()));
        stack->addWidget(wrapPage(pagePembaruan()));
        stack->addWidget(wrapPage(pageAplikasi()));
        stack->addWidget(wrapPage(pagePemulihan()));
        stack->addWidget(wrapPage(pageBackup()));
        stack->addWidget(wrapPage(pageStartup()));
        stack->addWidget(wrapPage(pageLayar()));
        stack->addWidget(wrapPage(pageBaterai()));
        stack->addWidget(wrapPage(pagePintasan()));
        stack->addWidget(wrapPage(pagePenyimpanan()));
        stack->addWidget(wrapPage(pageTentang()));
        root->addWidget(stack, 1);

        connect(side, &QListWidget::currentRowChanged, stack, &QStackedWidget::setCurrentIndex);
        connect(side, &QListWidget::currentRowChanged, this, [this](int row) {
            if (row == 7 && !appsLoaded) { appsLoaded = true; loadApps(); }
            if (row == 8 && !snapsLoaded) { snapsLoaded = true; loadSnaps(); }
            if (row == 9) refreshBackups();
            if (row == 10) refreshStartup();
            if (row == 12) refreshBattery();
            if (row == 13) refreshKeys();
            if (row == 14) refreshStorage();
        });
    }

    QWidget *wrapPage(QWidget *inner) {
        auto *sc = new QScrollArea;
        sc->setWidgetResizable(true);
        sc->setWidget(inner);
        return sc;
    }

    // Grup kartu membulat ala macOS dengan judul kecil di atasnya.
    QFrame *group(const QString &title, QVBoxLayout *parent, QWidget **rowsOut = nullptr) {
        auto *t = new QLabel(title.toUpper());
        t->setObjectName("groupTitle");
        parent->addWidget(t);
        auto *fr = new QFrame;
        fr->setObjectName("group");
        auto *v = new QVBoxLayout(fr);
        v->setContentsMargins(16, 12, 16, 12);
        v->setSpacing(10);
        parent->addWidget(fr);
        if (rowsOut) *rowsOut = fr;
        return fr;
    }
    QVBoxLayout *rowsOf(QFrame *fr) { return qobject_cast<QVBoxLayout *>(fr->layout()); }

    QWidget *pageBase(const QString &title) {
        auto *page = new QWidget;
        page->setStyleSheet("background:#f5f5f7");
        auto *v = new QVBoxLayout(page);
        v->setContentsMargins(24, 18, 24, 18);
        v->setSpacing(8);
        auto *t = new QLabel(title);
        t->setStyleSheet("font-size:20px;font-weight:bold;background:transparent");
        v->addWidget(t);
        v->addSpacing(4);
        return page;
    }
    QVBoxLayout *lay(QWidget *page) { return qobject_cast<QVBoxLayout *>(page->layout()); }

    static void run(const QString &prog, const QStringList &args = {}) {
        QProcess::startDetached(prog, args);
    }
    static QString runCapture(const QString &prog, const QStringList &args = {}) {
        QProcess p;
        p.start(prog, args);
        p.waitForFinished(4000);
        return QString::fromLocal8Bit(p.readAllStandardOutput());
    }

    // ---------------- Tampilan ----------------
    // ---------------- Template Tema ----------------
    // Tema = berkas JSON: name, mode (light/dark), wallpaper (2-3 warna
    // hex untuk gradasi), accent (hex), dockStart/dockEnd ([r,g,b,a]).
    // Bawaan di /usr/share/kizos/themes, buatan pengguna di
    // ~/.local/share/kizos/themes. Menerapkan tema: mode terang/gelap
    // lewat skrip kizos-theme-*, wallpaper gradasi dibuat dari warnanya,
    // warna dock Plank ditulis ke tema KizOS-Custom, aksen disimpan di
    // QSettings kizos/theme (dibaca Dynamic Island).
    static QString themeSlug(const QString &name) {
        QString s = name.toLower();
        s.replace(QRegularExpression("[^a-z0-9]+"), "-");
        while (s.startsWith('-')) s.remove(0, 1);
        while (s.endsWith('-')) s.chop(1);
        return s.isEmpty() ? QStringLiteral("tema") : s;
    }

    static QStringList themeColors(const QJsonObject &o) {
        QStringList cols;
        for (const auto &v : o.value("wallpaper").toArray()) {
            const QColor c(v.toString());
            if (c.isValid()) cols += c.name();
        }
        return cols;
    }

    static QPixmap gradientPixmap(const QStringList &cols, const QSize &sz) {
        QPixmap pm(sz);
        pm.fill(Qt::black);
        if (cols.size() < 2) return pm;
        QPainter p(&pm);
        QLinearGradient g(0, 0, sz.width(), sz.height());
        for (int i = 0; i < cols.size(); i++)
            g.setColorAt(double(i) / (cols.size() - 1), QColor(cols.at(i)));
        p.fillRect(pm.rect(), g);
        QRadialGradient rg(sz.width() * 0.22, sz.height() * 0.2, sz.width() * 0.55);
        rg.setColorAt(0, QColor(255, 255, 255, 70));
        rg.setColorAt(1, QColor(255, 255, 255, 0));
        p.fillRect(pm.rect(), rg);
        return pm;
    }

    struct ThemeItem { QString path; QJsonObject obj; bool userMade; };

    QList<ThemeItem> scanThemes() {
        QMap<QString, ThemeItem> bySlug;
        const QStringList dirs = {QStringLiteral("/usr/share/kizos/themes"),
                                  home("/.local/share/kizos/themes")};
        for (int d = 0; d < dirs.size(); d++) {
            QDir dir(dirs.at(d));
            const auto files = dir.entryList({"*.json"}, QDir::Files, QDir::Name);
            for (const auto &fn : files) {
                QFile f(dir.filePath(fn));
                if (!f.open(QIODevice::ReadOnly)) continue;
                const auto doc = QJsonDocument::fromJson(f.readAll());
                if (!doc.isObject()) continue;
                const auto o = doc.object();
                const QString name = o.value("name").toString();
                if (name.isEmpty() || themeColors(o).size() < 2) continue;
                bySlug[themeSlug(name)] = ThemeItem{dir.filePath(fn), o, d == 1};
            }
        }
        QList<ThemeItem> out = bySlug.values();
        std::sort(out.begin(), out.end(), [](const ThemeItem &a, const ThemeItem &b) {
            return a.obj.value("name").toString() < b.obj.value("name").toString();
        });
        return out;
    }

    void refreshThemes() {
        if (!themeGrid) return;
        while (auto *it = themeGrid->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        const auto items = scanThemes();
        int i = 0;
        for (const auto &t : items) {
            const QString name = t.obj.value("name").toString();
            const bool dark = t.obj.value("mode").toString() == "dark";
            auto *card = new QWidget;
            auto *cv = new QVBoxLayout(card);
            auto *pv = new QLabel;
            pv->setPixmap(gradientPixmap(themeColors(t.obj), QSize(168, 96)));
            pv->setFixedSize(168, 96);
            cv->addWidget(pv);
            auto *nm = new QLabel(name);
            nm->setStyleSheet("font-weight:bold;background:transparent");
            cv->addWidget(nm);
            auto *sub = new QLabel(QString("%1 • %2").arg(dark ? "Gelap" : "Terang",
                                   t.userMade ? "Buatanmu" : "Bawaan"));
            sub->setObjectName("rowSub");
            cv->addWidget(sub);
            auto *b = new QPushButton("Terapkan");
            cv->addWidget(b);
            themeGrid->addWidget(card, i / 3, i % 3);
            i++;
            const QJsonObject obj = t.obj;
            connect(b, &QPushButton::clicked, this, [this, obj] { applyTheme(obj); });
        }
        if (items.isEmpty()) {
            auto *l = new QLabel("Tidak ada template tema yang terbaca.");
            l->setObjectName("rowSub");
            themeGrid->addWidget(l, 0, 0);
        }
    }

    void applyTheme(const QJsonObject &o) {
        const QString name = o.value("name").toString();
        const bool dark = o.value("mode").toString() == "dark";
        const QStringList cols = themeColors(o);
        if (themeStatus) themeStatus->setText(QString("Menerapkan tema \"%1\"...").arg(name));
        // 1) Mode terang/gelap, sinkron supaya langkah berikutnya tidak balapan.
        runCapture(dark ? "/usr/local/bin/kizos-theme-dark" : "/usr/local/bin/kizos-theme-light", {});
        // 2) Wallpaper gradasi dari warna tema.
        if (cols.size() >= 2) {
            QDir().mkpath(home("/Pictures/Wallpapers"));
            const QString wp = home("/Pictures/Wallpapers/kizos-tema-") + themeSlug(name) + ".png";
            gradientPixmap(cols, QSize(1920, 1080)).save(wp, "PNG");
            run("/usr/local/bin/kizos-wallpaper", {"set", wp});
            // Instans desktop pcmanfm yang sudah berjalan tidak selalu
            // menggambar ulang wallpaper baru (terbukti di uji v1.5.0:
            // konfigurasi berubah tapi layar tetap wallpaper lama sampai
            // desktop dimulai ulang). Matikan dan nyalakan lagi khusus
            // permukaan desktopnya saja, jendela file manager tidak ikut.
            // WAJIB --profile=lxqt: tanpa itu perintah tidak mencapai
            // instans desktop sesi (terbukti di uji v1.5.1).
            // WAJIB lepas tanpa menunggu (run, bukan runCapture): proses
            // pcmanfm baru butuh lebih dari batas 4 detik runCapture untuk
            // start dan menyampaikan perintah, jadi versi yang ditunggu
            // terbunuh sebelum bekerja (terbukti di uji v1.5.2, PID desktop
            // lama tetap hidup).
            // Jeda tetap juga tidak cukup: perintah menyalakan yang datang
            // selagi instans lama masih menutup diri diteruskan ke instans
            // lama itu lalu ikut mati (terbukti di uji v1.5.3, desktop
            // berhasil mati tapi tidak pernah menyala lagi). Satu skrip
            // shell lepas menunggu proses pcmanfm benar benar hilang dulu,
            // baru menyalakan desktop (tunggu maksimal sekitar 60 detik).
            run("/bin/sh", {"-c",
                "pcmanfm-qt --profile=lxqt --desktop-off; "
                "for i in $(seq 1 60); do pgrep -x pcmanfm-qt >/dev/null || break; sleep 1; done; "
                "sleep 1; pcmanfm-qt --desktop --profile=lxqt"});
        }
        // 3) Warna dock Plank lewat tema KizOS-Custom milik pengguna.
        auto dockArr = [&o](const char *key, const QList<int> &def) {
            const auto a = o.value(key).toArray();
            QList<int> r = def;
            for (int i = 0; i < 4 && i < a.size(); i++) r[i] = a.at(i).toInt(def.at(i));
            return QString("%1;;%2;;%3;;%4").arg(r.at(0)).arg(r.at(1)).arg(r.at(2)).arg(r.at(3));
        };
        QFile tf("/usr/share/plank/themes/KizOS/dock.theme");
        if (tf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QString th = QString::fromUtf8(tf.readAll());
            tf.close();
            th.replace(QRegularExpression("(?m)^FillStartColor=.*$"),
                       "FillStartColor=" + dockArr("dockStart", {255, 255, 255, 165}));
            th.replace(QRegularExpression("(?m)^FillEndColor=.*$"),
                       "FillEndColor=" + dockArr("dockEnd", {255, 255, 255, 130}));
            const QString dir = home("/.local/share/plank/themes/KizOS-Custom");
            QDir().mkpath(dir);
            QFile out(dir + "/dock.theme");
            if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
                out.write(th.toUtf8());
                out.close();
                run("dconf", {"write", "/net/launchpad/plank/docks/dock1/theme", "'KizOS-Custom'"});
                run("pkill", {"plank"});
                QTimer::singleShot(700, this, [] { run("plank", {}); });
            }
        }
        // 4) Aksen untuk Dynamic Island dan aplikasi KizOS.
        QSettings ts("kizos", "theme");
        const QColor acc(o.value("accent").toString());
        ts.setValue("accent", acc.isValid() ? acc.name() : QString("#0a84ff"));
        ts.setValue("name", name);
        ts.sync();
        if (themeStatus) themeStatus->setText(QString("Tema \"%1\" diterapkan. Aplikasi yang sudah terbuka mungkin perlu dibuka ulang agar warna modenya ikut berubah.").arg(name));
    }

    void importTheme() {
        const QString src = QFileDialog::getOpenFileName(this, "Pilih Berkas Tema",
            QDir::homePath(), "Tema KizOS (*.json)");
        if (src.isEmpty()) return;
        QFile f(src);
        if (!f.open(QIODevice::ReadOnly)) return;
        const auto doc = QJsonDocument::fromJson(f.readAll());
        f.close();
        const auto o = doc.object();
        const QString name = o.value("name").toString();
        if (!doc.isObject() || name.isEmpty() || themeColors(o).size() < 2) {
            QMessageBox::warning(this, "Tema Tidak Valid",
                "Berkas itu bukan tema yang valid. Tema wajib punya name dan minimal dua warna wallpaper. Pakai template dari tombol Unduh Template Tema sebagai contoh.");
            return;
        }
        const QString dir = home("/.local/share/kizos/themes");
        QDir().mkpath(dir);
        const QString dst = dir + "/" + themeSlug(name) + ".json";
        QFile::remove(dst);
        QFile::copy(src, dst);
        refreshThemes();
        if (themeStatus) themeStatus->setText(QString("Tema \"%1\" diimpor. Tekan Terapkan di kartunya untuk memakai.").arg(name));
    }

    void downloadTemplate() {
        const QString dir = home("/Documents/Tema KizOS");
        QDir().mkpath(dir);
        QFile::remove(dir + "/tema-contoh.json");
        QFile::copy("/usr/share/kizos/theme-template/tema-contoh.json", dir + "/tema-contoh.json");
        QFile::remove(dir + "/CARA-PAKAI.txt");
        QFile::copy("/usr/share/kizos/theme-template/CARA-PAKAI.txt", dir + "/CARA-PAKAI.txt");
        if (themeStatus) themeStatus->setText("Template tema tersalin ke Dokumen > Tema KizOS. Rombak tema-contoh.json lalu impor kembali lewat tombol Impor Tema.");
    }

    QWidget *pageTampilan() {
        auto *page = pageBase("Tampilan");
        auto *v = lay(page);
        QString st = runCapture("/usr/local/bin/kizos-fx", {"status"});
        bool glass = st.contains("GLASS=1"), anim = st.contains("ANIM=1");

        QWidget *g1w; auto *g1 = group("Tema", v, &g1w);
        auto *h = new QHBoxLayout;
        auto *bLight = new QPushButton("Terang");
        auto *bDark = new QPushButton("Gelap");
        bLight->setObjectName("seg"); bDark->setObjectName("seg");
        h->addWidget(bLight); h->addWidget(bDark); h->addStretch();
        rowsOf(g1)->addLayout(h);
        connect(bLight, &QPushButton::clicked, this, [] { run("/usr/local/bin/kizos-theme-light"); });
        connect(bDark, &QPushButton::clicked, this, [] { run("/usr/local/bin/kizos-theme-dark"); });

        QWidget *gtw; auto *gt = group("Template Tema", v, &gtw);
        auto *tn = new QLabel("Template tema mengganti mode terang/gelap, wallpaper gradasi, warna dock, "
                              "dan warna aksen sekaligus. Kamu juga bisa mengunduh template contoh, "
                              "merombaknya sendiri, lalu mengimpor tema buatanmu.");
        tn->setObjectName("rowSub");
        tn->setWordWrap(true);
        rowsOf(gt)->addWidget(tn);
        themeGrid = new QGridLayout;
        rowsOf(gt)->addLayout(themeGrid);
        themeStatus = new QLabel;
        themeStatus->setObjectName("rowSub");
        themeStatus->setWordWrap(true);
        rowsOf(gt)->addWidget(themeStatus);
        auto *rowT = new QHBoxLayout;
        auto *bImport = new QPushButton("Impor Tema...");
        auto *bTpl = new QPushButton("Unduh Template Tema");
        rowT->addWidget(bImport);
        rowT->addWidget(bTpl);
        rowT->addStretch();
        rowsOf(gt)->addLayout(rowT);
        connect(bImport, &QPushButton::clicked, this, [this] { importTheme(); });
        connect(bTpl, &QPushButton::clicked, this, [this] { downloadTemplate(); });
        refreshThemes();

        QWidget *g2w; auto *g2 = group("Efek Desktop", v, &g2w);
        auto *r1 = new QHBoxLayout;
        auto *l1 = new QLabel("Liquid Glass (blur + panel transparan)");
        l1->setObjectName("rowLabel");
        auto *swGlass = new Switch;
        swGlass->setChecked(glass);
        r1->addWidget(l1); r1->addStretch(); r1->addWidget(swGlass);
        rowsOf(g2)->addLayout(r1);
        connect(swGlass, &QAbstractButton::toggled, this, [](bool on) {
            run("/usr/local/bin/kizos-fx", {on ? "glass" : "lite"});
        });
        auto *r2 = new QHBoxLayout;
        auto *l2 = new QLabel("Animasi jendela & dock");
        l2->setObjectName("rowLabel");
        auto *swAnim = new Switch;
        swAnim->setChecked(anim);
        r2->addWidget(l2); r2->addStretch(); r2->addWidget(swAnim);
        rowsOf(g2)->addLayout(r2);
        connect(swAnim, &QAbstractButton::toggled, this, [](bool on) {
            run("/usr/local/bin/kizos-fx", {on ? "anim-on" : "anim-off"});
        });
        auto *lite = new QPushButton("Mode Ringan — matikan semua efek");
        rowsOf(g2)->addWidget(lite);
        connect(lite, &QPushButton::clicked, this, [swGlass, swAnim] {
            run("/usr/local/bin/kizos-fx", {"light"});
            swGlass->setChecked(false); swAnim->setChecked(false);
        });

        QWidget *g3w; auto *g3 = group("Dock", v, &g3w);
        auto *r3 = new QHBoxLayout;
        auto *l3 = new QLabel("Sembunyikan dock otomatis (Plank)");
        l3->setObjectName("rowLabel");
        auto *swDock = new Switch;
        QString hm = runCapture("dconf", {"read", "/net/launchpad/plank/docks/dock1/hide-mode"});
        swDock->setChecked(hm.trimmed() != "0" && !hm.trimmed().isEmpty());
        r3->addWidget(l3); r3->addStretch(); r3->addWidget(swDock);
        rowsOf(g3)->addLayout(r3);
        connect(swDock, &QAbstractButton::toggled, this, [](bool on) {
            run("dconf", {"write", "/net/launchpad/plank/docks/dock1/hide-mode", on ? "1" : "0"});
        });
        v->addStretch();
        return page;
    }

    // ---------------- Wallpaper ----------------
    QWidget *pageWallpaper() {
        auto *page = pageBase("Wallpaper");
        auto *v = lay(page);
        QWidget *g1w; auto *g1 = group("Galeri Bawaan", v, &g1w);
        auto *grid = new QGridLayout;
        const char *files[] = {"blue-wave.jpg", "purple-aurora.jpg", "sunset-dune.jpg"};
        const char *names[] = {"Blue Wave", "Purple Aurora", "Sunset Dune"};
        for (int i = 0; i < 3; i++) {
            QString path = QString("/usr/share/kizos/wallpapers/") + files[i];
            auto *b = new QPushButton;
            QPixmap pm(path);
            if (!pm.isNull()) b->setIcon(QIcon(pm.scaled(168, 96, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)));
            b->setIconSize(QSize(168, 96));
            b->setToolTip(names[i]);
            b->setStyleSheet("QPushButton{border-radius:10px;padding:2px}");
            grid->addWidget(b, 0, i);
            connect(b, &QPushButton::clicked, this, [this, path] {
                run("/usr/local/bin/kizos-wallpaper", {"set", path});
                refreshWpStatus();
            });
        }
        rowsOf(g1)->addLayout(grid);

        QWidget *g2w; auto *g2 = group("Kustom & Live Wallpaper", v, &g2w);
        wpStatus = new QLabel;
        wpStatus->setObjectName("rowLabel");
        rowsOf(g2)->addWidget(wpStatus);
        auto *h = new QHBoxLayout;
        auto *bImg = new QPushButton("Pilih Foto…");
        auto *bVid = new QPushButton("Pilih Video Live…");
        auto *bStop = new QPushButton("Matikan Live");
        h->addWidget(bImg); h->addWidget(bVid); h->addWidget(bStop); h->addStretch();
        rowsOf(g2)->addLayout(h);
        connect(bImg, &QPushButton::clicked, this, [this] {
            QString f = QFileDialog::getOpenFileName(this, "Pilih Foto", QDir::homePath(),
                "Gambar (*.jpg *.jpeg *.png *.webp)");
            if (!f.isEmpty()) { run("/usr/local/bin/kizos-wallpaper", {"set", f}); refreshWpStatus(); }
        });
        connect(bVid, &QPushButton::clicked, this, [this] {
            QString f = QFileDialog::getOpenFileName(this, "Pilih Video Live Wallpaper", QDir::homePath(),
                "Video (*.mp4 *.mkv *.webm)");
            if (!f.isEmpty()) { run("/usr/local/bin/kizos-wallpaper", {"set", f}); refreshWpStatus(); }
        });
        connect(bStop, &QPushButton::clicked, this, [this] {
            run("/usr/local/bin/kizos-wallpaper", {"stop-live"});
            refreshWpStatus();
        });
        refreshWpStatus();
        v->addStretch();
        return page;
    }
    void refreshWpStatus() {
        if (!wpStatus) return;
        QFile f(home("/.config/kizos/live-wallpaper.state"));
        if (f.exists()) {
            f.open(QIODevice::ReadOnly);
            wpStatus->setText("Live wallpaper AKTIF: " + QString::fromLocal8Bit(f.readAll()).trimmed());
        } else {
            wpStatus->setText("Live wallpaper mati (wallpaper statis aktif).");
        }
    }

    // ---------------- Dynamic Island ----------------
    QWidget *pageIsland() {
        auto *page = pageBase("Dynamic Island");
        auto *v = lay(page);
        QString auto1 = home("/.config/autostart/kizos-island.desktop");

        QWidget *g1w; auto *g1 = group("Status", v, &g1w);
        auto *r = new QHBoxLayout;
        auto *l = new QLabel("Dynamic Island aktif saat login");
        l->setObjectName("rowLabel");
        auto *sw = new Switch;
        sw->setChecked(QFile::exists(auto1));
        r->addWidget(l); r->addStretch(); r->addWidget(sw);
        rowsOf(g1)->addLayout(r);
        connect(sw, &QAbstractButton::toggled, this, [auto1](bool on) {
            QString dis = auto1 + ".disabled";
            if (on) {
                if (QFile::exists(dis)) QFile::rename(dis, auto1);
                QProcess::startDetached("/usr/local/bin/kizos-island");
            } else {
                QProcess::execute("pkill", {"-f", "kizos-island"});
                if (QFile::exists(auto1)) QFile::rename(auto1, dis);
            }
        });
        auto *restart = new QPushButton("Mulai Ulang Island (terapkan maskot/kata)");
        rowsOf(g1)->addWidget(restart);
        connect(restart, &QPushButton::clicked, this, [] {
            QProcess::execute("pkill", {"-f", "kizos-island"});
            QProcess::startDetached("/usr/local/bin/kizos-island");
        });

        QWidget *g2w; auto *g2 = group("Maskot", v, &g2w);
        auto *h = new QHBoxLayout;
        struct M { const char *key, *label; };
        const M ms[] = {{"kiz", "Gradien K"}, {"robot", "Robot"}, {"blob", "Blob"}, {"cat", "Kucing"}, {"none", "Tanpa"}};
        QString curM = islandCfg.value("mascot", "kiz").toString();
        for (const auto &m : ms) {
            auto *b = new QPushButton(m.label);
            b->setCheckable(true);
            b->setChecked(curM == m.key);
            b->setObjectName(curM == m.key ? "segOn" : "seg");
            if (QString(m.key) != "kiz" && QString(m.key) != "none") {
                QPixmap pm(QString("/usr/share/kizos/mascots/%1.png").arg(m.key));
                if (!pm.isNull()) b->setIcon(QIcon(pm.scaled(22, 22)));
            }
            if (QString(m.key) == "kiz")
                b->setIcon(QIcon(badgePixmap("K", 22, QColor("#0a84ff"), QColor("#0a84ff"))));
            h->addWidget(b);
            connect(b, &QPushButton::clicked, this, [this, key = QString(m.key)] {
                islandCfg.setValue("mascot", key);
                islandCfg.sync();
            });
        }
        h->addStretch();
        rowsOf(g2)->addLayout(h);

        QWidget *g3w; auto *g3 = group("Kata pada Pil", v, &g3w);
        auto *combo = new QComboBox;
        combo->addItems({"KizOS", "Halo!", "Fokus", "Ngoding", "Santuy"});
        combo->setCurrentText(islandCfg.value("word", "KizOS").toString());
        combo->setFixedWidth(220);
        rowsOf(g3)->addWidget(combo);
        connect(combo, &QComboBox::currentTextChanged, this, [this](const QString &t) {
            islandCfg.setValue("word", t);
            islandCfg.sync();
        });

        // Pemutar musik yang dikontrol tab Musik di Dynamic Island.
        // Pilihan disimpan sebagai potongan nama layanan MPRIS di
        // island.ini (kunci music/player dan music/playerName); kosong
        // berarti Otomatis. Island membacanya ulang tiap 2 detik, jadi
        // perubahan di sini langsung berlaku tanpa mulai ulang.
        QWidget *g4w; auto *g4 = group("Pemutar Musik", v, &g4w);
        auto *musNote = new QLabel("Tab Musik di Dynamic Island mengontrol pemutar ini. "
                                   "Otomatis berarti pemutar media mana pun yang sedang berjalan.");
        musNote->setWordWrap(true);
        musNote->setObjectName("rowLabel");
        rowsOf(g4)->addWidget(musNote);
        auto *musCombo = new QComboBox;
        struct PlayerOpt { const char *label; const char *frag; };
        const PlayerOpt playerOpts[] = {
            {"Otomatis (yang sedang berjalan)", ""},
            {"Spotify", "spotify"},
            {"VLC", "vlc"},
            {"mpv", "mpv"},
            {"Brave", "brave"},
            {"Chromium / Chrome", "chromium"},
            {"Audacious", "audacious"},
            {"Rhythmbox", "rhythmbox"},
            {"Lollypop", "lollypop"},
            {"Strawberry", "strawberry"},
            {"Elisa", "elisa"},
            {"Tauon", "tauon"},
            {"DeaDBeeF", "deadbeef"},
        };
        const QString curFrag = islandCfg.value("music/player").toString();
        int curIdx = 0;
        for (const auto &po : playerOpts) {
            musCombo->addItem(po.label, QString(po.frag));
            if (curFrag == QString(po.frag)) curIdx = musCombo->count() - 1;
        }
        musCombo->setCurrentIndex(curIdx);
        musCombo->setFixedWidth(260);
        rowsOf(g4)->addWidget(musCombo);
        auto *musStatus = new QLabel("Berlaku langsung, Island tidak perlu dimulai ulang.");
        musStatus->setStyleSheet("color:#6e6e73;background:transparent");
        rowsOf(g4)->addWidget(musStatus);
        connect(musCombo, &QComboBox::currentIndexChanged, this, [this, musCombo, musStatus](int idx) {
            const QString frag = musCombo->itemData(idx).toString();
            islandCfg.setValue("music/player", frag);
            islandCfg.setValue("music/playerName", frag.isEmpty() ? QString() : musCombo->itemText(idx));
            islandCfg.sync();
            musStatus->setText(frag.isEmpty()
                ? "Tersimpan: Otomatis, Island mengikuti pemutar yang sedang berjalan."
                : "Tersimpan: tab Musik sekarang mengontrol " + musCombo->itemText(idx) + ".");
        });

        v->addStretch();
        return page;
    }

    // ---------------- Agen AI ----------------
    QWidget *pageAi() {
        auto *page = pageBase("Agen AI");
        auto *v = lay(page);
        auto *note = new QLabel("API key milikmu sendiri, tersimpan LOKAL di ~/.config/kizos/ai-keys.conf (izin 600) "
                                "dan hanya dikirim ke provider saat agen dijalankan dari Dynamic Island. "
                                "Island hanya menampilkan sisa token/limit + status tugas.");
        note->setWordWrap(true);
        note->setStyleSheet("color:#6e6e73;background:transparent");
        v->addWidget(note);

        loadKeys();
        QWidget *g1w; auto *g1 = group("API Key Provider", v, &g1w);
        auto mkRow = [this](QVBoxLayout *rv, const QString &label, QLineEdit **out, const QString &keyName) {
            auto *lab = new QLabel(label);
            lab->setObjectName("rowLabel");
            rv->addWidget(lab);
            auto *e = new QLineEdit;
            e->setEchoMode(QLineEdit::Password);
            e->setPlaceholderText(keyExists.value(keyName) ? "•••••••• tersimpan — isi untuk mengganti"
                                                           : "Tempel API key…");
            rv->addWidget(e);
            *out = e;
        };
        mkRow(rowsOf(g1), "ChatGPT (OpenAI) — OPENAI_API_KEY", &keyOpenAI, "OPENAI_API_KEY");
        mkRow(rowsOf(g1), "Claude (Anthropic) — ANTHROPIC_API_KEY", &keyAnthropic, "ANTHROPIC_API_KEY");
        mkRow(rowsOf(g1), "Gemini (Google) — GEMINI_API_KEY", &keyGemini, "GEMINI_API_KEY");
        auto *save = new QPushButton("Simpan API Key");
        save->setObjectName("accent");
        rowsOf(g1)->addWidget(save);
        connect(save, &QPushButton::clicked, this, [this] { saveKeys(); });

        QWidget *g2w; auto *g2 = group("Endpoint OpenAI Kustom (opsional)", v, &g2w);
        auto *bl = new QLabel("Base URL untuk endpoint kompatibel OpenAI (OpenRouter, Groq, Ollama lokal). Kosongkan untuk api.openai.com.");
        bl->setWordWrap(true); bl->setObjectName("rowLabel");
        rowsOf(g2)->addWidget(bl);
        baseUrl = new QLineEdit;
        baseUrl->setText(islandCfg.value("ai_base_openai", "https://api.openai.com").toString());
        rowsOf(g2)->addWidget(baseUrl);
        auto *saveUrl = new QPushButton("Simpan Base URL");
        rowsOf(g2)->addWidget(saveUrl);
        connect(saveUrl, &QPushButton::clicked, this, [this] {
            islandCfg.setValue("ai_base_openai", baseUrl->text().trimmed());
            islandCfg.sync();
        });
        v->addStretch();
        return page;
    }
    void loadKeys() {
        keyExists.clear();
        QFile f(home("/.config/kizos/ai-keys.conf"));
        if (!f.open(QIODevice::ReadOnly)) return;
        for (const QString &line : QString::fromLocal8Bit(f.readAll()).split('\n')) {
            int eq = line.indexOf('=');
            if (eq > 0 && !line.mid(eq + 1).trimmed().isEmpty())
                keyExists[line.left(eq).trimmed()] = true;
        }
    }
    void saveKeys() {
        QMap<QString, QString> vals = {
            {"OPENAI_API_KEY", keyOpenAI->text().trimmed()},
            {"ANTHROPIC_API_KEY", keyAnthropic->text().trimmed()},
            {"GEMINI_API_KEY", keyGemini->text().trimmed()},
        };
        QString path = home("/.config/kizos/ai-keys.conf");
        QDir().mkpath(home("/.config/kizos"));
        QStringList lines;
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            for (const QString &line : QString::fromLocal8Bit(f.readAll()).split('\n')) {
                QString k = line.section('=', 0, 0).trimmed();
                if (!vals.contains(k) && !line.trimmed().isEmpty()) lines << line;
            }
            f.close();
        }
        for (auto it = vals.begin(); it != vals.end(); ++it)
            if (!it.value().isEmpty()) lines << QString("%1=%2").arg(it.key(), it.value());
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(lines.join('\n').toLocal8Bit() + "\n");
            f.close();
            QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        }
        loadKeys();
        keyOpenAI->clear(); keyAnthropic->clear(); keyGemini->clear();
        keyOpenAI->setPlaceholderText(keyExists.value("OPENAI_API_KEY") ? "•••••••• tersimpan — isi untuk mengganti" : "Tempel API key…");
        keyAnthropic->setPlaceholderText(keyExists.value("ANTHROPIC_API_KEY") ? "•••••••• tersimpan — isi untuk mengganti" : "Tempel API key…");
        keyGemini->setPlaceholderText(keyExists.value("GEMINI_API_KEY") ? "•••••••• tersimpan — isi untuk mengganti" : "Tempel API key…");
    }

    // ---------------- Sistem ----------------
    QWidget *pageSistem() {
        auto *page = pageBase("Sistem");
        auto *v = lay(page);
        QWidget *g1w; auto *g1 = group("Perawatan", v, &g1w);
        auto *h = new QHBoxLayout;
        auto *bUpd = new QPushButton("Update Sistem");
        auto *bCache = new QPushButton("Bersihkan Cache Paket");
        auto *bTm = new QPushButton("Task Manager");
        auto *bStore = new QPushButton("KizOS Store");
        h->addWidget(bUpd); h->addWidget(bCache); h->addWidget(bTm); h->addWidget(bStore); h->addStretch();
        rowsOf(g1)->addLayout(h);
        connect(bUpd, &QPushButton::clicked, this, [] {
            QProcess::startDetached("qterminal", {"-e", "bash", "-c",
                "sudo pacman -Syu; echo; echo '— Selesai. Tekan Enter —'; read -r _"});
        });
        connect(bCache, &QPushButton::clicked, this, [] {
            QProcess::startDetached("qterminal", {"-e", "bash", "-c",
                "sudo pacman -Sc; echo; echo '— Selesai. Tekan Enter —'; read -r _"});
        });
        connect(bTm, &QPushButton::clicked, this, [] { run("/usr/local/bin/kizos-taskman"); });
        connect(bStore, &QPushButton::clicked, this, [] { run("/usr/local/bin/kizos-store-qt"); });

        QWidget *g2w; auto *g2 = group("Info GPU & Driver", v, &g2w);
        gpuText = new QLabel("Klik tombol untuk memuat laporan GPU.");
        gpuText->setObjectName("rowLabel");
        gpuText->setWordWrap(true);
        rowsOf(g2)->addWidget(gpuText);
        auto *bGpu = new QPushButton("Muat Info GPU");
        rowsOf(g2)->addWidget(bGpu);
        connect(bGpu, &QPushButton::clicked, this, [this] {
            QString out = runCapture("/usr/local/bin/kizos-gpu-setup", {"--report"});
            gpuText->setText(out.trimmed().isEmpty() ? "Laporan kosong." : out);
        });
        v->addStretch();
        return page;
    }

    // ---------------- Perangkat & Driver ----------------
    static QString readSys(const QString &path) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return QString();
        return QString::fromLocal8Bit(f.readAll()).trimmed();
    }
    static QString captureLong(const QString &prog, const QStringList &args, int ms = 9000) {
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(prog, args);
        p.waitForFinished(ms);
        return QString::fromLocal8Bit(p.readAll());
    }
    QWidget *pagePerangkat() {
        auto *page = pageBase("Perangkat & Driver");
        auto *v = lay(page);
        auto *note = new QLabel("Pusat kendali perangkat ala control center bawaan brand laptop, "
                                "dibangun dari yang benar-benar disediakan kernel Linux dan firmware perangkatmu.");
        note->setWordWrap(true);
        note->setStyleSheet("color:#6e6e73;background:transparent");
        v->addWidget(note);

        // --- Identitas laptop + driver platform ---
        QWidget *g1w; auto *g1 = group("Laptop Ini", v, &g1w);
        const QString vendor = readSys("/sys/devices/virtual/dmi/id/sys_vendor");
        const QString product = readSys("/sys/devices/virtual/dmi/id/product_name");
        const QString version = readSys("/sys/devices/virtual/dmi/id/product_version");
        QString brand = vendor;
        const QString vl = vendor.toLower();
        if (vl.contains("lenovo")) brand = "Lenovo";
        else if (vl.contains("asus")) brand = "ASUS";
        else if (vl.contains("hewlett") || vl == "hp") brand = "HP";
        else if (vl.contains("dell")) brand = "Dell";
        else if (vl.contains("micro-star") || vl.contains("msi")) brand = "MSI";
        else if (vl.contains("acer")) brand = "Acer";
        else if (vl.contains("apple")) brand = "Apple";
        else if (vl.contains("qemu") || vl.contains("kvm")) brand = "Mesin Virtual (QEMU/KVM)";
        const QString modules = captureLong("cat", {"/proc/modules"}, 2000);
        QStringList known = {"ideapad_laptop", "thinkpad_acpi", "asus_wmi", "hp_wmi", "dell_wmi",
                             "dell_laptop", "msi_wmi", "acer_wmi", "lg_laptop", "huawei_wmi",
                             "gigabyte_wmi", "system76_acpi"};
        QStringList active;
        for (const QString &k : known) if (modules.contains(k)) active << k;
        auto *id = new QLabel(QString("Merek: %1\nModel: %2 %3\nKernel: %4\nDriver platform aktif: %5")
            .arg(brand.isEmpty() ? QStringLiteral("(tidak terbaca)") : brand,
                 product, version,
                 readSys("/proc/sys/kernel/osrelease"),
                 active.isEmpty() ? QStringLiteral("generik (tidak ada modul khusus brand)") : active.join(", ")));
        id->setObjectName("rowLabel");
        id->setWordWrap(true);
        rowsOf(g1)->addWidget(id);

        // --- Firmware ---
        QWidget *g2w; auto *g2 = group("Firmware (fwupd)", v, &g2w);
        auto *fwOut = new QTextEdit;
        fwOut->setReadOnly(true);
        fwOut->setFixedHeight(120);
        fwOut->setPlaceholderText("Klik untuk membaca daftar perangkat firmware dari fwupd.");
        rowsOf(g2)->addWidget(fwOut);
        auto *bFw = new QPushButton("Baca Perangkat Firmware");
        rowsOf(g2)->addWidget(bFw);
        connect(bFw, &QPushButton::clicked, this, [fwOut] {
            fwOut->setPlainText("Membaca...");
            QString out = captureLong("fwupdmgr", {"get-devices", "--no-unreported-check"}, 12000);
            fwOut->setPlainText(out.trimmed().isEmpty()
                ? QStringLiteral("fwupd tidak menjawab. Daemon fwupd mungkin belum jalan, atau tidak ada perangkat yang mendukung update firmware lewat LVFS.")
                : out);
        });
        auto *fwNote = new QLabel("Update firmware berjalan lewat fwupdmgr dan butuh internet (LVFS). Tidak semua laptop didukung vendor di LVFS.");
        fwNote->setWordWrap(true); fwNote->setObjectName("rowLabel");
        rowsOf(g2)->addWidget(fwNote);

        // --- Audio & mikrofon ---
        QWidget *g3w; auto *g3 = group("Audio & Mikrofon", v, &g3w);
        auto *auOut = new QTextEdit;
        auOut->setReadOnly(true);
        auOut->setFixedHeight(120);
        auOut->setPlaceholderText("Klik untuk membaca perangkat audio dari PipeWire (wpctl).");
        rowsOf(g3)->addWidget(auOut);
        auto *bAu = new QPushButton("Baca Perangkat Audio");
        rowsOf(g3)->addWidget(bAu);
        connect(bAu, &QPushButton::clicked, this, [auOut] {
            QString out = captureLong("wpctl", {"status"}, 6000);
            auOut->setPlainText(out.trimmed().isEmpty()
                ? QStringLiteral("PipeWire tidak menjawab (wpctl status kosong).")
                : out);
        });
        auto *auNote = new QLabel("Ganti perangkat keluaran/masukan dan volume juga bisa dari Control Center (Super+C). Mikrofon USB dan headset Bluetooth otomatis dikenali PipeWire.");
        auNote->setWordWrap(true); auNote->setObjectName("rowLabel");
        rowsOf(g3)->addWidget(auNote);

        // --- Kamera ---
        QWidget *g4w; auto *g4 = group("Kamera", v, &g4w);
        QString camText = "Tidak ada kamera terdeteksi di /dev/video*.";
        for (int i = 0; i < 4; i++) {
            const QString nm = readSys(QString("/sys/class/video4linux/video%1/name").arg(i));
            if (!nm.isEmpty()) { camText = QString("Kamera terdeteksi: %1 (/dev/video%2)").arg(nm).arg(i); break; }
        }
        auto *cam = new QLabel(camText);
        cam->setObjectName("rowLabel"); cam->setWordWrap(true);
        rowsOf(g4)->addWidget(cam);

        // --- Baterai ---
        QWidget *g5w; auto *g5 = group("Baterai", v, &g5w);
        QString batDir;
        for (int i = 0; i < 3; i++) {
            const QString d = QString("/sys/class/power_supply/BAT%1").arg(i);
            if (QFile::exists(d + "/capacity")) { batDir = d; break; }
        }
        if (batDir.isEmpty()) {
            auto *nb = new QLabel("Tidak ada baterai terdeteksi (mesin virtual atau desktop).");
            nb->setObjectName("rowLabel");
            rowsOf(g5)->addWidget(nb);
        } else {
            const QString cap = readSys(batDir + "/capacity");
            const QString status = readSys(batDir + "/status");
            const double full = readSys(batDir + "/charge_full").toDouble();
            const double design = readSys(batDir + "/charge_full_design").toDouble();
            QString health = "";
            if (full > 0 && design > 0) health = QString(" · Kesehatan %1%").arg(int(full * 100.0 / design));
            auto *bi = new QLabel(QString("Level %1% · %2%3").arg(cap, status, health));
            bi->setObjectName("rowLabel");
            rowsOf(g5)->addWidget(bi);
            const QString thrPath = batDir + "/charge_control_end_threshold";
            if (QFile::exists(thrPath)) {
                auto *th = new QLabel(QString("Batas cas maksimum saat ini: %1%. Batas lebih rendah (60 atau 80) memperpanjang umur baterai untuk laptop yang sering menancap adaptor.").arg(readSys(thrPath)));
                th->setWordWrap(true); th->setObjectName("rowLabel");
                rowsOf(g5)->addWidget(th);
                auto *h = new QHBoxLayout;
                auto *combo = new QComboBox;
                combo->addItems({"60", "80", "90", "100"});
                combo->setCurrentText(readSys(thrPath));
                combo->setFixedWidth(90);
                auto *apply = new QPushButton("Terapkan Batas Cas");
                h->addWidget(combo); h->addWidget(apply); h->addStretch();
                rowsOf(g5)->addLayout(h);
                connect(apply, &QPushButton::clicked, this, [combo, thrPath] {
                    QProcess::execute("pkexec", {"sh", "-c",
                        QString("echo %1 > %2").arg(combo->currentText(), thrPath)});
                });
            } else {
                auto *nt = new QLabel("Kernel laptop ini tidak menyediakan pengaturan batas cas.");
                nt->setObjectName("rowLabel");
                rowsOf(g5)->addWidget(nt);
            }
        }
        v->addStretch();
        return page;
    }

    // ---------------- Pembaruan ----------------
    // Prinsip halaman ini (permintaan pemilik KizOS): pembaruan 100%
    // keputusan pengguna. Tidak ada pemeriksaan otomatis, tidak ada
    // unduhan latar, tidak ada pemasangan paksa, tidak ada hitung mundur.
    QWidget *pagePembaruan() {
        auto *page = pageBase("Pembaruan");
        auto *v = lay(page);

        QWidget *g1w; auto *g1 = group("Kebijakan Pembaruan", v, &g1w);
        auto *intro = new QLabel("Pembaruan sepenuhnya keputusanmu. KizOS tidak pernah memeriksa, mengunduh, "
                                 "atau memasang pembaruan secara otomatis. Tekan Periksa Pembaruan hanya bila kamu "
                                 "ingin melihat daftar paket yang lebih baru. Setelah daftar tampil, kamu bebas memilih "
                                 "Pasang Sekarang atau Nanti Saja. Memilih Nanti Saja tidak mengubah apa pun di sistem.");
        intro->setObjectName("rowLabel");
        intro->setWordWrap(true);
        rowsOf(g1)->addWidget(intro);

        QWidget *g2w; auto *g2 = group("Pembaruan Paket", v, &g2w);
        auto *list = new QTextEdit;
        list->setReadOnly(true);
        list->setFixedHeight(170);
        list->setPlaceholderText("Belum diperiksa. Hasil pemeriksaan tampil di sini.");
        rowsOf(g2)->addWidget(list);
        auto *status = new QLabel("Status: belum diperiksa.");
        status->setObjectName("rowLabel");
        rowsOf(g2)->addWidget(status);
        auto *bCheck = new QPushButton("Periksa Pembaruan");
        auto *bInstall = new QPushButton("Pasang Sekarang");
        bInstall->setEnabled(false);
        auto *bLater = new QPushButton("Nanti Saja");
        auto *bSnap = new QCheckBox("Buat snapshot pemulihan sebelum memasang (disarankan, hanya di sistem terpasang)");
        bSnap->setChecked(QSettings(QStringLiteral("kizos"), QStringLiteral("settings"))
                              .value(QStringLiteral("snapBeforeUpdate"), true).toBool());
        connect(bSnap, &QCheckBox::toggled, this, [](bool on) {
            QSettings(QStringLiteral("kizos"), QStringLiteral("settings"))
                .setValue(QStringLiteral("snapBeforeUpdate"), on);
        });
        rowsOf(g2)->addWidget(bSnap);
        auto *btnRow = new QHBoxLayout;
        btnRow->addWidget(bCheck); btnRow->addWidget(bInstall); btnRow->addWidget(bLater); btnRow->addStretch();
        rowsOf(g2)->addLayout(btnRow);
        auto *updLog = new QTextEdit;
        updLog->setReadOnly(true);
        updLog->setFixedHeight(130);
        updLog->setPlaceholderText("Log pemasangan tampil di sini bila kamu memilih Pasang Sekarang.");
        rowsOf(g2)->addWidget(updLog);

        auto *count = new int(0);
        connect(bCheck, &QPushButton::clicked, this, [this, list, status, bInstall, bCheck, count] {
            bCheck->setEnabled(false);
            status->setText("Status: memeriksa ke repo Arch (butuh internet)...");
            auto *p = new QProcess(this);
            p->setProcessChannelMode(QProcess::MergedChannels);
            connect(p, &QProcess::finished, this, [p, list, status, bInstall, bCheck, count](int code) {
                const QString out = QString::fromUtf8(p->readAll()).trimmed();
                p->deleteLater();
                bCheck->setEnabled(true);
                if (code == 2 || out.isEmpty()) {
                    *count = 0;
                    list->setPlainText("Tidak ada pembaruan. Semua paket sudah versi terbaru yang tersedia di repo.");
                    status->setText("Status: sistem sudah mutakhir.");
                    bInstall->setEnabled(false);
                } else if (code == 0) {
                    const QStringList lines = out.split('\n', Qt::SkipEmptyParts);
                    *count = lines.size();
                    list->setPlainText(out);
                    status->setText(QString("Status: %1 paket bisa diperbarui. Keputusan di tanganmu: Pasang Sekarang atau Nanti Saja.").arg(*count));
                    bInstall->setEnabled(true);
                } else {
                    *count = 0;
                    list->setPlainText(out.isEmpty() ? QStringLiteral("Pemeriksaan gagal. Periksa koneksi internet lalu coba lagi.") : out);
                    status->setText("Status: pemeriksaan gagal.");
                    bInstall->setEnabled(false);
                }
            });
            p->start(QStringLiteral("checkupdates"), {});
        });
        connect(bLater, &QPushButton::clicked, this, [list, status, bInstall] {
            list->clear();
            bInstall->setEnabled(false);
            status->setText("Status: dilewatkan atas pilihanmu. Tidak ada perubahan apa pun.");
        });
        connect(bInstall, &QPushButton::clicked, this, [this, status, bInstall, bCheck, updLog, count, bSnap] {
            const auto ans = QMessageBox::question(this, QStringLiteral("Pembaruan"),
                QStringLiteral("Pasang %1 pembaruan sekarang? Kamu akan diminta kata sandi admin. "
                               "Selama pemasangan berjalan, jangan matikan laptop.").arg(*count),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ans != QMessageBox::Yes) {
                status->setText("Status: dibatalkan atas pilihanmu. Tidak ada perubahan apa pun.");
                return;
            }
            bInstall->setEnabled(false); bCheck->setEnabled(false);
            updLog->clear();
            auto *p = new QProcess(this);
            p->setProcessChannelMode(QProcess::MergedChannels);
            connect(p, &QProcess::readyRead, this, [p, updLog] { updLog->append(QString::fromUtf8(p->readAll()).trimmed()); });
            connect(p, &QProcess::finished, this, [p, status, bInstall, bCheck](int code) {
                p->deleteLater();
                bCheck->setEnabled(true);
                status->setText(code == 0 ? QStringLiteral("Status: pembaruan selesai dipasang.")
                                          : QStringLiteral("Status: pemasangan berhenti dengan kode %1. Baca log di atas.").arg(code));
            });
            const bool liveRoot = runCapture(QStringLiteral("findmnt"), {QStringLiteral("-no"), QStringLiteral("FSTYPE"), QStringLiteral("/")}).trimmed() == QStringLiteral("overlay");
            if (bSnap->isChecked() && !liveRoot) {
                status->setText("Status: membuat snapshot pemulihan dulu, lalu memasang pembaruan...");
                p->start(QStringLiteral("pkexec"),
                         {QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                          QStringLiteral("kizos-snapshot create && pacman -Syu --noconfirm")});
            } else {
                status->setText("Status: memasang pembaruan...");
                p->start(QStringLiteral("pkexec"),
                         {QStringLiteral("/usr/bin/pacman"), QStringLiteral("-Syu"), QStringLiteral("--noconfirm")});
            }
        });

        v->addStretch();
        return page;
    }

    // ---------------- Aplikasi ----------------
    // Daftar aplikasi terpasang (dari berkas .desktop) dipetakan ke paket
    // pacman pemiliknya. Info menampilkan detail paket (pacman -Qi).
    // Copot memakai pkexec pacman -Rns; paket inti dilindungi daftar blokir
    // dan pacman sendiri menolak pencopotan yang merusak dependensi.
    static bool appProtected(const QString &pkg) {
        static const QStringList core = {
            "base", "base-devel", "linux", "linux-headers", "linux-firmware",
            "systemd", "pacman", "glibc", "bash", "coreutils", "filesystem",
            "sddm", "networkmanager", "mesa", "xorg-server", "pipewire",
            "pipewire-pulse", "wireplumber", "sudo", "grub", "efibootmgr",
            "mkinitcpio", "dbus", "polkit", "qt6-base", "lxqt-session", "openbox"};
        return core.contains(pkg);
    }

    QWidget *pageAplikasi() {
        auto *page = pageBase("Aplikasi");
        auto *v = lay(page);
        auto *note = new QLabel("Semua aplikasi yang terpasang di sistem ini. Pilih satu aplikasi untuk melihat "
                                "informasinya, atau copot pemasangannya dari sini. Pencopotan meminta kata sandi admin "
                                "dan menghapus paket beserta dependensi yang tidak lagi dipakai aplikasi lain.");
        note->setWordWrap(true);
        note->setStyleSheet("color:#6e6e73;background:transparent");
        v->addWidget(note);

        auto *search = new QLineEdit;
        search->setPlaceholderText("Cari aplikasi atau nama paket...");
        v->addWidget(search);
        connect(search, &QLineEdit::textChanged, this, [this](const QString &) { refreshAppList(); });

        appCount = new QLabel("Daftar aplikasi dimuat saat halaman ini dibuka.");
        appCount->setObjectName("rowLabel");
        v->addWidget(appCount);

        auto *split = new QHBoxLayout;
        appList = new QListWidget;
        appList->setIconSize(QSize(32, 32));
        appList->setMinimumWidth(250);
        split->addWidget(appList, 2);
        auto *right = new QVBoxLayout;
        appInfo = new QTextEdit;
        appInfo->setReadOnly(true);
        appInfo->setPlaceholderText("Pilih aplikasi di daftar kiri untuk melihat informasinya.");
        right->addWidget(appInfo, 1);
        auto *btnRow = new QHBoxLayout;
        auto *bRefresh = new QPushButton("Segarkan");
        btnUnins = new QPushButton("Copot Aplikasi");
        btnUnins->setStyleSheet("QPushButton{background:#ff3b30;color:white;border:none;font-weight:bold;}"
                                "QPushButton:disabled{background:#f3b8b4;}");
        btnUnins->setEnabled(false);
        btnRow->addWidget(bRefresh);
        btnRow->addStretch();
        btnRow->addWidget(btnUnins);
        right->addLayout(btnRow);
        split->addLayout(right, 3);
        v->addLayout(split, 1);

        connect(appList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *cur) {
            if (!cur) { appSel = -1; btnUnins->setEnabled(false); return; }
            appSel = cur->data(Qt::UserRole).toInt();
            showAppInfo();
        });
        connect(bRefresh, &QPushButton::clicked, this, [this] { loadApps(); });
        connect(btnUnins, &QPushButton::clicked, this, [this] { uninstallSelected(); });
        return page;
    }

    void loadApps() {
        if (!appList) return;
        appEntries.clear();
        appSel = -1;
        btnUnins->setEnabled(false);
        appCount->setText("Memuat daftar aplikasi...");
        // Peta berkas .desktop ke paket pemiliknya, satu kali jalan pacman -Ql.
        QMap<QString, QString> owner;
        const QString ql = captureLong("pacman", {"-Ql"}, 30000);
        for (const QString &line : ql.split('\n')) {
            const int sp = line.indexOf(' ');
            if (sp < 1) continue;
            const QString path = line.mid(sp + 1).trimmed();
            if (path.contains("/applications/") && path.endsWith(".desktop"))
                owner[path] = line.left(sp);
        }
        QMap<QString, QString> versions;
        const QString qq = captureLong("pacman", {"-Q"}, 15000);
        for (const QString &line : qq.split('\n')) {
            const int sp = line.indexOf(' ');
            if (sp > 1) versions[line.left(sp)] = line.mid(sp + 1).trimmed();
        }
        // Urutan: sistem dulu, lokal pengguna terakhir agar menang saat nama sama.
        QMap<QString, AppEntry> byFile;
        const QStringList dirs = {"/usr/share/applications", "/usr/local/share/applications",
                                  home("/.local/share/applications")};
        for (const QString &dir : dirs) {
            const QStringList files = QDir(dir).entryList({"*.desktop"}, QDir::Files);
            for (const QString &fn : files) {
                const QString path = dir + "/" + fn;
                QFile f(path);
                if (!f.open(QIODevice::ReadOnly)) continue;
                AppEntry e;
                e.desktopPath = path;
                bool inEntry = false;
                for (const QString &raw : QString::fromUtf8(f.readAll()).split('\n')) {
                    const QString line = raw.trimmed();
                    if (line.startsWith('[')) { inEntry = (line == "[Desktop Entry]"); continue; }
                    if (!inEntry) continue;
                    const int eq = line.indexOf('=');
                    if (eq < 1) continue;
                    const QString k = line.left(eq), val = line.mid(eq + 1);
                    if (k == "Name") e.name = val;
                    else if (k == "Comment") e.comment = val;
                    else if (k == "Exec") e.exec = val;
                    else if (k == "Icon") e.icon = val;
                    else if (k == "Categories") e.categories = val;
                    else if (k == "Type" && val != "Application") e.name.clear();
                    else if ((k == "NoDisplay" || k == "Hidden") && val == "true") e.name.clear();
                }
                if (e.name.isEmpty()) continue;
                e.package = owner.value(path);
                e.localOnly = e.package.isEmpty();
                if (!e.localOnly) e.version = versions.value(e.package);
                byFile[fn] = e;
            }
        }
        appEntries = byFile.values();
        std::sort(appEntries.begin(), appEntries.end(),
                  [](const AppEntry &a, const AppEntry &b) { return a.name.toLower() < b.name.toLower(); });
        refreshAppList();
    }

    void refreshAppList() {
        if (!appList) return;
        // Teks pencarian dibaca dari placeholder widget pencarian di halaman.
        QString filter;
        const auto edits = findChildren<QLineEdit *>();
        for (QLineEdit *e : edits)
            if (e->placeholderText().startsWith("Cari aplikasi")) { filter = e->text().toLower(); break; }
        appList->clear();
        int shown = 0;
        for (int i = 0; i < appEntries.size(); i++) {
            const AppEntry &e = appEntries.at(i);
            if (!filter.isEmpty() && !e.name.toLower().contains(filter) && !e.package.toLower().contains(filter))
                continue;
            auto *it = new QListWidgetItem(e.name);
            QIcon ic = e.icon.contains('/') ? QIcon(e.icon) : QIcon::fromTheme(e.icon);
            if (!ic.isNull()) it->setIcon(ic);
            it->setData(Qt::UserRole, i);
            it->setToolTip(e.localOnly ? QStringLiteral("Pintasan pengguna (bukan paket sistem)")
                                       : QStringLiteral("Paket: %1 %2").arg(e.package, e.version));
            appList->addItem(it);
            shown++;
        }
        appCount->setText(QString("%1 aplikasi terpasang, %2 ditampilkan.").arg(appEntries.size()).arg(shown));
    }

    void showAppInfo() {
        if (appSel < 0 || appSel >= appEntries.size()) return;
        const AppEntry &e = appEntries.at(appSel);
        QStringList lines;
        lines << QString("Nama: %1").arg(e.name);
        if (!e.comment.isEmpty()) lines << QString("Deskripsi: %1").arg(e.comment);
        if (e.localOnly) {
            lines << "Paket: bukan paket sistem (pintasan pengguna)";
            lines << "Copot di sini hanya menghapus pintasannya, berkas program di folder pengguna tetap ada.";
        } else {
            lines << QString("Paket: %1").arg(e.package);
            lines << QString("Versi: %1").arg(e.version);
            if (appProtected(e.package))
                lines << "Status: paket inti sistem, dilindungi dan tidak bisa dicopot dari sini.";
        }
        if (!e.categories.isEmpty()) lines << QString("Kategori: %1").arg(e.categories);
        if (!e.exec.isEmpty()) lines << QString("Perintah: %1").arg(e.exec);
        lines << QString("Berkas: %1").arg(e.desktopPath);
        if (!e.localOnly) {
            const QString qi = captureLong("pacman", {"-Qi", e.package}, 8000);
            if (!qi.trimmed().isEmpty()) {
                lines << "" << "Detail paket (pacman -Qi):" << qi.trimmed();
            }
        }
        appInfo->setPlainText(lines.join('\n'));
        btnUnins->setText(e.localOnly ? "Hapus Pintasan" : "Copot Aplikasi");
        btnUnins->setEnabled(e.localOnly || !appProtected(e.package));
    }

    void uninstallSelected() {
        if (appSel < 0 || appSel >= appEntries.size()) return;
        const AppEntry e = appEntries.at(appSel);
        if (e.localOnly) {
            const auto ans = QMessageBox::question(this, "Hapus Pintasan",
                QString("Hapus pintasan aplikasi %1? Berkas programnya tidak ikut terhapus.").arg(e.name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ans != QMessageBox::Yes) return;
            QFile::remove(e.desktopPath);
            appsLoaded = true;
            loadApps();
            return;
        }
        if (appProtected(e.package)) return;
        const auto ans = QMessageBox::question(this, "Copot Aplikasi",
            QString("Copot %1 (paket %2 %3)?\n\nKamu akan diminta kata sandi admin. Paket ini dan dependensi "
                    "yang tidak lagi dipakai aplikasi lain akan dihapus. Aplikasi yang masih membutuhkan paket ini "
                    "membuat pencopotan ditolak pacman, jadi tidak ada yang rusak diam diam.")
                .arg(e.name, e.package, e.version),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes) return;
        btnUnins->setEnabled(false);
        appInfo->setPlainText(QString("Mencopot %1...\n").arg(e.package));
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::readyRead, this, [this, p] {
            appInfo->append(QString::fromUtf8(p->readAll()).trimmed());
        });
        connect(p, &QProcess::finished, this, [this, p](int code) {
            p->deleteLater();
            appInfo->append(code == 0 ? QStringLiteral("\nSelesai. Aplikasi sudah dicopot.")
                                      : QStringLiteral("\nPencopotan berhenti (kode %1). Baca pesan di atas, biasanya karena aplikasi lain masih membutuhkan paket ini.").arg(code));
            loadApps();
        });
        p->start(QStringLiteral("pkexec"),
                 {QStringLiteral("/usr/bin/pacman"), QStringLiteral("-Rns"),
                  QStringLiteral("--noconfirm"), e.package});
    }

    // ---------------- Pemulihan ----------------
    // Snapshot sistem berbasis rsync lewat helper root /usr/local/bin/
    // kizos-snapshot. Hanya berjalan di sistem terpasang (root bukan
    // overlay live). /home tidak pernah masuk snapshot dan tidak pernah
    // disentuh pemulihan, data pengguna aman terpisah dari sistem.
    bool snapLiveRoot() {
        return runCapture(QStringLiteral("findmnt"),
                          {QStringLiteral("-no"), QStringLiteral("FSTYPE"), QStringLiteral("/")}).trimmed()
               == QStringLiteral("overlay");
    }

    void loadSnaps() {
        if (!snapList) return;
        snapList->clear();
        const bool live = snapLiveRoot();
        QStorageInfo st(QStringLiteral("/"));
        const double freeGb = st.bytesAvailable() / 1073741824.0;
        QDir d(QStringLiteral("/.snapshots"));
        const QStringList names = d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &n : names) {
            QString label = n;
            QDateTime dt = QDateTime::fromString(n, QStringLiteral("yyyyMMdd-HHmmss"));
            // Kata "Snapshot" wajib dikutip: huruf tanpa kutip di format
            // QDateTime dibaca sebagai kode format (bug terbukti di v1.2,
            // label tampil kacau seperti "Snam448oWIB").
            if (dt.isValid()) label = dt.toString(QStringLiteral("'Snapshot' dd MMM yyyy, HH:mm"));
            QFile f(QStringLiteral("/.snapshots/%1/KIZOS-SNAPSHOT-INFO").arg(n));
            if (f.open(QIODevice::ReadOnly)) {
                const QString info = QString::fromUtf8(f.readAll());
                for (const QString &line : info.split('\n'))
                    if (line.startsWith(QStringLiteral("kernel=")))
                        label += QStringLiteral("  •  kernel ") + line.mid(7).trimmed();
            }
            auto *it = new QListWidgetItem(label, snapList);
            it->setData(Qt::UserRole, n);
        }
        if (snapStatus) {
            if (live)
                snapStatus->setText(QString("Sesi live: snapshot hanya berjalan di KizOS yang sudah terpasang di disk. "
                                            "Ruang kosong sesi ini %1 GB.").arg(freeGb, 0, 'f', 1));
            else
                snapStatus->setText(QString("%1 snapshot tersimpan di /.snapshots. Ruang kosong disk %2 GB.")
                                        .arg(names.size()).arg(freeGb, 0, 'f', 1));
        }
    }

    void runSnapCmd(const QStringList &args, QPushButton *b1, QPushButton *b2, QPushButton *b3) {
        if (snapBusy) return;
        snapBusy = true;
        for (QPushButton *b : {b1, b2, b3}) if (b) b->setEnabled(false);
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::readyRead, this, [this, p] {
            if (snapLog) snapLog->append(QString::fromUtf8(p->readAll()).trimmed());
        });
        connect(p, &QProcess::finished, this, [this, p, b1, b2, b3](int code) {
            p->deleteLater();
            snapBusy = false;
            for (QPushButton *b : {b1, b2, b3}) if (b) b->setEnabled(true);
            if (snapLog)
                snapLog->append(code == 0 ? QStringLiteral("Selesai.")
                                          : QStringLiteral("Berhenti dengan kode %1. Baca pesan di atas.").arg(code));
            loadSnaps();
        });
        QStringList full{QStringLiteral("/usr/local/bin/kizos-snapshot")};
        full += args;
        p->start(QStringLiteral("pkexec"), full);
    }

    QWidget *pagePemulihan() {
        auto *page = pageBase("Pemulihan");
        auto *v = lay(page);
        auto *note = new QLabel("Snapshot adalah salinan seluruh sistem pada satu waktu. Bila pembaruan atau "
                                "pemasangan aplikasi membuat sistem bermasalah, pulihkan snapshot terakhir dan "
                                "sistem kembali seperti semula. Folder rumah (/home) tidak masuk snapshot dan "
                                "tidak disentuh pemulihan, berkas pribadimu terpisah dan aman.");
        note->setObjectName("rowLabel");
        note->setWordWrap(true);
        v->addWidget(note);

        auto *recNote = new QLabel("Sistem rusak sampai tidak bisa masuk desktop? Matikan komputer, nyalakan lagi, "
                                   "lalu pilih entri \"KizOS (Pemulihan Snapshot)\" di menu boot. Snapshot terakhir "
                                   "dipulihkan sebelum desktop mulai, dan komputer menyala ulang sendiri ke sistem "
                                   "yang sudah pulih.");
        recNote->setObjectName("rowLabel");
        recNote->setWordWrap(true);
        v->addWidget(recNote);

        snapStatus = new QLabel("Memuat status snapshot...");
        snapStatus->setObjectName("rowLabel");
        v->addWidget(snapStatus);

        auto *split = new QHBoxLayout;
        snapList = new QListWidget;
        snapList->setMinimumHeight(180);
        split->addWidget(snapList, 1);
        snapLog = new QTextEdit;
        snapLog->setReadOnly(true);
        snapLog->setPlaceholderText("Log pembuatan, pemulihan, dan penghapusan snapshot tampil di sini.");
        split->addWidget(snapLog, 1);
        v->addLayout(split);

        auto *bCreate = new QPushButton("Buat Snapshot Sekarang");
        auto *bRestore = new QPushButton("Pulihkan Snapshot Terpilih");
        bRestore->setStyleSheet("color:#b00020");
        auto *bDelete = new QPushButton("Hapus Snapshot");
        auto *bRefresh = new QPushButton("Segarkan");
        auto *row = new QHBoxLayout;
        row->addWidget(bCreate); row->addWidget(bRestore); row->addWidget(bDelete); row->addWidget(bRefresh);
        row->addStretch();
        v->addLayout(row);

        connect(bRefresh, &QPushButton::clicked, this, [this] { loadSnaps(); });
        connect(bCreate, &QPushButton::clicked, this, [this, bCreate, bRestore, bDelete] {
            if (snapLiveRoot()) {
                if (snapLog) snapLog->append("Snapshot tidak dibuat: ini sesi live. Pasang KizOS ke disk dulu, "
                                             "snapshot berjalan di sistem yang terpasang.");
                return;
            }
            if (snapLog) { snapLog->clear(); snapLog->append("Membuat snapshot, ini bisa memakan waktu beberapa menit..."); }
            runSnapCmd({QStringLiteral("create")}, bCreate, bRestore, bDelete);
        });
        connect(bRestore, &QPushButton::clicked, this, [this, bCreate, bRestore, bDelete] {
            auto *cur = snapList ? snapList->currentItem() : nullptr;
            if (!cur) { if (snapLog) snapLog->append("Pilih dulu snapshot yang mau dipulihkan."); return; }
            const QString name = cur->data(Qt::UserRole).toString();
            const auto ans = QMessageBox::question(this, QStringLiteral("Pulihkan Snapshot"),
                QStringLiteral("Seluruh sistem akan dikembalikan ke keadaan snapshot ini. Aplikasi dan "
                               "pengaturan sistem yang berubah setelah snapshot dibuat akan hilang. "
                               "Berkas di folder rumahmu TIDAK berubah. Setelah pemulihan selesai, "
                               "mulai ulang komputer. Lanjutkan?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ans != QMessageBox::Yes) return;
            if (snapLog) { snapLog->clear(); snapLog->append("Memulihkan sistem dari snapshot " + name + " ..."); }
            runSnapCmd({QStringLiteral("restore"), name}, bCreate, bRestore, bDelete);
        });
        connect(bDelete, &QPushButton::clicked, this, [this, bCreate, bRestore, bDelete] {
            auto *cur = snapList ? snapList->currentItem() : nullptr;
            if (!cur) { if (snapLog) snapLog->append("Pilih dulu snapshot yang mau dihapus."); return; }
            const QString name = cur->data(Qt::UserRole).toString();
            const auto ans = QMessageBox::question(this, QStringLiteral("Hapus Snapshot"),
                QStringLiteral("Hapus snapshot ini selamanya? Ruang disknya kembali kosong, "
                               "dan titik pulih ini tidak bisa dipakai lagi."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ans != QMessageBox::Yes) return;
            runSnapCmd({QStringLiteral("delete"), name}, bCreate, bRestore, bDelete);
        });

        v->addStretch();
        return page;
    }

    // ---------------- Backup Beranda ----------------
    // Pasangan snapshot sistem: snapshot tidak pernah menyentuh /home,
    // halaman ini mencadangkan folder rumah pengguna ke tujuan pilihan
    // (flashdisk, disk lain, atau folder) sebagai set bertanggal di dalam
    // folder KizOS-Backup. Berjalan sebagai pengguna biasa, tanpa root.
    static QString bakQuote(const QString &s) {
        QString r = s;
        r.replace('\'', "'\\''");
        return "'" + r + "'";
    }

    QString bakRoot() {
        const QString dest = bakDest ? bakDest->text().trimmed() : QString();
        if (dest.isEmpty()) return QString();
        return dest + QStringLiteral("/KizOS-Backup");
    }

    void refreshBackups() {
        if (!bakList) return;
        bakList->clear();
        const QString root = bakRoot();
        QStringList names;
        if (!root.isEmpty())
            names = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &n : names) {
            QString label = n;
            QDateTime dt = QDateTime::fromString(n, QStringLiteral("yyyyMMdd-HHmmss"));
            if (dt.isValid()) label = dt.toString(QStringLiteral("'Backup' dd MMM yyyy, HH:mm"));
            const QString sz = runCapture(QStringLiteral("du"),
                {QStringLiteral("-sh"), root + "/" + n}).section('\t', 0, 0).trimmed();
            if (!sz.isEmpty()) label += QStringLiteral("  •  ") + sz;
            auto *it = new QListWidgetItem(label, bakList);
            it->setData(Qt::UserRole, n);
        }
        if (bakStatus) {
            const QString dest = bakDest ? bakDest->text().trimmed() : QString();
            if (dest.isEmpty())
                bakStatus->setText(QStringLiteral("Pilih dulu folder tujuan backup, misalnya flashdisk atau disk data."));
            else {
                QStorageInfo st(dest);
                const double freeGb = st.bytesAvailable() / 1073741824.0;
                bakStatus->setText(QString("%1 set backup di %2. Ruang kosong tujuan %3 GB.")
                                       .arg(names.size()).arg(root).arg(freeGb, 0, 'f', 1));
            }
        }
    }

    void runBakShell(const QString &script, QList<QPushButton *> btns) {
        if (bakBusy) return;
        bakBusy = true;
        for (auto *b : btns) if (b) b->setEnabled(false);
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::readyRead, this, [this, p] {
            if (bakLog) bakLog->append(QString::fromUtf8(p->readAll()).trimmed());
        });
        connect(p, &QProcess::finished, this, [this, p, btns](int code) {
            p->deleteLater();
            bakBusy = false;
            for (auto *b : btns) if (b) b->setEnabled(true);
            if (bakLog)
                bakLog->append(code == 0 ? QStringLiteral("Selesai.")
                                         : QStringLiteral("Berhenti dengan kode %1. Baca pesan di atas.").arg(code));
            refreshBackups();
        });
        p->start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), script});
    }

    QWidget *pageBackup() {
        auto *page = pageBase("Backup Beranda");
        auto *v = lay(page);
        auto *note = new QLabel("Snapshot sistem tidak mencadangkan berkas pribadimu. Halaman ini mencadangkan "
                                "folder rumahmu ke tempat yang kamu pilih, misalnya flashdisk atau disk lain. "
                                "Setiap backup disimpan sebagai set bertanggal, jadi backup lama tidak menimpa "
                                "backup baru, dan set mana pun bisa dipulihkan lagi ke folder rumah.");
        note->setObjectName("rowLabel");
        note->setWordWrap(true);
        v->addWidget(note);

        auto *destRow = new QHBoxLayout;
        bakDest = new QLineEdit;
        bakDest->setPlaceholderText("Folder tujuan, mis. /run/media/liveuser/FLASHDISK");
        bakDest->setText(QSettings(QStringLiteral("kizos"), QStringLiteral("settings"))
                             .value(QStringLiteral("backup/dest")).toString());
        auto *bPick = new QPushButton("Pilih Folder");
        destRow->addWidget(bakDest, 1);
        destRow->addWidget(bPick);
        v->addLayout(destRow);
        connect(bPick, &QPushButton::clicked, this, [this] {
            const QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Pilih Folder Tujuan Backup"),
                                                                bakDest->text());
            if (!d.isEmpty()) {
                bakDest->setText(d);
                QSettings(QStringLiteral("kizos"), QStringLiteral("settings"))
                    .setValue(QStringLiteral("backup/dest"), d);
                refreshBackups();
            }
        });
        connect(bakDest, &QLineEdit::editingFinished, this, [this] {
            QSettings(QStringLiteral("kizos"), QStringLiteral("settings"))
                .setValue(QStringLiteral("backup/dest"), bakDest->text().trimmed());
            refreshBackups();
        });

        struct FDef { const char *label; const char *dir; };
        const FDef defs[6] = {{"Dokumen", "Documents"}, {"Gambar", "Pictures"}, {"Video", "Videos"},
                              {"Musik", "Music"}, {"Unduhan", "Downloads"}, {"Desktop", "Desktop"}};
        auto *grid = new QGridLayout;
        const QString home = QDir::homePath();
        for (int i = 0; i < 6; i++) {
            const QString path = home + "/" + defs[i].dir;
            const QString sz = QDir(path).exists()
                ? runCapture(QStringLiteral("du"), {QStringLiteral("-sh"), path}).section('\t', 0, 0).trimmed()
                : QStringLiteral("tidak ada");
            bakFolders[i] = new QCheckBox(QString("%1 (%2)").arg(defs[i].label, sz));
            bakFolders[i]->setProperty("dirname", defs[i].dir);
            bakFolders[i]->setChecked(true);
            grid->addWidget(bakFolders[i], i / 3, i % 3);
        }
        v->addLayout(grid);

        bakStatus = new QLabel("Memuat status backup...");
        bakStatus->setObjectName("rowLabel");
        v->addWidget(bakStatus);

        auto *split = new QHBoxLayout;
        bakList = new QListWidget;
        bakList->setMinimumHeight(160);
        split->addWidget(bakList, 1);
        bakLog = new QTextEdit;
        bakLog->setReadOnly(true);
        bakLog->setPlaceholderText("Log backup dan pemulihan tampil di sini.");
        split->addWidget(bakLog, 1);
        v->addLayout(split);

        auto *bBackup = new QPushButton("Backup Sekarang");
        auto *bRestore = new QPushButton("Pulihkan Set Terpilih");
        auto *bDelete = new QPushButton("Hapus Set");
        auto *bRefresh = new QPushButton("Segarkan");
        auto *row = new QHBoxLayout;
        row->addWidget(bBackup); row->addWidget(bRestore); row->addWidget(bDelete); row->addWidget(bRefresh);
        row->addStretch();
        v->addLayout(row);
        const QList<QPushButton *> btns{bBackup, bRestore, bDelete};

        connect(bRefresh, &QPushButton::clicked, this, [this] { refreshBackups(); });
        connect(bBackup, &QPushButton::clicked, this, [this, btns] {
            const QString root = bakRoot();
            if (root.isEmpty()) { if (bakLog) bakLog->append("Isi dulu folder tujuan backup."); return; }
            QStringList picked;
            for (int i = 0; i < 6; i++)
                if (bakFolders[i] && bakFolders[i]->isChecked()) {
                    const QString dn = bakFolders[i]->property("dirname").toString();
                    if (QDir(QDir::homePath() + "/" + dn).exists()) picked += dn;
                }
            if (picked.isEmpty()) { if (bakLog) bakLog->append("Centang minimal satu folder untuk dicadangkan."); return; }
            const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
            const QString setDir = root + "/" + ts;
            QString script = QStringLiteral("mkdir -p ") + bakQuote(setDir) + QStringLiteral(" && ");
            QStringList parts;
            for (const QString &dn : picked)
                parts += QStringLiteral("rsync -a --exclude=.cache ") + bakQuote(QDir::homePath() + "/" + dn + "/") +
                         " " + bakQuote(setDir + "/" + dn + "/");
            script += parts.join(QStringLiteral(" && "));
            script += QStringLiteral(" && printf 'tanggal=%1\\nfolders=%2\\n' > ").arg(ts, picked.join(","))
                      + bakQuote(setDir + "/KIZOS-BACKUP-INFO");
            if (bakLog) { bakLog->clear(); bakLog->append("Membuat backup ke " + setDir + " ..."); }
            runBakShell(script, btns);
        });
        connect(bRestore, &QPushButton::clicked, this, [this, btns] {
            auto *cur = bakList ? bakList->currentItem() : nullptr;
            if (!cur) { if (bakLog) bakLog->append("Pilih dulu set backup yang mau dipulihkan."); return; }
            const QString root = bakRoot();
            if (root.isEmpty()) return;
            const QString setDir = root + "/" + cur->data(Qt::UserRole).toString();
            const auto ans = QMessageBox::question(this, QStringLiteral("Pulihkan Backup"),
                QStringLiteral("Isi set backup ini akan disalin kembali ke folder rumah dan menimpa berkas "
                               "dengan nama yang sama di sana. Berkas yang tidak ada di backup tidak dihapus. "
                               "Lanjutkan?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ans != QMessageBox::Yes) return;
            const QStringList subs = QDir(setDir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
            QStringList parts;
            for (const QString &dn : subs)
                parts += QStringLiteral("rsync -a ") + bakQuote(setDir + "/" + dn + "/") + " " +
                         bakQuote(QDir::homePath() + "/" + dn + "/");
            if (parts.isEmpty()) { if (bakLog) bakLog->append("Set ini kosong, tidak ada yang dipulihkan."); return; }
            if (bakLog) { bakLog->clear(); bakLog->append("Memulihkan dari " + setDir + " ..."); }
            runBakShell(parts.join(QStringLiteral(" && ")), btns);
        });
        connect(bDelete, &QPushButton::clicked, this, [this, btns] {
            auto *cur = bakList ? bakList->currentItem() : nullptr;
            if (!cur) { if (bakLog) bakLog->append("Pilih dulu set backup yang mau dihapus."); return; }
            const QString root = bakRoot();
            if (root.isEmpty()) return;
            const QString setDir = root + "/" + cur->data(Qt::UserRole).toString();
            const auto ans = QMessageBox::question(this, QStringLiteral("Hapus Set Backup"),
                QStringLiteral("Hapus set backup ini selamanya dari folder tujuan?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ans != QMessageBox::Yes) return;
            runBakShell(QStringLiteral("rm -rf ") + bakQuote(setDir), btns);
        });

        v->addStretch();
        return page;
    }

    // ---------------- Aplikasi Startup ----------------
    // Daftar gabungan autostart sistem (/etc/xdg/autostart) dan pengguna
    // (~/.config/autostart). Menonaktifkan menulis berkas penimpa di folder
    // pengguna dengan Hidden=true, cara standar XDG, tanpa menyentuh berkas
    // sistem. Mengaktifkan menghapus penimpa itu lagi.
    struct StartInfo {
        QString base, name, comment, path;
        bool enabled = true, noDisplay = false, userFile = false;
    };

    static QMap<QString, QString> parseDesktopEntry(const QString &path) {
        QMap<QString, QString> kv;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return kv;
        const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
        bool inEntry = false;
        for (const QString &ln : lines) {
            const QString t = ln.trimmed();
            if (t.startsWith('[')) { inEntry = (t == QStringLiteral("[Desktop Entry]")); continue; }
            if (!inEntry) continue;
            const int eq = t.indexOf('=');
            if (eq > 0) kv.insert(t.left(eq).trimmed(), t.mid(eq + 1).trimmed());
        }
        return kv;
    }

    static void setDesktopKey(const QString &path, const QString &key, const QString &value) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
        QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
        f.close();
        bool inEntry = false, done = false;
        for (int i = 0; i < lines.size(); i++) {
            const QString t = lines.at(i).trimmed();
            if (t.startsWith('[')) {
                if (inEntry && !done && !value.isEmpty()) {
                    lines.insert(i, key + "=" + value);
                    done = true;
                }
                inEntry = (t == QStringLiteral("[Desktop Entry]"));
                continue;
            }
            if (inEntry && t.startsWith(key + "=")) {
                if (value.isEmpty()) { lines.removeAt(i); i--; }
                else lines[i] = key + "=" + value;
                done = true;
            }
        }
        if (!done && !value.isEmpty()) {
            const int idx = lines.indexOf(QStringLiteral("[Desktop Entry]"));
            if (idx >= 0) lines.insert(idx + 1, key + "=" + value);
        }
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            f.write(lines.join('\n').toUtf8());
            f.close();
        }
    }

    QList<StartInfo> scanStartup() {
        QMap<QString, StartInfo> byBase;
        const QString userDir = home("/.config/autostart");
        const QStringList dirs{QStringLiteral("/etc/xdg/autostart"), userDir};
        for (const QString &dir : dirs) {
            const QStringList files = QDir(dir).entryList({QStringLiteral("*.desktop")}, QDir::Files, QDir::Name);
            for (const QString &fn : files) {
                const QString path = dir + "/" + fn;
                const auto kv = parseDesktopEntry(path);
                StartInfo si;
                si.base = fn;
                si.name = kv.value(QStringLiteral("Name"), fn);
                si.comment = kv.value(QStringLiteral("Comment"));
                si.path = path;
                si.userFile = (dir == userDir);
                si.noDisplay = kv.value(QStringLiteral("NoDisplay")) == QStringLiteral("true");
                si.enabled = kv.value(QStringLiteral("Hidden")) != QStringLiteral("true") &&
                             kv.value(QStringLiteral("X-GNOME-Autostart-enabled")) != QStringLiteral("false");
                byBase.insert(fn, si);
            }
        }
        QList<StartInfo> out;
        for (const auto &si : byBase)
            if (!si.noDisplay) out += si;
        std::sort(out.begin(), out.end(), [](const StartInfo &a, const StartInfo &b) {
            return a.name.localeAwareCompare(b.name) < 0;
        });
        return out;
    }

    void setStartupEnabled(const StartInfo &si, bool on) {
        const QString userFile = home("/.config/autostart/") + si.base;
        if (on) {
            if (QFile::exists(userFile)) {
                setDesktopKey(userFile, QStringLiteral("Hidden"), QString());
                setDesktopKey(userFile, QStringLiteral("X-GNOME-Autostart-enabled"), QStringLiteral("true"));
            } else if (!si.enabled) {
                QDir().mkpath(home("/.config/autostart"));
                QFile::copy(si.path, userFile);
                setDesktopKey(userFile, QStringLiteral("Hidden"), QString());
                setDesktopKey(userFile, QStringLiteral("X-GNOME-Autostart-enabled"), QStringLiteral("true"));
            }
        } else {
            if (!QFile::exists(userFile)) {
                QDir().mkpath(home("/.config/autostart"));
                QFile::copy(si.path, userFile);
            }
            setDesktopKey(userFile, QStringLiteral("Hidden"), QStringLiteral("true"));
        }
    }

    void refreshStartup() {
        if (!startList) return;
        startList->clear();
        const auto entries = scanStartup();
        int onCount = 0;
        for (const auto &si : entries) {
            if (si.enabled) onCount++;
            auto *it = new QListWidgetItem(startList);
            auto *rowW = new QWidget;
            auto *h = new QHBoxLayout(rowW);
            h->setContentsMargins(10, 6, 10, 6);
            auto *tx = new QVBoxLayout;
            auto *nm = new QLabel(si.name);
            nm->setStyleSheet("font-weight:bold;background:transparent");
            auto *cm = new QLabel(si.comment.isEmpty()
                ? (si.userFile ? QStringLiteral("Pengaturan pengguna") : QStringLiteral("Bawaan sistem"))
                : si.comment);
            cm->setStyleSheet("color:#6e6e73;font-size:11px;background:transparent");
            cm->setWordWrap(true);
            tx->addWidget(nm);
            tx->addWidget(cm);
            h->addLayout(tx, 1);
            auto *sw = new Switch;
            {
                const QSignalBlocker blk(sw);
                sw->setChecked(si.enabled);
            }
            h->addWidget(sw);
            it->setSizeHint(rowW->sizeHint());
            startList->setItemWidget(it, rowW);
            const StartInfo cap = si;
            connect(sw, &QAbstractButton::toggled, this, [this, cap](bool on) {
                setStartupEnabled(cap, on);
                if (startStatus)
                    startStatus->setText(QStringLiteral("Perubahan berlaku mulai login berikutnya."));
            });
        }
        if (startStatus)
            startStatus->setText(QString("%1 aplikasi mulai otomatis, %2 aktif.")
                                     .arg(entries.size()).arg(onCount));
    }

    QWidget *pageStartup() {
        auto *page = pageBase("Aplikasi Startup");
        auto *v = lay(page);
        auto *note = new QLabel("Aplikasi ini jalan sendiri setiap kamu login. Matikan yang tidak perlu "
                                "supaya login terasa lebih ringan. Perubahan ditulis sebagai pengaturan "
                                "pengguna, berkas sistem tidak pernah diubah.");
        note->setObjectName("rowLabel");
        note->setWordWrap(true);
        v->addWidget(note);
        startList = new QListWidget;
        startList->setMinimumHeight(300);
        v->addWidget(startList);
        startStatus = new QLabel("Memuat daftar startup...");
        startStatus->setObjectName("rowLabel");
        v->addWidget(startStatus);
        auto *row = new QHBoxLayout;
        auto *bAdd = new QPushButton("Tambah Aplikasi...");
        auto *bRef = new QPushButton("Segarkan");
        row->addWidget(bAdd);
        row->addWidget(bRef);
        row->addStretch();
        v->addLayout(row);
        connect(bRef, &QPushButton::clicked, this, [this] { refreshStartup(); });
        connect(bAdd, &QPushButton::clicked, this, [this] {
            const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Pilih Aplikasi untuk Startup"),
                QStringLiteral("/usr/share/applications"), QStringLiteral("Aplikasi (*.desktop)"));
            if (f.isEmpty()) return;
            const QString dest = home("/.config/autostart/") + QFileInfo(f).fileName();
            QDir().mkpath(home("/.config/autostart"));
            QFile::remove(dest);
            if (QFile::copy(f, dest)) {
                setDesktopKey(dest, QStringLiteral("Hidden"), QString());
                setDesktopKey(dest, QStringLiteral("X-GNOME-Autostart-enabled"), QStringLiteral("true"));
            }
            refreshStartup();
        });
        v->addStretch();
        return page;
    }

    // ---------------- Layar dan Night Light ----------------
    // Kecerahan memakai brightnessctl bila ada (laptop asli), cadangan
    // xrandr --brightness untuk mesin tanpa backlight. Night Light memakai
    // gamma xrandr lewat helper kizos-nightlight; jadwalnya diperiksa
    // timer systemd pengguna tiap menit.
    QString primaryOutput() {
        const QString out = runCapture(QStringLiteral("xrandr"), {});
        for (const QString &ln : out.split('\n'))
            if (ln.contains(QStringLiteral(" connected")))
                return ln.section(' ', 0, 0);
        return QString();
    }

    QMap<QString, QString> nightlightConf() {
        QMap<QString, QString> kv;
        QFile f(home("/.config/kizos/nightlight.conf"));
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const QString &ln : QString::fromUtf8(f.readAll()).split('\n')) {
                const int eq = ln.indexOf('=');
                if (eq > 0) kv.insert(ln.left(eq).trimmed(), ln.mid(eq + 1).trimmed());
            }
        }
        return kv;
    }

    void saveNightlight() {
        QDir().mkpath(home("/.config/kizos"));
        QFile f(home("/.config/kizos/nightlight.conf"));
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QString s;
            s += QStringLiteral("enabled=") + (nlOn->isChecked() ? '1' : '0') + '\n';
            s += QStringLiteral("warmth=") + QString::number(nlWarm->value()) + '\n';
            s += QStringLiteral("sched=") + (nlSched->isChecked() ? '1' : '0') + '\n';
            s += QStringLiteral("from=") + nlFrom->time().toString(QStringLiteral("HH:mm")) + '\n';
            s += QStringLiteral("to=") + nlTo->time().toString(QStringLiteral("HH:mm")) + '\n';
            f.write(s.toUtf8());
            f.close();
        }
        if (nlSched->isChecked()) {
            run(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("enable"),
                QStringLiteral("--now"), QStringLiteral("kizos-nightlight.timer")});
            run(QStringLiteral("/usr/local/bin/kizos-nightlight"), {QStringLiteral("tick")});
        } else {
            run(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("disable"),
                QStringLiteral("--now"), QStringLiteral("kizos-nightlight.timer")});
            run(QStringLiteral("/usr/local/bin/kizos-nightlight"), {QStringLiteral("apply")});
        }
        if (layStatus) layStatus->setText(QStringLiteral("Pengaturan cahaya malam diterapkan."));
    }

    void applyBrightness(int pct) {
        QSettings st(QStringLiteral("kizos"), QStringLiteral("settings"));
        st.setValue(QStringLiteral("layar/brightness"), pct);
        if (!QStandardPaths::findExecutable(QStringLiteral("brightnessctl")).isEmpty()) {
            run(QStringLiteral("brightnessctl"), {QStringLiteral("set"), QString("%1%").arg(pct)});
        } else {
            const QString o = primaryOutput();
            if (!o.isEmpty())
                run(QStringLiteral("xrandr"), {QStringLiteral("--output"), o, QStringLiteral("--brightness"),
                    QString::number(pct / 100.0, 'f', 2)});
        }
    }

    QWidget *pageLayar() {
        auto *page = pageBase("Layar");
        auto *v = lay(page);
        const auto conf = nightlightConf();
        QSettings st(QStringLiteral("kizos"), QStringLiteral("settings"));

        auto *g1 = group("Kecerahan", v);
        auto *h1 = new QHBoxLayout;
        brightSlider = new QSlider(Qt::Horizontal);
        brightSlider->setRange(20, 100);
        brightSlider->setValue(st.value(QStringLiteral("layar/brightness"), 100).toInt());
        brightVal = new QLabel(QString("%1%").arg(brightSlider->value()));
        brightVal->setMinimumWidth(42);
        h1->addWidget(brightSlider, 1);
        h1->addWidget(brightVal);
        rowsOf(g1)->addLayout(h1);
        connect(brightSlider, &QSlider::valueChanged, this, [this](int val) {
            if (brightVal) brightVal->setText(QString("%1%").arg(val));
            applyBrightness(val);
        });

        auto *g2 = group("Resolusi", v);
        auto *h2 = new QHBoxLayout;
        resCombo = new QComboBox;
        const QString prim = primaryOutput();
        if (!prim.isEmpty()) {
            const QString out = runCapture(QStringLiteral("xrandr"), {});
            bool inPrim = false;
            for (const QString &ln : out.split('\n')) {
                if (ln.startsWith(prim + QStringLiteral(" "))) { inPrim = true; continue; }
                if (inPrim) {
                    if (!ln.startsWith(' ') && !ln.startsWith('\t')) break;
                    const QString mode = ln.trimmed().section(' ', 0, 0);
                    if (mode.contains('x') && resCombo->findText(mode) < 0) {
                        resCombo->addItem(mode);
                        if (ln.contains('*')) resCombo->setCurrentText(mode);
                    }
                }
            }
        }
        auto *bRes = new QPushButton("Terapkan");
        h2->addWidget(resCombo, 1);
        h2->addWidget(bRes);
        rowsOf(g2)->addLayout(h2);
        connect(bRes, &QPushButton::clicked, this, [this, prim] {
            if (prim.isEmpty() || resCombo->currentText().isEmpty()) return;
            run(QStringLiteral("xrandr"), {QStringLiteral("--output"), prim, QStringLiteral("--mode"),
                resCombo->currentText()});
            if (layStatus) layStatus->setText(QStringLiteral("Resolusi diubah ke ") + resCombo->currentText() + ".");
        });

        auto *g3 = group("Night Light", v);
        auto *r1 = new QHBoxLayout;
        auto *l1 = new QLabel("Kurangi cahaya biru agar mata tidak cepat lelah");
        l1->setObjectName("rowLabel");
        nlOn = new Switch;
        nlOn->setChecked(conf.value(QStringLiteral("enabled")) == QStringLiteral("1"));
        r1->addWidget(l1);
        r1->addStretch();
        r1->addWidget(nlOn);
        rowsOf(g3)->addLayout(r1);
        auto *r2 = new QHBoxLayout;
        auto *l2 = new QLabel("Kehangatan");
        l2->setObjectName("rowLabel");
        nlWarm = new QSlider(Qt::Horizontal);
        nlWarm->setRange(0, 100);
        nlWarm->setValue(conf.value(QStringLiteral("warmth"), QStringLiteral("60")).toInt());
        nlWarmVal = new QLabel(QString("%1%").arg(nlWarm->value()));
        nlWarmVal->setMinimumWidth(42);
        r2->addWidget(l2);
        r2->addWidget(nlWarm, 1);
        r2->addWidget(nlWarmVal);
        rowsOf(g3)->addLayout(r2);
        auto *r3 = new QHBoxLayout;
        auto *l3 = new QLabel("Jadwal otomatis");
        l3->setObjectName("rowLabel");
        nlSched = new Switch;
        nlSched->setChecked(conf.value(QStringLiteral("sched")) == QStringLiteral("1"));
        r3->addWidget(l3);
        r3->addStretch();
        r3->addWidget(nlSched);
        rowsOf(g3)->addLayout(r3);
        auto *r4 = new QHBoxLayout;
        auto *l4 = new QLabel("Menyala pukul");
        l4->setObjectName("rowLabel");
        nlFrom = new QTimeEdit(QTime::fromString(conf.value(QStringLiteral("from"), QStringLiteral("19:00")), QStringLiteral("HH:mm")));
        nlTo = new QTimeEdit(QTime::fromString(conf.value(QStringLiteral("to"), QStringLiteral("06:00")), QStringLiteral("HH:mm")));
        auto *l5 = new QLabel("sampai");
        l5->setObjectName("rowLabel");
        r4->addWidget(l4);
        r4->addWidget(nlFrom);
        r4->addWidget(l5);
        r4->addWidget(nlTo);
        r4->addStretch();
        rowsOf(g3)->addLayout(r4);
        connect(nlOn, &QAbstractButton::toggled, this, [this] { saveNightlight(); });
        connect(nlWarm, &QSlider::valueChanged, this, [this](int val) {
            if (nlWarmVal) nlWarmVal->setText(QString("%1%").arg(val));
            saveNightlight();
        });
        connect(nlSched, &QAbstractButton::toggled, this, [this] { saveNightlight(); });
        connect(nlFrom, &QTimeEdit::timeChanged, this, [this] { saveNightlight(); });
        connect(nlTo, &QTimeEdit::timeChanged, this, [this] { saveNightlight(); });

        layStatus = new QLabel(prim.isEmpty()
            ? QStringLiteral("Layar tidak terdeteksi lewat xrandr.")
            : QStringLiteral("Layar aktif: ") + prim + ".");
        layStatus->setObjectName("rowLabel");
        v->addWidget(layStatus);
        v->addStretch();
        return page;
    }

    // ---------------- Baterai dan Daya ----------------
    static QString sysRead(const QString &path) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return QString();
        return QString::fromUtf8(f.readAll()).trimmed();
    }

    void refreshBattery() {
        if (!batInfo) return;
        const QStringList bats = QDir(QStringLiteral("/sys/class/power_supply"))
            .entryList({QStringLiteral("BAT*")}, QDir::Dirs, QDir::Name);
        batPath = bats.isEmpty() ? QString() : QStringLiteral("/sys/class/power_supply/") + bats.first();
        if (batPath.isEmpty()) {
            batInfo->setText(QStringLiteral("Tidak ada baterai terdeteksi pada perangkat ini. "
                                            "Di laptop, halaman ini menampilkan isi, status, dan kesehatan baterai."));
        } else {
            const int cap = sysRead(batPath + "/capacity").toInt();
            const QString status = sysRead(batPath + "/status");
            const double full = sysRead(batPath + "/charge_full").toDouble();
            const double design = sysRead(batPath + "/charge_full_design").toDouble();
            const QString cycles = sysRead(batPath + "/cycle_count");
            QString txt = QString("Isi baterai %1%, status %2.").arg(cap).arg(status.isEmpty() ? "-" : status);
            if (full > 0 && design > 0)
                txt += QString(" Kesehatan baterai %1%.").arg(full / design * 100.0, 0, 'f', 0);
            if (!cycles.isEmpty() && cycles != QStringLiteral("0"))
                txt += QString(" Siklus pengisian tercatat %1 kali.").arg(cycles);
            const double eNow = sysRead(batPath + "/energy_now").toDouble();
            const double pNow = sysRead(batPath + "/power_now").toDouble();
            if (status == QStringLiteral("Discharging") && eNow > 0 && pNow > 0) {
                const double h = eNow / pNow;
                txt += QString(" Perkiraan sisa waktu %1 jam %2 menit.")
                           .arg(int(h)).arg(int((h - int(h)) * 60));
            }
            batInfo->setText(txt);
        }
        bool acOn = false, acAny = false;
        for (const QString &d : QDir(QStringLiteral("/sys/class/power_supply")).entryList(QDir::Dirs)) {
            if (d.startsWith(QStringLiteral("AC")) || d.startsWith(QStringLiteral("ADP"))) {
                acAny = true;
                if (sysRead(QStringLiteral("/sys/class/power_supply/") + d + "/online") == QStringLiteral("1")) acOn = true;
            }
        }
        if (acInfo)
            acInfo->setText(!acAny ? QStringLiteral("Adaptor tidak terdeteksi.")
                                   : (acOn ? QStringLiteral("Adaptor terhubung, daya dari listrik.")
                                           : QStringLiteral("Adaptor tidak terhubung, daya dari baterai.")));
        const bool hasThr = !batPath.isEmpty() &&
            QFile::exists(batPath + "/charge_control_end_threshold");
        if (thrInfo)
            thrInfo->setText(hasThr
                ? QStringLiteral("Batas isi berhenti di %1%. Geser lalu tekan Terapkan untuk mengubahnya.")
                      .arg(sysRead(batPath + "/charge_control_end_threshold"))
                : QStringLiteral("Perangkat ini tidak mendukung batas pengisian, jadi baterai selalu diisi sampai penuh."));
        if (thrSlider) {
            const QSignalBlocker blk(thrSlider);
            thrSlider->setEnabled(hasThr);
            const int cur = hasThr ? sysRead(batPath + "/charge_control_end_threshold").toInt() : 100;
            thrSlider->setValue(cur > 0 ? cur : 100);
            if (thrVal) thrVal->setText(QString("%1%").arg(thrSlider->value()));
        }
    }

    QWidget *pageBaterai() {
        auto *page = pageBase("Baterai dan Daya");
        auto *v = lay(page);
        auto *g1 = group("Baterai", v);
        batInfo = new QLabel("Memuat info baterai...");
        batInfo->setObjectName("rowLabel");
        batInfo->setWordWrap(true);
        rowsOf(g1)->addWidget(batInfo);
        acInfo = new QLabel;
        acInfo->setObjectName("rowLabel");
        acInfo->setWordWrap(true);
        rowsOf(g1)->addWidget(acInfo);

        auto *g2 = group("Batas Pengisian", v);
        auto *note2 = new QLabel("Menghentikan pengisian sebelum penuh, misalnya di 80%, membuat baterai "
                                 "lebih awet untuk laptop yang sering menancap adaptor.");
        note2->setObjectName("rowLabel");
        note2->setWordWrap(true);
        rowsOf(g2)->addWidget(note2);
        auto *h2 = new QHBoxLayout;
        thrSlider = new QSlider(Qt::Horizontal);
        thrSlider->setRange(50, 100);
        thrSlider->setValue(100);
        thrVal = new QLabel("100%");
        thrVal->setMinimumWidth(42);
        auto *bThr = new QPushButton("Terapkan");
        h2->addWidget(thrSlider, 1);
        h2->addWidget(thrVal);
        h2->addWidget(bThr);
        rowsOf(g2)->addLayout(h2);
        thrInfo = new QLabel;
        thrInfo->setObjectName("rowLabel");
        thrInfo->setWordWrap(true);
        rowsOf(g2)->addWidget(thrInfo);
        connect(thrSlider, &QSlider::valueChanged, this, [this](int val) {
            if (thrVal) thrVal->setText(QString("%1%").arg(val));
        });
        connect(bThr, &QPushButton::clicked, this, [this] {
            if (batPath.isEmpty()) return;
            const QString script = QString("printf %1 > %2/charge_control_end_threshold")
                                       .arg(thrSlider->value()).arg(batPath);
            run(QStringLiteral("pkexec"), {QStringLiteral("/bin/sh"), QStringLiteral("-c"), script});
            refreshBattery();
        });

        auto *g3 = group("Layar Mati Otomatis", v);
        auto *h3 = new QHBoxLayout;
        auto *l3 = new QLabel("Matikan layar setelah tidak dipakai");
        l3->setObjectName("rowLabel");
        scrTimeout = new QComboBox;
        scrTimeout->addItem(QStringLiteral("5 menit"), 300);
        scrTimeout->addItem(QStringLiteral("10 menit"), 600);
        scrTimeout->addItem(QStringLiteral("15 menit"), 900);
        scrTimeout->addItem(QStringLiteral("30 menit"), 1800);
        scrTimeout->addItem(QStringLiteral("Tidak pernah"), 0);
        QSettings st(QStringLiteral("kizos"), QStringLiteral("settings"));
        const int saved = st.value(QStringLiteral("daya/screenTimeout"), 600).toInt();
        const int idx = scrTimeout->findData(saved);
        scrTimeout->setCurrentIndex(idx >= 0 ? idx : 1);
        h3->addWidget(l3);
        h3->addStretch();
        h3->addWidget(scrTimeout);
        rowsOf(g3)->addLayout(h3);
        connect(scrTimeout, &QComboBox::currentIndexChanged, this, [this](int i) {
            const int sec = scrTimeout->itemData(i).toInt();
            QSettings st2(QStringLiteral("kizos"), QStringLiteral("settings"));
            st2.setValue(QStringLiteral("daya/screenTimeout"), sec);
            const QString cmd = sec > 0
                ? QString("xset s %1; xset dpms %1 %1 %1").arg(sec)
                : QStringLiteral("xset s off; xset -dpms");
            run(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), cmd});
            QDir().mkpath(home("/.config/autostart"));
            QFile f(home("/.config/autostart/kizos-power.desktop"));
            if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
                f.write(QString("[Desktop Entry]\nType=Application\nName=KizOS Daya\n"
                                "Exec=sh -c \"%1\"\nHidden=false\nX-GNOME-Autostart-enabled=true\n")
                            .arg(cmd).toUtf8());
                f.close();
            }
        });
        v->addStretch();
        return page;
    }

    // ---------------- Pintasan Keyboard ----------------
    // Tujuh pintasan KizOS dibaca dari rc.xml Openbox efektif dan ditulis
    // ke rc.xml pengguna (~/.config/openbox/rc.xml), lalu openbox
    // --reconfigure. Mengubah di sini langsung berlaku, tanpa login ulang.
    QList<QStringList> keyDefList() {
        return {
            {QStringLiteral("Spotlight (pencarian)"), QStringLiteral("kizos-spot"), QStringLiteral("W-s")},
            {QStringLiteral("Pusat Kontrol"), QStringLiteral("kizos-cc"), QStringLiteral("W-c")},
            {QStringLiteral("Clipboard"), QStringLiteral("kizos-clip"), QStringLiteral("W-v")},
            {QStringLiteral("Screenshot"), QStringLiteral("kizos-shot"), QStringLiteral("Print")},
            {QStringLiteral("Pusat Notifikasi"), QStringLiteral("kizos-notif --toggle"), QStringLiteral("W-n")},
            {QStringLiteral("Launchpad"), QStringLiteral("kizos-launch"), QStringLiteral("W-a")},
            {QStringLiteral("Perekam Layar"), QStringLiteral("kizos-rec"), QStringLiteral("W-S-r")},
        };
    }

    QString rcEffectivePath() {
        const QString user = home("/.config/openbox/rc.xml");
        if (QFile::exists(user)) return user;
        if (QFile::exists(QStringLiteral("/etc/skel/.config/openbox/rc.xml")))
            return QStringLiteral("/etc/skel/.config/openbox/rc.xml");
        return QStringLiteral("/etc/xdg/openbox/rc.xml");
    }

    QString currentKey(const QString &command) {
        QFile f(rcEffectivePath());
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return QString();
        const QString content = QString::fromUtf8(f.readAll());
        QRegularExpression re(QStringLiteral("<keybind key=\"([^\"]+)\"[^>]*>\\s*<action name=\"Execute\"><command>")
                              + QRegularExpression::escape(command) + QStringLiteral("</command>"));
        const auto m = re.match(content);
        return m.hasMatch() ? m.captured(1) : QString();
    }

    static QString prettyKey(const QString &ob) {
        if (ob.isEmpty()) return QStringLiteral("(tidak diatur)");
        const QStringList parts = ob.split('-');
        QStringList out;
        for (int i = 0; i + 1 < parts.size(); i++) {
            const QString m = parts.at(i);
            out += (m == QStringLiteral("W") ? QStringLiteral("Win")
                  : m == QStringLiteral("C") ? QStringLiteral("Ctrl")
                  : m == QStringLiteral("A") ? QStringLiteral("Alt")
                  : m == QStringLiteral("S") ? QStringLiteral("Shift") : m);
        }
        QString key = parts.last();
        if (key == QStringLiteral("Print")) key = QStringLiteral("Print Screen");
        else if (key == QStringLiteral("space")) key = QStringLiteral("Spasi");
        else if (key.size() == 1) key = key.toUpper();
        out += key;
        return out.join(QStringLiteral(" + "));
    }

    static QString seqToOpenbox(const QKeySequence &seq) {
        if (seq.isEmpty()) return QString();
        const QString s = seq.toString(QKeySequence::NativeText);
        const QStringList parts = s.split('+');
        QStringList mods;
        bool shift = false;
        for (int i = 0; i + 1 < parts.size(); i++) {
            const QString m = parts.at(i);
            if (m == QStringLiteral("Meta")) mods << QStringLiteral("W");
            else if (m == QStringLiteral("Ctrl")) mods << QStringLiteral("C");
            else if (m == QStringLiteral("Alt")) mods << QStringLiteral("A");
            else if (m == QStringLiteral("Shift")) shift = true;
        }
        if (shift) mods << QStringLiteral("S");
        QString key = parts.last();
        if (key.size() == 1) key = shift ? key.toUpper() : key.toLower();
        else if (key == QStringLiteral("Space")) key = QStringLiteral("space");
        else if (key == QStringLiteral("Esc")) key = QStringLiteral("Escape");
        else if (key == QStringLiteral("Enter")) key = QStringLiteral("Return");
        return mods.isEmpty() ? key : mods.join('-') + '-' + key;
    }

    bool writeKeybind(const QString &command, const QString &newKey) {
        const QString userRc = home("/.config/openbox/rc.xml");
        if (!QFile::exists(userRc)) {
            QDir().mkpath(home("/.config/openbox"));
            QFile::copy(rcEffectivePath(), userRc);
        }
        QFile f(userRc);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        QString content = QString::fromUtf8(f.readAll());
        f.close();
        QRegularExpression re(QStringLiteral("<keybind key=\"([^\"]+)\"[^>]*>\\s*<action name=\"Execute\"><command>")
                              + QRegularExpression::escape(command) + QStringLiteral("</command>"));
        const auto m = re.match(content);
        if (!m.hasMatch()) return false;
        content.replace(m.capturedStart(1), m.capturedLength(1), newKey);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
        f.write(content.toUtf8());
        f.close();
        run(QStringLiteral("openbox"), {QStringLiteral("--reconfigure")});
        return true;
    }

    void refreshKeys() {
        const auto defs = keyDefList();
        for (int i = 0; i < defs.size() && i < keyLabels.size(); i++)
            if (keyLabels.at(i)) keyLabels.at(i)->setText(prettyKey(currentKey(defs.at(i).at(1))));
        refreshCustom();
    }

    // ---- Pintasan custom: blok terkelola di rc.xml pengguna ----
    // Semua pintasan buatan pengguna hidup di antara penanda
    // KIZOS-CUSTOM-BEGIN dan KIZOS-CUSTOM-END di dalam <keyboard>.
    // Blok ditulis ulang utuh setiap ada perubahan, keybind lain di
    // rc.xml tidak pernah disentuh. Nama disimpan sebagai komentar
    // KZNAMA tepat sebelum keybind-nya.
    static QString xmlEsc(const QString &s) {
        QString r = s;
        r.replace('&', QStringLiteral("&amp;"));
        r.replace('<', QStringLiteral("&lt;"));
        r.replace('>', QStringLiteral("&gt;"));
        return r;
    }

    static QString xmlUnesc(const QString &s) {
        QString r = s;
        r.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
        r.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
        r.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
        r.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
        return r;
    }

    void loadCustom() {
        custDefs.clear();
        QFile f(rcEffectivePath());
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
        const QString content = QString::fromUtf8(f.readAll());
        QRegularExpression reBlock(QStringLiteral("<!--KIZOS-CUSTOM-BEGIN-->(.*)<!--KIZOS-CUSTOM-END-->"),
                                   QRegularExpression::DotMatchesEverythingOption);
        const auto mb = reBlock.match(content);
        if (!mb.hasMatch()) return;
        const QString block = mb.captured(1);
        QRegularExpression re(QStringLiteral("<!--KZNAMA:(.*?)-->\\s*<keybind key=\"([^\"]+)\"[^>]*>\\s*<action name=\"Execute\"><command>(.*?)</command>"));
        auto it = re.globalMatch(block);
        while (it.hasNext()) {
            const auto m = it.next();
            custDefs += QStringList{m.captured(1), m.captured(2), xmlUnesc(m.captured(3))};
        }
    }

    bool writeCustom() {
        const QString userRc = home("/.config/openbox/rc.xml");
        if (!QFile::exists(userRc)) {
            QDir().mkpath(home("/.config/openbox"));
            QFile::copy(rcEffectivePath(), userRc);
        }
        QFile f(userRc);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        QString content = QString::fromUtf8(f.readAll());
        f.close();
        QString block = QStringLiteral("<!--KIZOS-CUSTOM-BEGIN-->\n");
        for (const auto &d : custDefs) {
            QString nm = d.at(0);
            nm.remove('<').remove('>');
            nm.replace(QStringLiteral("--"), QStringLiteral("-"));
            block += QStringLiteral("<!--KZNAMA:") + nm + QStringLiteral("-->\n");
            block += QStringLiteral("<keybind key=\"") + d.at(1)
                   + QStringLiteral("\"><action name=\"Execute\"><command>")
                   + xmlEsc(d.at(2)) + QStringLiteral("</command></action></keybind>\n");
        }
        block += QStringLiteral("<!--KIZOS-CUSTOM-END-->");
        QRegularExpression reBlock(QStringLiteral("<!--KIZOS-CUSTOM-BEGIN-->.*<!--KIZOS-CUSTOM-END-->"),
                                   QRegularExpression::DotMatchesEverythingOption);
        if (reBlock.match(content).hasMatch())
            content.replace(reBlock, block);
        else
            content.replace(QStringLiteral("</keyboard>"), block + QStringLiteral("\n</keyboard>"));
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
        f.write(content.toUtf8());
        f.close();
        run(QStringLiteral("openbox"), {QStringLiteral("--reconfigure")});
        return true;
    }

    void refreshCustom() {
        if (!custList) return;
        loadCustom();
        custList->clear();
        if (custDefs.isEmpty()) {
            auto *it = new QListWidgetItem(QStringLiteral("Belum ada pintasan buatanmu. Tekan Tambah Pintasan untuk membuat yang pertama."));
            it->setFlags(Qt::NoItemFlags);
            custList->addItem(it);
            return;
        }
        for (int i = 0; i < custDefs.size(); i++) {
            const auto d = custDefs.at(i);
            auto *it = new QListWidgetItem(custList);
            it->setSizeHint(QSize(0, 50));
            auto *w = new QWidget;
            auto *h = new QHBoxLayout(w);
            h->setContentsMargins(10, 4, 10, 4);
            auto *col = new QVBoxLayout;
            auto *nm = new QLabel(d.at(0));
            nm->setStyleSheet("font-weight:bold;background:transparent");
            auto *cm = new QLabel(d.at(2));
            cm->setObjectName("rowSub");
            col->addWidget(nm);
            col->addWidget(cm);
            auto *val = new QLabel(prettyKey(d.at(1)));
            val->setStyleSheet("font-weight:bold;background:transparent");
            auto *bE = new QPushButton("Ubah");
            auto *bD = new QPushButton("Hapus");
            h->addLayout(col);
            h->addStretch();
            h->addWidget(val);
            h->addWidget(bE);
            h->addWidget(bD);
            custList->setItemWidget(it, w);
            connect(bE, &QPushButton::clicked, this, [this, i] { customDialog(i); });
            connect(bD, &QPushButton::clicked, this, [this, i] {
                const auto ans = QMessageBox::question(this, QStringLiteral("Hapus Pintasan"),
                    QStringLiteral("Hapus pintasan \"%1\"?").arg(custDefs.value(i).value(0)),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
                if (ans != QMessageBox::Yes) return;
                custDefs.removeAt(i);
                writeCustom();
                refreshCustom();
            });
        }
    }

    void customDialog(int idx) {
        QDialog dlg(this);
        dlg.setWindowTitle(idx < 0 ? QStringLiteral("Pintasan Baru") : QStringLiteral("Ubah Pintasan"));
        auto *dv = new QVBoxLayout(&dlg);
        dv->addWidget(new QLabel(QStringLiteral("Nama pintasan:")));
        auto *eName = new QLineEdit(idx < 0 ? QString() : custDefs.at(idx).at(0), &dlg);
        eName->setPlaceholderText(QStringLiteral("mis. Terminal Cepat"));
        dv->addWidget(eName);
        dv->addWidget(new QLabel(QStringLiteral("Perintah yang dijalankan:")));
        auto *eCmd = new QLineEdit(idx < 0 ? QString() : custDefs.at(idx).at(2), &dlg);
        eCmd->setPlaceholderText(QStringLiteral("mis. qterminal, brave, pcmanfm-qt"));
        dv->addWidget(eCmd);
        dv->addWidget(new QLabel(idx < 0
            ? QStringLiteral("Klik kotak ini, lalu tekan kombinasi tombolnya:")
            : QStringLiteral("Klik kotak ini dan tekan kombinasi baru, atau biarkan kosong untuk mempertahankan yang lama:")));
        auto *eKey = new QKeySequenceEdit(&dlg);
        dv->addWidget(eKey);
        auto *rowB = new QHBoxLayout;
        auto *ok = new QPushButton(QStringLiteral("Simpan"));
        auto *no = new QPushButton(QStringLiteral("Batal"));
        rowB->addStretch();
        rowB->addWidget(no);
        rowB->addWidget(ok);
        dv->addLayout(rowB);
        connect(ok, &QPushButton::clicked, &dlg, &QDialog::accept);
        connect(no, &QPushButton::clicked, &dlg, &QDialog::reject);
        if (dlg.exec() != QDialog::Accepted) return;
        const QString name = eName->text().trimmed();
        const QString cmd = eCmd->text().trimmed();
        QString key = seqToOpenbox(eKey->keySequence());
        if (key.isEmpty() && idx >= 0) key = custDefs.at(idx).at(1);
        if (name.isEmpty() || cmd.isEmpty() || key.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Belum Lengkap"),
                QStringLiteral("Nama, perintah, dan kombinasi tombol harus terisi semua."));
            return;
        }
        for (const auto &d : keyDefList()) {
            if (currentKey(d.at(1)) == key) {
                QMessageBox::warning(this, QStringLiteral("Kombinasi Sudah Dipakai"),
                    QStringLiteral("Kombinasi %1 sudah dipakai oleh %2.").arg(prettyKey(key), d.at(0)));
                return;
            }
        }
        for (int i = 0; i < custDefs.size(); i++) {
            if (i != idx && custDefs.at(i).at(1) == key) {
                QMessageBox::warning(this, QStringLiteral("Kombinasi Sudah Dipakai"),
                    QStringLiteral("Kombinasi %1 sudah dipakai oleh pintasan \"%2\".").arg(prettyKey(key), custDefs.at(i).at(0)));
                return;
            }
        }
        const QStringList entry{name, key, cmd};
        if (idx < 0) custDefs += entry;
        else custDefs[idx] = entry;
        writeCustom();
        refreshCustom();
    }

    QWidget *pagePintasan() {
        auto *page = pageBase("Pintasan Keyboard");
        auto *v = lay(page);
        auto *note = new QLabel("Pintasan bawaan aplikasi KizOS. Tekan Ubah lalu tekan kombinasi tombol "
                                "barunya. Perubahan langsung berlaku dan tersimpan di pengaturan Openbox "
                                "milikmu, tidak mengubah berkas sistem.");
        note->setObjectName("rowLabel");
        note->setWordWrap(true);
        v->addWidget(note);
        auto *g = group("Pintasan KizOS", v);
        keyLabels.clear();
        const auto defs = keyDefList();
        for (int i = 0; i < defs.size(); i++) {
            auto *h = new QHBoxLayout;
            auto *l = new QLabel(defs.at(i).at(0));
            l->setObjectName("rowLabel");
            auto *val = new QLabel(prettyKey(currentKey(defs.at(i).at(1))));
            val->setStyleSheet("font-weight:bold;background:transparent");
            auto *b = new QPushButton("Ubah");
            h->addWidget(l);
            h->addStretch();
            h->addWidget(val);
            h->addWidget(b);
            rowsOf(g)->addLayout(h);
            keyLabels += val;
            const QString cmd = defs.at(i).at(1);
            connect(b, &QPushButton::clicked, this, [this, cmd] {
                QDialog dlg(this);
                dlg.setWindowTitle(QStringLiteral("Tekan Kombinasi Baru"));
                auto *dv = new QVBoxLayout(&dlg);
                dv->addWidget(new QLabel(QStringLiteral("Klik kotak ini, lalu tekan kombinasi tombol yang kamu mau:")));
                auto *edit = new QKeySequenceEdit(&dlg);
                dv->addWidget(edit);
                auto *rowB = new QHBoxLayout;
                auto *ok = new QPushButton(QStringLiteral("Simpan"));
                auto *no = new QPushButton(QStringLiteral("Batal"));
                rowB->addStretch();
                rowB->addWidget(no);
                rowB->addWidget(ok);
                dv->addLayout(rowB);
                connect(ok, &QPushButton::clicked, &dlg, &QDialog::accept);
                connect(no, &QPushButton::clicked, &dlg, &QDialog::reject);
                if (dlg.exec() == QDialog::Accepted) {
                    const QString nk = seqToOpenbox(edit->keySequence());
                    if (!nk.isEmpty()) writeKeybind(cmd, nk);
                    refreshKeys();
                }
            });
        }
        auto *bReset = new QPushButton("Kembalikan Semua ke Bawaan");
        auto *row = new QHBoxLayout;
        row->addWidget(bReset);
        row->addStretch();
        v->addLayout(row);
        connect(bReset, &QPushButton::clicked, this, [this] {
            for (const auto &d : keyDefList()) writeKeybind(d.at(1), d.at(2));
            refreshKeys();
        });
        auto *g2 = group("Pintasan Buatanmu", v);
        auto *cn = new QLabel("Buat pintasan sendiri untuk perintah apa pun, misalnya membuka aplikasi "
                              "favoritmu dengan kombinasi tombol pilihanmu. Tersimpan di pengaturan "
                              "Openbox milikmu dan langsung berlaku.");
        cn->setObjectName("rowSub");
        cn->setWordWrap(true);
        rowsOf(g2)->addWidget(cn);
        custList = new QListWidget;
        custList->setObjectName("appList");
        rowsOf(g2)->addWidget(custList);
        auto *bAdd = new QPushButton("Tambah Pintasan...");
        auto *rowA = new QHBoxLayout;
        rowA->addWidget(bAdd);
        rowA->addStretch();
        v->addLayout(rowA);
        connect(bAdd, &QPushButton::clicked, this, [this] { customDialog(-1); });
        refreshCustom();
        v->addStretch();
        return page;
    }

    // ---------------- Penyimpanan ----------------
    static QString fmtSize(qint64 b) {
        if (b >= (qint64)1073741824) return QString("%1 GB").arg(b / 1073741824.0, 0, 'f', 1);
        if (b >= 1048576) return QString("%1 MB").arg(b / 1048576.0, 0, 'f', 0);
        if (b >= 1024) return QString("%1 KB").arg(b / 1024.0, 0, 'f', 0);
        return QString("%1 B").arg(b);
    }

    void refreshStorage() {
        if (!storList || storBusy) return;
        QStorageInfo root(QStringLiteral("/"));
        if (storBar && root.isValid()) {
            const qint64 total = root.bytesTotal(), freeB = root.bytesAvailable();
            storBar->setRange(0, 100);
            storBar->setValue(total > 0 ? int((total - freeB) * 100 / total) : 0);
            if (storText)
                storText->setText(QString("Disk sistem: %1 terpakai dari %2, sisa %3.")
                                      .arg(fmtSize(total - freeB), fmtSize(total), fmtSize(freeB)));
        }
        storBusy = true;
        storList->clear();
        storList->addItem(QStringLiteral("Memindai folder..."));
        const QList<QPair<QString, QString>> targets = {
            {QStringLiteral("Dokumen"), home("/Documents")},
            {QStringLiteral("Gambar"), home("/Pictures")},
            {QStringLiteral("Video"), home("/Videos")},
            {QStringLiteral("Musik"), home("/Music")},
            {QStringLiteral("Unduhan"), home("/Downloads")},
            {QStringLiteral("Desktop"), home("/Desktop")},
            {QStringLiteral("Cache pengguna"), home("/.cache")},
            {QStringLiteral("Data aplikasi pengguna"), home("/.local")},
            {QStringLiteral("Cache paket (pacman)"), QStringLiteral("/var/cache/pacman/pkg")},
            {QStringLiteral("Log sistem"), QStringLiteral("/var/log")},
            {QStringLiteral("Snapshot sistem"), QStringLiteral("/.snapshots")},
        };
        QString script;
        for (const auto &t : targets)
            script += QStringLiteral("du -sb ") + bakQuote(t.second) + QStringLiteral(" 2>/dev/null; ");
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::finished, this, [this, p, targets](int) {
            const QString out = QString::fromUtf8(p->readAll());
            p->deleteLater();
            storBusy = false;
            if (!storList) return;
            QMap<QString, qint64> sizes;
            for (const QString &ln : out.split('\n')) {
                const QStringList parts = ln.trimmed().split('\t');
                if (parts.size() == 2) sizes.insert(parts.at(1), parts.at(0).toLongLong());
            }
            QList<QPair<QString, qint64>> rows;
            for (const auto &t : targets)
                if (sizes.contains(t.second)) rows += {t.first, sizes.value(t.second)};
            std::sort(rows.begin(), rows.end(), [](const QPair<QString, qint64> &a,
                                                   const QPair<QString, qint64> &b) {
                return a.second > b.second;
            });
            storList->clear();
            for (const auto &r : rows)
                storList->addItem(QString("%1  •  %2").arg(r.first, fmtSize(r.second)));
            if (rows.isEmpty()) storList->addItem(QStringLiteral("Tidak ada folder yang bisa dipindai."));
        });
        p->start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), script});
    }

    QWidget *pagePenyimpanan() {
        auto *page = pageBase("Penyimpanan");
        auto *v = lay(page);
        auto *g1 = group("Disk Sistem", v);
        storBar = new QProgressBar;
        storBar->setRange(0, 100);
        storBar->setValue(0);
        rowsOf(g1)->addWidget(storBar);
        storText = new QLabel("Memuat info disk...");
        storText->setObjectName("rowLabel");
        rowsOf(g1)->addWidget(storText);
        auto *g2 = group("Pemakaian per Folder", v);
        storList = new QListWidget;
        storList->setMinimumHeight(220);
        rowsOf(g2)->addWidget(storList);
        auto *row = new QHBoxLayout;
        auto *bRef = new QPushButton("Segarkan");
        auto *bClean = new QPushButton("Buka Pembersih");
        row->addWidget(bRef);
        row->addWidget(bClean);
        row->addStretch();
        v->addLayout(row);
        connect(bRef, &QPushButton::clicked, this, [this] { refreshStorage(); });
        connect(bClean, &QPushButton::clicked, this, [] {
            run(QStringLiteral("kizos-clean"), {});
        });
        v->addStretch();
        return page;
    }

    // ---------------- Tentang ----------------
    QWidget *pageTentang() {
        auto *page = pageBase("Tentang");
        auto *v = lay(page);
        auto *card = new QFrame;
        card->setObjectName("group");
        auto *cv = new QVBoxLayout(card);
        cv->setContentsMargins(20, 18, 20, 18);
        auto *ava = new QLabel;
        ava->setPixmap(badgePixmap("K", 84, QColor("#0a84ff"), QColor("#0a84ff")));
        ava->setAlignment(Qt::AlignCenter);
        ava->setStyleSheet("background:transparent");
        cv->addWidget(ava);
        auto *nm = new QLabel("KizOS v1.6.1");
        nm->setAlignment(Qt::AlignCenter);
        nm->setStyleSheet("font-size:19px;font-weight:bold;background:transparent");
        cv->addWidget(nm);
        QString os = runCapture("sh", {"-c", "grep PRETTY_NAME /etc/os-release | cut -d= -f2 | tr -d '\"'"});
        QString kr = runCapture("uname", {"-r"});
        auto *inf = new QLabel(QString("Berbasis %1 • Kernel %2\nDesktop LXQt • Tema WhiteSur (macOS) • Jendela Openbox")
                                   .arg(os.trimmed(), kr.trimmed()));
        inf->setAlignment(Qt::AlignCenter);
        inf->setStyleSheet("color:#6e6e73;background:transparent");
        cv->addWidget(inf);
        auto *cred = new QLabel("Kredit: katalog aplikasi mengikuti linutil oleh Chris Titus Tech (MIT). "
                                "Tema WhiteSur oleh vinceliuice (GPL — khusus tema, atas izin pemilik KizOS). "
                                "Aplikasi KizOS (Store, Settings, Task Manager, Dynamic Island) ditulis orisinal untuk KizOS (MIT).");
        cred->setWordWrap(true);
        cred->setAlignment(Qt::AlignCenter);
        cred->setStyleSheet("color:#6e6e73;font-size:11px;background:transparent");
        cv->addWidget(cred);
        v->addWidget(card);
        v->addStretch();
        return page;
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("KizOS Settings");
    Settings s;
    const QStringList args = app.arguments();
    const int pi = args.indexOf(QStringLiteral("--page"));
    if (pi >= 0 && pi + 1 < args.size()) {
        const QString p = args.at(pi + 1);
        if (p == QStringLiteral("perangkat") || p == QStringLiteral("device")) s.side->setCurrentRow(5);
        else if (p == QStringLiteral("sistem")) s.side->setCurrentRow(4);
        else if (p == QStringLiteral("pembaruan") || p == QStringLiteral("update")) s.side->setCurrentRow(6);
        else if (p == QStringLiteral("aplikasi") || p == QStringLiteral("apps")) s.side->setCurrentRow(7);
        else if (p == QStringLiteral("pemulihan") || p == QStringLiteral("snapshot")) s.side->setCurrentRow(8);
        else if (p == QStringLiteral("backup")) s.side->setCurrentRow(9);
        else if (p == QStringLiteral("startup")) s.side->setCurrentRow(10);
        else if (p == QStringLiteral("layar") || p == QStringLiteral("display")) s.side->setCurrentRow(11);
        else if (p == QStringLiteral("baterai") || p == QStringLiteral("battery")) s.side->setCurrentRow(12);
        else if (p == QStringLiteral("pintasan") || p == QStringLiteral("keys")) s.side->setCurrentRow(13);
        else if (p == QStringLiteral("penyimpanan") || p == QStringLiteral("storage")) s.side->setCurrentRow(14);
        else if (p == QStringLiteral("tentang")) s.side->setCurrentRow(15);
    }
    s.show();
    return app.exec();
}
