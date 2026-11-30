// kizos-island — Dynamic Island ala macOS untuk KizOS.
// Pil melayang di tengah atas layar:
//  - Idle     : lingkaran gradien/maskot + kata (bisa diganti-ganti).
//  - Musik    : info lagu dari pemutar media (MPRIS/D-Bus) + equalizer
//               bergerak; klik = play/pause.
//  - Notif    : membesar sesaat saat perangkat Bluetooth tersambung (BlueZ)
//               atau saat tugas agen AI selesai.
//  - Panel    : klik pil membuka panel 6 tab: Agen AI, Sistem (statistik
//               CPU/RAM/Disk/Uptime live dari /proc), Fokus (timer Pomodoro
//               25/5/15 menit; hitung mundur tampil di pil saat panel
//               tertutup dan notif muncul saat sesi selesai), Musik
//               (kontrol MPRIS), Pintasan (buka aplikasi KizOS), Cuaca
//               (Open-Meteo, kota bisa diganti di tab). Bar tab
//               menampilkan 3 tab dan bisa digeser dengan tombol < >,
//               roda mouse, atau seret.
//  - Panel AI : tab agen AI. Agen bekerja memakai API key
//               milik pengguna sendiri (diisi dulu di KizOS Settings ->
//               tersimpan lokal di ~/.config/kizos/ai-keys.conf, mode 600).
//               Panel menampilkan SISA TOKEN/limit dari header rate-limit
//               provider dan STATUS tugas (berjalan / selesai / gagal).
//               Hasil tugas disimpan ke ~/hasil-agen-ai-<provider>.txt.
// Provider: OpenAI (ChatGPT), Anthropic (Claude), Google (Gemini).
// Base URL OpenAI bisa diganti di island.conf (ai_base_openai) untuk
// endpoint kompatibel OpenAI lain (OpenRouter, Groq, Ollama lokal, dll).
// Klik kanan: ganti maskot & kata, atau tutup.
// Ditulis untuk KizOS. Lisensi: MIT.

#include <QApplication>
#include <QWidget>
#include <QBitmap>
#include <QResizeEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QTimer>
#include <QSettings>
#include <QMenu>
#include <QPushButton>
#include <QLineEdit>
#include <QLabel>
#include <QProgressBar>
#include <sys/statvfs.h>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QNetworkProxyFactory>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrl>
#include <QScreen>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusArgument>
#include <QIcon>
#include <QMouseEvent>
#include <QEnterEvent>
#include <QWheelEvent>
#include <QProcess>
#include <QFile>
#include <QDir>
#include <QElapsedTimer>
#include <cmath>

class Island : public QWidget {
public:
    enum Mode { Idle, Music, Notice, Panel };
    Mode mode = Idle;
    Mode modeBeforeNotice = Idle;

    QSettings cfg;
    QSettings themeCfg;
    QColor accentCol{"#0a84ff"};
    QString mascot, word;
    QPixmap mascotPix;

    // musik (MPRIS)
    QString mprisService, trackTitle, trackArtist, playState;
    // bluetooth
    QMap<QString, QString> btConnected;
    bool btPrimed = false;
    QString noticeText;

    // agen AI
    QNetworkAccessManager net;
    QString aiProvider = "openai";   // openai | anthropic | gemini
    bool aiBusy = false;
    QElapsedTimer aiClock;
    QString aiStatus = "siap";
    QString aiQuota = "sisa token: —";

    QTimer mprisTimer, btTimer, eqTimer, noticeTimer, aiTick;
    int eqPhase = 0;

    QWidget *panelBox = nullptr;
    QLineEdit *taskEdit = nullptr;
    QLabel *statusLabel = nullptr;
    QPushButton *provBtn[3];

    bool hovered = false;

    // tab panel: 0 Agen AI, 1 Sistem, 2 Fokus (Pomodoro), 3 Musik, 4 Pintasan,
    // 5 Cuaca. Bar tab menampilkan 3 tab sekaligus; sisanya digeser dengan
    // tombol < dan >, roda mouse, atau seret (permintaan user 27 Nov 2026).
    static const int TAB_COUNT = 6;
    static const int TAB_VISIBLE = 3;
    int curTab = 0;
    int tabOffset = 0;
    QPushButton *tabBtn[TAB_COUNT];
    QPushButton *tabPrevBtn = nullptr, *tabNextBtn = nullptr;
    QWidget *aiBox = nullptr, *sysBox = nullptr, *pomoBox = nullptr;
    QWidget *musBox = nullptr, *quickBox = nullptr;
    QLabel *musTitle = nullptr, *musArtist = nullptr;
    QPushButton *musPlayBtn = nullptr;
    int dragStartX = -1;
    // cuaca (Open-Meteo, tanpa API key; lokasi di QSettings wx/*)
    QWidget *wxBox = nullptr;
    QLabel *wxTemp = nullptr, *wxCond = nullptr, *wxMeta = nullptr;
    QLabel *wxDay[3] = {nullptr, nullptr, nullptr};
    QLabel *wxCityLbl = nullptr, *wxStatus = nullptr;
    QLineEdit *wxCityEdit = nullptr;
    QPushButton *wxEditBtn = nullptr, *wxSaveBtn = nullptr;
    bool wxBusy = false;
    qint64 wxLastFetch = 0;
    // statistik sistem
    QProgressBar *cpuBar = nullptr, *ramBar = nullptr, *diskBar = nullptr;
    QLabel *cpuVal = nullptr, *ramVal = nullptr, *diskVal = nullptr, *sysInfo = nullptr;
    long long prevIdle = -1, prevTotal = 0;
    QTimer sysTimer;
    // pomodoro
    int pomoTotal = 25 * 60, pomoLeft = 25 * 60;
    bool pomoRun = false;
    QString pomoKind = "Fokus";
    QLabel *pomoTime = nullptr;
    QPushButton *pomoStart = nullptr;
    QTimer pomoTimer;

    Island()
        : cfg(QSettings::IniFormat, QSettings::UserScope, "kizos", "island"),
          themeCfg("kizos", "theme")
    {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        setAttribute(Qt::WA_TranslucentBackground);
        setContextMenuPolicy(Qt::CustomContextMenu);
        setMouseTracking(true);

        mascot = cfg.value("mascot", "kiz").toString();
        word = cfg.value("word", "KizOS").toString();
        loadMascot();

        buildPanel();
        refreshAccent();
        setGeometry(targetRect(Idle));
        show();

        connect(&mprisTimer, &QTimer::timeout, this, [this] { pollMpris(); });
        mprisTimer.start(2000);
        connect(&btTimer, &QTimer::timeout, this, [this] { pollBluetooth(); });
        btTimer.start(3000);
        connect(&eqTimer, &QTimer::timeout, this, [this] { eqPhase++; update(); });
        eqTimer.start(130);
        noticeTimer.setSingleShot(true);
        connect(&noticeTimer, &QTimer::timeout, this, [this] {
            setMode(modeBeforeNotice == Panel ? Idle : modeBeforeNotice);
        });
        connect(&aiTick, &QTimer::timeout, this, [this] {
            if (aiBusy) {
                aiStatus = QString("tugas berjalan… %1 dtk").arg(aiClock.elapsed() / 1000);
                refreshStatus();
            }
        });
        aiTick.start(500);
        connect(&sysTimer, &QTimer::timeout, this, [this] {
            refreshAccent();
            if (mode == Panel && curTab == 1) pollSys();
        });
        sysTimer.start(1000);
        connect(&pomoTimer, &QTimer::timeout, this, [this] { pomoTick(); });
        pomoTimer.start(1000);
        pollMpris();
        pollBluetooth();
    }

    // Lebar pil Idle/Notice MENGIKUTI isi (hug content) supaya maskot + kata
    // selalu seimbang kiri-kanan di tengah pil — bukan pil lebar tetap dengan
    // isi menempel di kiri (keluhan user v0.4.2: "posisi ga sesuai").
    int contentWidth(const QString &text, int ptSize, bool bold, int badgeW) const {
        QFont f; f.setPointSize(ptSize); f.setBold(bold);
        QFontMetrics fm(f);
        return badgeW + (badgeW > 0 ? 10 : 0) + fm.horizontalAdvance(text);
    }

    QString pomoText() const {
        return QString("%1:%2").arg(pomoLeft / 60, 2, 10, QChar('0'))
                               .arg(pomoLeft % 60, 2, 10, QChar('0'));
    }

    // Teks pil Idle: saat sesi Pomodoro sudah dimulai (belum selesai), pil
    // menampilkan hitung mundur — perilaku khas Dynamic Island.
    QString displayWord() const {
        if (pomoLeft > 0 && pomoLeft < pomoTotal)
            return pomoKind + " " + pomoText();
        return word;
    }

    QRect targetRect(Mode m) const {
        QRect scr = QGuiApplication::primaryScreen()->geometry();
        int w = 280, h = 38;
        if (m == Idle) {
            int badge = (mascot == "none") ? 0 : 28;
            w = qBound(150, 36 + contentWidth(displayWord(), 13, true, badge), 360);
        }
        if (m == Music) { w = 420; h = 44; }
        if (m == Notice) {
            int badge = noticeText.startsWith("Bluetooth") ? 22 : 0;
            w = qBound(240, 36 + contentWidth(noticeText, 11, false, badge), 520);
            h = 44;
        }
        if (m == Panel) { w = 440; h = 300; }
        return QRect(scr.center().x() - w / 2, scr.top() + 36, w, h);
    }

    // Animasi ulang ke rect target walau mode tidak berubah (maskot/kata ganti).
    void retarget() {
        auto *anim = new QPropertyAnimation(this, "geometry", this);
        anim->setDuration(300);
        QEasingCurve ec(QEasingCurve::OutBack);
        ec.setOvershoot(1.05);
        anim->setEasingCurve(ec);
        anim->setEndValue(targetRect(mode));
        anim->start(QAbstractAnimation::DeleteWhenStopped);
        update();
    }

    void setMode(Mode m) {
        if (mode == m) { update(); return; }
        mode = m;
        panelBox->setVisible(m == Panel);
        auto *anim = new QPropertyAnimation(this, "geometry", this);
        if (m == Panel) {
            // Membuka panel: pegas halus ala Dynamic Island (sedikit overshoot).
            anim->setDuration(430);
            QEasingCurve ec(QEasingCurve::OutBack);
            ec.setOvershoot(1.12);
            anim->setEasingCurve(ec);
        } else {
            anim->setDuration(300);
            anim->setEasingCurve(QEasingCurve::OutQuint);
        }
        anim->setEndValue(targetRect(m));
        anim->start(QAbstractAnimation::DeleteWhenStopped);
        update();
    }

    void loadMascot() {
        mascotPix = QPixmap();
        if (mascot == "robot" || mascot == "blob" || mascot == "cat") {
            QString p = "/usr/share/kizos/mascots/" + mascot + ".png";
            if (QFile::exists(p)) mascotPix.load(p);
        }
    }

    // ---------- Panel (3 tab: Agen AI / Sistem / Fokus) ----------
    void buildPanel() {
        panelBox = new QWidget(this);
        panelBox->setGeometry(0, 0, 440, 300);
        panelBox->setVisible(false);

        const char *tabNames[TAB_COUNT] = {"Agen AI", "Sistem", "Fokus", "Musik", "Pintasan", "Cuaca"};
        for (int i = 0; i < TAB_COUNT; i++) {
            auto *b = new QPushButton(tabNames[i], panelBox);
            b->setCursor(Qt::PointingHandCursor);
            connect(b, &QPushButton::clicked, this, [this, i] { selectTab(i); });
            tabBtn[i] = b;
        }
        // Tombol geser < dan > di ujung bar tab (gayanya diatur layoutTabs).
        tabPrevBtn = new QPushButton("<", panelBox);
        tabPrevBtn->setCursor(Qt::PointingHandCursor);
        tabPrevBtn->setGeometry(10, 52, 30, 30);
        connect(tabPrevBtn, &QPushButton::clicked, this, [this] { shiftTabs(-1); });
        tabNextBtn = new QPushButton(">", panelBox);
        tabNextBtn->setCursor(Qt::PointingHandCursor);
        tabNextBtn->setGeometry(400, 52, 30, 30);
        connect(tabNextBtn, &QPushButton::clicked, this, [this] { shiftTabs(1); });
        panelBox->installEventFilter(this);

        // --- Tab Agen AI ---
        aiBox = new QWidget(panelBox);
        aiBox->setGeometry(0, 92, 440, 208);
        const char *names[3] = {"ChatGPT", "Claude", "Gemini"};
        const char *keys[3] = {"openai", "anthropic", "gemini"};
        for (int i = 0; i < 3; i++) {
            auto *b = new QPushButton(names[i], aiBox);
            b->setCursor(Qt::PointingHandCursor);
            b->setCheckable(true);
            b->setGeometry(14 + i * 140, 0, 132, 34);
            QString prov = keys[i];
            connect(b, &QPushButton::clicked, this, [this, prov] { selectProvider(prov); });
            provBtn[i] = b;
        }
        selectProvider("openai");

        taskEdit = new QLineEdit(aiBox);
        taskEdit->setPlaceholderText("Tulis tugas untuk agen AI, lalu Jalankan…");
        taskEdit->setStyleSheet("QLineEdit{background:#1b1b1f;color:#f2f2f5;border:1px solid #3a3a41;"
                                "border-radius:12px;padding:8px 10px;font-size:13px;}");
        taskEdit->setGeometry(14, 44, 412, 36);
        connect(taskEdit, &QLineEdit::returnPressed, this, [this] { runTask(false); });

        auto *run = new QPushButton("Jalankan Tugas", aiBox);
        run->setCursor(Qt::PointingHandCursor);
        run->setStyleSheet("QPushButton{background:#0a84ff;color:white;border:none;border-radius:12px;"
                           "padding:8px 4px;font-size:13px;font-weight:bold;}"
                           "QPushButton:hover{background:#1d4ed8;}");
        run->setGeometry(14, 90, 200, 36);
        connect(run, &QPushButton::clicked, this, [this] { runTask(false); });

        auto *cek = new QPushButton("Cek Sisa Token", aiBox);
        cek->setCursor(Qt::PointingHandCursor);
        cek->setStyleSheet("QPushButton{background:#2c2c31;color:#f2f2f5;border:none;border-radius:12px;"
                           "padding:8px 4px;font-size:13px;}"
                           "QPushButton:hover{background:#3a3a41;}");
        cek->setGeometry(226, 90, 200, 36);
        connect(cek, &QPushButton::clicked, this, [this] { runTask(true); });

        statusLabel = new QLabel(aiBox);
        statusLabel->setWordWrap(true);
        statusLabel->setStyleSheet("QLabel{color:#c9c9d1;font-size:12px;}");
        statusLabel->setGeometry(14, 134, 412, 60);
        refreshStatus();

        // --- Tab Sistem ---
        sysBox = new QWidget(panelBox);
        sysBox->setGeometry(0, 92, 440, 208);
        const char *rowNames[3] = {"CPU", "RAM", "Disk"};
        const char *rowColors[3] = {"#0a84ff", "#bf5af2", "#ff9f0a"};
        QProgressBar *bars[3];
        QLabel *vals[3];
        for (int i = 0; i < 3; i++) {
            auto *nm = new QLabel(rowNames[i], sysBox);
            nm->setStyleSheet("QLabel{color:#f2f2f5;font-size:12px;font-weight:bold;}");
            nm->setGeometry(14, i * 46, 60, 18);
            auto *vl = new QLabel("—", sysBox);
            vl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            vl->setStyleSheet("QLabel{color:#c9c9d1;font-size:12px;}");
            vl->setGeometry(286, i * 46, 140, 18);
            auto *bar = new QProgressBar(sysBox);
            bar->setRange(0, 100);
            bar->setValue(0);
            bar->setTextVisible(false);
            bar->setStyleSheet(QString("QProgressBar{background:#26262c;border:none;border-radius:4px;}"
                                       "QProgressBar::chunk{background:%1;border-radius:4px;}")
                                   .arg(rowColors[i]));
            bar->setGeometry(14, i * 46 + 23, 412, 8);
            bars[i] = bar; vals[i] = vl;
        }
        cpuBar = bars[0]; ramBar = bars[1]; diskBar = bars[2];
        cpuVal = vals[0]; ramVal = vals[1]; diskVal = vals[2];
        sysInfo = new QLabel(sysBox);
        sysInfo->setWordWrap(true);
        sysInfo->setStyleSheet("QLabel{color:#9a9aa2;font-size:12px;}");
        sysInfo->setGeometry(14, 146, 412, 52);

        // --- Tab Fokus (Pomodoro) ---
        pomoBox = new QWidget(panelBox);
        pomoBox->setGeometry(0, 92, 440, 208);
        pomoTime = new QLabel(pomoText(), pomoBox);
        pomoTime->setAlignment(Qt::AlignCenter);
        pomoTime->setStyleSheet("QLabel{color:#f2f2f5;font-size:32px;font-weight:bold;}");
        pomoTime->setGeometry(0, 2, 440, 48);
        const char *presetNames[3] = {"Fokus 25", "Istirahat 5", "Santai 15"};
        const int presetMins[3] = {25, 5, 15};
        const char *presetKinds[3] = {"Fokus", "Istirahat", "Santai"};
        for (int i = 0; i < 3; i++) {
            auto *b = new QPushButton(presetNames[i], pomoBox);
            b->setCursor(Qt::PointingHandCursor);
            b->setStyleSheet("QPushButton{background:#2c2c31;color:#f2f2f5;border:none;border-radius:12px;"
                             "padding:8px 4px;font-size:13px;} QPushButton:hover{background:#3a3a41;}");
            b->setGeometry(14 + i * 140, 60, 132, 32);
            int mins = presetMins[i];
            QString kind = presetKinds[i];
            connect(b, &QPushButton::clicked, this, [this, mins, kind] { setPomo(mins, kind); });
        }
        pomoStart = new QPushButton("Mulai", pomoBox);
        pomoStart->setCursor(Qt::PointingHandCursor);
        pomoStart->setStyleSheet("QPushButton{background:#34c759;color:white;border:none;border-radius:12px;"
                                 "padding:8px 4px;font-size:13px;font-weight:bold;}"
                                 "QPushButton:hover{background:#2db84e;}");
        pomoStart->setGeometry(14, 102, 200, 36);
        connect(pomoStart, &QPushButton::clicked, this, [this] { togglePomo(); });
        auto *reset = new QPushButton("Atur Ulang", pomoBox);
        reset->setCursor(Qt::PointingHandCursor);
        reset->setStyleSheet("QPushButton{background:#2c2c31;color:#f2f2f5;border:none;border-radius:12px;"
                             "padding:8px 4px;font-size:13px;} QPushButton:hover{background:#3a3a41;}");
        reset->setGeometry(226, 102, 200, 36);
        connect(reset, &QPushButton::clicked, this, [this] { setPomo(pomoTotal / 60, pomoKind); });
        auto *hint = new QLabel("Hitung mundur tampil di pil saat panel ditutup.\nSelesai → notif muncul otomatis.", pomoBox);
        hint->setAlignment(Qt::AlignCenter);
        hint->setStyleSheet("QLabel{color:#9a9aa2;font-size:12px;}");
        hint->setGeometry(0, 150, 440, 36);

        // --- Tab Musik (kontrol MPRIS) ---
        musBox = new QWidget(panelBox);
        musBox->setGeometry(0, 92, 440, 208);
        musTitle = new QLabel("Tidak ada pemutar media", musBox);
        musTitle->setAlignment(Qt::AlignCenter);
        musTitle->setStyleSheet("QLabel{color:#f2f2f5;font-size:15px;font-weight:bold;}");
        musTitle->setGeometry(14, 14, 412, 24);
        musArtist = new QLabel("Putar musik di Brave, VLC, atau Spotify untuk mengontrolnya dari sini.", musBox);
        musArtist->setAlignment(Qt::AlignCenter);
        musArtist->setWordWrap(true);
        musArtist->setStyleSheet("QLabel{color:#9a9aa2;font-size:12px;}");
        musArtist->setGeometry(14, 42, 412, 32);
        auto ctrlStyle = "QPushButton{background:#26262c;color:#f2f2f5;border:1px solid #3d3d45;border-radius:12px;padding:8px 4px;font-size:15px;} QPushButton:hover{background:#33333b;}";
        auto *prevB = new QPushButton("⏮", musBox);
        prevB->setCursor(Qt::PointingHandCursor);
        prevB->setStyleSheet(ctrlStyle);
        prevB->setGeometry(14, 92, 132, 40);
        connect(prevB, &QPushButton::clicked, this, [this] { mprisCall("Previous"); });
        musPlayBtn = new QPushButton("▶", musBox);
        musPlayBtn->setCursor(Qt::PointingHandCursor);
        musPlayBtn->setStyleSheet("QPushButton{background:#0a84ff;color:white;border:none;border-radius:12px;padding:8px 4px;font-size:15px;font-weight:bold;} QPushButton:hover{background:#1d4ed8;}");
        musPlayBtn->setGeometry(154, 92, 132, 40);
        connect(musPlayBtn, &QPushButton::clicked, this, [this] { mprisCall("PlayPause"); });
        auto *nextB = new QPushButton("⏭", musBox);
        nextB->setCursor(Qt::PointingHandCursor);
        nextB->setStyleSheet(ctrlStyle);
        nextB->setGeometry(294, 92, 132, 40);
        connect(nextB, &QPushButton::clicked, this, [this] { mprisCall("Next"); });
        auto *musHint = new QLabel("Klik pil saat mode Musik juga memutar atau menjeda lagu.", musBox);
        musHint->setAlignment(Qt::AlignCenter);
        musHint->setStyleSheet("QLabel{color:#9a9aa2;font-size:12px;}");
        musHint->setGeometry(0, 150, 440, 36);

        // --- Tab Pintasan (buka aplikasi KizOS) ---
        quickBox = new QWidget(panelBox);
        quickBox->setGeometry(0, 92, 440, 208);
        struct QuickApp { const char *label; const char *prog; const char *icon; };
        const QuickApp quickApps[6] = {
            {"Screenshot", "kizos-shot", "camera-photo"},
            {"Perekam", "kizos-rec", "media-record"},
            {"Pusat Kontrol", "kizos-cc", "preferences-system"},
            {"Clipboard", "kizos-clip", "edit-paste"},
            {"Store", "kizos-store-qt", "system-software-install"},
            {"Pengaturan", "kizos-settings-qt", "preferences-system"},
        };
        for (int i = 0; i < 6; i++) {
            auto *b = new QPushButton(quickApps[i].label, quickBox);
            b->setCursor(Qt::PointingHandCursor);
            QIcon ic = QIcon::fromTheme(quickApps[i].icon);
            if (!ic.isNull()) { b->setIcon(ic); b->setIconSize(QSize(20, 20)); }
            b->setStyleSheet("QPushButton{background:#26262c;color:#f2f2f5;border:1px solid #3d3d45;border-radius:12px;padding:8px 4px;font-size:13px;text-align:left;} QPushButton:hover{background:#33333b;}");
            b->setGeometry(14 + (i % 3) * 140, (i / 3) * 64 + 8, 132, 52);
            QString prog = quickApps[i].prog;
            connect(b, &QPushButton::clicked, this, [this, prog] {
                QProcess::startDetached(prog, QStringList());
                setMode(Idle);
            });
        }
        auto *qHint = new QLabel("Satu klik membuka aplikasi, panel island ikut tertutup.", quickBox);
        qHint->setAlignment(Qt::AlignCenter);
        qHint->setStyleSheet("QLabel{color:#9a9aa2;font-size:12px;}");
        qHint->setGeometry(0, 150, 440, 36);

        // --- Tab Cuaca (Open-Meteo) ---
        wxBox = new QWidget(panelBox);
        wxBox->setGeometry(0, 92, 440, 208);
        wxTemp = new QLabel("--°", wxBox);
        wxTemp->setStyleSheet("QLabel{color:#f2f2f5;font-size:34px;font-weight:bold;}");
        wxTemp->setGeometry(14, 4, 118, 48);
        wxCond = new QLabel("Memuat cuaca…", wxBox);
        wxCond->setStyleSheet("QLabel{color:#f2f2f5;font-size:15px;font-weight:bold;}");
        wxCond->setGeometry(132, 8, 294, 24);
        wxMeta = new QLabel("Butuh koneksi internet untuk data terbaru.", wxBox);
        wxMeta->setStyleSheet("QLabel{color:#9a9aa2;font-size:12px;}");
        wxMeta->setGeometry(132, 34, 294, 20);
        for (int i = 0; i < 3; i++) {
            wxDay[i] = new QLabel("…", wxBox);
            wxDay[i]->setAlignment(Qt::AlignCenter);
            wxDay[i]->setStyleSheet("QLabel{background:#26262c;color:#d7d7de;border:1px solid #3d3d45;border-radius:12px;font-size:12px;padding:6px 2px;}");
            wxDay[i]->setGeometry(14 + i * 140, 62, 132, 56);
        }
        wxCityLbl = new QLabel("Rembang", wxBox);
        wxCityLbl->setStyleSheet("QLabel{color:#d7d7de;font-size:13px;font-weight:bold;}");
        wxCityLbl->setGeometry(14, 134, 270, 30);
        auto btnStyle = "QPushButton{background:#26262c;color:#f2f2f5;border:1px solid #3d3d45;border-radius:12px;padding:6px 4px;font-size:12px;} QPushButton:hover{background:#33333b;}";
        wxEditBtn = new QPushButton("Ganti Kota", wxBox);
        wxEditBtn->setCursor(Qt::PointingHandCursor);
        wxEditBtn->setStyleSheet(btnStyle);
        wxEditBtn->setGeometry(316, 134, 110, 30);
        connect(wxEditBtn, &QPushButton::clicked, this, [this] {
            wxCityEdit->setText(cfg.value("wx/kota", "Rembang").toString());
            wxCityEdit->setVisible(true);
            wxSaveBtn->setVisible(true);
            wxCityLbl->setVisible(false);
            wxEditBtn->setVisible(false);
            wxCityEdit->setFocus();
            wxCityEdit->selectAll();
        });
        wxCityEdit = new QLineEdit(wxBox);
        wxCityEdit->setPlaceholderText("Nama kota, mis. Semarang");
        wxCityEdit->setStyleSheet("QLineEdit{background:#1b1b1f;color:#f2f2f5;border:1px solid #3d3d45;border-radius:12px;padding:6px 10px;font-size:13px;}");
        wxCityEdit->setGeometry(14, 134, 270, 30);
        wxCityEdit->setVisible(false);
        connect(wxCityEdit, &QLineEdit::returnPressed, this, [this] { saveCity(); });
        wxSaveBtn = new QPushButton("Simpan", wxBox);
        wxSaveBtn->setCursor(Qt::PointingHandCursor);
        wxSaveBtn->setStyleSheet("QPushButton{background:#0a84ff;color:white;border:none;border-radius:12px;padding:6px 4px;font-size:12px;font-weight:bold;} QPushButton:hover{background:#1d4ed8;}");
        wxSaveBtn->setGeometry(316, 134, 110, 30);
        wxSaveBtn->setVisible(false);
        connect(wxSaveBtn, &QPushButton::clicked, this, [this] { saveCity(); });
        wxStatus = new QLabel("", wxBox);
        wxStatus->setAlignment(Qt::AlignCenter);
        wxStatus->setStyleSheet("QLabel{color:#9a9aa2;font-size:12px;}");
        wxStatus->setGeometry(0, 172, 440, 28);

        wxInit();
        selectTab(0);
    }

    // Atur posisi dan gaya bar tab: hanya TAB_VISIBLE tab yang tampil di
    // antara tombol < dan >; gaya panah redup saat geser mentok.
    // Warna aksen tema aktif (Pengaturan > Tampilan > Template Tema),
    // disimpan di QSettings kizos/theme. Dicek ulang tiap detik lewat
    // sysTimer, jadi mengganti tema langsung terasa di Island.
    void refreshAccent() {
        themeCfg.sync();
        QColor c(themeCfg.value("accent", "#0a84ff").toString());
        if (!c.isValid()) c = QColor("#0a84ff");
        if (c == accentCol) return;
        accentCol = c;
        layoutTabs();
        restyleAccent();
        update();
    }

    void restyleAccent() {
        const QString a = accentCol.name();
        if (musPlayBtn) musPlayBtn->setStyleSheet(QString(
            "QPushButton{background:%1;color:white;border:none;border-radius:12px;padding:8px 4px;font-size:15px;font-weight:bold;}").arg(a));
        if (wxSaveBtn) wxSaveBtn->setStyleSheet(QString(
            "QPushButton{background:%1;color:white;border:none;border-radius:12px;padding:6px 4px;font-size:12px;font-weight:bold;}").arg(a));
    }

    void layoutTabs() {
        for (int i = 0; i < TAB_COUNT; i++) {
            int slot = i - tabOffset;
            bool vis = slot >= 0 && slot < TAB_VISIBLE;
            tabBtn[i]->setVisible(vis);
            if (vis) tabBtn[i]->setGeometry(48 + slot * 118, 52, 108, 30);
            tabBtn[i]->setStyleSheet(i == curTab
                ? QString("QPushButton{background:%1;color:white;border:none;border-radius:15px;padding:6px 4px;font-size:13px;font-weight:bold;}").arg(accentCol.name())
                : "QPushButton{background:#26262c;color:#d7d7de;border:1px solid #3d3d45;border-radius:15px;padding:6px 4px;font-size:13px;} QPushButton:hover{background:#33333b;}");
        }
        auto arrow = [](bool enabled) {
            return enabled
                ? "QPushButton{background:#26262c;color:#f2f2f5;border:1px solid #3d3d45;border-radius:15px;font-size:14px;font-weight:bold;} QPushButton:hover{background:#33333b;}"
                : "QPushButton{background:#1b1b1f;color:#5a5a63;border:1px solid #2c2c31;border-radius:15px;font-size:14px;font-weight:bold;}";
        };
        tabPrevBtn->setStyleSheet(arrow(tabOffset > 0));
        tabNextBtn->setStyleSheet(arrow(tabOffset < TAB_COUNT - TAB_VISIBLE));
    }

    void shiftTabs(int dir) {
        int no = qBound(0, tabOffset + dir, TAB_COUNT - TAB_VISIBLE);
        if (no == tabOffset) return;
        tabOffset = no;
        layoutTabs();
        update();
    }

    void selectTab(int t) {
        curTab = t;
        aiBox->setVisible(t == 0);
        sysBox->setVisible(t == 1);
        pomoBox->setVisible(t == 2);
        musBox->setVisible(t == 3);
        quickBox->setVisible(t == 4);
        wxBox->setVisible(t == 5);
        // Tab terpilih harus ikut terlihat: geser jendela tab seperlunya.
        if (t < tabOffset) tabOffset = t;
        if (t >= tabOffset + TAB_VISIBLE) tabOffset = t - TAB_VISIBLE + 1;
        layoutTabs();
        if (t == 1) pollSys();
        if (t == 3) refreshMusic();
        if (t == 5 && QDateTime::currentSecsSinceEpoch() - wxLastFetch > 900) fetchWeather();
        update();
    }

    // Geser dengan roda mouse dan seret di area bar tab panel.
    bool eventFilter(QObject *obj, QEvent *ev) override {
        if (obj == panelBox && mode == Panel) {
            if (ev->type() == QEvent::Wheel) {
                auto *w = static_cast<QWheelEvent *>(ev);
                if (w->angleDelta().y() != 0) {
                    shiftTabs(w->angleDelta().y() > 0 ? -1 : 1);
                    return true;
                }
            }
            if (ev->type() == QEvent::MouseButtonPress) {
                auto *m = static_cast<QMouseEvent *>(ev);
                if (m->position().y() >= 44 && m->position().y() <= 90)
                    dragStartX = int(m->position().x());
            }
            if (ev->type() == QEvent::MouseButtonRelease && dragStartX >= 0) {
                auto *m = static_cast<QMouseEvent *>(ev);
                int dx = int(m->position().x()) - dragStartX;
                dragStartX = -1;
                if (dx <= -40) { shiftTabs(1); return true; }
                if (dx >= 40) { shiftTabs(-1); return true; }
            }
        }
        return QWidget::eventFilter(obj, ev);
    }

    // ---------- Statistik sistem (dari /proc, tanpa dependensi luar) ----------
    void pollSys() {
        if (!cpuBar) return;
        QFile f("/proc/stat");
        if (f.open(QIODevice::ReadOnly)) {
            QStringList p = QString::fromUtf8(f.readLine()).split(' ', Qt::SkipEmptyParts);
            if (p.size() > 4 && p[0] == "cpu") {
                long long tot = 0, idleAll = p[4].toLongLong();
                for (int i = 1; i < p.size() && i <= 8; i++) tot += p[i].toLongLong();
                if (p.size() > 5) idleAll += p[5].toLongLong();
                if (prevIdle >= 0 && tot > prevTotal) {
                    double pct = 100.0 * (1.0 - double(idleAll - prevIdle) / double(tot - prevTotal));
                    cpuBar->setValue(int(pct));
                    cpuVal->setText(QString::number(pct, 'f', 0) + " %");
                }
                prevIdle = idleAll; prevTotal = tot;
            }
        }
        QFile m("/proc/meminfo");
        if (m.open(QIODevice::ReadOnly)) {
            long long totalKb = 0, availKb = 0;
            for (const QByteArray &line : m.readAll().split('\n')) {
                QStringList p = QString::fromUtf8(line).split(' ', Qt::SkipEmptyParts);
                if (p.size() >= 2 && p[0] == "MemTotal:") totalKb = p[1].toLongLong();
                if (p.size() >= 2 && p[0] == "MemAvailable:") availKb = p[1].toLongLong();
            }
            if (totalKb > 0) {
                double usedGb = (totalKb - availKb) / 1048576.0, totGb = totalKb / 1048576.0;
                ramBar->setValue(int(100.0 * (totalKb - availKb) / totalKb));
                ramVal->setText(QString("%1 / %2 GB")
                                    .arg(usedGb, 0, 'f', 1).arg(totGb, 0, 'f', 1));
            }
        }
        struct statvfs v;
        if (statvfs("/", &v) == 0 && v.f_blocks > 0) {
            double totGb = double(v.f_blocks) * v.f_frsize / 1073741824.0;
            double freeGb = double(v.f_bavail) * v.f_frsize / 1073741824.0;
            diskBar->setValue(int(100.0 * (totGb - freeGb) / totGb));
            diskVal->setText(QString("%1 / %2 GB")
                                 .arg(totGb - freeGb, 0, 'f', 1).arg(totGb, 0, 'f', 1));
        }
        QString up = "—";
        QFile u("/proc/uptime");
        if (u.open(QIODevice::ReadOnly)) {
            long long s = QString::fromUtf8(u.readAll()).split(' ').first().toDouble();
            up = QString("Uptime %1 j %2 m").arg(s / 3600).arg((s % 3600) / 60);
        }
        int procs = 0;
        for (const QString &d : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            bool ok = false; d.toInt(&ok); if (ok) procs++;
        }
        sysInfo->setText(up + QString("  •  %1 proses berjalan").arg(procs));
    }

    // ---------- Pomodoro ----------
    void setPomo(int minutes, const QString &kind) {
        pomoTotal = pomoLeft = minutes * 60;
        pomoKind = kind;
        pomoRun = false;
        if (pomoStart) pomoStart->setText("Mulai");
        refreshPomo();
        if (mode == Idle) retarget();
    }

    void refreshPomo() { if (pomoTime) pomoTime->setText(pomoText()); }

    void togglePomo() {
        if (pomoLeft <= 0) pomoLeft = pomoTotal;
        pomoRun = !pomoRun;
        pomoStart->setText(pomoRun ? "Jeda" : "Lanjut");
        refreshPomo();
        if (mode == Idle) retarget();
    }

    void pomoTick() {
        if (!pomoRun) return;
        if (pomoLeft > 0) pomoLeft--;
        refreshPomo();
        if (mode == Idle) {
            if (geometry() != targetRect(Idle)) retarget(); else update();
        }
        if (pomoLeft == 0) {
            pomoRun = false;
            if (pomoStart) pomoStart->setText("Mulai");
            modeBeforeNotice = Idle;
            noticeText = pomoKind == "Fokus" ? "Fokus selesai — waktunya istirahat"
                                             : pomoKind + " selesai — kembali fokus";
            setMode(Notice);
            noticeTimer.start(6000);
        }
    }

    void selectProvider(const QString &p) {
        aiProvider = p;
        const char *keys[3] = {"openai", "anthropic", "gemini"};
        for (int i = 0; i < 3; i++) {
            bool on = (p == keys[i]);
            provBtn[i]->setChecked(on);
            provBtn[i]->setStyleSheet(on
                ? "QPushButton{background:#0a84ff;color:white;border:none;border-radius:12px;padding:8px 4px;font-size:13px;font-weight:bold;}"
                : "QPushButton{background:#2c2c31;color:#f2f2f5;border:none;border-radius:12px;padding:8px 4px;font-size:13px;} QPushButton:hover{background:#3a3a41;}");
        }
        aiQuota = "sisa token: —";
        refreshStatus();
    }

    void refreshStatus() {
        if (!statusLabel) return;
        QString provName = aiProvider == "openai" ? "ChatGPT" : aiProvider == "anthropic" ? "Claude" : "Gemini";
        statusLabel->setText(QString("%1 • %2 • Status: %3")
                                 .arg(provName, aiQuota, aiStatus));
    }

    QMap<QString, QString> loadKeys() {
        QMap<QString, QString> out;
        QFile f(QDir::homePath() + "/.config/kizos/ai-keys.conf");
        if (f.open(QIODevice::ReadOnly)) {
            for (const QByteArray &line : f.readAll().split('\n')) {
                int i = line.indexOf('=');
                if (i > 0) out[line.left(i).trimmed()] = line.mid(i + 1).trimmed();
            }
        }
        return out;
    }

    void runTask(bool quotaOnly) {
        if (aiBusy) return;
        QMap<QString, QString> keys = loadKeys();
        QString keyName = aiProvider == "openai" ? "OPENAI_API_KEY"
                        : aiProvider == "anthropic" ? "ANTHROPIC_API_KEY" : "GEMINI_API_KEY";
        QString key = keys.value(keyName);
        if (key.isEmpty()) {
            aiStatus = "API key belum diisi — isi dulu di KizOS Settings";
            refreshStatus();
            return;
        }
        QString prompt = quotaOnly ? "ping" : taskEdit->text().trimmed();
        if (prompt.isEmpty()) { aiStatus = "tulis tugasnya dulu"; refreshStatus(); return; }

        QNetworkRequest req;
        QJsonObject body;
        if (aiProvider == "openai") {
            QString base = cfg.value("ai_base_openai", "https://api.openai.com").toString();
            req.setUrl(QUrl(base + "/v1/chat/completions"));
            req.setRawHeader("Authorization", ("Bearer " + key).toUtf8());
            body = {{"model", "gpt-4o-mini"},
                    {"max_tokens", quotaOnly ? 1 : 1024},
                    {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", prompt}}}}};
        } else if (aiProvider == "anthropic") {
            req.setUrl(QUrl("https://api.anthropic.com/v1/messages"));
            req.setRawHeader("x-api-key", key.toUtf8());
            req.setRawHeader("anthropic-version", "2023-06-01");
            body = {{"model", "claude-3-5-haiku-latest"},
                    {"max_tokens", quotaOnly ? 1 : 1024},
                    {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", prompt}}}}};
        } else {
            req.setUrl(QUrl("https://generativelanguage.googleapis.com/v1beta/models/"
                            "gemini-2.0-flash:generateContent?key=" + key));
            body = {{"contents", QJsonArray{QJsonObject{
                        {"parts", QJsonArray{QJsonObject{{"text", prompt}}}}}}}};
        }
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

        aiBusy = true;
        aiClock.restart();
        aiStatus = quotaOnly ? "mengecek sisa token…" : "tugas berjalan… 0 dtk";
        refreshStatus();

        QNetworkReply *rep = net.post(req, QJsonDocument(body).toJson());
        connect(rep, &QNetworkReply::finished, this, [this, rep, quotaOnly] {
            aiBusy = false;
            QByteArray data = rep->readAll();
            int http = rep->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

            // Sisa token dari header rate-limit (OpenAI & Anthropic mengirimnya).
            QString rem, lim;
            for (const auto &h : rep->rawHeaderPairs()) {
                QString n = QString::fromUtf8(h.first).toLower();
                if (n.endsWith("ratelimit-remaining-tokens") || n == "x-ratelimit-remaining-tokens")
                    rem = QString::fromUtf8(h.second);
                if (n.endsWith("ratelimit-limit-tokens") || n == "x-ratelimit-limit-tokens")
                    lim = QString::fromUtf8(h.second);
            }
            if (!rem.isEmpty())
                aiQuota = "sisa token: " + rem + (lim.isEmpty() ? "" : " / " + lim);

            if (rep->error() != QNetworkReply::NoError || http >= 300) {
                aiStatus = QString("gagal (HTTP %1) — periksa API key/koneksi").arg(http);
                refreshStatus();
                rep->deleteLater();
                return;
            }
            if (quotaOnly) {
                aiStatus = "cek token selesai";
                refreshStatus();
                rep->deleteLater();
                return;
            }
            // Ambil teks jawaban sesuai bentuk respons provider.
            QJsonObject root = QJsonDocument::fromJson(data).object();
            QString answer;
            if (aiProvider == "openai")
                answer = root["choices"].toArray().first()["message"].toObject()["content"].toString();
            else if (aiProvider == "anthropic")
                answer = root["content"].toArray().first()["text"].toString();
            else
                answer = root["candidates"].toArray().first()["content"].toObject()
                             ["parts"].toArray().first()["text"].toString();
            if (answer.isEmpty()) answer = "(jawaban kosong)";

            QString fname = QDir::homePath() + "/hasil-agen-ai-" + aiProvider + ".txt";
            QFile out(fname);
            if (out.open(QIODevice::WriteOnly))
                out.write(("Tugas: " + taskEdit->text() + "\n\n" + answer).toUtf8());

            aiStatus = "SELESAI — hasil di ~/hasil-agen-ai-" + aiProvider + ".txt";
            refreshStatus();
            modeBeforeNotice = Idle;
            noticeText = "Tugas AI selesai (" + aiProvider + ") — " + aiQuota;
            setMode(Notice);
            noticeTimer.start(6000);
            rep->deleteLater();
        });
    }

    // ---------- MPRIS ----------
    // Pemutar pilihan pengguna dibaca dari kunci music/player di
    // island.ini (diatur dari Pengaturan > Dynamic Island). Isinya
    // potongan nama layanan MPRIS, mis. "vlc" atau "spotify"; kosong
    // berarti Otomatis (pemutar mana pun yang sedang berjalan).
    QString musPrefFrag, musPrefName;
    bool musPrefMissing = false;
    void pollMpris() {
        cfg.sync();
        musPrefFrag = cfg.value("music/player").toString();
        musPrefName = cfg.value("music/playerName").toString();
        QDBusConnection bus = QDBusConnection::sessionBus();
        QDBusInterface names("org.freedesktop.DBus", "/org/freedesktop/DBus",
                             "org.freedesktop.DBus", bus);
        QDBusReply<QStringList> r = names.call("ListNames");
        QStringList all;
        if (r.isValid())
            for (const QString &n : r.value())
                if (n.startsWith("org.mpris.MediaPlayer2.")) all << n;
        QString svc;
        musPrefMissing = false;
        if (!musPrefFrag.isEmpty()) {
            for (const QString &n : all)
                if (n.contains(musPrefFrag, Qt::CaseInsensitive)) { svc = n; break; }
            if (svc.isEmpty()) musPrefMissing = true;
        } else if (!all.isEmpty()) {
            svc = all.first();
        }
        if (svc.isEmpty()) {
            if (mode == Music) setMode(Idle);
            mprisService.clear();
            trackTitle.clear();
            refreshMusic();
            return;
        }
        // Ambil properti lewat panggilan Properties.GetAll secara
        // eksplisit. property() bawaan QDBusInterface terbukti
        // mengembalikan nilai kosong untuk Metadata di pemutar asli
        // (terbukti di uji v1.6.0 dengan Brave: gdbus membaca
        // xesam:title dengan benar, island membaca kosong).
        QDBusInterface props(svc, "/org/mpris/MediaPlayer2",
                             "org.freedesktop.DBus.Properties", bus);
        QDBusReply<QVariantMap> pr = props.call("GetAll",
                             QString("org.mpris.MediaPlayer2.Player"));
        QVariantMap allProps = pr.isValid() ? pr.value() : QVariantMap();
        QString st = allProps.value("PlaybackStatus").toString();
        QVariant mv = allProps.value("Metadata");
        QVariantMap meta;
        if (mv.userType() == qMetaTypeId<QDBusArgument>())
            meta = qdbus_cast<QVariantMap>(mv);
        else
            meta = mv.toMap();
        QString title = meta.value("xesam:title").toString();
        QVariant av = meta.value("xesam:artist");
        QStringList artists;
        if (av.userType() == qMetaTypeId<QDBusArgument>())
            artists = qdbus_cast<QStringList>(av);
        else
            artists = av.toStringList();
        QString artist = artists.isEmpty() ? "" : artists.first();
        bool changed = (svc != mprisService || title != trackTitle || st != playState);
        mprisService = svc; trackTitle = title; trackArtist = artist; playState = st;
        if (title.isEmpty()) { if (mode == Music) setMode(Idle); refreshMusic(); return; }
        if (mode == Idle || mode == Music) setMode(Music);
        if (changed) { refreshMusic(); update(); }
    }

    // ---------- Cuaca (Open-Meteo, tanpa API key) ----------
    static QString wxGlyphText(int code, QString &glyph) {
        glyph = "☁";
        switch (code) {
            case 0: glyph = "☀"; return "Cerah";
            case 1: glyph = "🌤"; return "Cerah berawan";
            case 2: glyph = "⛅"; return "Berawan sebagian";
            case 3: glyph = "☁"; return "Mendung";
            case 45: case 48: glyph = "🌫"; return "Berkabut";
            case 51: case 53: case 55: glyph = "🌦"; return "Gerimis";
            case 56: case 57: glyph = "🌦"; return "Gerimis beku";
            case 61: glyph = "🌧"; return "Hujan ringan";
            case 63: glyph = "🌧"; return "Hujan";
            case 65: glyph = "🌧"; return "Hujan lebat";
            case 66: case 67: glyph = "🌧"; return "Hujan beku";
            case 71: case 73: case 75: case 77: glyph = "❄"; return "Salju";
            case 80: glyph = "🌦"; return "Hujan lokal ringan";
            case 81: glyph = "🌦"; return "Hujan lokal";
            case 82: glyph = "🌦"; return "Hujan lokal lebat";
            case 85: case 86: glyph = "❄"; return "Salju lokal";
            case 95: glyph = "⛈"; return "Badai petir";
            case 96: case 99: glyph = "⛈"; return "Badai petir, hujan es";
            default: return "Tidak diketahui";
        }
    }

    void wxInit() {
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        wxCityLbl->setText(cfg.value("wx/kota", "Rembang").toString());
        QByteArray cache = cfg.value("wx/cache").toByteArray();
        if (!cache.isEmpty()) {
            QJsonObject root = QJsonDocument::fromJson(cache).object();
            if (!root.isEmpty()) renderWx(root);
            qint64 t = cfg.value("wx/cacheTime", 0).toLongLong();
            if (t > 0)
                wxStatus->setText("Data terakhir pukul " +
                    QDateTime::fromSecsSinceEpoch(t).toString("HH.mm") + ". Memperbarui…");
        }
        auto *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this] { fetchWeather(); });
        timer->start(30 * 60 * 1000);
        QTimer::singleShot(4000, this, [this] { fetchWeather(); });
    }

    void fetchWeather() {
        if (wxBusy) return;
        wxBusy = true;
        double lat = cfg.value("wx/lat", -6.7063).toDouble();
        double lon = cfg.value("wx/lon", 111.3417).toDouble();
        QString url = QString("https://api.open-meteo.com/v1/forecast?latitude=%1&longitude=%2"
            "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
            "&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=4")
            .arg(lat, 0, 'f', 4).arg(lon, 0, 'f', 4);
        QNetworkRequest req{QUrl(url)};
        req.setHeader(QNetworkRequest::UserAgentHeader, "KizOS-Island");
        QNetworkReply *rep = net.get(req);
        connect(rep, &QNetworkReply::finished, this, [this, rep] {
            wxBusy = false;
            rep->deleteLater();
            if (rep->error() != QNetworkReply::NoError) {
                if (cfg.value("wx/cache").toByteArray().isEmpty()) {
                    wxCond->setText("Tidak ada koneksi");
                    wxStatus->setText("Periksa internet, lalu buka lagi tab ini.");
                } else {
                    wxStatus->setText("Tidak ada koneksi. Menampilkan data terakhir.");
                }
                return;
            }
            QByteArray data = rep->readAll();
            QJsonObject root = QJsonDocument::fromJson(data).object();
            if (root.isEmpty()) return;
            cfg.setValue("wx/cache", data);
            cfg.setValue("wx/cacheTime", QDateTime::currentSecsSinceEpoch());
            wxLastFetch = QDateTime::currentSecsSinceEpoch();
            renderWx(root);
            wxStatus->setText("Diperbarui pukul " + QDateTime::currentDateTime().toString("HH.mm") + ".");
        });
    }

    void renderWx(const QJsonObject &root) {
        QJsonObject cur = root.value("current").toObject();
        if (cur.isEmpty()) return;
        QString glyph;
        QString cond = wxGlyphText(cur.value("weather_code").toInt(), glyph);
        wxTemp->setText(QString::number(qRound(cur.value("temperature_2m").toDouble())) + "°");
        wxCond->setText(glyph + " " + cond);
        wxMeta->setText(QString("Lembap %1% • Angin %2 km/j")
            .arg(qRound(cur.value("relative_humidity_2m").toDouble()))
            .arg(qRound(cur.value("wind_speed_10m").toDouble())));
        QJsonObject daily = root.value("daily").toObject();
        QJsonArray times = daily.value("time").toArray();
        QJsonArray codes = daily.value("weather_code").toArray();
        QJsonArray tmax = daily.value("temperature_2m_max").toArray();
        QJsonArray tmin = daily.value("temperature_2m_min").toArray();
        static const char *hari[7] = {"Senin", "Selasa", "Rabu", "Kamis", "Jumat", "Sabtu", "Minggu"};
        for (int i = 0; i < 3; i++) {
            int d = i + 1;
            if (d >= times.size() || d >= codes.size() || d >= tmax.size() || d >= tmin.size()) break;
            QDate date = QDate::fromString(times.at(d).toString(), Qt::ISODate);
            QString g2;
            wxGlyphText(codes.at(d).toInt(), g2);
            QString nama = (d == 1) ? "Besok" : (date.isValid() ? hari[date.dayOfWeek() - 1] : "");
            wxDay[i]->setText(QString("%1\n%2  %3°–%4°").arg(nama, g2)
                .arg(qRound(tmin.at(d).toDouble())).arg(qRound(tmax.at(d).toDouble())));
        }
    }

    void saveCity() {
        QString name = wxCityEdit->text().trimmed();
        wxCityEdit->setVisible(false);
        wxSaveBtn->setVisible(false);
        wxCityLbl->setVisible(true);
        wxEditBtn->setVisible(true);
        if (name.isEmpty() || wxBusy) return;
        wxBusy = true;
        wxStatus->setText("Mencari kota " + name + "…");
        QString url = "https://geocoding-api.open-meteo.com/v1/search?name=" +
            QString(QUrl::toPercentEncoding(name)) + "&count=1&language=id&format=json";
        QNetworkRequest req{QUrl(url)};
        req.setHeader(QNetworkRequest::UserAgentHeader, "KizOS-Island");
        QNetworkReply *rep = net.get(req);
        connect(rep, &QNetworkReply::finished, this, [this, rep] {
            wxBusy = false;
            rep->deleteLater();
            QJsonArray results;
            if (rep->error() == QNetworkReply::NoError)
                results = QJsonDocument::fromJson(rep->readAll()).object().value("results").toArray();
            if (results.isEmpty()) {
                wxStatus->setText("Kota tidak ditemukan atau tidak ada koneksi.");
                return;
            }
            QJsonObject r = results.at(0).toObject();
            QString label = r.value("name").toString();
            cfg.setValue("wx/kota", label);
            cfg.setValue("wx/lat", r.value("latitude").toDouble());
            cfg.setValue("wx/lon", r.value("longitude").toDouble());
            cfg.remove("wx/cache");
            wxCityLbl->setText(label);
            wxStatus->setText("Kota diganti ke " + label + ". Memperbarui…");
            wxLastFetch = 0;
            fetchWeather();
        });
    }

    // ---------- Tab Musik ----------
    void mprisCall(const char *method) {
        if (mprisService.isEmpty()) return;
        QDBusInterface player(mprisService, "/org/mpris/MediaPlayer2",
                              "org.mpris.MediaPlayer2.Player",
                              QDBusConnection::sessionBus());
        player.call(method);
        QTimer::singleShot(350, this, [this] { pollMpris(); });
    }

    void refreshMusic() {
        if (!musTitle) return;
        if (musPrefMissing) {
            musTitle->setText(musPrefName + " tidak berjalan");
            musArtist->setText("Buka " + musPrefName + ", atau ganti pemutar di Pengaturan > Dynamic Island.");
            musPlayBtn->setText("▶");
            return;
        }
        if (mprisService.isEmpty()) {
            musTitle->setText("Tidak ada pemutar media");
            musArtist->setText("Putar musik di Brave, VLC, atau Spotify untuk mengontrolnya dari sini.");
            musPlayBtn->setText("▶");
            return;
        }
        if (trackTitle.isEmpty()) {
            musTitle->setText(musPrefName.isEmpty() ? "Pemutar media" : musPrefName);
            musArtist->setText("Belum memutar apa pun.");
            musPlayBtn->setText("▶");
            return;
        }
        QFontMetrics fm(musTitle->font());
        musTitle->setText(fm.elidedText(trackTitle, Qt::ElideRight, 400));
        musArtist->setText(trackArtist.isEmpty() ? "Artis tidak dikenal" : trackArtist);
        musPlayBtn->setText(playState == "Playing" ? "❚❚" : "▶");
    }

    // ---------- Bluetooth (BlueZ) ----------
    void pollBluetooth() {
        QDBusConnection sys = QDBusConnection::systemBus();
        if (!sys.isConnected()) return;
        QDBusInterface om("org.bluez", "/", "org.freedesktop.DBus.ObjectManager", sys);
        QDBusReply<QDBusArgument> r = om.call("GetManagedObjects");
        if (!r.isValid()) return;
        QMap<QDBusObjectPath, QMap<QString, QVariantMap>> objs;
        r.value() >> objs;
        QMap<QString, QString> now;
        for (auto it = objs.begin(); it != objs.end(); ++it) {
            const auto &ifaces = it.value();
            if (!ifaces.contains("org.bluez.Device1")) continue;
            QVariantMap props = ifaces.value("org.bluez.Device1");
            if (props.value("Connected").toBool()) {
                QString alias = props.value("Alias").toString();
                if (alias.isEmpty()) alias = props.value("Name").toString();
                now[it.key().path()] = alias.isEmpty() ? "Perangkat" : alias;
            }
        }
        if (btPrimed) {
            for (auto it = now.begin(); it != now.end(); ++it)
                if (!btConnected.contains(it.key())) {
                    modeBeforeNotice = (mode == Panel ? Idle : mode);
                    noticeText = "Bluetooth terhubung: " + it.value();
                    setMode(Notice);
                    noticeTimer.start(4200);
                }
        }
        btConnected = now;
        btPrimed = true;
    }

    // ---------- Interaksi ----------
    void enterEvent(QEnterEvent *) override { hovered = true; update(); }
    void leaveEvent(QEvent *) override { hovered = false; update(); }

    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::RightButton) { showMenu(e->globalPosition().toPoint()); return; }
        if (e->button() != Qt::LeftButton) return;
        // Tombol tutup (x) di pojok kanan atas Panel.
        if (mode == Panel && QRect(width() - 46, 6, 38, 32).contains(e->position().toPoint())) {
            setMode(Idle);
            return;
        }
        if (mode == Panel && e->position().y() > 50) return;
        if (mode == Music) {
            if (!mprisService.isEmpty()) {
                QDBusInterface player(mprisService, "/org/mpris/MediaPlayer2",
                                      "org.mpris.MediaPlayer2.Player",
                                      QDBusConnection::sessionBus());
                player.call("PlayPause");
            }
            return;
        }
        if (mode == Notice) { noticeTimer.stop(); setMode(Idle); return; }
        setMode(mode == Panel ? Idle : Panel);
    }

    void showMenu(const QPoint &pos) {
        QMenu menu;
        QMenu *m = menu.addMenu("Maskot");
        auto addM = [&](const QString &label, const QString &key) {
            QAction *a = m->addAction(label);
            a->setCheckable(true);
            a->setChecked(mascot == key);
            connect(a, &QAction::triggered, this, [this, key] {
                mascot = key; cfg.setValue("mascot", key); loadMascot(); retarget();
            });
        };
        addM("KizOS (lingkaran gradien + kata)", "kiz");
        addM("Robot", "robot");
        addM("Blob", "blob");
        addM("Kucing", "cat");
        addM("Tanpa maskot", "none");
        QAction *w = menu.addAction("Ganti kata…");
        connect(w, &QAction::triggered, this, [this] {
            static const QStringList words = {"KizOS", "Halo!", "Fokus", "Ngoding", "Santuy"};
            int i = words.indexOf(word);
            word = words.at((i + 1) % words.size());
            cfg.setValue("word", word);
            retarget();
        });
        menu.addSeparator();
        QAction *q = menu.addAction("Tutup Dynamic Island");
        connect(q, &QAction::triggered, this, [] { qApp->quit(); });
        menu.exec(pos);
    }

    // ---------- Bentuk jendela ----------
    // Masker mengikuti persis path rounded-rect paintEvent, sehingga bentuk
    // jendela X11 benar-benar pil/panel, bukan kotak. Tanpa ini picom
    // menggambar bayangan dan pembulatan sudut untuk kotak jendela penuh,
    // terlihat sebagai kotak di belakang pil (keluhan user 26 Nov 2026:
    // "di belakang dynamic island masih ada kotak-kotaknya"). Masker juga
    // membuat klik di sudut transparan menembus ke jendela di bawahnya.
    void updateMask() {
        if (width() <= 2 || height() <= 2) return;
        QBitmap bm(size());
        bm.clear();
        QPainter mp(&bm);
        QRectF box = QRectF(rect()).adjusted(1, 1, -1, -1);
        double radius = (mode == Panel) ? 34 : height() / 2.0 - 1;
        QPainterPath path;
        path.addRoundedRect(box, radius, radius);
        mp.fillPath(path, Qt::color1);
        mp.end();
        setMask(QRegion(bm));
    }
    void resizeEvent(QResizeEvent *) override { updateMask(); }

    // ---------- Gambar ----------
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF box = rect().adjusted(1, 1, -1, -1);
        QPainterPath path;
        // Radius mengikuti tinggi (pil kapsul penuh ala Dynamic Island asli);
        // mode Panel memakai radius besar tetap.
        double radius = (mode == Panel) ? 34 : height() / 2.0 - 1;
        path.addRoundedRect(box, radius, radius);
        // Liquid Glass: isi semi-transparan supaya blur picom
        // (blur-background) menembus dari belakang jendela, kilau (sheen)
        // gradasi putih di paruh atas, dan bingkai highlight 1px —
        // tiga ciri khas kaca Apple. Tanpa picom glass, tetap terbaca
        // sebagai kaca gelap di atas wallpaper.
        // Polesan v1.2.8: isi gradasi vertikal tiga titik (atas lebih
        // terang, bawah lebih dalam), pita gloss diagonal lembut, bayang
        // dasar di tepi bawah, dan bingkai ganda (luar + highlight dalam).
        const bool panel = (mode == Panel);
        QLinearGradient fill(box.topLeft(), box.bottomLeft());
        fill.setColorAt(0, QColor(32, 32, 44, panel ? 226 : 210));
        fill.setColorAt(0.5, QColor(17, 17, 25, panel ? 219 : 201));
        fill.setColorAt(1, QColor(8, 8, 13, panel ? 229 : 215));
        p.fillPath(path, fill);
        p.save();
        p.setClipPath(path);
        QLinearGradient sheen(box.topLeft(), QPointF(box.left(), box.top() + box.height() * 0.55));
        sheen.setColorAt(0, QColor(255, 255, 255, 54));
        sheen.setColorAt(1, QColor(255, 255, 255, 0));
        p.fillRect(QRectF(box.left(), box.top(), box.width(), box.height() * 0.55), sheen);
        QLinearGradient gloss(box.topLeft(), QPointF(box.right(), box.top() + box.height() * 0.9));
        gloss.setColorAt(0, QColor(255, 255, 255, 0));
        gloss.setColorAt(0.42, QColor(255, 255, 255, 9));
        gloss.setColorAt(0.55, QColor(255, 255, 255, 22));
        gloss.setColorAt(0.68, QColor(255, 255, 255, 9));
        gloss.setColorAt(1, QColor(255, 255, 255, 0));
        p.fillRect(box, gloss);
        QLinearGradient shade(QPointF(box.left(), box.bottom() - box.height() * 0.28), box.bottomLeft());
        shade.setColorAt(0, QColor(0, 0, 0, 0));
        shade.setColorAt(1, QColor(0, 0, 0, 66));
        p.fillRect(QRectF(box.left(), box.bottom() - box.height() * 0.28,
                          box.width(), box.height() * 0.28), shade);
        p.restore();
        p.setPen(QPen(QColor(255, 255, 255, hovered ? 88 : 58), 1));
        p.drawPath(path);
        QPainterPath inner;
        QRectF ibox = QRectF(rect()).adjusted(2.5, 2.5, -2.5, -2.5);
        inner.addRoundedRect(ibox, qMax(2.0, radius - 1.5), qMax(2.0, radius - 1.5));
        p.setPen(QPen(QColor(255, 255, 255, 24), 1));
        p.drawPath(inner);

        // Pusat vertikal mengikuti tinggi jendela (header Panel tetap 22).
        const int cy = (mode == Panel) ? 22 : height() / 2;
        int x = 16;

        if (mode == Panel) {
            drawBadge(&p, x, cy);
            p.setPen(QColor("#f2f2f5"));
            QFont f = font(); f.setPointSize(13); f.setWeight(QFont::DemiBold); p.setFont(f);
            p.drawText(QRect(56, cy - 12, width() - 80, 24), Qt::AlignVCenter,
                       curTab == 1 ? "Statistik Sistem"
                       : curTab == 2 ? "Fokus — Pomodoro"
                       : curTab == 3 ? "Musik"
                       : curTab == 4 ? "Pintasan Aplikasi"
                       : curTab == 5 ? "Cuaca"
                       : aiBusy ? "Agen AI — bekerja…" : "Agen AI KizOS");
            // Tombol tutup: lingkaran kaca redup + tanda x, pojok kanan atas.
            QPointF cc(width() - 27, cy);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, hovered ? 44 : 28));
            p.drawEllipse(cc, 11, 11);
            p.setPen(QColor(255, 255, 255, 205));
            f.setPointSize(10); f.setWeight(QFont::Normal); p.setFont(f);
            p.drawText(QRectF(cc.x() - 11, cc.y() - 11, 22, 22), Qt::AlignCenter, "✕");
            return;
        }
        if (mode == Notice) {
            const bool isBt = noticeText.startsWith("Bluetooth");
            // Chip lingkaran di kiri: hijau centang untuk kabar selesai,
            // netral untuk Bluetooth (ikon temanya digambar di atas chip).
            p.setPen(Qt::NoPen);
            if (isBt) {
                p.setBrush(QColor(255, 255, 255, 30));
                p.drawEllipse(QPoint(x + 12, cy), 12, 12);
                QIcon bt = QIcon::fromTheme("bluetooth");
                if (!bt.isNull()) bt.paint(&p, x + 2, cy - 10, 20, 20);
            } else {
                QLinearGradient cg(QPointF(x, cy - 12), QPointF(x, cy + 12));
                cg.setColorAt(0, QColor("#34c759"));
                cg.setColorAt(1, QColor("#1f9d4d"));
                p.setBrush(cg);
                p.drawEllipse(QPoint(x + 12, cy), 12, 12);
                p.setPen(QColor("white"));
                QFont cf = font(); cf.setPointSize(12); cf.setBold(true); p.setFont(cf);
                p.drawText(QRect(x, cy - 12, 24, 24), Qt::AlignCenter, "✓");
            }
            p.setPen(QColor("#f2f2f5"));
            QFont f = font(); f.setPointSize(11); p.setFont(f);
            QFontMetrics fm(f);
            p.drawText(QRect(x + 32, cy - 12, width() - x - 46, 24), Qt::AlignVCenter,
                       fm.elidedText(noticeText, Qt::ElideRight, width() - x - 46));
            return;
        }
        if (mode == Music) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#4ade80"));
            for (int i = 0; i < 4; i++) {
                double s = (playState == "Playing")
                    ? (0.35 + 0.65 * std::abs(std::sin(eqPhase * 0.7 + i * 1.3))) : 0.3;
                int bh = int(18 * s);
                p.drawRoundedRect(QRectF(x + i * 7, cy - bh / 2.0, 4, bh), 2, 2);
            }
            x += 36;
            p.setPen(QColor("#f2f2f5"));
            QFont f = font(); f.setPointSize(12); f.setBold(true); p.setFont(f);
            QFontMetrics fm(f);
            p.drawText(QRect(x, cy - 13, width() - x - 60, 24), Qt::AlignVCenter,
                       fm.elidedText(trackTitle, Qt::ElideRight, width() - x - 70));
            if (!trackArtist.isEmpty()) {
                p.setPen(QColor("#b9b9c0"));
                f.setBold(false); f.setPointSize(10); p.setFont(f);
                p.drawText(QRect(width() - 118, cy - 10, 104, 20),
                           Qt::AlignRight | Qt::AlignVCenter,
                           fm.elidedText(trackArtist, Qt::ElideRight, 104));
            }
            p.setPen(QColor("#9a9aa2"));
            f.setPointSize(11); f.setBold(true); p.setFont(f);
            p.drawText(QRect(width() - 40, cy - 11, 26, 22), Qt::AlignCenter,
                       playState == "Playing" ? "❚❚" : "▶");
            return;
        }
        // Idle
        drawBadge(&p, x, cy);
        int tx = (mascot == "none") ? 18 : 56;
        p.setPen(QColor("#f2f2f5"));
        QFont f = font(); f.setPointSize(13); f.setWeight(QFont::DemiBold); p.setFont(f);
        p.drawText(QRect(tx, cy - 12, width() - tx - 14, 24), Qt::AlignVCenter, displayWord());
    }

    void drawBadge(QPainter *p, int x, int cy) {
        if (mascot == "none") return;
        const int d = 28;
        QRect r(x, cy - d / 2, d, d);
        if (!mascotPix.isNull()) {
            QPainterPath clip;
            clip.addEllipse(r);
            p->save();
            p->setClipPath(clip);
            p->drawPixmap(r, mascotPix);
            p->restore();
        } else {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, QColor("#3b82f6"));
            g.setColorAt(1, QColor("#9333ea"));
            p->setPen(Qt::NoPen);
            p->setBrush(g);
            p->drawEllipse(r);
            // Kilau kecil di tepi atas lencana supaya terasa kaca, bukan datar.
            p->save();
            QPainterPath clip;
            clip.addEllipse(r);
            p->setClipPath(clip);
            QLinearGradient gl(r.topLeft(), QPointF(r.left(), r.top() + d * 0.55));
            gl.setColorAt(0, QColor(255, 255, 255, 64));
            gl.setColorAt(1, QColor(255, 255, 255, 0));
            p->fillRect(QRectF(r.left(), r.top(), d, d * 0.55), gl);
            p->restore();
            p->setPen(QColor("white"));
            QFont f = font(); f.setPointSize(15); f.setBold(true); p->setFont(f);
            p->drawText(r, Qt::AlignCenter, "K");
        }
        // Ring kemajuan Pomodoro mengelilingi lencana saat sesi berjalan,
        // ciri khas Dynamic Island untuk aktivitas yang sedang hidup.
        if (pomoTotal > 0 && pomoLeft > 0 && pomoLeft < pomoTotal) {
            QRectF ring = QRectF(r).adjusted(-3.5, -3.5, 3.5, 3.5);
            QPen track(QColor(255, 255, 255, 42), 2);
            track.setCapStyle(Qt::RoundCap);
            p->setPen(track);
            p->setBrush(Qt::NoBrush);
            p->drawEllipse(ring);
            double frac = 1.0 - double(pomoLeft) / double(pomoTotal);
            QPen prog(accentCol, 2);
            prog.setCapStyle(Qt::RoundCap);
            p->setPen(prog);
            p->drawArc(ring, 90 * 16, int(-360 * 16 * frac));
        }
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    // Nama aplikasi eksplisit supaya WM_CLASS selalu "kizos-island";
    // aturan picom (tanpa bayangan/bulat paksa untuk island) memakainya.
    app.setApplicationName(QStringLiteral("kizos-island"));
    // Inter adalah font tema KizOS; semua teks island memakainya supaya
    // sekeluarga dengan panel dan aplikasi Qt lain.
    QFont appFont(QStringLiteral("Inter"));
    appFont.setPointSize(11);
    app.setFont(appFont);
    app.setQuitOnLastWindowClosed(true);
    Island island;
    return app.exec();
}
