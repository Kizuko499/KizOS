// kizos-clip — Manajer clipboard KizOS (ditulis dari nol, lisensi MIT).
//
// Dua mode dalam satu binary:
//   kizos-clip --daemon   : mengawasi clipboard, menyimpan riwayat
//                           (teks & gambar, maks 25) sebagai berkas di
//                           ~/.cache/kizos/clip/ (item-<waktu>.txt/.png)
//   kizos-clip            : jendela riwayat (Super+V) — klik item untuk
//                           menyalinnya lagi; tombol Hapus Semua.
// Komunikasi daemon<->GUI lewat berkas: GUI menaikkan angka generasi
// (berkas "gen") saat menghapus semua; daemon membuang ingatannya.
#include <QApplication>
#include <QWidget>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QClipboard>
#include <QMimeData>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <QDateTime>
#include <QGuiApplication>
#include <QScreen>
#include <QKeyEvent>
#include <csignal>
#include <unistd.h>

static QString clipDir() {
    QString d = QDir::homePath() + "/.cache/kizos/clip";
    QDir().mkpath(d);
    return d;
}
static int readGen() {
    QFile f(clipDir() + "/gen");
    if (f.open(QIODevice::ReadOnly)) return f.readAll().trimmed().toInt();
    return 0;
}
static void writeGen(int g) {
    QFile f(clipDir() + "/gen");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(QByteArray::number(g));
}
static QStringList itemFiles() {
    QDir d(clipDir());
    QStringList files = d.entryList({"item-*"}, QDir::Files, QDir::Name);
    files.sort();         // nama berkas mengandung cap waktu
    std::reverse(files.begin(), files.end());   // terbaru dulu
    return files;
}
static void prune() {
    QStringList files = itemFiles();
    QDir d(clipDir());
    for (int i = 25; i < files.size(); ++i) d.remove(files[i]);
}
static void markSuppress() {
    QFile f(clipDir() + "/suppress");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QByteArray::number(QDateTime::currentMSecsSinceEpoch()));
}
static bool suppressed() {
    QFile f(clipDir() + "/suppress");
    if (f.open(QIODevice::ReadOnly)) {
        qint64 t = f.readAll().trimmed().toLongLong();
        return QDateTime::currentMSecsSinceEpoch() - t < 2000;
    }
    return false;
}

// ---------------- DAEMON ----------------
static int runDaemon(QApplication &app) {
    QClipboard *cb = QGuiApplication::clipboard();
    auto *state = new QString();       // sidik item terakhir (teks/gambar)
    auto *gen = new int(readGen());
    auto *debounce = new QTimer();
    debounce->setSingleShot(true);
    debounce->setInterval(350);
    QObject::connect(cb, &QClipboard::dataChanged, [debounce] { debounce->start(); });
    QObject::connect(debounce, &QTimer::timeout, [cb, state, gen] {
        if (suppressed()) return;
        int g = readGen();
        if (g != *gen) { *gen = g; state->clear(); }   // GUI menghapus semua
        const QMimeData *md = cb->mimeData();
        if (!md) return;
        QString stamp = QDateTime::currentDateTime().toString("yyyyMMddHHmmsszzz");
        if (md->hasText() && !md->text().trimmed().isEmpty()) {
            QString text = md->text();
            QString sid = "t:" + text.left(200);
            if (sid == *state) return;
            *state = sid;
            QFile f(clipDir() + "/item-" + stamp + ".txt");
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                f.write(text.left(8000).toUtf8());
            prune();
        } else if (md->hasImage()) {
            QImage img = qvariant_cast<QImage>(md->imageData());
            if (img.isNull()) return;
            QString sid = QString("i:%1x%2").arg(img.width()).arg(img.height());
            if (sid == *state) return;
            *state = sid;
            img.save(clipDir() + "/item-" + stamp + ".png", "PNG");
            prune();
        }
    });
    return app.exec();
}

// ---------------- GUI ----------------
class ClipWin : public QWidget {
public:
    ClipWin() {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Popup);
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(420, 480);
        setStyleSheet("QWidget{background:rgba(18,18,24,240);border-radius:18px;}"
                      "QLabel{background:transparent;}"
                      "QLineEdit{background:rgba(255,255,255,18);border:1px solid rgba(255,255,255,26);"
                      "border-radius:10px;color:white;padding:7px 10px;font-size:12px;}"
                      "QListWidget{background:transparent;border:none;color:#f5f5f7;font-size:12px;outline:0;}"
                      "QListWidget::item{padding:9px 10px;border-radius:10px;}"
                      "QListWidget::item:selected{background:#0a84ff;color:white;}"
                      "QListWidget::item:hover{background:rgba(255,255,255,22);}"
                      "QPushButton{background:rgba(255,255,255,16);border:1px solid rgba(255,255,255,26);"
                      "border-radius:10px;color:#f5f5f7;font-size:12px;padding:7px 12px;}"
                      "QPushButton:hover{background:rgba(255,80,80,120);}");
    }
protected:
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) close();
        else QWidget::keyPressEvent(e);
    }
};

static int runGui(QApplication &app) {
    // Toggle: GUI kedua menutup GUI pertama.
    QString pidPath = clipDir() + "/gui.pid";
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
    {
        QFile f(pidPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(QByteArray::number(QCoreApplication::applicationPid()));
    }
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [pidPath] { QFile::remove(pidPath); });

    auto *w = new ClipWin();
    auto *title = new QLabel("📋  Riwayat Clipboard", w);
    title->setGeometry(16, 12, 260, 22);
    title->setStyleSheet("color:white;font-size:14px;font-weight:700;");
    auto *clear = new QPushButton("Hapus Semua", w);
    clear->setGeometry(292, 10, 112, 30);
    auto *search = new QLineEdit(w);
    search->setGeometry(16, 48, 388, 34);
    search->setPlaceholderText("Cari di riwayat…");
    auto *list = new QListWidget(w);
    list->setGeometry(10, 92, 400, 372);

    auto load = [list] {
        list->clear();
        for (const QString &fn : itemFiles()) {
            QString path = clipDir() + "/" + fn;
            auto *it = new QListWidgetItem(list);
            it->setData(Qt::UserRole, path);
            QDateTime dt = QDateTime::fromString(fn.mid(5, 17), "yyyyMMddHHmmsszzz");
            QString when = dt.isValid() ? dt.toString("HH:mm") : "";
            if (fn.endsWith(".txt")) {
                QFile f(path);
                QString text;
                if (f.open(QIODevice::ReadOnly)) text = QString::fromUtf8(f.readAll());
                QString one = text.simplified();
                if (one.size() > 90) one = one.left(90) + "…";
                it->setText("📝  " + one + "   ·  " + when);
            } else {
                QPixmap px(path);
                it->setText(QString("🖼  Gambar %1×%2   ·  %3").arg(px.width()).arg(px.height()).arg(when));
            }
        }
        if (list->count() == 0) {
            auto *it = new QListWidgetItem("Belum ada riwayat — salin sesuatu dulu.", list);
            it->setFlags(Qt::NoItemFlags);
        }
    };
    load();
    QObject::connect(search, &QLineEdit::textChanged, [list](const QString &q) {
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *it = list->item(i);
            it->setHidden(!q.isEmpty() && !it->text().contains(q, Qt::CaseInsensitive)
                          && it->data(Qt::UserRole).isValid());
        }
    });
    QObject::connect(list, &QListWidget::itemClicked, [w](QListWidgetItem *it) {
        QString path = it->data(Qt::UserRole).toString();
        if (path.isEmpty()) return;
        markSuppress();
        if (path.endsWith(".txt")) {
            QFile f(path);
            if (f.open(QIODevice::ReadOnly))
                QGuiApplication::clipboard()->setText(QString::fromUtf8(f.readAll()));
        } else {
            QPixmap px(path);
            if (!px.isNull()) QGuiApplication::clipboard()->setPixmap(px);
        }
        w->close();
    });
    QObject::connect(clear, &QPushButton::clicked, [load] {
        QDir d(clipDir());
        for (const QString &fn : itemFiles()) d.remove(fn);
        writeGen(readGen() + 1);
        load();
    });

    QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    w->move(avail.center().x() - 210, avail.top() + 90);
    w->show();
    search->setFocus();
    return app.exec();
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    if (argc > 1 && QString(argv[1]) == "--daemon") return runDaemon(app);
    return runGui(app);
}
