// kizos-shot — Alat screenshot KizOS (ditulis dari nol, lisensi MIT).
// Mode: Layar Penuh, Pilih Area (seret), Jendela Aktif (xprop/xwininfo).
// Hasil selalu: disimpan ke ~/Pictures/Screenshots/ DAN disalin ke
// clipboard, lalu toast pratinjau kecil muncul 3,5 detik.
#include <QApplication>
#include <QWidget>
#include <QPushButton>
#include <QLabel>
#include <QScreen>
#include <QGuiApplication>
#include <QClipboard>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QProcess>
#include <QDir>
#include <QDateTime>
#include <QTimer>

static void finishCapture(const QPixmap &px, QWidget *toastHost) {
    if (px.isNull()) { qApp->quit(); return; }
    QString dir = QDir::homePath() + "/Pictures/Screenshots";
    QDir().mkpath(dir);
    QString name = "kizos-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".png";
    px.save(dir + "/" + name, "PNG");
    QGuiApplication::clipboard()->setPixmap(px);
    // Toast pratinjau
    auto *t = new QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    t->setAttribute(Qt::WA_TranslucentBackground);
    t->setFixedSize(300, 96);
    auto *thumb = new QLabel(t);
    thumb->setGeometry(10, 10, 120, 76);
    thumb->setPixmap(px.scaled(120, 76, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    thumb->setStyleSheet("border:1px solid rgba(255,255,255,60);border-radius:6px;");
    auto *l1 = new QLabel("Screenshot tersimpan", t);
    l1->setGeometry(142, 18, 150, 18);
    l1->setStyleSheet("color:white;font-size:12px;font-weight:700;");
    auto *l2 = new QLabel(name + "\nJuga disalin ke clipboard", t);
    l2->setGeometry(142, 38, 150, 32);
    l2->setStyleSheet("color:rgba(255,255,255,170);font-size:10px;");
    t->setStyleSheet("QWidget{background:rgba(18,18,24,238);border-radius:14px;}"
                     "QLabel{background:transparent;border:none;}");
    QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    t->move(avail.center().x() - 150, avail.bottom() - 130);
    t->show();
    auto *tm = new QTimer(t); tm->setSingleShot(true); tm->start(3500);
    QObject::connect(tm, &QTimer::timeout, qApp, &QCoreApplication::quit);
    Q_UNUSED(toastHost);
}

// Overlay pilih area: tangkap layar dulu, tampilkan membeku, seret untuk
// memilih; hasil dipotong dari tangkapan itu.
class AreaOverlay : public QWidget {
public:
    QPixmap shot;
    QPoint start, cur;
    bool dragging = false;
    AreaOverlay(const QPixmap &px) : shot(px) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setGeometry(QGuiApplication::primaryScreen()->geometry());
        setCursor(Qt::CrossCursor);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.drawPixmap(0, 0, shot);
        p.fillRect(rect(), QColor(0, 0, 0, 110));
        if (dragging) {
            QRect r(start, cur);
            r = r.normalized();
            p.drawPixmap(r, shot, r);
            p.setPen(QPen(QColor(10, 132, 255), 2));
            p.drawRect(r);
            p.setPen(Qt::white);
            p.setFont(QFont("Inter", 11, QFont::Bold));
            p.drawText(r.topLeft() + QPoint(4, -6),
                       QString("%1 × %2").arg(r.width()).arg(r.height()));
        } else {
            p.setPen(Qt::white);
            p.setFont(QFont("Inter", 13, QFont::Bold));
            p.drawText(rect(), Qt::AlignCenter, "Seret untuk memilih area  •  Esc untuk batal");
        }
    }
    void mousePressEvent(QMouseEvent *e) override { start = cur = e->pos(); dragging = true; update(); }
    void mouseMoveEvent(QMouseEvent *e) override { cur = e->pos(); update(); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        cur = e->pos();
        QRect r(start, cur); r = r.normalized();
        hide();
        if (r.width() > 8 && r.height() > 8) finishCapture(shot.copy(r), this);
        else qApp->quit();
    }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) qApp->quit(); }
};

static QString runOut(const QString &prog, const QStringList &args) {
    QProcess p; p.start(prog, args);
    if (!p.waitForFinished(2500)) { p.kill(); return QString(); }
    return QString::fromUtf8(p.readAllStandardOutput());
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    auto *win = new QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    win->setAttribute(Qt::WA_TranslucentBackground);
    win->setFixedSize(400, 158);
    win->show();
    // Latar kaca digambar lewat stylesheet sederhana (sudut bulat + alpha)
    win->setStyleSheet("QWidget{background:rgba(18,18,24,235);border-radius:18px;}"
                       "QPushButton{background:rgba(255,255,255,16);border:1px solid rgba(255,255,255,30);"
                       "border-radius:12px;color:#f5f5f7;font-size:12px;font-weight:600;padding:8px;}"
                       "QPushButton:hover{background:#0a84ff;}");
    auto *title = new QLabel("📸  Screenshot", win);
    title->setGeometry(16, 12, 300, 22);
    title->setStyleSheet("color:white;font-size:14px;font-weight:700;background:transparent;");
    auto *x = new QPushButton("✕", win);
    x->setGeometry(358, 10, 28, 28);
    x->setStyleSheet("QPushButton{background:rgba(255,255,255,16);border:none;border-radius:14px;color:#ddd;}"
                     "QPushButton:hover{background:rgba(255,255,255,40);}");
    QObject::connect(x, &QPushButton::clicked, &app, &QCoreApplication::quit);

    struct Mode { const char *label; int id; };
    QList<Mode> modes = {{"Layar Penuh", 0}, {"Pilih Area", 1}, {"Jendela Aktif", 2}};
    for (int i = 0; i < 3; ++i) {
        auto *b = new QPushButton(modes[i].label, win);
        b->setGeometry(16 + i * 124, 52, 116, 44);
        int id = modes[i].id;
        QObject::connect(b, &QPushButton::clicked, [win, id] {
            if (id == 0) {
                win->hide();
                QTimer::singleShot(400, [] {
                    QPixmap px = QGuiApplication::primaryScreen()->grabWindow(0);
                    finishCapture(px, nullptr);
                });
            } else if (id == 1) {
                win->hide();
                QTimer::singleShot(400, [] {
                    QPixmap px = QGuiApplication::primaryScreen()->grabWindow(0);
                    auto *ov = new AreaOverlay(px);
                    ov->show();
                });
            } else {
                win->hide();
                QTimer::singleShot(400, [] {
                    QString wid = runOut("xprop", {"-root", "_NET_ACTIVE_WINDOW"});
                    wid = wid.section('#', -1).trimmed();
                    QString geo = runOut("xwininfo", {"-id", wid});
                    int gx = 0, gy = 0, gw = 0, gh = 0;
                    for (const QString &line : geo.split('\n')) {
                        QString t = line.trimmed();
                        if (t.startsWith("Absolute upper-left X:")) gx = t.section(':', 1).trimmed().toInt();
                        if (t.startsWith("Absolute upper-left Y:")) gy = t.section(':', 1).trimmed().toInt();
                        if (t.startsWith("Width:")) gw = t.section(':', 1).trimmed().toInt();
                        if (t.startsWith("Height:")) gh = t.section(':', 1).trimmed().toInt();
                    }
                    QPixmap full = QGuiApplication::primaryScreen()->grabWindow(0);
                    if (gw > 0 && gh > 0) finishCapture(full.copy(gx, gy, gw, gh), nullptr);
                    else finishCapture(full, nullptr);
                });
            }
        });
    }
    auto *hint = new QLabel("Hasil tersimpan di Pictures/Screenshots + tersalin ke clipboard", win);
    hint->setGeometry(16, 112, 368, 16);
    hint->setAlignment(Qt::AlignCenter);
    hint->setStyleSheet("color:rgba(255,255,255,130);font-size:10px;background:transparent;");
    QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    win->move(avail.center().x() - 200, avail.top() + 120);
    return app.exec();
}
