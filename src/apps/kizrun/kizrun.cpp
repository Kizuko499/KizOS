// KizOS KizRun (kizrun) — penerus WinRun: menjalankan aplikasi Windows
// (.exe/.msi) di KizOS memakai Wine, dengan lapisan ketahanan tambahan:
//  - inspeksi berkas PE sebelum jalan (arsitektur, .NET, subsistem)
//  - semua proses Wine menulis log; bila aplikasi berhenti tidak normal,
//    log dianalisis dan pengguna mendapat saran perbaikan yang konkret
//    (DLL hilang dipetakan ke komponen winetricks yang tepat)
//  - panel Komponen Tambahan (winetricks): corefonts, vcrun, directx, .NET
//  - alat prefix: perbaiki dan reset, plus mode Desktop Virtual dan
//    Grafis Software untuk aplikasi yang crash di mode biasa
// Wine TIDAK ditanam di ISO: saat pertama dipakai KizRun menawarkan
// pemasangan dari repo resmi Arch lewat pkexec. Prefix tetap di lokasi
// WinRun lama agar aplikasi yang sudah terpasang tidak hilang.
// Ditulis native Qt6 untuk KizOS, MIT.
#include <QApplication>
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QScrollArea>
#include <QRegularExpression>
#include <QtEndian>

static QString prefixPath() {
    // Lokasi sama dengan era WinRun: prefix pengguna tidak perlu dibuat ulang.
    return QDir::homePath() + QStringLiteral("/.local/share/kizos/winrun/prefix");
}
static QString logDir() {
    return QDir::homePath() + QStringLiteral("/.cache/kizos/kizrun/logs");
}
static bool wineInstalled() {
    return !QStandardPaths::findExecutable(QStringLiteral("wine")).isEmpty();
}
static QString wineVersion() {
    QProcess p;
    p.start(QStringLiteral("wine"), {QStringLiteral("--version")});
    p.waitForFinished(4000);
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}
static QString slugify(const QString &s) {
    QString out;
    for (QChar c : s.toLower()) out += c.isLetterOrNumber() ? c : QChar('-');
    while (out.contains(QStringLiteral("--"))) out.replace(QStringLiteral("--"), QStringLiteral("-"));
    return out.replace(QRegularExpression(QStringLiteral("^-+|-+$")), QString());
}
static QString displayName(const QString &path) {
    QString base = QFileInfo(path).completeBaseName().replace('_', ' ').replace('-', ' ');
    QStringList words = base.split(' ', Qt::SkipEmptyParts);
    for (QString &w : words) if (!w.isEmpty()) w[0] = w[0].toUpper();
    return words.join(' ');
}
static QSettings kizSettings() { return QSettings(QStringLiteral("kizos"), QStringLiteral("kizrun")); }

// ---------- Inspeksi berkas PE ----------
struct PeInfo {
    bool valid = false;
    QString arch;          // "x64", "x86 (32-bit)", "ARM64", "ARM", "lainnya"
    bool arm = false;
    bool dotNet = false;
    bool console = false;
    QString error;
};
static quint16 u16le(const QByteArray &b, int off) {
    if (off < 0 || off + 2 > b.size()) return 0;
    return qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(b.constData()) + off);
}
static quint32 u32le(const QByteArray &b, int off) {
    if (off < 0 || off + 4 > b.size()) return 0;
    return qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(b.constData()) + off);
}
static PeInfo inspectPe(const QString &path) {
    PeInfo pi;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { pi.error = QStringLiteral("berkas tidak bisa dibaca"); return pi; }
    const QByteArray b = f.read(1 << 20);
    if (b.size() < 0x40 || b.at(0) != 'M' || b.at(1) != 'Z') { pi.error = QStringLiteral("bukan berkas PE Windows (header MZ tidak ada)"); return pi; }
    const int pe = static_cast<int>(u32le(b, 0x3C));
    if (pe <= 0 || pe + 24 > b.size() || b.at(pe) != 'P' || b.at(pe + 1) != 'E') { pi.error = QStringLiteral("header PE tidak ditemukan"); return pi; }
    const quint16 machine = u16le(b, pe + 4);
    switch (machine) {
    case 0x8664: pi.arch = QStringLiteral("x64"); break;
    case 0x014c: pi.arch = QStringLiteral("x86 (32-bit)"); break;
    case 0xAA64: pi.arch = QStringLiteral("ARM64"); pi.arm = true; break;
    case 0x01c0: pi.arch = QStringLiteral("ARM"); pi.arm = true; break;
    default: pi.arch = QStringLiteral("tidak dikenal (0x%1)").arg(machine, 4, 16, QChar('0')); break;
    }
    const int opt = pe + 24;
    const quint16 magic = u16le(b, opt);
    pi.console = (u16le(b, opt + 68) == 3);
    const int dirsBase = opt + (magic == 0x20B ? 112 : 96);
    const quint32 numDirs = u32le(b, dirsBase - 4);
    if (numDirs > 14) pi.dotNet = u32le(b, dirsBase + 14 * 8) != 0;
    pi.valid = true;
    return pi;
}

// ---------- Lingkungan dan perintah Wine ----------
static QProcessEnvironment wineEnv() {
    QSettings s = kizSettings();
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("WINEPREFIX"), prefixPath());
    env.insert(QStringLiteral("WINEDEBUG"),
               s.value(QStringLiteral("diag")).toBool() ? QStringLiteral("") : QStringLiteral("-all"));
    env.insert(QStringLiteral("WINEDLLOVERRIDES"), QStringLiteral("winemenubuilder.exe=d"));
    if (s.value(QStringLiteral("softgl")).toBool()) {
        env.insert(QStringLiteral("LIBGL_ALWAYS_SOFTWARE"), QStringLiteral("1"));
        env.insert(QStringLiteral("GALLIUM_DRIVER"), QStringLiteral("llvmpipe"));
    }
    return env;
}
static QString wineCommandLine(const QString &path, const QString &logPath) {
    QString q = path; q.replace(QStringLiteral("\""), QStringLiteral("\\\""));
    QString inner;
    if (path.endsWith(QStringLiteral(".msi"), Qt::CaseInsensitive))
        inner = QStringLiteral("msiexec /i \"%1\"").arg(q);
    else if (kizSettings().value(QStringLiteral("vdesk")).toBool())
        inner = QStringLiteral("explorer /desktop=KizRun,1280x800 \"%1\"").arg(q);
    else
        inner = QStringLiteral("\"%1\"").arg(q);
    QString lq = logPath; lq.replace(QStringLiteral("\""), QStringLiteral("\\\""));
    return QStringLiteral("exec wine %1 >\"%2\" 2>&1").arg(inner, lq);
}
static QString newLogPath(const QString &path) {
    QDir().mkpath(logDir());
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    return logDir() + QStringLiteral("/") + slugify(QFileInfo(path).completeBaseName()) + QStringLiteral("-") + stamp + QStringLiteral(".log");
}

// Analisis log Wine menjadi saran perbaikan berbahasa pengguna.
static QStringList analyzeLog(const QString &text) {
    QStringList hints;
    const QString t = text.toLower();
    auto dll = [&hints, &t](const char *needle, const char *verb, const char *label) {
        if (t.contains(QLatin1String(needle)))
            hints << QStringLiteral("Komponen hilang: %1. Pasang lewat panel Komponen Tambahan (winetricks %2).")
                         .arg(QLatin1String(label), QLatin1String(verb));
    };
    dll("msvcp140", "vcrun2022", "Visual C++ 2015-2022 (MSVCP140)");
    dll("vcruntime140", "vcrun2022", "Visual C++ 2015-2022 (VCRUNTIME140)");
    dll("api-ms-win-crt", "vcrun2022", "Universal CRT (api-ms-win-crt)");
    dll("msvcr100", "vcrun2010", "Visual C++ 2010 (MSVCR100)");
    dll("msvcp100", "vcrun2010", "Visual C++ 2010 (MSVCP100)");
    dll("msvcr120", "vcrun2013", "Visual C++ 2013 (MSVCR120)");
    dll("d3dx9", "d3dx9", "DirectX 9 (d3dx9)");
    dll("d3dx11", "d3dx11_43", "DirectX 11 (d3dx11)");
    dll("d3dcompiler", "d3dcompiler_47", "Direct3D Compiler (d3dcompiler_47)");
    dll("xinput", "xinput", "XInput (kontroler Xbox)");
    dll("xaudio", "xact", "XAudio (xact)");
    dll("openal32", "openal", "OpenAL");
    dll("physx", "physx", "NVIDIA PhysX");
    if (t.contains(QStringLiteral("mscoree")) || t.contains(QStringLiteral(".net framework")))
        hints << QStringLiteral("Aplikasi ini memakai .NET Framework. Pasang .NET 4.8 lewat panel Komponen Tambahan (dotnet48, unduhannya besar).");
    if (t.contains(QStringLiteral("vulkan")))
        hints << QStringLiteral("Ada galat Vulkan. Coba aktifkan mode Grafis Software di halaman utama, atau periksa driver GPU.");
    if (t.contains(QStringLiteral("page fault")) || t.contains(QStringLiteral("segv")) || t.contains(QStringLiteral("unhandled exception")))
        hints << QStringLiteral("Aplikasi crash di dalam proses (page fault). Coba aktifkan Desktop Virtual dan Grafis Software, lalu jalankan lagi. Bila tetap crash, besar kemungkinan aplikasi memakai driver Windows atau anti-cheat yang memang tidak didukung Wine.");
    if (t.contains(QStringLiteral("cannot find")) && hints.isEmpty())
        hints << QStringLiteral("Ada berkas atau DLL yang tidak ditemukan. Buka log lengkap untuk melihat namanya, lalu pasang komponen yang sesuai lewat panel Komponen Tambahan.");
    if (hints.isEmpty())
        hints << QStringLiteral("Tidak ada pola galat yang dikenali di log. Buka log lengkap, atau aktifkan Mode Diagnosis lalu jalankan lagi agar log lebih rinci.");
    return hints;
}

static void makeShortcut(const QString &path) {
    const QString dir = QDir::homePath() + QStringLiteral("/.local/share/applications");
    QDir().mkpath(dir);
    const QString fname = dir + QStringLiteral("/kizrun-") + slugify(QFileInfo(path).completeBaseName()) + QStringLiteral(".desktop");
    QFile f(fname);
    if (f.exists()) return;
    if (!f.open(QIODevice::WriteOnly)) return;
    const QString esc = QString(path).replace(QStringLiteral("\""), QStringLiteral("\\\""));
    f.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nComment=Aplikasi Windows via KizRun\nExec=kizrun --run \"%2\"\nIcon=kizrun\nCategories=Utility;\nTerminal=false\n")
                .arg(displayName(path), esc).toUtf8());
}
static void rememberPath(const QString &path) {
    QSettings s = kizSettings();
    QStringList r = s.value(QStringLiteral("recents")).toStringList();
    r.removeAll(path); r.prepend(path);
    while (r.size() > 12) r.removeLast();
    s.setValue(QStringLiteral("recents"), r);
}

class KizRun : public QWidget {
    Q_OBJECT
public:
    QStackedWidget *stack;
    QPlainTextEdit *log;
    QProgressBar *bar;
    QPushButton *installBtn;
    QWidget *recentHost;
    QVBoxLayout *recentLay;
    QLabel *statusChip;
    QLabel *verLabel;
    QLabel *peLabel;
    QPlainTextEdit *compLog;
    QLabel *compStatus;
    QList<QPushButton *> compBtns;
    QProcess *proc = nullptr;
    QProcess *runProc = nullptr;
    QString lastLogPath;

    KizRun() {
        setWindowTitle(QStringLiteral("KizRun"));
        setWindowIcon(QIcon::fromTheme(QStringLiteral("kizrun")));
        resize(780, 580);
        setAcceptDrops(true);
        setStyleSheet(QStringLiteral(
            "QWidget{background:#f5f5f7;color:#1d1d1f;font-size:13px;}"
            "QPushButton{background:#0a84ff;color:white;border:none;border-radius:9px;padding:9px 18px;font-weight:600;}"
            "QPushButton:hover{background:#0077ed;}"
            "QPushButton:disabled{background:#b9d9fb;}"
            "QPushButton.ghost{background:#e9e9ee;color:#1d1d1f;font-weight:500;}"
            "QPushButton.ghost:hover{background:#dedee5;}"
            "QCheckBox{spacing:6px;}"
            "QPlainTextEdit{background:#1d1d1f;color:#d6d6da;border-radius:10px;font-family:monospace;font-size:11px;padding:8px;}"));

        // Migrasi daftar terakhir-dijalankan dari era WinRun.
        QSettings nw = kizSettings();
        if (!nw.contains(QStringLiteral("recents"))) {
            const QStringList old = QSettings(QStringLiteral("kizos"), QStringLiteral("winrun"))
                                        .value(QStringLiteral("recents")).toStringList();
            if (!old.isEmpty()) nw.setValue(QStringLiteral("recents"), old);
        }

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(26, 22, 26, 22);
        root->setSpacing(14);

        auto *head = new QHBoxLayout;
        auto *title = new QLabel(QStringLiteral("KizRun"));
        title->setStyleSheet(QStringLiteral("font-size:24px;font-weight:700;"));
        auto *sub = new QLabel(QStringLiteral("Jalankan aplikasi Windows di KizOS, lebih tahan crash"));
        sub->setStyleSheet(QStringLiteral("color:#86868b;font-size:12px;"));
        auto *tv = new QVBoxLayout; tv->addWidget(title); tv->addWidget(sub); tv->setSpacing(1);
        statusChip = new QLabel;
        statusChip->setStyleSheet(QStringLiteral("background:#e9e9ee;border-radius:8px;padding:5px 10px;color:#55555c;font-size:11px;"));
        head->addLayout(tv); head->addStretch(); head->addWidget(statusChip);
        root->addLayout(head);

        stack = new QStackedWidget;
        root->addWidget(stack, 1);
        stack->addWidget(buildSetupPage());
        stack->addWidget(buildMainPage());
        stack->addWidget(buildComponentsPage());
        refreshState();
    }

    QWidget *buildSetupPage() {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 6, 0, 0);
        auto *card = new QLabel(QStringLiteral(
            "Wine belum terpasang. KizRun bisa memasangnya sekarang dari repo resmi Arch "
            "(unduhan sekitar 200 MB, terpasang sekitar 1 GB, butuh internet). Setelah terpasang satu kali, aplikasi "
            ".exe dan .msi bisa langsung dijalankan dari sini dan dari Launchpad."));
        card->setWordWrap(true);
        card->setStyleSheet(QStringLiteral("background:white;border:1px solid #e3e3e8;border-radius:14px;padding:16px;"));
        v->addWidget(card);
        installBtn = new QPushButton(QStringLiteral("Pasang Wine Sekarang"));
        connect(installBtn, &QPushButton::clicked, this, &KizRun::startInstall);
        auto *row = new QHBoxLayout; row->addWidget(installBtn); row->addStretch();
        v->addLayout(row);
        bar = new QProgressBar; bar->setRange(0, 0); bar->hide();
        v->addWidget(bar);
        log = new QPlainTextEdit; log->setReadOnly(true); log->hide();
        v->addWidget(log, 1);
        return w;
    }

    QWidget *buildMainPage() {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 6, 0, 0);
        auto *pick = new QPushButton(QStringLiteral("Pilih Aplikasi Windows (.exe / .msi)"));
        connect(pick, &QPushButton::clicked, this, [this] {
            const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Pilih aplikasi Windows"),
                QDir::homePath(), QStringLiteral("Aplikasi Windows (*.exe *.msi)"));
            if (!f.isEmpty()) inspectThenLaunch(f);
        });
        auto *hint = new QLabel(QStringLiteral("atau seret berkas .exe ke jendela ini"));
        hint->setStyleSheet(QStringLiteral("color:#86868b;font-size:12px;"));
        auto *row = new QHBoxLayout; row->addWidget(pick); row->addWidget(hint); row->addStretch();
        v->addLayout(row);
        verLabel = new QLabel; verLabel->setStyleSheet(QStringLiteral("color:#86868b;font-size:12px;"));
        v->addWidget(verLabel);
        peLabel = new QLabel; peLabel->setWordWrap(true);
        peLabel->setStyleSheet(QStringLiteral("color:#55555c;font-size:12px;"));
        v->addWidget(peLabel);

        auto *optRow = new QHBoxLayout;
        auto *cbVdesk = new QCheckBox(QStringLiteral("Desktop Virtual"));
        auto *cbGl = new QCheckBox(QStringLiteral("Grafis Software"));
        auto *cbDiag = new QCheckBox(QStringLiteral("Mode Diagnosis"));
        QSettings s = kizSettings();
        cbVdesk->setChecked(s.value(QStringLiteral("vdesk")).toBool());
        cbGl->setChecked(s.value(QStringLiteral("softgl")).toBool());
        cbDiag->setChecked(s.value(QStringLiteral("diag")).toBool());
        connect(cbVdesk, &QCheckBox::toggled, this, [](bool on) { kizSettings().setValue(QStringLiteral("vdesk"), on); });
        connect(cbGl, &QCheckBox::toggled, this, [](bool on) { kizSettings().setValue(QStringLiteral("softgl"), on); });
        connect(cbDiag, &QCheckBox::toggled, this, [](bool on) { kizSettings().setValue(QStringLiteral("diag"), on); });
        auto *optHint = new QLabel(QStringLiteral("Aktifkan bila aplikasi crash atau tampil hitam"));
        optHint->setStyleSheet(QStringLiteral("color:#86868b;font-size:11px;"));
        optRow->addWidget(cbVdesk); optRow->addWidget(cbGl); optRow->addWidget(cbDiag); optRow->addWidget(optHint); optRow->addStretch();
        v->addLayout(optRow);

        auto *toolRow = new QHBoxLayout;
        auto *compBtn = new QPushButton(QStringLiteral("Komponen Tambahan"));
        compBtn->setProperty("class", "ghost");
        connect(compBtn, &QPushButton::clicked, this, [this] { stack->setCurrentIndex(2); });
        auto *logBtn = new QPushButton(QStringLiteral("Buka Log Terakhir"));
        logBtn->setProperty("class", "ghost");
        connect(logBtn, &QPushButton::clicked, this, [this] {
            if (lastLogPath.isEmpty() || !QFile::exists(lastLogPath)) {
                QMessageBox::information(this, QStringLiteral("KizRun"), QStringLiteral("Belum ada log. Jalankan satu aplikasi dulu."));
                return;
            }
            showLogDialog(lastLogPath);
        });
        toolRow->addWidget(compBtn); toolRow->addWidget(logBtn); toolRow->addStretch();
        v->addLayout(toolRow);

        auto *rt = new QLabel(QStringLiteral("Terakhir dijalankan"));
        rt->setStyleSheet(QStringLiteral("font-size:15px;font-weight:700;margin-top:6px;"));
        v->addWidget(rt);
        auto *scroll = new QScrollArea; scroll->setWidgetResizable(true);
        scroll->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;border:none;}"));
        recentHost = new QWidget; recentHost->setStyleSheet(QStringLiteral("background:transparent;"));
        recentLay = new QVBoxLayout(recentHost); recentLay->setContentsMargins(0, 0, 0, 0); recentLay->setSpacing(8);
        scroll->setWidget(recentHost);
        v->addWidget(scroll, 1);
        return w;
    }

    QWidget *buildComponentsPage() {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 6, 0, 0);
        auto *back = new QPushButton(QStringLiteral("‹ Kembali"));
        back->setProperty("class", "ghost");
        connect(back, &QPushButton::clicked, this, [this] { stack->setCurrentIndex(1); });
        auto *brow = new QHBoxLayout; brow->addWidget(back); brow->addStretch();
        v->addLayout(brow);
        auto *desc = new QLabel(QStringLiteral(
            "Banyak aplikasi Windows crash hanya karena satu komponen belum ada di prefix. "
            "Pasang yang dibutuhkan aplikasimu. Semua berjalan lewat winetricks pada prefix KizRun."));
        desc->setWordWrap(true);
        desc->setStyleSheet(QStringLiteral("color:#55555c;"));
        v->addWidget(desc);

        struct Comp { const char *name; const char *verb; const char *note; };
        const Comp comps[] = {
            {"Font Inti Windows", "corefonts", "Teks hilang atau tampilan rusak sering sembuh dengan ini"},
            {"Visual C++ 2015-2022", "vcrun2022", "Paling sering jadi penyebab crash aplikasi modern"},
            {"DirectX 9", "d3dx9", "Untuk game dan aplikasi 3D lama"},
            {"Direct3D Compiler 47", "d3dcompiler_47", "Shader compiler untuk game DirectX 10/11"},
            {"XInput", "xinput", "Dukungan kontroler Xbox"},
            {".NET Framework 4.8", "dotnet48", "Untuk aplikasi .NET. Unduhan besar, perlu waktu"},
        };
        for (const Comp &c : comps) {
            auto *cardW = new QWidget;
            cardW->setStyleSheet(QStringLiteral("background:white;border:1px solid #e3e3e8;border-radius:12px;"));
            auto *h = new QHBoxLayout(cardW); h->setContentsMargins(14, 10, 14, 10);
            auto *nm = new QLabel(QString::fromLatin1(c.name));
            nm->setStyleSheet(QStringLiteral("font-weight:600;"));
            auto *nt = new QLabel(QString::fromLatin1(c.note));
            nt->setStyleSheet(QStringLiteral("color:#86868b;font-size:11px;"));
            auto *tt = new QVBoxLayout; tt->addWidget(nm); tt->addWidget(nt); tt->setSpacing(0);
            auto *btn = new QPushButton(QStringLiteral("Pasang"));
            btn->setProperty("class", "ghost");
            const QString verb = QString::fromLatin1(c.verb);
            const QString cname = QString::fromLatin1(c.name);
            connect(btn, &QPushButton::clicked, this, [this, verb, cname] { installComponent(verb, cname); });
            compBtns << btn;
            h->addLayout(tt); h->addStretch(); h->addWidget(btn);
            v->addWidget(cardW);
        }

        auto *pfRow = new QHBoxLayout;
        auto *fixBtn = new QPushButton(QStringLiteral("Perbaiki Prefix"));
        fixBtn->setProperty("class", "ghost");
        connect(fixBtn, &QPushButton::clicked, this, &KizRun::repairPrefix);
        auto *resetBtn = new QPushButton(QStringLiteral("Reset Prefix"));
        resetBtn->setProperty("class", "ghost");
        connect(resetBtn, &QPushButton::clicked, this, &KizRun::resetPrefix);
        compBtns << fixBtn << resetBtn;
        pfRow->addWidget(fixBtn); pfRow->addWidget(resetBtn); pfRow->addStretch();
        v->addLayout(pfRow);
        compStatus = new QLabel;
        compStatus->setStyleSheet(QStringLiteral("color:#55555c;font-size:12px;"));
        v->addWidget(compStatus);
        compLog = new QPlainTextEdit; compLog->setReadOnly(true);
        v->addWidget(compLog, 1);
        return w;
    }

    void refreshState() {
        const bool ok = wineInstalled();
        statusChip->setText(ok ? QStringLiteral("Wine siap") : QStringLiteral("Wine belum terpasang"));
        if (stack->currentIndex() != 2) stack->setCurrentIndex(ok ? 1 : 0);
        if (ok) {
            verLabel->setText(QStringLiteral("Versi: %1 · Prefix: %2").arg(wineVersion(), prefixPath()));
            rebuildRecents();
        }
    }

    QStringList recents() { return kizSettings().value(QStringLiteral("recents")).toStringList(); }

    void rebuildRecents() {
        while (QLayoutItem *it = recentLay->takeAt(0)) { if (it->widget()) it->widget()->deleteLater(); delete it; }
        const QStringList r = recents();
        if (r.isEmpty()) {
            auto *e = new QLabel(QStringLiteral("Belum ada. Jalankan aplikasi pertamamu, shortcutnya otomatis dibuat di Launchpad."));
            e->setStyleSheet(QStringLiteral("color:#86868b;"));
            recentLay->addWidget(e);
        }
        for (const QString &path : r) {
            auto *cardW = new QWidget;
            cardW->setStyleSheet(QStringLiteral("background:white;border:1px solid #e3e3e8;border-radius:12px;"));
            auto *h = new QHBoxLayout(cardW); h->setContentsMargins(14, 10, 14, 10);
            auto *nm = new QLabel(displayName(path));
            nm->setStyleSheet(QStringLiteral("font-weight:600;"));
            auto *pt = new QLabel(path);
            pt->setStyleSheet(QStringLiteral("color:#86868b;font-size:11px;"));
            auto *tt = new QVBoxLayout; tt->addWidget(nm); tt->addWidget(pt); tt->setSpacing(0);
            auto *run = new QPushButton(QStringLiteral("Jalankan"));
            run->setProperty("class", "ghost");
            connect(run, &QPushButton::clicked, this, [this, path] { inspectThenLaunch(path); });
            auto *del = new QPushButton(QStringLiteral("Hapus"));
            del->setProperty("class", "ghost");
            connect(del, &QPushButton::clicked, this, [this, path] {
                QStringList rr = recents(); rr.removeAll(path);
                kizSettings().setValue(QStringLiteral("recents"), rr);
                const QString slug = slugify(QFileInfo(path).completeBaseName());
                QFile::remove(QDir::homePath() + QStringLiteral("/.local/share/applications/kizrun-") + slug + QStringLiteral(".desktop"));
                QFile::remove(QDir::homePath() + QStringLiteral("/.local/share/applications/winrun-") + slug + QStringLiteral(".desktop"));
                rebuildRecents();
            });
            h->addLayout(tt); h->addStretch(); h->addWidget(run); h->addWidget(del);
            recentLay->addWidget(cardW);
        }
        recentLay->addStretch();
    }

    // Periksa berkas dulu: blokir ARM, beri konteks .NET, lalu jalankan.
    void inspectThenLaunch(const QString &path) {
        if (!QFile::exists(path)) {
            QMessageBox::warning(this, QStringLiteral("KizRun"), QStringLiteral("Berkas tidak ditemukan:\n%1").arg(path));
            return;
        }
        if (path.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
            const PeInfo pi = inspectPe(path);
            if (pi.valid) {
                peLabel->setText(QStringLiteral("Berkas: %1 · Arsitektur %2%3%4")
                                     .arg(QFileInfo(path).fileName(), pi.arch,
                                          pi.dotNet ? QStringLiteral(" · aplikasi .NET") : QString(),
                                          pi.console ? QStringLiteral(" · konsol") : QString()));
                if (pi.arm) {
                    QMessageBox::critical(this, QStringLiteral("KizRun"),
                        QStringLiteral("Aplikasi ini dibuat untuk prosesor ARM (%1), sedangkan Wine di KizOS menjalankan aplikasi x86/x64. "
                                       "Aplikasi ini tidak bisa dijalankan di sini. Cari versi x64 atau x86 dari pembuatnya.").arg(pi.arch));
                    return;
                }
                if (pi.dotNet) {
                    const auto ans = QMessageBox::question(this, QStringLiteral("KizRun"),
                        QStringLiteral("Aplikasi ini memakai .NET Framework. Bila .NET belum terpasang di prefix, aplikasi akan langsung berhenti. "
                                       "Tetap jalankan sekarang?"),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
                    if (ans != QMessageBox::Yes) { stack->setCurrentIndex(2); return; }
                }
            } else {
                peLabel->setText(QStringLiteral("Berkas: %1 · %2").arg(QFileInfo(path).fileName(), pi.error));
            }
        }
        launch(path);
    }

    void launch(const QString &path) {
        lastLogPath = newLogPath(path);
        auto *p = new QProcess(this);
        p->setProgram(QStringLiteral("/bin/sh"));
        p->setArguments({QStringLiteral("-c"), wineCommandLine(path, lastLogPath)});
        p->setProcessEnvironment(wineEnv());
        p->setWorkingDirectory(QFileInfo(path).absolutePath());
        const QString lp = lastLogPath;
        connect(p, &QProcess::finished, this, [this, p, path, lp](int code, QProcess::ExitStatus st) {
            p->deleteLater();
            if (runProc == p) runProc = nullptr;
            if (st == QProcess::CrashExit || code != 0) showCrashDialog(path, lp, code);
        });
        p->start();
        runProc = p;
        rememberPath(path);
        makeShortcut(path);
        rebuildRecents();
        statusChip->setText(QStringLiteral("Menjalankan %1").arg(displayName(path)));
    }

    void showCrashDialog(const QString &path, const QString &lp, int code) {
        QString text;
        QFile f(lp);
        if (f.open(QIODevice::ReadOnly)) text = QString::fromUtf8(f.readAll());
        const QStringList hints = analyzeLog(text);
        QMessageBox box(this);
        box.setWindowTitle(QStringLiteral("KizRun"));
        box.setIcon(QMessageBox::Warning);
        box.setText(QStringLiteral("%1 berhenti tidak normal (kode %2).").arg(displayName(path)).arg(code));
        box.setInformativeText(QStringLiteral("Saran dari log Wine:\n• ") + hints.join(QStringLiteral("\n• ")));
        auto *bLog = box.addButton(QStringLiteral("Buka Log"), QMessageBox::ActionRole);
        box.addButton(QStringLiteral("Tutup"), QMessageBox::AcceptRole);
        box.exec();
        if (box.clickedButton() == bLog) showLogDialog(lp);
    }

    void showLogDialog(const QString &lp) {
        QDialog d(this);
        d.setWindowTitle(QStringLiteral("Log Wine"));
        d.resize(680, 420);
        auto *v = new QVBoxLayout(&d);
        auto *te = new QPlainTextEdit; te->setReadOnly(true);
        QFile f(lp);
        if (f.open(QIODevice::ReadOnly)) te->setPlainText(QString::fromUtf8(f.readAll()));
        v->addWidget(te);
        auto *hint = new QLabel(QStringLiteral("Log tersimpan di %1").arg(lp));
        hint->setStyleSheet(QStringLiteral("color:#86868b;font-size:11px;"));
        v->addWidget(hint);
        d.exec();
    }

    void setCompBusy(bool busy, const QString &msg) {
        for (QPushButton *b : compBtns) b->setEnabled(!busy);
        compStatus->setText(msg);
    }

    void installComponent(const QString &verb, const QString &cname) {
        if (verb == QStringLiteral("dotnet48")) {
            const auto ans = QMessageBox::question(this, QStringLiteral("KizRun"),
                QStringLiteral(".NET Framework 4.8 unduhannya besar dan pemasangannya lama. Lanjutkan?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ans != QMessageBox::Yes) return;
        }
        setCompBusy(true, QStringLiteral("Memasang %1 (winetricks %2)...").arg(cname, verb));
        compLog->clear();
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        p->setProcessEnvironment(wineEnv());
        connect(p, &QProcess::readyRead, this, [this, p] { compLog->appendPlainText(QString::fromUtf8(p->readAll()).trimmed()); });
        connect(p, &QProcess::finished, this, [this, p, cname](int code) {
            p->deleteLater();
            setCompBusy(false, code == 0 ? QStringLiteral("%1 selesai dipasang.").arg(cname)
                                         : QStringLiteral("Pemasangan %1 gagal (kode %2). Periksa internet lalu coba lagi.").arg(cname).arg(code));
        });
        p->start(QStringLiteral("winetricks"), {QStringLiteral("-q"), verb});
    }

    void repairPrefix() {
        setCompBusy(true, QStringLiteral("Memperbaiki prefix (wineboot --update)..."));
        compLog->clear();
        QProcess::execute(QStringLiteral("wineserver"), {QStringLiteral("-k")});
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        p->setProcessEnvironment(wineEnv());
        connect(p, &QProcess::readyRead, this, [this, p] { compLog->appendPlainText(QString::fromUtf8(p->readAll()).trimmed()); });
        connect(p, &QProcess::finished, this, [this, p](int code) {
            p->deleteLater();
            setCompBusy(false, code == 0 ? QStringLiteral("Prefix diperbaiki.") : QStringLiteral("Perbaikan prefix gagal (kode %1).").arg(code));
        });
        p->start(QStringLiteral("wine"), {QStringLiteral("wineboot"), QStringLiteral("--update")});
    }

    void resetPrefix() {
        const auto ans = QMessageBox::warning(this, QStringLiteral("KizRun"),
            QStringLiteral("Reset prefix menghapus SEMUA aplikasi Windows yang terpasang di prefix KizRun beserta datanya. Lanjutkan?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes) return;
        setCompBusy(true, QStringLiteral("Membuat ulang prefix..."));
        QProcess::execute(QStringLiteral("wineserver"), {QStringLiteral("-k")});
        QDir(prefixPath()).removeRecursively();
        QDir().mkpath(prefixPath());
        auto *p = new QProcess(this);
        p->setProcessEnvironment(wineEnv());
        connect(p, &QProcess::finished, this, [this, p](int code) {
            p->deleteLater();
            setCompBusy(false, code == 0 ? QStringLiteral("Prefix baru selesai dibuat.") : QStringLiteral("Pembuatan prefix gagal (kode %1).").arg(code));
        });
        p->start(QStringLiteral("wine"), {QStringLiteral("wineboot"), QStringLiteral("--init")});
    }

    void startInstall() {
        installBtn->setEnabled(false);
        bar->show(); log->show(); log->clear();
        log->appendPlainText(QStringLiteral("$ pkexec pacman -Sy --needed wine wine-mono winetricks ntsync-autoload"));
        proc = new QProcess(this);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        connect(proc, &QProcess::readyRead, this, [this] {
            log->appendPlainText(QString::fromUtf8(proc->readAll()).trimmed());
        });
        connect(proc, &QProcess::finished, this, [this](int code) {
            if (code == 0 && wineInstalled()) {
                log->appendPlainText(QStringLiteral("Wine terpasang. Menyiapkan prefix pertama..."));
                auto *boot = new QProcess(this);
                boot->setProcessEnvironment(wineEnv());
                connect(boot, &QProcess::finished, this, [this](int) {
                    bar->hide();
                    refreshState();
                });
                QDir().mkpath(prefixPath());
                boot->start(QStringLiteral("wine"), {QStringLiteral("wineboot"), QStringLiteral("--init")});
            } else {
                bar->hide();
                installBtn->setEnabled(true);
                log->appendPlainText(QStringLiteral("Pemasangan gagal (kode %1). Periksa internet lalu coba lagi.").arg(code));
            }
        });
        proc->start(QStringLiteral("pkexec"),
                    {QStringLiteral("/usr/bin/pacman"), QStringLiteral("-Sy"), QStringLiteral("--needed"),
                     QStringLiteral("--noconfirm"), QStringLiteral("wine"), QStringLiteral("wine-mono"),
                     QStringLiteral("winetricks"), QStringLiteral("ntsync-autoload")});
    }

protected:
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (e->mimeData()->hasUrls()) e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override {
        for (const QUrl &u : e->mimeData()->urls()) {
            const QString p = u.toLocalFile();
            if (p.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive) || p.endsWith(QStringLiteral(".msi"), Qt::CaseInsensitive)) {
                if (wineInstalled()) inspectThenLaunch(p);
                else QMessageBox::information(this, QStringLiteral("KizRun"), QStringLiteral("Pasang Wine dulu lewat tombol di atas."));
                break;
            }
        }
    }
};

// Jalur CLI (--run dari shortcut): detached, tetapi tetap menulis log dan
// memakai pola environment yang terbukti (setProgram/setArguments +
// setProcessEnvironment + startDetached tanpa argumen).
static bool runDetachedLogged(const QString &path) {
    const QString lp = newLogPath(path);
    QProcess proc;
    proc.setProgram(QStringLiteral("/bin/sh"));
    proc.setArguments({QStringLiteral("-c"), wineCommandLine(path, lp)});
    proc.setProcessEnvironment(wineEnv());
    proc.setWorkingDirectory(QFileInfo(path).absolutePath());
    QDir().mkpath(prefixPath());
    return proc.startDetached();
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kizrun"));
    const QStringList args = app.arguments();
    const int ri = args.indexOf(QStringLiteral("--run"));
    if (ri >= 0 && ri + 1 < args.size()) {
        if (!wineInstalled()) {
            QMessageBox::critical(nullptr, QStringLiteral("KizRun"), QStringLiteral("Wine belum terpasang. Buka KizRun untuk memasangnya."));
            return 1;
        }
        const QString target = args.at(ri + 1);
        if (target.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
            const PeInfo pi = inspectPe(target);
            if (pi.valid && pi.arm) {
                QMessageBox::critical(nullptr, QStringLiteral("KizRun"),
                    QStringLiteral("Aplikasi ini untuk prosesor ARM dan tidak bisa dijalankan oleh Wine x86/x64."));
                return 1;
            }
        }
        if (runDetachedLogged(target)) {
            rememberPath(target);
            makeShortcut(target);
            return 0;
        }
        return 1;
    }
    if (args.size() > 1 && QFile::exists(args.at(1)) && wineInstalled()) {
        if (runDetachedLogged(args.at(1))) {
            rememberPath(args.at(1));
            makeShortcut(args.at(1));
        }
        return 0;
    }
    KizRun w;
    w.show();
    return app.exec();
}
#include "kizrun.moc"
