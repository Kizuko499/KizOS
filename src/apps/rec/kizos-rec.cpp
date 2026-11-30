// KizOS Perekam Layar (kizos-rec) — merekam layar penuh atau area pilihan
// memakai ffmpeg (x11grab + PulseAudio), hasil MP4 di ~/Videos/Recordings.
// Saat merekam, jendela berubah menjadi pil kecil berisi timer dan tombol
// berhenti. Ditulis native Qt6 untuk KizOS, MIT.
#include <QApplication>
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QCheckBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QProcess>
#include <QDir>
#include <QFileInfo>
#include <QDateTime>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QUrl>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QMessageBox>
#include <QPainter>
#include <QMouseEvent>
#include <QRegularExpression>
#include <csignal>

// Overlay pilih area: layar dibekukan secara visual oleh overlay tembus
// pandang; pengguna menyeret persegi, Esc batal.
class AreaOverlay : public QWidget {
    Q_OBJECT
public:
    QRect chosen;
    bool cancelled = false;
    AreaOverlay() {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground);
        QScreen *s = QGuiApplication::primaryScreen();
        setGeometry(s->geometry());
        setCursor(Qt::CrossCursor);
    }
signals:
    void done();
protected:
    void mousePressEvent(QMouseEvent *e) override { start = e->pos(); cur = QRect(e->pos(), e->pos()); update(); }
    void mouseMoveEvent(QMouseEvent *e) override { cur = QRect(start, e->pos()).normalized(); update(); }
    void mouseReleaseEvent(QMouseEvent *) override {
        chosen = cur;
        if (chosen.width() < 40 || chosen.height() < 40) cancelled = true;
        emit done();
        close();
    }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) { cancelled = true; emit done(); close(); } }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(10, 10, 16, 120));
        if (!cur.isNull()) {
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.fillRect(cur, Qt::transparent);
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.setPen(QPen(QColor(0x0a, 0x84, 0xff), 2));
            p.drawRect(cur);
            p.setPen(Qt::white);
            p.drawText(cur.topLeft() + QPoint(4, -6),
                       QStringLiteral("%1 x %2").arg(cur.width()).arg(cur.height()));
        }
    }
private:
    QPoint start;
    QRect cur;
};

class Rec : public QWidget {
    Q_OBJECT
public:
    QRadioButton *rbFull;
    QRadioButton *rbArea;
    QRadioButton *rbApp;
    QCheckBox *cbAudio;
    QPushButton *btnMain;
    QLabel *title;
    QLabel *info;
    QWidget *setupBox;
    QWidget *recBox;
    QLabel *timerLabel;
    QProcess *ffmpeg = nullptr;
    QTimer *tick;
    int elapsed = 0;
    QString outPath;

    Rec() {
        setWindowTitle(QStringLiteral("Perekam Layar"));
        setWindowIcon(QIcon::fromTheme(QStringLiteral("kizos-rec")));
        resize(430, 300);
        setStyleSheet(QStringLiteral(
            "QWidget{background:#f5f5f7;color:#1d1d1f;font-size:13px;}"
            "QPushButton{background:#ff3b30;color:white;border:none;border-radius:9px;padding:10px 20px;font-weight:700;}"
            "QPushButton:hover{background:#e03128;}"
            "QPushButton.ghost{background:#e9e9ee;color:#1d1d1f;font-weight:500;}"
            "QPushButton.ghost:hover{background:#dedee5;}"));
        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(24, 20, 24, 20);
        root->setSpacing(12);

        setupBox = new QWidget;
        auto *sv = new QVBoxLayout(setupBox); sv->setContentsMargins(0, 0, 0, 0); sv->setSpacing(12);
        title = new QLabel(QStringLiteral("Perekam Layar"));
        title->setStyleSheet(QStringLiteral("font-size:21px;font-weight:700;"));
        sv->addWidget(title);
        auto *sub = new QLabel(QStringLiteral("Hasil rekaman MP4 tersimpan di folder Videos/Recordings."));
        sub->setStyleSheet(QStringLiteral("color:#86868b;font-size:12px;"));
        sv->addWidget(sub);
        rbFull = new QRadioButton(QStringLiteral("Layar Penuh"));
        rbFull->setChecked(true);
        rbArea = new QRadioButton(QStringLiteral("Pilih Area"));
        rbApp = new QRadioButton(QStringLiteral("Satu Aplikasi (klik jendelanya setelah ini)"));
        sv->addWidget(rbFull);
        sv->addWidget(rbArea);
        sv->addWidget(rbApp);
        cbAudio = new QCheckBox(QStringLiteral("Rekam suara (mikrofon/sistem)"));
        cbAudio->setChecked(true);
        sv->addWidget(cbAudio);
        btnMain = new QPushButton(QStringLiteral("●  Mulai Rekam"));
        connect(btnMain, &QPushButton::clicked, this, &Rec::beginFlow);
        sv->addWidget(btnMain);
        info = new QLabel;
        info->setWordWrap(true);
        info->setStyleSheet(QStringLiteral("color:#55555c;font-size:12px;"));
        sv->addWidget(info);
        root->addWidget(setupBox);

        recBox = new QWidget;
        auto *rv = new QVBoxLayout(recBox); rv->setContentsMargins(0, 0, 0, 0); rv->setSpacing(10);
        auto *recTitle = new QLabel(QStringLiteral("● Merekam"));
        recTitle->setStyleSheet(QStringLiteral("color:#ff3b30;font-size:17px;font-weight:700;"));
        rv->addWidget(recTitle);
        timerLabel = new QLabel(QStringLiteral("00:00"));
        timerLabel->setStyleSheet(QStringLiteral("font-size:30px;font-weight:700;"));
        rv->addWidget(timerLabel);
        auto *stop = new QPushButton(QStringLiteral("Berhenti"));
        connect(stop, &QPushButton::clicked, this, &Rec::stopRec);
        rv->addWidget(stop);
        recBox->hide();
        root->addWidget(recBox);

        tick = new QTimer(this);
        connect(tick, &QTimer::timeout, this, [this] {
            elapsed++;
            timerLabel->setText(QStringLiteral("%1:%2")
                .arg(elapsed / 60, 2, 10, QChar('0'))
                .arg(elapsed % 60, 2, 10, QChar('0')));
        });
    }

    void beginFlow() {
        if (rbArea->isChecked()) {
            hide();
            auto *ov = new AreaOverlay;
            connect(ov, &AreaOverlay::done, this, [this, ov] {
                show();
                if (!ov->cancelled) startRec(ov->chosen);
                ov->deleteLater();
            });
            ov->show();
        } else if (rbApp->isChecked()) {
            pickWindow();
        } else {
            QScreen *s = QGuiApplication::primaryScreen();
            startRec(s->geometry());
        }
    }

    // Mode satu aplikasi: xwininfo mengubah kursor jadi bidik, pengguna
    // mengklik jendela target, lalu ffmpeg menangkap jendela itu saja
    // lewat -window_id (mengikuti jendela bila dipindah atau diubah
    // ukurannya, jendela lain tidak ikut terekam).
    void pickWindow() {
        info->setText(QStringLiteral("Klik jendela aplikasi yang mau direkam..."));
        hide();
        auto *p = new QProcess(this);
        connect(p, &QProcess::finished, this, [this, p](int code) {
            const QString out = QString::fromUtf8(p->readAllStandardOutput());
            p->deleteLater();
            show();
            quint32 wid = 0;
            const QRegularExpression re(QStringLiteral("Window id: 0x([0-9a-fA-F]+)"));
            const auto m = re.match(out);
            if (code == 0 && m.hasMatch()) wid = m.captured(1).toUInt(nullptr, 16);
            if (!wid) {
                info->setText(QStringLiteral("Pemilihan jendela dibatalkan."));
                return;
            }
            startRecWindow(wid);
        });
        p->start(QStringLiteral("xwininfo"), {});
    }

    void startRecWindow(quint32 wid) {
        QStringList grab;
        grab << QStringLiteral("-f") << QStringLiteral("x11grab")
             << QStringLiteral("-window_id") << QString::number(wid)
             << QStringLiteral("-framerate") << QStringLiteral("30")
             << QStringLiteral("-i") << QStringLiteral(":0.0")
             << QStringLiteral("-vf") << QStringLiteral("scale=trunc(iw/2)*2:trunc(ih/2)*2");
        launchRec(grab);
    }

    void startRec(QRect area) {
        // ffmpeg butuh ukuran genap untuk yuv420p.
        if (area.width() % 2) area.setWidth(area.width() - 1);
        if (area.height() % 2) area.setHeight(area.height() - 1);
        QStringList grab;
        grab << QStringLiteral("-f") << QStringLiteral("x11grab")
             << QStringLiteral("-framerate") << QStringLiteral("30")
             << QStringLiteral("-video_size") << QStringLiteral("%1x%2").arg(area.width()).arg(area.height())
             << QStringLiteral("-i") << QStringLiteral(":0.0+%1,%2").arg(area.x()).arg(area.y());
        launchRec(grab);
    }

    void launchRec(const QStringList &grabArgs) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + QStringLiteral("/Recordings");
        QDir().mkpath(dir);
        outPath = dir + QStringLiteral("/kizos-rec-")
                  + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")) + QStringLiteral(".mp4");
        QStringList args;
        args << QStringLiteral("-y") << grabArgs;
        if (cbAudio->isChecked())
            args << QStringLiteral("-f") << QStringLiteral("pulse") << QStringLiteral("-i") << QStringLiteral("default");
        args << QStringLiteral("-c:v") << QStringLiteral("libx264")
             << QStringLiteral("-preset") << QStringLiteral("veryfast")
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
        if (cbAudio->isChecked())
            args << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a") << QStringLiteral("128k");
        args << outPath;
        ffmpeg = new QProcess(this);
        connect(ffmpeg, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
            tick->stop();
            recBox->hide();
            setupBox->show();
            resize(430, 300);
            if (code == 0 && QFile::exists(outPath) && QFileInfo(outPath).size() > 0) {
                info->setText(QStringLiteral("Tersimpan: %1 (%2 KB). Durasi %3 detik.")
                                  .arg(outPath).arg(QFileInfo(outPath).size() / 1024).arg(elapsed));
            } else {
                info->setText(QStringLiteral("Rekaman gagal (kode %1). Pastikan ffmpeg terpasang dan tidak ada rekaman lain berjalan.").arg(code));
            }
            ffmpeg->deleteLater();
            ffmpeg = nullptr;
        });
        ffmpeg->start(QStringLiteral("ffmpeg"), args);
        if (!ffmpeg->waitForStarted(3000)) {
            info->setText(QStringLiteral("ffmpeg tidak ditemukan. Pasang paket ffmpeg dari KizOS Store."));
            ffmpeg->deleteLater(); ffmpeg = nullptr;
            return;
        }
        elapsed = 0;
        timerLabel->setText(QStringLiteral("00:00"));
        setupBox->hide();
        recBox->show();
        resize(300, 210);
        tick->start(1000);
    }

    void stopRec() {
        if (ffmpeg && ffmpeg->state() != QProcess::NotRunning)
            ::kill(static_cast<pid_t>(ffmpeg->processId()), SIGINT);  // SIGINT agar MP4 ditutup rapi
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kizos-rec"));
    Rec r;
    r.show();
    return app.exec();
}
#include "kizos-rec.moc"
