// kizos-taskman — Task Manager gaya Windows 11 untuk KizOS.
// Menggantikan qps (tampilan jadul) dengan antarmuka Fluent: rel navigasi
// kiri (Proses / Performa), tabel proses yang bisa dicari + Akhiri Tugas,
// dan halaman Performa dengan grafik CPU/RAM/Disk/Jaringan real-time.
// Semua data dibaca langsung dari /proc — tanpa dependensi tambahan.
// Terinspirasi tata letak Windows 11 Task Manager & Mission Center
// (GPL — hanya inspirasi visual, kode ini orisinal). Lisensi: MIT.

#include <QApplication>
#include <QWidget>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QListWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QStackedWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QMap>
#include <QVector>
#include <algorithm>
#include <csignal>
#include <unistd.h>
#include <sys/statvfs.h>

static const QColor ACCENT(0, 103, 192);

static QString readFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromLocal8Bit(f.readAll());
}

static QString fmtMB(double mb) {
    if (mb >= 1024) return QString::number(mb / 1024.0, 'f', 1) + " GB";
    return QString::number(mb, 'f', 0) + " MB";
}

// ---------- Grafik garis gaya Win11 ----------
class Graph : public QWidget {
public:
    QVector<double> hist;      // 0..100 (atau nilai mentah bila scaled)
    QColor color = ACCENT;
    bool autoScale = false;
    double maxSeen = 1;
    explicit Graph(QWidget *parent = nullptr) : QWidget(parent) { setMinimumHeight(180); }
    void push(double v) {
        hist.append(v);
        while (hist.size() > 60) hist.removeFirst();
        if (autoScale) { maxSeen = qMax(maxSeen * 0.98, v); }
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF r = rect().adjusted(1, 1, -1, -1);
        p.setPen(QColor("#e1e1e1"));
        p.setBrush(QColor("#fbfbfb"));
        p.drawRect(r);
        double top = autoScale ? qMax(1.0, maxSeen) : 100.0;
        p.setPen(QColor("#e9e9e9"));
        for (int i = 1; i < 4; i++) {
            double y = r.top() + r.height() * i / 4.0;
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        }
        if (hist.size() < 2) return;
        QPainterPath fill, line;
        double dx = r.width() / 59.0;
        for (int i = 0; i < hist.size(); i++) {
            double x = r.right() - (hist.size() - 1 - i) * dx;
            double y = r.bottom() - (qBound(0.0, hist[i], top) / top) * r.height();
            if (i == 0) { line.moveTo(x, y); fill.moveTo(x, r.bottom()); fill.lineTo(x, y); }
            else { line.lineTo(x, y); fill.lineTo(x, y); }
            if (i == hist.size() - 1) fill.lineTo(x, r.bottom());
        }
        fill.closeSubpath();
        QColor fc = color; fc.setAlpha(38);
        p.fillPath(fill, fc);
        p.setPen(QPen(color, 1.8));
        p.drawPath(line);
    }
};

// ---------- Data sistem ----------
struct ProcInfo {
    int pid; QString name, user; double cpu = 0; double rssMB = 0;
    unsigned long long jiff = 0, start = 0;
};

class Sampler {
public:
    unsigned long long prevTotal = 0, prevIdle = 0;
    QMap<int, ProcInfo> prev;
    int cores = 1;
    double cpuPct = 0, memPct = 0, memUsedMB = 0, memTotalMB = 0;
    double netRxRate = 0, netTxRate = 0;   // KB/s
    unsigned long long prevRx = 0, prevTx = 0;
    QVector<ProcInfo> procs;

    Sampler() { cores = qMax(1L, sysconf(_SC_NPROCESSORS_ONLN)); }

    void cpuSample() {
        QString s = readFile("/proc/stat").section('\n', 0, 0);
        auto parts = s.split(' ', Qt::SkipEmptyParts);
        unsigned long long total = 0, idle = 0;
        for (int i = 1; i < parts.size(); i++) {
            auto v = parts[i].toULongLong();
            total += v;
            if (i == 4 || i == 5) idle += v;   // idle + iowait
        }
        if (prevTotal) {
            double dt = double(total - prevTotal), di = double(idle - prevIdle);
            cpuPct = dt > 0 ? qBound(0.0, 100.0 * (1.0 - di / dt), 100.0) : 0;
        }
        prevTotal = total; prevIdle = idle;
    }

    void memSample() {
        QString s = readFile("/proc/meminfo");
        double tot = 0, avail = 0;
        for (const QString &line : s.split('\n')) {
            if (line.startsWith("MemTotal:")) tot = line.split(' ', Qt::SkipEmptyParts).value(1).toDouble();
            if (line.startsWith("MemAvailable:")) avail = line.split(' ', Qt::SkipEmptyParts).value(1).toDouble();
        }
        memTotalMB = tot / 1024.0;
        memUsedMB = (tot - avail) / 1024.0;
        memPct = tot > 0 ? 100.0 * (tot - avail) / tot : 0;
    }

    void netSample() {
        unsigned long long rx = 0, tx = 0;
        for (const QString &line : readFile("/proc/net/dev").split('\n')) {
            int c = line.indexOf(':');
            if (c < 0) continue;
            QString ifc = line.left(c).trimmed();
            if (ifc == "lo") continue;
            auto parts = line.mid(c + 1).split(' ', Qt::SkipEmptyParts);
            if (parts.size() > 8) { rx += parts[0].toULongLong(); tx += parts[8].toULongLong(); }
        }
        if (prevRx) {
            netRxRate = double(rx - prevRx) / 1024.0;
            netTxRate = double(tx - prevTx) / 1024.0;
        }
        prevRx = rx; prevTx = tx;
    }

    void procSample() {
        QMap<int, ProcInfo> cur;
        QDir d("/proc");
        for (const QString &e : d.entryList(QDir::Dirs)) {
            bool ok; int pid = e.toInt(&ok);
            if (!ok || pid <= 0) continue;
            QString stat = readFile(QString("/proc/%1/stat").arg(pid));
            int rp = stat.lastIndexOf(')');
            if (rp < 0) continue;
            auto tok = stat.mid(rp + 2).split(' ');
            if (tok.size() < 20) continue;
            ProcInfo pi;
            pi.pid = pid;
            pi.jiff = tok[11].toULongLong() + tok[12].toULongLong();  // utime+stime
            pi.start = tok[19].toULongLong();
            pi.name = readFile(QString("/proc/%1/comm").arg(pid)).trimmed();
            if (pi.name.isEmpty()) continue;
            QString st = readFile(QString("/proc/%1/status").arg(pid));
            for (const QString &line : st.split('\n'))
                if (line.startsWith("VmRSS:"))
                    pi.rssMB = line.split(' ', Qt::SkipEmptyParts).value(1).toDouble() / 1024.0;
            pi.user = QFileInfo(QString("/proc/%1").arg(pid)).owner();
            auto it = prev.find(pid);
            if (it != prev.end() && it->start == pi.start && prevTotal > 0) {
                // persen terhadap total jiffies antar-sampel disimpan di cpuPct global;
                // di sini pakai pendekatan top: delta proc / delta total * 100 * cores
                pi.cpu = 0; // dihitung di bawah dengan totalDelta
            }
            cur[pid] = pi;
        }
        // Hitung CPU per proses memakai delta total dari dua sampel /proc/stat.
        static unsigned long long lastTotal = 0;
        if (lastTotal > 0 && prevTotal > lastTotal) {
            double dt = double(prevTotal - lastTotal);
            for (auto &pi : cur) {
                auto it = prev.find(pi.pid);
                if (it != prev.end() && it->start == pi.start && pi.jiff >= it->jiff)
                    pi.cpu = qBound(0.0, 100.0 * double(pi.jiff - it->jiff) / dt * cores, 100.0 * cores);
            }
        }
        lastTotal = prevTotal;
        prev = cur;
        procs = cur.values().toVector();
        std::sort(procs.begin(), procs.end(),
                  [](const ProcInfo &a, const ProcInfo &b) { return a.cpu > b.cpu; });
        if (procs.size() > 90) procs.resize(90);
    }
};

// ---------- Jendela utama ----------
class TaskMan : public QWidget {
public:
    Sampler smp;
    QTimer timer;
    QListWidget *rail, *tiles;
    QStackedWidget *stack, *perfStack;
    QTableWidget *table;
    QLineEdit *search;
    Graph *gCpu, *gMem, *gDisk, *gNet;
    QLabel *perfTitle, *perfBig, *perfDetail, *tileCpu, *tileMem, *tileDisk, *tileNet;
    int perfSel = 0;

    TaskMan() {
        setWindowTitle("Task Manager");
        resize(980, 640);
        setStyleSheet(R"(
            QWidget { background:#f3f3f3; color:#1b1b1b; font-size:13px; }
            QListWidget#rail { background:#f9f9f9; border:none; border-right:1px solid #e6e6e6; outline:0; }
            QListWidget#rail::item { padding:11px 14px; border-radius:6px; margin:3px 8px; }
            QListWidget#rail::item:selected { background:#e8f3fc; color:#0a84ff; }
            QListWidget#tiles { background:transparent; border:none; outline:0; }
            QListWidget#tiles::item { background:#ffffff; border:1px solid #e6e6e6; border-radius:8px;
                                      padding:10px 12px; margin:0 0 8px 0; }
            QListWidget#tiles::item:selected { border:1px solid #0a84ff; background:#eef6fd; color:#1b1b1b; }
            QTableWidget { background:#ffffff; border:1px solid #e6e6e6; border-radius:8px;
                           gridline-color:#f0f0f0; outline:0; }
            QHeaderView::section { background:#fafafa; border:none; border-bottom:1px solid #e6e6e6;
                                   padding:7px 8px; font-weight:bold; }
            QLineEdit { background:#ffffff; border:1px solid #d1d1d1; border-radius:6px; padding:6px 10px; }
            QPushButton { background:#ffffff; border:1px solid #d1d1d1; border-radius:6px; padding:6px 14px; }
            QPushButton:hover { background:#f5f5f5; }
            QPushButton#danger { color:#b91c1c; border-color:#e5a3a3; }
            QScrollBar:vertical { width:10px; background:transparent; }
            QScrollBar::handle:vertical { background:#c7ccd4; border-radius:5px; }
        )");

        auto *root = new QHBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        rail = new QListWidget;
        rail->setObjectName("rail");
        rail->setFixedWidth(176);
        rail->setIconSize(QSize(18, 18));
        new QListWidgetItem(QIcon::fromTheme("utilities-system-monitor"), "Proses", rail);
        new QListWidgetItem(QIcon::fromTheme("office-chart-line-symbolic", QIcon::fromTheme("utilities-system-monitor")), "Performa", rail);
        rail->setCurrentRow(0);
        root->addWidget(rail);

        stack = new QStackedWidget;
        stack->addWidget(buildProcPage());
        stack->addWidget(buildPerfPage());
        root->addWidget(stack, 1);

        connect(rail, &QListWidget::currentRowChanged, stack, &QStackedWidget::setCurrentIndex);
        connect(&timer, &QTimer::timeout, this, [this] { tick(); });
        timer.start(1000);
        tick();
    }

    QWidget *buildProcPage() {
        auto *page = new QWidget;
        auto *v = new QVBoxLayout(page);
        v->setContentsMargins(16, 14, 16, 14);
        auto *bar = new QHBoxLayout;
        auto *t = new QLabel("<span style='font-size:17px;font-weight:bold'>Proses</span>");
        search = new QLineEdit;
        search->setPlaceholderText("Cari proses…");
        search->setFixedWidth(220);
        auto *endBtn = new QPushButton("Akhiri Tugas");
        endBtn->setObjectName("danger");
        bar->addWidget(t);
        bar->addStretch();
        bar->addWidget(search);
        bar->addWidget(endBtn);
        v->addLayout(bar);

        table = new QTableWidget(0, 5);
        table->setHorizontalHeaderLabels({"Nama", "PID", "CPU %", "Memori", "Pengguna"});
        table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        table->verticalHeader()->setVisible(false);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setAlternatingRowColors(true);
        v->addWidget(table, 1);

        connect(search, &QLineEdit::textChanged, this, [this] { fillTable(); });
        connect(endBtn, &QPushButton::clicked, this, [this] {
            int row = table->currentRow();
            if (row < 0) return;
            int pid = table->item(row, 1)->text().toInt();
            QString nm = table->item(row, 0)->text();
            if (QMessageBox::question(this, "Akhiri Tugas",
                    QString("Akhiri proses %1 (PID %2)?").arg(nm).arg(pid)) == QMessageBox::Yes) {
                ::kill(pid, SIGTERM);
                QTimer::singleShot(600, this, [this] { tick(); });
            }
        });
        return page;
    }

    QWidget *buildPerfPage() {
        auto *page = new QWidget;
        auto *h = new QHBoxLayout(page);
        h->setContentsMargins(16, 14, 16, 14);

        tiles = new QListWidget;
        tiles->setObjectName("tiles");
        tiles->setFixedWidth(248);
        tileCpu = new QLabel; tileMem = new QLabel; tileDisk = new QLabel; tileNet = new QLabel;
        auto mkTile = [this](QLabel *lab, const QString &name) {
            auto *it = new QListWidgetItem(tiles);
            auto *w = new QWidget;
            auto *vl = new QVBoxLayout(w);
            vl->setContentsMargins(2, 2, 2, 2);
            auto *nm = new QLabel(name);
            nm->setStyleSheet("color:#616161;font-size:11px;background:transparent");
            lab->setStyleSheet("font-size:15px;font-weight:bold;background:transparent");
            vl->addWidget(nm);
            vl->addWidget(lab);
            it->setSizeHint(QSize(230, 58));
            tiles->setItemWidget(it, w);
        };
        mkTile(tileCpu, "CPU");
        mkTile(tileMem, "Memori");
        mkTile(tileDisk, "Disk (/)");
        mkTile(tileNet, "Jaringan");
        tiles->setCurrentRow(0);
        h->addWidget(tiles);

        auto *right = new QVBoxLayout;
        perfTitle = new QLabel;
        perfTitle->setStyleSheet("font-size:17px;font-weight:bold");
        perfBig = new QLabel;
        perfBig->setStyleSheet("font-size:30px;font-weight:bold;color:#0a84ff");
        perfDetail = new QLabel;
        perfDetail->setStyleSheet("color:#444444");
        perfDetail->setWordWrap(true);
        perfStack = new QStackedWidget;
        gCpu = new Graph; gMem = new Graph; gMem->color = QColor(135, 100, 184);
        gDisk = new Graph; gDisk->color = QColor(16, 124, 16);
        gNet = new Graph; gNet->color = QColor(202, 81, 0); gNet->autoScale = true;
        for (Graph *g : {gCpu, gMem, gDisk, gNet}) {
            auto *fr = new QFrame;
            fr->setStyleSheet("QFrame{background:#ffffff;border:1px solid #e6e6e6;border-radius:8px}");
            auto *fl = new QVBoxLayout(fr);
            fl->setContentsMargins(10, 10, 10, 10);
            fl->addWidget(g);
            perfStack->addWidget(fr);
        }
        right->addWidget(perfTitle);
        right->addWidget(perfBig);
        right->addWidget(perfStack, 1);
        right->addWidget(perfDetail);
        h->addLayout(right, 1);

        connect(tiles, &QListWidget::currentRowChanged, this, [this](int r) {
            perfSel = r;
            perfStack->setCurrentIndex(r);
            updatePerfTexts();
        });
        return page;
    }

    void fillTable() {
        QString q = search->text().trimmed();
        int selPid = -1;
        if (table->currentRow() >= 0 && table->item(table->currentRow(), 1))
            selPid = table->item(table->currentRow(), 1)->text().toInt();
        int rows = 0;
        for (const auto &pi : smp.procs)
            if (q.isEmpty() || pi.name.contains(q, Qt::CaseInsensitive)) rows++;
        table->setRowCount(rows);
        int r = 0;
        for (const auto &pi : smp.procs) {
            if (!q.isEmpty() && !pi.name.contains(q, Qt::CaseInsensitive)) continue;
            auto *nm = new QTableWidgetItem(pi.name);
            auto *cpu = new QTableWidgetItem(QString::number(pi.cpu, 'f', 1));
            cpu->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            if (pi.cpu >= 25) cpu->setBackground(QColor("#fdecec"));
            table->setItem(r, 0, nm);
            table->setItem(r, 1, new QTableWidgetItem(QString::number(pi.pid)));
            table->setItem(r, 2, cpu);
            table->setItem(r, 3, new QTableWidgetItem(fmtMB(pi.rssMB)));
            table->setItem(r, 4, new QTableWidgetItem(pi.user));
            if (pi.pid == selPid) table->selectRow(r);
            r++;
        }
    }

    void updatePerfTexts() {
        struct statvfs sv {};
        double diskPct = 0; QString diskInfo;
        if (statvfs("/", &sv) == 0) {
            double tot = double(sv.f_blocks) * sv.f_frsize / 1e9;
            double freeG = double(sv.f_bavail) * sv.f_frsize / 1e9;
            diskPct = tot > 0 ? 100.0 * (tot - freeG) / tot : 0;
            diskInfo = QString("Total %1 GB • Bebas %2 GB").arg(tot, 0, 'f', 0).arg(freeG, 0, 'f', 0);
        }
        tileCpu->setText(QString("%1 %").arg(smp.cpuPct, 0, 'f', 0));
        tileMem->setText(QString("%1 / %2").arg(fmtMB(smp.memUsedMB), fmtMB(smp.memTotalMB)));
        tileDisk->setText(QString("%1 % terpakai").arg(diskPct, 0, 'f', 0));
        tileNet->setText(QString("↓ %1 KB/s  ↑ %2 KB/s").arg(smp.netRxRate, 0, 'f', 0).arg(smp.netTxRate, 0, 'f', 0));

        QString cpuModel = readFile("/proc/cpuinfo").section("model name", 1, 1).section('\n', 0, 0).section(':', 1).trimmed();
        double up = readFile("/proc/uptime").section(' ', 0, 0).toDouble();
        int uh = int(up) / 3600, um = (int(up) % 3600) / 60;
        QString upStr = QString("%1 jam %2 menit").arg(uh).arg(um);
        switch (perfSel) {
        case 0:
            perfTitle->setText("CPU");
            perfBig->setText(QString("%1 %").arg(smp.cpuPct, 0, 'f', 1));
            perfDetail->setText(QString("%1\n%2 core • Uptime %3 • %4 proses berjalan")
                .arg(cpuModel).arg(smp.cores).arg(upStr).arg(smp.procs.size()));
            break;
        case 1:
            perfTitle->setText("Memori");
            perfBig->setText(QString("%1 %").arg(smp.memPct, 0, 'f', 1));
            perfDetail->setText(QString("Terpakai %1 dari %2 • Bebas %3")
                .arg(fmtMB(smp.memUsedMB), fmtMB(smp.memTotalMB), fmtMB(smp.memTotalMB - smp.memUsedMB)));
            break;
        case 2:
            perfTitle->setText("Disk (/)");
            perfBig->setText(QString("%1 %").arg(diskPct, 0, 'f', 1));
            perfDetail->setText(diskInfo);
            break;
        default:
            perfTitle->setText("Jaringan");
            perfBig->setText(QString("%1 KB/s").arg(smp.netRxRate + smp.netTxRate, 0, 'f', 0));
            perfDetail->setText(QString("Unduh ↓ %1 KB/s • Unggah ↑ %2 KB/s (semua antarmuka kecuali loopback)")
                .arg(smp.netRxRate, 0, 'f', 0).arg(smp.netTxRate, 0, 'f', 0));
            break;
        }
    }

    void tick() {
        smp.cpuSample();
        smp.memSample();
        smp.netSample();
        smp.procSample();
        gCpu->push(smp.cpuPct);
        gMem->push(smp.memPct);
        struct statvfs sv {};
        if (statvfs("/", &sv) == 0) {
            double tot = double(sv.f_blocks) * sv.f_frsize, freeG = double(sv.f_bavail) * sv.f_frsize;
            gDisk->push(tot > 0 ? 100.0 * (tot - freeG) / tot : 0);
        }
        gNet->push(smp.netRxRate + smp.netTxRate);
        if (stack->currentIndex() == 0) fillTable();
        updatePerfTexts();
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("Task Manager");
    TaskMan w;
    w.show();
    return app.exec();
}
