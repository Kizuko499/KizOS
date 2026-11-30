// KizOS Cleaner (kizos-clean) — pemindai & pembersih ruang disk gaya LordOS.
// Prinsip LordOS Cleaner: pemindaian hanya membaca; tidak ada yang berubah
// sampai pengguna meninjau dan mengonfirmasi rencana pembersihan.
// Ditulis ulang native (Qt6) untuk KizOS, lisensi MIT.
#include <QApplication>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QFrame>
#include <QMessageBox>
#include <QDirIterator>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QThread>
#include <QScrollArea>
#include <QStandardPaths>
#include <QRegularExpression>
#include <functional>

static QString human(qint64 b) {
    if (b <= 0) return QStringLiteral("0 B");
    const char *u[] = {"B", "KB", "MB", "GB", "TB"};
    int i = 0; double v = b;
    while (v >= 1024 && i < 4) { v /= 1024; i++; }
    return QStringLiteral("%1 %2").arg(v, 0, 'f', v >= 100 ? 0 : 1).arg(u[i]);
}

struct Item {
    QString id, name, desc;
    QStringList paths;      // direktori yang isinya dihapus (user)
    QString cleanCmd;       // perintah root opsional (sudo -n ...)
    bool root = false;
    qint64 size = -1;
    QCheckBox *box = nullptr;
    QLabel *sizeLabel = nullptr;
};

class ScanWorker : public QThread {
public:
    QList<Item*> items;
    std::function<qint64(const QString&, const QString&)> sizer;
    void run() override {
        for (auto *it : items) {
            qint64 total = 0;
            if (it->id == QStringLiteral("journal")) {
                QProcess p; p.start(QStringLiteral("journalctl"), {QStringLiteral("--disk-usage")});
                p.waitForFinished(5000);
                QString out = QString::fromUtf8(p.readAllStandardOutput());
                // "Archived and active journals take up 128.5M in the file system."
                QRegularExpression rx(QStringLiteral("take up ([0-9.]+)([KMGT]?)"));
                auto m = rx.match(out);
                if (m.hasMatch()) {
                    double v = m.captured(1).toDouble();
                    QString u = m.captured(2);
                    qint64 mult = u == "K" ? 1024LL : u == "M" ? 1048576LL : u == "G" ? 1073741824LL : u == "T" ? 1099511627776LL : 1;
                    total = qint64(v * mult);
                }
            } else {
                for (const QString &path : it->paths) {
                    QString exclude = it->id == QStringLiteral("cache") ? QDir::homePath() + "/.cache/kizos" : QString();
                    total += sizer(path, exclude);
                }
            }
            it->size = total;
        }
    }
};

static qint64 dirSize(const QString &path, const QString &exclude) {
    QFileInfo fi(path);
    if (!fi.exists()) return 0;
    if (fi.isFile()) return fi.size();
    qint64 total = 0;
    QDirIterator it(path, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QString p = it.next();
        if (!exclude.isEmpty() && (p == exclude || p.startsWith(exclude + "/"))) continue;
        QFileInfo f = it.fileInfo();
        if (f.isFile()) total += f.size();
    }
    return total;
}

static void emptyDir(const QString &path, const QString &exclude) {
    QDir d(path);
    if (!d.exists()) return;
    for (const QFileInfo &fi : d.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
        QString p = fi.absoluteFilePath();
        if (!exclude.isEmpty() && (p == exclude || p.startsWith(exclude + "/"))) continue;
        if (fi.isDir() && !fi.isSymLink()) { emptyDir(p, QString()); QDir().rmdir(p); }
        else QFile::remove(p);
    }
}

class Cleaner : public QWidget {
    Q_OBJECT
public:
    QList<Item> store;
    QList<Item*> ptrs;
    QVBoxLayout *listBox;
    QLabel *statusLabel, *totalLabel;
    QPushButton *cleanBtn, *scanBtn;
    ScanWorker *worker = nullptr;

    Cleaner() {
        setWindowTitle(QStringLiteral("Pembersih"));
        resize(580, 660);
        setStyleSheet(QStringLiteral(
            "QWidget{background:#ffffff;color:#1d1d1f;font-family:Inter;font-size:13px;}"
            "QLabel#title{font-size:22px;font-weight:700;}"
            "QLabel#sub{color:#86868b;font-size:12px;}"
            "QFrame#row{background:#f5f5f7;border-radius:12px;}"
            "QLabel#name{font-weight:600;}"
            "QLabel#desc{color:#86868b;font-size:11px;}"
            "QLabel#size{font-weight:700;color:#0a84ff;}"
            "QPushButton{background:#0a84ff;color:white;border:none;border-radius:9px;padding:8px 18px;font-weight:600;}"
            "QPushButton:hover{background:#0077ed;}"
            "QPushButton:disabled{background:#d2d2d7;color:#86868b;}"
            "QPushButton#ghost{background:#e3e3e8;color:#1d1d1f;}"
            "QCheckBox{spacing:8px;}"));

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(22, 18, 22, 18);
        root->setSpacing(12);

        auto *title = new QLabel(QStringLiteral("Pembersih")); title->setObjectName("title");
        auto *sub = new QLabel(QStringLiteral("Pindai dulu, tinjau hasilnya, baru bersihkan. Pemindaian tidak mengubah apa pun."));
        sub->setObjectName("sub"); sub->setWordWrap(true);
        root->addWidget(title); root->addWidget(sub);

        auto *scroll = new QScrollArea; scroll->setWidgetResizable(true);
        scroll->setStyleSheet("QScrollArea{border:none;}");
        auto *listWidget = new QWidget;
        listBox = new QVBoxLayout(listWidget);
        listBox->setSpacing(8); listBox->setContentsMargins(0, 0, 0, 0);
        listBox->addStretch();
        scroll->setWidget(listWidget);
        root->addWidget(scroll, 1);

        statusLabel = new QLabel(QStringLiteral("Klik Pindai untuk mulai."));
        statusLabel->setObjectName("sub");
        root->addWidget(statusLabel);

        auto *bar = new QHBoxLayout;
        totalLabel = new QLabel(QStringLiteral("Dipilih: 0 B"));
        totalLabel->setStyleSheet("font-weight:700;");
        scanBtn = new QPushButton(QStringLiteral("Pindai"));
        scanBtn->setObjectName("ghost");
        cleanBtn = new QPushButton(QStringLiteral("Bersihkan yang Dipilih"));
        cleanBtn->setEnabled(false);
        bar->addWidget(totalLabel); bar->addStretch();
        bar->addWidget(scanBtn); bar->addWidget(cleanBtn);
        root->addLayout(bar);

        const QString home = QDir::homePath();
        store = {
            {"cache", "Cache aplikasi", "Berkas cache di ~/.cache (riwayat Clipboard & Notifikasi KizOS dikecualikan)", {home + "/.cache"}, "", false},
            {"trash", "Sampah", "Isi tempat sampah", {home + "/.local/share/Trash/files", home + "/.local/share/Trash/info"}, "", false},
            {"brave", "Cache Brave", "Cache halaman & kode peramban Brave", {home + "/.config/BraveSoftware/Brave-Browser/Default/Cache", home + "/.config/BraveSoftware/Brave-Browser/Default/Code Cache"}, "", false},
            {"pacman", "Cache paket pacman", "Paket unduhan lama di /var/cache/pacman/pkg (dibersihkan dengan pacman -Sc)", {"/var/cache/pacman/pkg"}, "pacman -Sc --noconfirm", true},
            {"journal", "Log sistem (jurnal)", "Jurnal systemd lebih lama dari 7 hari akan dipangkas", {}, "journalctl --vacuum-time=7d", true},
        };
        for (auto &it : store) {
            ptrs << &it;
            auto *row = new QFrame; row->setObjectName("row");
            auto *h = new QHBoxLayout(row); h->setContentsMargins(14, 10, 14, 10);
            it.box = new QCheckBox;
            auto *texts = new QVBoxLayout;
            auto *nm = new QLabel(it.name); nm->setObjectName("name");
            auto *ds = new QLabel(it.desc); ds->setObjectName("desc"); ds->setWordWrap(true);
            texts->addWidget(nm); texts->addWidget(ds);
            it.sizeLabel = new QLabel(QStringLiteral("…")); it.sizeLabel->setObjectName("size");
            h->addWidget(it.box); h->addLayout(texts, 1); h->addWidget(it.sizeLabel);
            listBox->insertWidget(listBox->count() - 1, row);
            connect(it.box, &QCheckBox::toggled, this, &Cleaner::recalc);
        }
        connect(scanBtn, &QPushButton::clicked, this, &Cleaner::scan);
        connect(cleanBtn, &QPushButton::clicked, this, &Cleaner::clean);
    }

    void recalc() {
        qint64 total = 0; bool any = false;
        for (auto *it : ptrs) if (it->box->isChecked() && it->size > 0) { total += it->size; any = true; }
        totalLabel->setText(QStringLiteral("Dipilih: %1").arg(human(total)));
        cleanBtn->setEnabled(any);
    }

    void scan() {
        if (worker && worker->isRunning()) return;
        scanBtn->setEnabled(false);
        statusLabel->setText(QStringLiteral("Memindai…"));
        for (auto *it : ptrs) { it->sizeLabel->setText("…"); it->box->setEnabled(false); }
        worker = new ScanWorker;
        worker->items = ptrs;
        worker->sizer = [](const QString &p, const QString &e) { return dirSize(p, e); };
        connect(worker, &QThread::finished, this, [this] {
            qint64 total = 0;
            for (auto *it : ptrs) {
                it->sizeLabel->setText(human(it->size));
                it->box->setEnabled(it->size > 0);
                it->box->setChecked(it->size > 0);
                total += it->size;
            }
            statusLabel->setText(QStringLiteral("Total yang bisa dibersihkan: %1").arg(human(total)));
            scanBtn->setEnabled(true);
            recalc();
            worker->deleteLater(); worker = nullptr;
        });
        worker->start();
    }

    void clean() {
        QStringList plan; qint64 est = 0;
        for (auto *it : ptrs) if (it->box->isChecked() && it->size > 0) { plan << QStringLiteral("• %1 (%2)").arg(it->name, human(it->size)); est += it->size; }
        if (plan.isEmpty()) return;
        auto ans = QMessageBox::question(this, QStringLiteral("Konfirmasi pembersihan"),
            QStringLiteral("Item berikut akan dibersihkan (perkiraan %1):\n\n%2\n\nLanjutkan?").arg(human(est), plan.join("\n")),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes) return;
        cleanBtn->setEnabled(false);
        QStringList notes;
        for (auto *it : ptrs) {
            if (!it->box->isChecked() || it->size <= 0) continue;
            if (it->root) {
                QProcess p;
                p.start(QStringLiteral("sudo"), QStringList{"-n", "sh", "-c", it->cleanCmd});
                p.waitForFinished(60000);
                if (p.exitCode() != 0) notes << QStringLiteral("%1 dilewati (butuh kata sandi admin)").arg(it->name);
            } else {
                QString exclude = it->id == QStringLiteral("cache") ? QDir::homePath() + "/.cache/kizos" : QString();
                for (const QString &path : it->paths) emptyDir(path, exclude);
            }
        }
        statusLabel->setText(notes.isEmpty() ? QStringLiteral("Pembersihan selesai. Memindai ulang…") : notes.join("; ") + ". Memindai ulang…");
        scan();
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kizos-clean"));
    Cleaner w; w.show();
    return app.exec();
}
#include "kizos-clean.moc"
