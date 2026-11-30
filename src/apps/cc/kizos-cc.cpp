// kizos-cc — Pusat Kontrol KizOS (gaya Control Center macOS)
// Ditulis dari nol untuk KizOS (lisensi MIT).
//
// Kartu kaca melayang di kanan atas berisi:
//   - 4 ubin toggle: WiFi (nmcli), Bluetooth (bluetoothctl),
//     Mode Gelap (kizos-theme-*), Liquid Glass (kizos-fx)
//   - Slider kecerahan (brightnessctl) dan volume (wpctl/PipeWire)
//   - Baris tombol: Screenshot, Clipboard, Pengaturan, Daya
// Perilaku toggle: menjalankan ulang binary ini menutup jendela yang
// sedang terbuka (pidfile di ~/.cache/kizos/cc.pid).
#include <QApplication>
#include <QWidget>
#include <QPushButton>
#include <QSlider>
#include <QLabel>
#include <QProcess>
#include <QPainter>
#include <QPainterPath>
#include <QFile>
#include <QDir>
#include <QSettings>
#include <QGuiApplication>
#include <QScreen>
#include <QKeyEvent>
#include <QTimer>
#include <csignal>
#include <unistd.h>

static QString run(const QString &prog, const QStringList &args, int ms = 2500) {
    QProcess p;
    p.start(prog, args);
    if (!p.waitForFinished(ms)) { p.kill(); return QString(); }
    return QString::fromUtf8(p.readAllStandardOutput());
}
static void detach(const QString &prog, const QStringList &args = {}) {
    QProcess::startDetached(prog, args);
}

static const char *CSS_TILE = R"(
QPushButton{ background:rgba(255,255,255,16); border:1px solid rgba(255,255,255,28);
  border-radius:16px; color:#f5f5f7; font-size:12px; font-weight:600;
  text-align:left; padding-left:12px; }
QPushButton:checked{ background:#0a84ff; border:1px solid #0a84ff; color:white; }
QPushButton:hover{ border:1px solid rgba(255,255,255,70); }
)";
static const char *CSS_ROUND = R"(
QPushButton{ background:rgba(255,255,255,16); border:1px solid rgba(255,255,255,28);
  border-radius:23px; color:#f5f5f7; font-size:15px; }
QPushButton:hover{ background:rgba(255,255,255,34); }
)";
static const char *CSS_SLIDER = R"(
QSlider::groove:horizontal{ height:6px; border-radius:3px; background:rgba(255,255,255,40); }
QSlider::sub-page:horizontal{ border-radius:3px; background:#f5f5f7; }
QSlider::handle:horizontal{ width:20px; height:20px; margin:-7px 0; border-radius:10px;
  background:white; border:1px solid rgba(0,0,0,90); }
QSlider::groove:horizontal:disabled{ background:rgba(255,255,255,14); }
)";

class GlassWin : public QWidget {
public:
    GlassWin() {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Popup);
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(336, 446);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF box = rect().adjusted(1, 1, -1, -1);
        QPainterPath path;
        path.addRoundedRect(box, 24, 24);
        p.fillPath(path, QColor(18, 18, 24, 228));
        p.save();
        p.setClipPath(path);
        QLinearGradient sheen(box.topLeft(), QPointF(box.left(), box.top() + box.height() * 0.5));
        sheen.setColorAt(0, QColor(255, 255, 255, 40));
        sheen.setColorAt(1, QColor(255, 255, 255, 0));
        p.fillRect(QRectF(box.left(), box.top(), box.width(), box.height() * 0.5), sheen);
        p.restore();
        p.setPen(QPen(QColor(255, 255, 255, 52), 1));
        p.drawPath(path);
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) close();
        else QWidget::keyPressEvent(e);
    }
};

int main(int argc, char **argv) {
    // --- Perilaku toggle lewat pidfile ---
    QString cacheDir = QDir::homePath() + "/.cache/kizos";
    QDir().mkpath(cacheDir);
    QString pidPath = cacheDir + "/cc.pid";
    if (QFile::exists(pidPath)) {
        QFile f(pidPath);
        if (f.open(QIODevice::ReadOnly)) {
            qint64 old = f.readAll().trimmed().toLongLong();
            if (old > 0 && ::kill((pid_t)old, 0) == 0) {
                ::kill((pid_t)old, SIGTERM);
                QFile::remove(pidPath);
                return 0;
            }
        }
        QFile::remove(pidPath);
    }

    QApplication app(argc, argv);
    {
        QFile f(pidPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(QByteArray::number(QCoreApplication::applicationPid()));
    }
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        QFile::remove(QDir::homePath() + "/.cache/kizos/cc.pid");
    });

    auto *w = new GlassWin();

    auto *title = new QLabel("Pusat Kontrol", w);
    title->setGeometry(18, 14, 200, 24);
    title->setStyleSheet("color:white;font-size:15px;font-weight:700;");
    auto *closeBtn = new QPushButton("✕", w);
    closeBtn->setGeometry(292, 12, 28, 28);
    closeBtn->setStyleSheet("QPushButton{background:rgba(255,255,255,16);border:none;border-radius:14px;color:#ddd;font-size:12px;}QPushButton:hover{background:rgba(255,255,255,40);}");
    QObject::connect(closeBtn, &QPushButton::clicked, w, &QWidget::close);

    // --- Ubin toggle 2x2 ---
    struct Tile { QPushButton *btn; QLabel *sub; };
    auto makeTile = [&](int x, int y, const QString &name) {
        auto *b = new QPushButton(name, w);
        b->setGeometry(x, y, 146, 62);
        b->setCheckable(true);
        b->setStyleSheet(CSS_TILE);
        auto *s = new QLabel(w);
        s->setGeometry(x + 12, y + 36, 126, 16);
        s->setStyleSheet("color:rgba(255,255,255,170);font-size:10px;background:transparent;");
        return Tile{b, s};
    };
    Tile wifi = makeTile(18, 48, "WiFi");
    Tile bt = makeTile(172, 48, "Bluetooth");
    Tile dark = makeTile(18, 118, "Mode Gelap");
    Tile glass = makeTile(172, 118, "Liquid Glass");

    auto refresh = [&] {
        // WiFi
        bool wifiOn = run("nmcli", {"-t", "-f", "WIFI", "general"}).trimmed() == "enabled";
        wifi.btn->setChecked(wifiOn);
        QString ssid = run("nmcli", {"-t", "-f", "NAME", "connection", "show", "--active"})
                           .split('\n').value(0).trimmed();
        wifi.sub->setText(wifiOn ? (ssid.isEmpty() ? "Terhubung" : ssid) : "Mati");
        // Bluetooth
        bool btOn = run("bluetoothctl", {"show"}).contains("Powered: yes");
        bt.btn->setChecked(btOn);
        bt.sub->setText(btOn ? "Nyala" : "Mati");
        // Mode gelap dari tema GTK aktif
        QSettings gtk(QDir::homePath() + "/.config/gtk-3.0/settings.ini", QSettings::IniFormat);
        bool isDark = gtk.value("Settings/gtk-theme-name", "WhiteSur-Light").toString().contains("Dark");
        dark.btn->setChecked(isDark);
        dark.sub->setText(isDark ? "Gelap" : "Terang");
        // Liquid Glass dari fx.conf
        QSettings fx(QDir::homePath() + "/.config/kizos/fx.conf", QSettings::IniFormat);
        bool gl = fx.value("GLASS", 1).toInt() == 1;
        glass.btn->setChecked(gl);
        glass.sub->setText(gl ? "Nyala" : "Mati");
    };
    QObject::connect(wifi.btn, &QPushButton::clicked, [&] {
        detach("nmcli", {"radio", "wifi", wifi.btn->isChecked() ? "on" : "off"});
        QTimer::singleShot(900, [&] { refresh(); });
    });
    QObject::connect(bt.btn, &QPushButton::clicked, [&] {
        detach("bluetoothctl", {"power", bt.btn->isChecked() ? "on" : "off"});
        QTimer::singleShot(900, [&] { refresh(); });
    });
    QObject::connect(dark.btn, &QPushButton::clicked, [&] {
        detach(dark.btn->isChecked() ? "kizos-theme-dark" : "kizos-theme-light");
        dark.sub->setText(dark.btn->isChecked() ? "Gelap" : "Terang");
    });
    QObject::connect(glass.btn, &QPushButton::clicked, [&] {
        detach("kizos-fx", {glass.btn->isChecked() ? "glass" : "lite"});
        glass.sub->setText(glass.btn->isChecked() ? "Nyala" : "Mati");
    });

    // --- Kartu slider ---
    auto *card = new QWidget(w);
    card->setGeometry(18, 192, 300, 128);
    card->setStyleSheet("background:rgba(255,255,255,12);border:1px solid rgba(255,255,255,22);border-radius:16px;");
    auto mkRow = [&](int y, const QString &label) {
        auto *l = new QLabel(label, card);
        l->setGeometry(14, y, 110, 20);
        l->setStyleSheet("color:#f5f5f7;font-size:12px;font-weight:600;border:none;background:transparent;");
        auto *s = new QSlider(Qt::Horizontal, card);
        s->setGeometry(14, y + 22, 272, 24);
        s->setRange(0, 100);
        s->setStyleSheet(CSS_SLIDER);
        return s;
    };
    QSlider *sBright = mkRow(10, "☀  Kecerahan");
    QSlider *sVol = mkRow(68, "🔊  Volume");

    QString bout = run("brightnessctl", {"-m"});
    if (bout.contains(',')) {
        int pct = bout.split(',').value(3).remove('%').trimmed().toInt();
        sBright->setValue(pct);
    } else sBright->setEnabled(false);
    QObject::connect(sBright, &QSlider::valueChanged, [](int v) {
        detach("brightnessctl", {"set", QString::number(v) + "%"});
    });
    QString vout = run("wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"});
    if (vout.contains("Volume:")) {
        double vol = vout.split(':').value(1).trimmed().split(' ').value(0).toDouble();
        sVol->setValue(int(vol * 100));
    } else sVol->setEnabled(false);
    QObject::connect(sVol, &QSlider::valueChanged, [](int v) {
        detach("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@",
                         QString::number(v / 100.0, 'f', 2)});
    });

    // --- Baris tombol bawah ---
    struct Act { const char *icon; const char *tip; QString prog; QStringList args; };
    QList<Act> acts = {
        {"📸", "Screenshot", "kizos-shot", {}},
        {"📋", "Clipboard", "kizos-clip", {}},
        {"⚙", "Pengaturan", "kizos-settings-qt", {}},
        {"⏻", "Daya", "lxqt-leave", {}},
    };
    for (int i = 0; i < acts.size(); ++i) {
        auto *b = new QPushButton(acts[i].icon, w);
        b->setGeometry(18 + i * 78, 336, 46, 46);
        b->setStyleSheet(CSS_ROUND);
        b->setToolTip(acts[i].tip);
        QString prog = acts[i].prog; QStringList args = acts[i].args;
        QObject::connect(b, &QPushButton::clicked, [prog, args, w] {
            detach(prog, args);
            w->close();
        });
    }
    auto *hint = new QLabel("Screenshot • Clipboard • Pengaturan • Daya", w);
    hint->setGeometry(18, 390, 300, 16);
    hint->setAlignment(Qt::AlignCenter);
    hint->setStyleSheet("color:rgba(255,255,255,130);font-size:10px;");
    auto *foot = new QLabel("Super+C untuk membuka/menutup", w);
    foot->setGeometry(18, 410, 300, 16);
    foot->setAlignment(Qt::AlignCenter);
    foot->setStyleSheet("color:rgba(255,255,255,90);font-size:10px;");

    // Posisikan kanan atas, di bawah panel.
    QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    w->move(avail.right() - w->width() - 10, avail.top() + 38);
    refresh();
    w->show();
    return app.exec();
}
