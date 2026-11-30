// KizOS Launchpad (kizos-launch) — grid aplikasi layar penuh gaya macOS
// Launchpad / LordOS Launchpad, ditulis ulang native (Qt6) untuk KizOS.
// Toggle: jalankan sekali untuk membuka, jalankan lagi untuk menutup
// (pidfile di ~/.cache/kizos/launch.pid). Pintasan: Super+A. Lisensi MIT.
#include <QApplication>
#include <QWidget>
#include <QLineEdit>
#include <QLabel>
#include <functional>
#include <QToolButton>
#include <QScrollArea>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QProcess>
#include <QScreen>
#include <QPainter>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSet>
#include <csignal>
#include <unistd.h>

struct AppEntry {
    QString name, exec, icon;
};

// Ubin monogram berwarna (seperti KizOS Store) untuk aplikasi yang ikon
// temanya tidak punya pixmap, supaya grid selalu penuh dan berwarna.
static QIcon monogramIcon(const QString &name) {
    const int S = 124;
    QPixmap pm(S, S);
    pm.fill(Qt::transparent);
    uint h = 0;
    for (QChar c : name) h = h * 31 + c.unicode();
    QColor bg = QColor::fromHsv(int(h % 360), 165, 205);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(bg);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(4, 4, S - 8, S - 8, 26, 26);
    p.setPen(Qt::white);
    QFont f = p.font();
    f.setPixelSize(56);
    f.setBold(true);
    p.setFont(f);
    QString initial = name.isEmpty() ? QStringLiteral("?") : name.left(1).toUpper();
    p.drawText(pm.rect(), Qt::AlignCenter, initial);
    p.end();
    return QIcon(pm);
}

static QList<AppEntry> loadApps() {
    QList<AppEntry> apps;
    QSet<QString> seen;
    const QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString &dirPath : dirs) {
        QDir dir(dirPath);
        if (!dir.exists()) continue;
        for (const QFileInfo &fi : dir.entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
            if (seen.contains(fi.fileName())) continue;
            QSettings s(fi.absoluteFilePath(), QSettings::IniFormat);
            s.beginGroup(QStringLiteral("Desktop Entry"));
            if (s.value(QStringLiteral("Type")).toString() != QStringLiteral("Application")) continue;
            if (s.value(QStringLiteral("NoDisplay"), false).toBool()) continue;
            if (s.value(QStringLiteral("Hidden"), false).toBool()) continue;
            QString name = s.value(QStringLiteral("Name")).toString();
            QString exec = s.value(QStringLiteral("Exec")).toString();
            if (name.isEmpty() || exec.isEmpty()) continue;
            seen.insert(fi.fileName());
            apps << AppEntry{name, exec, s.value(QStringLiteral("Icon")).toString()};
            s.endGroup();
        }
    }
    std::sort(apps.begin(), apps.end(), [](const AppEntry &a, const AppEntry &b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return apps;
}

// Sel aplikasi: ikon besar + nama 2 baris yang membungkus (word wrap),
// bukan teks satu baris yang terpotong seperti QToolButton bawaan.
class Cell : public QWidget {
public:
    std::function<void()> onClick;
    bool hover = false;
    Cell(const QIcon &icon, const QString &name, QWidget *parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("launchCell"));
        setFixedSize(124, 130);
        setCursor(Qt::PointingHandCursor);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(6, 8, 6, 6);
        v->setSpacing(5);
        auto *ic = new QLabel;
        ic->setPixmap(icon.pixmap(72, 72));
        ic->setAlignment(Qt::AlignCenter);
        ic->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *lb = new QLabel(name);
        lb->setWordWrap(true);
        lb->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        lb->setFixedHeight(30);
        lb->setStyleSheet(QStringLiteral("color:#f5f5f7;font-size:11px;"));
        lb->setAttribute(Qt::WA_TransparentForMouseEvents);
        v->addWidget(ic);
        v->addWidget(lb);
        v->addStretch();
    }
protected:
    void enterEvent(QEnterEvent *) override { hover = true; update(); }
    void leaveEvent(QEvent *) override { hover = false; update(); }
    void mousePressEvent(QMouseEvent *) override { if (onClick) onClick(); }
    void paintEvent(QPaintEvent *) override {
        if (!hover) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(255, 255, 255, 36));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 16, 16);
    }
};

class Launchpad : public QWidget {
    Q_OBJECT
public:
    QList<AppEntry> apps;
    QList<AppEntry> visible;
    QLineEdit *search;
    QWidget *gridHost;
    QGridLayout *grid;

    Launchpad() {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground);
        apps = loadApps();

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(60, 46, 60, 40);
        root->setSpacing(26);

        auto *searchRow = new QHBoxLayout;
        search = new QLineEdit;
        search->setPlaceholderText(QStringLiteral("Cari aplikasi"));
        search->setFixedWidth(430);
        search->setStyleSheet(QStringLiteral(
            "QLineEdit{background:rgba(255,255,255,0.14);border:1px solid rgba(255,255,255,0.25);"
            "border-radius:13px;padding:9px 16px;color:#f5f5f7;font-size:14px;}"
            "QLineEdit:focus{border-color:#0a84ff;}"));
        searchRow->addStretch(); searchRow->addWidget(search); searchRow->addStretch();
        root->addLayout(searchRow);

        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setStyleSheet("QScrollArea{background:transparent;border:none;} QScrollBar:vertical{background:transparent;width:8px;} QScrollBar::handle:vertical{background:rgba(255,255,255,0.3);border-radius:4px;}");
        gridHost = new QWidget;
        gridHost->setStyleSheet("background:transparent;");
        grid = new QGridLayout(gridHost);
        grid->setSpacing(18);
        grid->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
        scroll->setWidget(gridHost);
        root->addWidget(scroll, 1);

        qApp->installEventFilter(this);
        connect(search, &QLineEdit::textChanged, this, &Launchpad::refilter);
        connect(search, &QLineEdit::returnPressed, this, [this] {
            if (!visible.isEmpty()) launch(visible.first());
        });
        refilter(QString());
    }

    void refilter(const QString &q) {
        while (QLayoutItem *it = grid->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        visible.clear();
        const QString needle = q.trimmed().toLower();
        for (const AppEntry &a : apps)
            if (needle.isEmpty() || a.name.toLower().contains(needle)) visible << a;
        const int cols = qMax(4, (width() - 104) / 140);
        int i = 0;
        for (const AppEntry &a : visible) {
            QIcon ic = a.icon.startsWith('/') ? QIcon(a.icon) : QIcon::fromTheme(a.icon);
            if (ic.isNull() || ic.pixmap(72, 72).isNull()) ic = monogramIcon(a.name);
            auto *cell = new Cell(ic, a.name);
            cell->onClick = [this, a] { launch(a); };
            grid->addWidget(cell, i / cols, i % cols);
            i++;
        }
    }

    void launch(const AppEntry &a) {
        QStringList parts = QProcess::splitCommand(a.exec);
        if (parts.isEmpty()) return;
        QString prog = parts.takeFirst();
        parts.removeAll(QStringLiteral("%f")); parts.removeAll(QStringLiteral("%F"));
        parts.removeAll(QStringLiteral("%u")); parts.removeAll(QStringLiteral("%U"));
        parts.removeAll(QStringLiteral("%c")); parts.removeAll(QStringLiteral("%k"));
        QProcess::startDetached(prog, parts);
        close();
        qApp->quit();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(22, 22, 30, 168));
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) { close(); qApp->quit(); }
        else QWidget::keyPressEvent(e);
    }
    bool eventFilter(QObject *obj, QEvent *ev) override {
        if (ev->type() == QEvent::MouseButtonPress) {
            auto *w = qobject_cast<QWidget*>(obj);
            bool onCell = false;
            for (QObject *o = obj; o; o = o->parent())
                if (o->objectName() == QStringLiteral("launchCell")) { onCell = true; break; }
            if (w && w->window() == this
                && !onCell
                && !qobject_cast<QLineEdit*>(w)
                && !qobject_cast<QScrollBar*>(w)) {
                close(); qApp->quit();
            }
        }
        return QWidget::eventFilter(obj, ev);
    }
    void showEvent(QShowEvent *e) override {
        QWidget::showEvent(e);
        search->setFocus();
        refilter(search->text());
    }
};

int main(int argc, char **argv) {
    const QString pidPath = QDir::homePath() + "/.cache/kizos/launch.pid";
    QDir().mkpath(QFileInfo(pidPath).absolutePath());
    QFile pf(pidPath);
    if (pf.exists() && pf.open(QIODevice::ReadOnly)) {
        pid_t old = pid_t(QString::fromUtf8(pf.readAll()).trimmed().toLongLong());
        pf.close();
        if (old > 0 && kill(old, 0) == 0) { kill(old, SIGTERM); return 0; }
    }
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kizos-launch"));
    {
        QFile out(pidPath);
        if (out.open(QIODevice::WriteOnly)) out.write(QByteArray::number(getpid()));
    }
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] { QFile::remove(QDir::homePath() + "/.cache/kizos/launch.pid"); });
    Launchpad w;
    QRect geo = QGuiApplication::primaryScreen()->geometry();
    w.setGeometry(geo);
    w.show();
    return app.exec();
}
#include "kizos-launch.moc"
