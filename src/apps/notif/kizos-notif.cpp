// KizOS Notification Center (kizos-notif) — server notifikasi freedesktop
// + panel riwayat gaya LordOS NotificationCenter, ditulis ulang native (Qt6).
// Mode:
//   kizos-notif --daemon   server + toast + panel (autostart sesi)
//   kizos-notif --toggle   minta daemon menampilkan/menyembunyikan panel
// Lisensi MIT.
#include <QApplication>
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QFile>
#include <QDir>
#include <QDateTime>
#include <QTimer>
#include <QScreen>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QThread>
#include <QUrl>
#include <QSettings>
#include <QProcess>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusVariant>

struct Record {
    uint id = 0;
    QString app, icon, summary, body;
    QDateTime time;
};

static QString histPath() {
    QString dir = QDir::homePath() + "/.cache/kizos/notif";
    QDir().mkpath(dir);
    return dir + "/history.json";
}

// ---------- jendela kaca gelas (toast & panel) ----------
class GlassWin : public QWidget {
public:
    explicit GlassWin(QWidget *parent = nullptr) : QWidget(parent) {
        setAttribute(Qt::WA_TranslucentBackground);
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Popup);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(rect().adjusted(1, 1, -1, -1), 18, 18);
        p.fillPath(path, QColor(28, 28, 34, 240));
        p.setPen(QColor(255, 255, 255, 42));
        p.drawPath(path);
    }
};

// ---------- server org.freedesktop.Notifications ----------
class Daemon;
class NotifServer : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    Daemon *d;
    explicit NotifServer(Daemon *daemon);
public Q_SLOTS:
    uint Notify(const QString &appName, uint replacesId, const QString &appIcon,
                const QString &summary, const QString &body, const QStringList &actions,
                const QVariantMap &hints, int expireTimeout);
    void CloseNotification(uint id);
    QStringList GetCapabilities();
    void GetServerInformation(QString &name, QString &vendor, QString &version, QString &specVersion);
Q_SIGNALS:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &actionKey);
};

class CenterIface : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kizos.NotifCenter")
public:
    Daemon *d;
    explicit CenterIface(Daemon *daemon);
public Q_SLOTS:
    void TogglePanel();
};

// ---------- daemon ----------
class Daemon : public QObject {
    Q_OBJECT
public:
    QList<Record> records;
    uint nextId = 1;
    GlassWin *toast = nullptr, *panel = nullptr;
    QLabel *tApp, *tSummary, *tBody, *tIcon;
    QListWidget *list = nullptr;
    QLabel *emptyLabel = nullptr;
    QTimer *toastTimer = nullptr;
    uint toastId = 0;
    QSettings settings;

    Daemon() : settings(QStringLiteral("kizos"), QStringLiteral("notif")) {
        load();
        buildToast();
        buildPanel();
        auto *server = new NotifServer(this);
        auto bus = QDBusConnection::sessionBus();
        bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), server,
                           QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
        if (!bus.registerService(QStringLiteral("org.freedesktop.Notifications")))
            qWarning("kizos-notif: org.freedesktop.Notifications sudah dimiliki server lain");
        auto *center = new CenterIface(this);
        bus.registerObject(QStringLiteral("/org/kizos/NotifCenter"), center, QDBusConnection::ExportAllSlots);
        bus.registerService(QStringLiteral("org.kizos.NotifCenter"));
    }

    bool dnd() const { return const_cast<Daemon*>(this)->settings.value(QStringLiteral("dnd"), false).toBool(); }

    void load() {
        QFile f(histPath());
        if (!f.open(QIODevice::ReadOnly)) return;
        for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array()) {
            QJsonObject o = v.toObject();
            Record r;
            r.id = nextId++;
            r.app = o.value("app").toString();
            r.icon = o.value("icon").toString();
            r.summary = o.value("summary").toString();
            r.body = o.value("body").toString();
            r.time = QDateTime::fromString(o.value("time").toString(), Qt::ISODate);
            records << r;
        }
    }
    void save() {
        QJsonArray arr;
        for (const Record &r : records) {
            QJsonObject o;
            o["app"] = r.app; o["icon"] = r.icon; o["summary"] = r.summary; o["body"] = r.body;
            o["time"] = r.time.toString(Qt::ISODate);
            arr << o;
        }
        QFile f(histPath());
        if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(arr).toJson());
    }

    QIcon iconFor(const QString &name) {
        if (name.isEmpty()) return QIcon::fromTheme(QStringLiteral("dialog-information"));
        if (name.startsWith('/') || name.startsWith(QStringLiteral("file:")))
            return QIcon(QUrl(name).toLocalFile().isEmpty() ? name : QUrl(name).toLocalFile());
        QIcon ic = QIcon::fromTheme(name);
        return ic.isNull() ? QIcon::fromTheme(QStringLiteral("dialog-information")) : ic;
    }

    void addRecord(const Record &r) {
        records.prepend(r);
        while (records.size() > 50) records.removeLast();
        save();
        if (!dnd()) showToast(r);
        if (panel->isVisible()) rebuildList();
    }

    void buildToast() {
        toast = new GlassWin;
        toast->resize(364, 96);
        auto *lay = new QHBoxLayout(toast);
        lay->setContentsMargins(16, 12, 16, 12); lay->setSpacing(12);
        tIcon = new QLabel; tIcon->setFixedSize(38, 38);
        auto *texts = new QVBoxLayout; texts->setSpacing(1);
        tApp = new QLabel; tApp->setStyleSheet("color:#9a9aa2;font-size:10px;font-weight:700;");
        tSummary = new QLabel; tSummary->setStyleSheet("color:#f5f5f7;font-size:13px;font-weight:700;");
        tBody = new QLabel; tBody->setStyleSheet("color:#c9c9d1;font-size:12px;");
        tBody->setWordWrap(true);
        texts->addWidget(tApp); texts->addWidget(tSummary); texts->addWidget(tBody); texts->addStretch();
        lay->addWidget(tIcon); lay->addLayout(texts, 1);
        toastTimer = new QTimer(this); toastTimer->setSingleShot(true);
        connect(toastTimer, &QTimer::timeout, toast, &QWidget::hide);
        toast->installEventFilter(this);
    }

    void showToast(const Record &r) {
        toastId = r.id;
        tApp->setText(r.app.toUpper());
        tSummary->setText(r.summary);
        tBody->setText(r.body.left(120));
        tIcon->setPixmap(iconFor(r.icon).pixmap(38, 38));
        QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
        toast->move(avail.right() - toast->width() - 14, avail.top() + 40);
        toast->show(); toast->raise();
        toastTimer->start(4500);
    }

    void buildPanel() {
        panel = new GlassWin;
        panel->resize(388, 540);
        auto *lay = new QVBoxLayout(panel);
        lay->setContentsMargins(16, 14, 16, 14); lay->setSpacing(10);
        auto *head = new QHBoxLayout;
        auto *title = new QLabel(QStringLiteral("Notifikasi"));
        title->setStyleSheet("color:#f5f5f7;font-size:16px;font-weight:700;");
        auto *clearBtn = new QPushButton(QStringLiteral("Hapus Semua"));
        clearBtn->setStyleSheet("QPushButton{background:rgba(255,255,255,0.10);color:#f5f5f7;border:none;border-radius:8px;padding:5px 10px;}QPushButton:hover{background:rgba(255,255,255,0.18);}");
        head->addWidget(title); head->addStretch(); head->addWidget(clearBtn);
        lay->addLayout(head);
        auto *dndRow = new QHBoxLayout;
        auto *dndLabel = new QLabel(QStringLiteral("Jangan Ganggu (senyapkan pop-up)"));
        dndLabel->setStyleSheet("color:#c9c9d1;font-size:12px;");
        auto *dndBox = new QCheckBox;
        dndBox->setChecked(dnd());
        dndBox->setStyleSheet("QCheckBox::indicator{width:34px;height:20px;}");
        dndRow->addWidget(dndLabel); dndRow->addStretch(); dndRow->addWidget(dndBox);
        lay->addLayout(dndRow);
        list = new QListWidget;
        list->setStyleSheet("QListWidget{background:transparent;border:none;}QListWidget::item{background:rgba(255,255,255,0.06);border-radius:12px;margin:3px 0;padding:6px;}QListWidget::item:selected{background:rgba(10,132,255,0.35);}");
        lay->addWidget(list, 1);
        emptyLabel = new QLabel(QStringLiteral("Tidak ada notifikasi."));
        emptyLabel->setStyleSheet("color:#9a9aa2;font-size:12px;");
        emptyLabel->setAlignment(Qt::AlignCenter);
        lay->addWidget(emptyLabel);
        connect(clearBtn, &QPushButton::clicked, this, [this] {
            records.clear(); save(); rebuildList();
        });
        connect(dndBox, &QCheckBox::toggled, this, [this](bool on) { settings.setValue(QStringLiteral("dnd"), on); });
    }

    void rebuildList() {
        list->clear();
        emptyLabel->setVisible(records.isEmpty());
        list->setVisible(!records.isEmpty());
        for (const Record &r : records) {
            auto *item = new QListWidgetItem(list);
            item->setSizeHint(QSize(0, 64));
            auto *row = new QWidget;
            auto *h = new QHBoxLayout(row); h->setContentsMargins(8, 6, 8, 6); h->setSpacing(10);
            auto *ic = new QLabel; ic->setPixmap(iconFor(r.icon).pixmap(30, 30)); ic->setFixedSize(30, 30);
            auto *texts = new QVBoxLayout; texts->setSpacing(0);
            QString when = r.time.date() == QDate::currentDate() ? r.time.toString("HH:mm") : r.time.toString("dd MMM HH:mm");
            auto *top = new QLabel(QStringLiteral("%1 · %2").arg(r.app, when));
            top->setStyleSheet("color:#9a9aa2;font-size:10px;font-weight:700;");
            auto *sum = new QLabel(r.summary);
            sum->setStyleSheet("color:#f5f5f7;font-size:12px;font-weight:700;");
            auto *bod = new QLabel(r.body.left(90));
            bod->setStyleSheet("color:#c9c9d1;font-size:11px;");
            texts->addWidget(top); texts->addWidget(sum); texts->addWidget(bod);
            h->addWidget(ic); h->addLayout(texts, 1);
            list->setItemWidget(item, row);
        }
    }

    void togglePanel() {
        if (panel->isVisible()) { panel->hide(); return; }
        rebuildList();
        QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
        panel->move(avail.right() - panel->width() - 14, avail.top() + 40);
        panel->show(); panel->activateWindow();
    }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override {
        if (obj == toast && ev->type() == QEvent::MouseButtonPress) {
            toast->hide(); togglePanel(); return true;
        }
        return QObject::eventFilter(obj, ev);
    }
};

// ---------- implementasi slot server ----------
NotifServer::NotifServer(Daemon *daemon) : QObject(daemon), d(daemon) {}
CenterIface::CenterIface(Daemon *daemon) : QObject(daemon), d(daemon) {}
uint NotifServer::Notify(const QString &appName, uint replacesId, const QString &appIcon,
                         const QString &summary, const QString &body, const QStringList &,
                         const QVariantMap &, int) {
    Record r;
    r.id = replacesId ? replacesId : d->nextId++;
    r.app = appName.isEmpty() ? QStringLiteral("Aplikasi") : appName;
    r.icon = appIcon; r.summary = summary; r.body = body; r.time = QDateTime::currentDateTime();
    if (replacesId) {
        for (int i = 0; i < d->records.size(); i++)
            if (d->records[i].id == replacesId) { d->records.removeAt(i); break; }
    }
    d->addRecord(r);
    return r.id;
}
void NotifServer::CloseNotification(uint id) {
    if (d->toastId == id) d->toast->hide();
    emit NotificationClosed(id, 3);
}
QStringList NotifServer::GetCapabilities() {
    return {"body", "body-markup", "icon-static", "persistence", "actions"};
}
void NotifServer::GetServerInformation(QString &name, QString &vendor, QString &version, QString &specVersion) {
    name = QStringLiteral("KizOS Notification Center");
    vendor = QStringLiteral("KizOS");
    version = QStringLiteral("1.0");
    specVersion = QStringLiteral("1.2");
}
void CenterIface::TogglePanel() { d->togglePanel(); }

int main(int argc, char **argv) {
    if (argc > 1 && QString(argv[1]) == QStringLiteral("--toggle")) {
        QCoreApplication app(argc, argv);
        QDBusInterface iface(QStringLiteral("org.kizos.NotifCenter"), QStringLiteral("/org/kizos/NotifCenter"),
                             QStringLiteral("org.kizos.NotifCenter"), QDBusConnection::sessionBus());
        QDBusReply<void> rep = iface.call(QStringLiteral("TogglePanel"));
        if (rep.isValid()) return 0;
        // daemon belum jalan: nyalakan lalu coba lagi sekali
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {QStringLiteral("--daemon")});
        QThread::msleep(900);
        QDBusInterface iface2(QStringLiteral("org.kizos.NotifCenter"), QStringLiteral("/org/kizos/NotifCenter"),
                              QStringLiteral("org.kizos.NotifCenter"), QDBusConnection::sessionBus());
        iface2.call(QStringLiteral("TogglePanel"));
        return 0;
    }
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kizos-notif"));
    app.setQuitOnLastWindowClosed(false);
    Daemon daemon;
    return app.exec();
}
#include "kizos-notif.moc"
