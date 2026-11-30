// KizOS Spotlight (kizos-spot) — pencarian cepat ala Spotlight:
// aplikasi, berkas di folder rumah, dan kalkulator sederhana, dari satu
// kotak pencarian melayang. Win+S untuk membuka (mengikuti tombol Search
// di keyboard Windows), Esc untuk tutup.
// Ditulis native Qt6 untuk KizOS, MIT.
#include <QApplication>
#include <QWidget>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>
#include <QLabel>
#include <QProcess>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QUrl>
#include <QGuiApplication>
#include <QScreen>
#include <QClipboard>
#include <QKeyEvent>
#include <QSet>
#include <csignal>
#include <cmath>
#include <cstdlib>

struct Item {
    QString name;     // nama tampilan
    QString sub;      // keterangan (jalur berkas / "Aplikasi" / hasil hitung)
    QString exec;     // untuk aplikasi: perintah
    QString file;     // untuk berkas: jalur
    QString calc;     // untuk kalkulator: hasil
    QIcon icon;
};
Q_DECLARE_METATYPE(Item)

// Parser aritmetika kecil: + - * / % ^ kurung dan desimal.
struct Calc {
    const char *p;
    bool ok = true;
    explicit Calc(const QString &s) { buf = s.toUtf8(); p = buf.constData(); }
    QByteArray buf;
    double expr() {
        double v = term();
        while (ok) {
            skip();
            if (*p == '+') { p++; v += term(); }
            else if (*p == '-') { p++; v -= term(); }
            else break;
        }
        return v;
    }
    double term() {
        double v = factor();
        while (ok) {
            skip();
            if (*p == '*') { p++; v *= factor(); }
            else if (*p == '/') { p++; double d = factor(); if (d == 0) { ok = false; return 0; } v /= d; }
            else if (*p == '%') { p++; double d = factor(); if (d == 0) { ok = false; return 0; } v = std::fmod(v, d); }
            else break;
        }
        return v;
    }
    double factor() {
        double v = atom();
        skip();
        if (*p == '^') { p++; v = std::pow(v, factor()); }
        return v;
    }
    double atom() {
        skip();
        if (*p == '(') { p++; double v = expr(); skip(); if (*p == ')') p++; else ok = false; return v; }
        if (*p == '-') { p++; return -atom(); }
        char *end = nullptr;
        double v = std::strtod(p, &end);
        if (end == p) { ok = false; return 0; }
        p = end;
        return v;
    }
    void skip() { while (*p == ' ') p++; }
};

class Spot : public QWidget {
    Q_OBJECT
public:
    QLineEdit *edit;
    QListWidget *list;
    QVector<Item> apps;
    QVector<Item> files;

    Spot() {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Popup);
        setAttribute(Qt::WA_TranslucentBackground);
        resize(660, 430);
        QScreen *scr = QGuiApplication::primaryScreen();
        const QRect g = scr->geometry();
        move(g.x() + (g.width() - width()) / 2, g.y() + g.height() / 5);
        setStyleSheet(QStringLiteral(
            "QWidget#panel{background:rgba(250,250,252,242);border:1px solid rgba(0,0,0,40);border-radius:18px;}"
            "QLineEdit{background:transparent;border:none;font-size:22px;padding:14px 18px;color:#1d1d1f;}"
            "QListWidget{background:transparent;border:none;font-size:14px;color:#1d1d1f;outline:none;}"
            "QListWidget::item{padding:8px 14px;border-radius:10px;}"
            "QListWidget::item:selected{background:#0a84ff;color:white;}"));
        auto *panel = new QWidget(this);
        panel->setObjectName(QStringLiteral("panel"));
        auto *pv = new QVBoxLayout(panel);
        pv->setContentsMargins(10, 8, 10, 10);
        edit = new QLineEdit;
        edit->setPlaceholderText(QStringLiteral("Cari aplikasi, berkas, atau hitung..."));
        connect(edit, &QLineEdit::textChanged, this, &Spot::refresh);
        connect(edit, &QLineEdit::returnPressed, this, [this] { activateRow(0); });
        pv->addWidget(edit);
        list = new QListWidget;
        connect(list, &QListWidget::itemActivated, this, [this](QListWidgetItem *it) { activateItem(it); });
        pv->addWidget(list, 1);
        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->addWidget(panel);
        indexApps();
        indexFiles();
        refresh(QString());
        edit->setFocus();
    }

    void indexApps() {
        QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
        QSet<QString> seen;
        for (const QString &d : dirs) {
            QDirIterator it(d, {QStringLiteral("*.desktop")}, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString path = it.next();
                QFile f(path);
                if (!f.open(QIODevice::ReadOnly)) continue;
                const QString content = QString::fromUtf8(f.readAll());
                if (content.contains(QStringLiteral("NoDisplay=true")) || content.contains(QStringLiteral("Hidden=true"))) continue;
                QString name, exec, icon;
                for (const QString &line : content.split('\n')) {
                    if (name.isEmpty() && line.startsWith(QStringLiteral("Name="))) name = line.mid(5).trimmed();
                    else if (exec.isEmpty() && line.startsWith(QStringLiteral("Exec="))) exec = line.mid(5).trimmed();
                    else if (icon.isEmpty() && line.startsWith(QStringLiteral("Icon="))) icon = line.mid(5).trimmed();
                }
                if (name.isEmpty() || exec.isEmpty() || seen.contains(name)) continue;
                seen.insert(name);
                Item item; item.name = name; item.sub = QStringLiteral("Aplikasi"); item.exec = exec;
                item.icon = QIcon::fromTheme(icon);
                apps << item;
            }
        }
        std::sort(apps.begin(), apps.end(), [](const Item &a, const Item &b) { return a.name.toLower() < b.name.toLower(); });
    }

    void indexFiles() {
        const QString home = QDir::homePath();
        QDirIterator it(home, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        int count = 0;
        while (it.hasNext() && count < 6000) {
            const QString path = it.next();
            const QString rel = path.mid(home.size() + 1);
            if (rel.startsWith(QStringLiteral("."))) continue;
            if (rel.contains(QStringLiteral("/."))) continue;
            Item item; item.name = QFileInfo(path).fileName(); item.sub = rel; item.file = path;
            item.icon = QIcon::fromTheme(QStringLiteral("text-x-generic"));
            files << item;
            count++;
        }
    }

    void addRow(const Item &item) {
        auto *li = new QListWidgetItem(item.icon, item.name + QStringLiteral("   ·   ") + item.sub);
        li->setData(Qt::UserRole, QVariant::fromValue(item));
        list->addItem(li);
    }

    void refresh(const QString &q) {
        list->clear();
        const QString query = q.trimmed();
        if (query.isEmpty()) {
            for (int i = 0; i < qMin(8, apps.size()); i++) addRow(apps.at(i));
            return;
        }
        // Kalkulator: hanya bila semua karakter aman dan ada operator.
        const QString allowed = QStringLiteral("0123456789+-*/().%^ ");
        bool calcOk = query.contains(QRegularExpression(QStringLiteral("[+\\-*/%^]")));
        for (QChar c : query) if (!allowed.contains(c)) calcOk = false;
        if (calcOk) {
            Calc calc(query);
            const double v = calc.expr();
            calc.skip();
            if (calc.ok && *calc.p == 0) {
                Item item; item.name = QStringLiteral("= %1").arg(QString::number(v, 'g', 12));
                item.sub = QStringLiteral("Kalkulator. Enter untuk menyalin hasil");
                item.calc = QString::number(v, 'g', 12);
                item.icon = QIcon::fromTheme(QStringLiteral("accessories-calculator"));
                addRow(item);
            }
        }
        const QString low = query.toLower();
        int shown = 0;
        for (const Item &a : apps) {
            if (a.name.toLower().contains(low)) { addRow(a); if (++shown >= 6) break; }
        }
        shown = 0;
        for (const Item &f : files) {
            if (f.name.toLower().contains(low)) { addRow(f); if (++shown >= 6) break; }
        }
        if (list->count() > 0) list->setCurrentRow(0);
    }

    void activateRow(int row) {
        if (row >= 0 && row < list->count()) activateItem(list->item(row));
    }

    void activateItem(QListWidgetItem *li) {
        if (!li) return;
        const Item item = li->data(Qt::UserRole).value<Item>();
        if (!item.calc.isEmpty()) {
            QGuiApplication::clipboard()->setText(item.calc);
        } else if (!item.exec.isEmpty()) {
            QString cmd = item.exec;
            cmd.replace(QRegularExpression(QStringLiteral("%[fFuUdDnNickvm]")), QString());
            QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), cmd.trimmed()});
        } else if (!item.file.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(item.file));
        }
        close();
    }

protected:
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) close();
        else if (e->key() == Qt::Key_Down && list->count()) list->setCurrentRow(qMin(list->currentRow() + 1, list->count() - 1));
        else if (e->key() == Qt::Key_Up && list->count()) list->setCurrentRow(qMax(list->currentRow() - 1, 0));
        else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) activateRow(list->currentRow());
        else QWidget::keyPressEvent(e);
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kizos-spot"));
    const QString pidFile = QDir::homePath() + QStringLiteral("/.cache/kizos/spot.pid");
    QDir().mkpath(QFileInfo(pidFile).absolutePath());
    if (QFile::exists(pidFile)) {
        QFile f(pidFile);
        if (f.open(QIODevice::ReadOnly)) {
            const qint64 old = QString::fromUtf8(f.readAll()).trimmed().toLongLong();
            if (old > 0 && ::kill(static_cast<pid_t>(old), 0) == 0) {
                ::kill(static_cast<pid_t>(old), SIGTERM);
                return 0;
            }
        }
    }
    {
        QFile f(pidFile);
        if (f.open(QIODevice::WriteOnly)) f.write(QByteArray::number(QCoreApplication::applicationPid()));
    }
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [pidFile] { QFile::remove(pidFile); });
    Spot s;
    s.show();
    return app.exec();
}
#include "kizos-spot.moc"
