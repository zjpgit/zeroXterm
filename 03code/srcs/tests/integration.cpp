#include <libssh2.h>
#include "net/session.h"
#include "widgets/terminal.h"
#include "workbench/window.h"
#include "common/dialog.h"
#include "common/i18n.h"
#include "login/login.h"
#include <QtTest>
#include <QtWidgets>
#include <qt_windows.h>

class TestSuite : public QObject
{
    Q_OBJECT
private:
    QProcess server;
    int port = 0;
    int shellOnly = 0;
    QString fingerprint;
    QTemporaryDir scratch;
    void checkDialog(const QString &capture)
    {
        auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QTimer::singleShot(2500, dialog, &QDialog::reject);
        QVERIFY(dialog->windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(!dialog->windowFlags().testFlag(Qt::WindowContextHelpButtonHint));
        auto header = dialog->findChild<QFrame *>("dialogHeader");
        auto closeButton = dialog->findChild<QPushButton *>("dialogClose");
        QVERIFY(header && header->isVisible());
        QVERIFY(closeButton && closeButton->isVisible());
        QCOMPARE(closeButton->cursor().shape(), Qt::PointingHandCursor);
        QVERIFY(!closeButton->isDefault());
        QVERIFY(closeButton->mapTo(dialog, QPoint()).x() > dialog->width() - 65);
        QVERIFY(closeButton->mapTo(dialog, QPoint()).y() < 24);
        QVERIFY(dialog->grab().save("../build/" + capture + ".png"));
        if (capture == "new-connection-dialog")
        {
            const QPoint start = dialog->pos();
            const QPoint local = header->rect().center();
            const QPoint screen = header->mapToGlobal(local);
            const QPoint delta(20, 12);
            QMouseEvent press(QEvent::MouseButtonPress, local, screen, Qt::LeftButton, Qt::LeftButton,
                              Qt::NoModifier);
            QApplication::sendEvent(header, &press);
            QMouseEvent move(QEvent::MouseMove, local + delta, screen + delta, Qt::NoButton, Qt::LeftButton,
                             Qt::NoModifier);
            QApplication::sendEvent(header, &move);
            QCOMPARE(dialog->pos(), start + delta);
            QEvent enter(QEvent::Enter);
            QApplication::sendEvent(closeButton, &enter);
            QCOMPARE(closeButton->cursor().shape(), Qt::PointingHandCursor);
            QVERIFY(dialog->grab().save("../build/dialog-hover.png"));
        }
        QTest::mouseClick(closeButton, Qt::LeftButton);
    }
private slots:
    void initTestCase()
    {
        QVERIFY(scratch.isValid());
        QApplication::setStyle("Fusion");
        QCoreApplication::setOrganizationName("zeroXtermTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, scratch.path());
        QVERIFY(I18n::load("zh_CN"));
        QCOMPARE(libssh2_init(0), 0);
        server.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("TEMP", scratch.path());
        environment.insert("TMP", scratch.path());
        server.setProcessEnvironment(environment);
        server.start("python", QStringList{"-u", "server.py"});
        QVERIFY(server.waitForReadyRead(15000));
        auto ports = server.readLine().trimmed().split(' ');
        QCOMPARE(ports.size(), 3);
        fingerprint = QString::fromUtf8(ports[2]);
        port = ports[0].toInt();
        shellOnly = ports[1].toInt();
    }
    void cleanupTestCase()
    {
        server.kill();
        server.waitForFinished();
        libssh2_exit();
    }
    void terminal()
    {
        Terminal term;
        term.resize(850, 460);
        term.show();
        term.setFocus();
        QSignalSpy data(&term, &Terminal::transmit);
        QSignalSpy osc(&term, &Terminal::directoryReported);
        QSignalSpy pid(&term, &Terminal::shellStarted);
        term.feed("\x1b]777;zeroX");
        term.feed("term:7321\x07");
        QCOMPARE(pid.count(), 1);
        QCOMPARE(pid.first()[0].toInt(), 7321);
        term.feed("\x1b]7;file://localhost/tmp/%E4%B8");
        term.feed("%AD%20x\x1b\\");
        QCOMPARE(osc.count(), 1);
        QCOMPARE(osc.first()[0].toString(), QString("/tmp/中 x"));
        term.feed("\x1b[32mTest 中文\x1b[0m");
        QVERIFY(term.lineText(0).contains("Test 中文"));
        QTest::keyClick(&term, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(data.takeLast()[0].toByteArray(), QByteArray(1, 3));
        QTest::keyClick(&term, Qt::Key_Tab);
        QCOMPARE(data.takeLast()[0].toByteArray(), QByteArray("\t"));
        QApplication::clipboard()->setText("foo\nbar");
        QTimer::singleShot(30,
                           [this]()
                           {
                               checkDialog("paste-dialog");
                           });
        QTest::keyClick(&term, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(data.isEmpty());
        term.feed(QByteArray("\r\nabc").repeated(120));
        QVERIFY(term.find("Test"));
    }
    void paths()
    {
        for (QString name : QStringList{"..", "CON.txt", "a:b", "a/b", "a\\b", "x. ", "nul", "prn."})
        {
            QVERIFY(!Paths::safeName(name));
        }
        QVERIFY(Paths::safeName("中文.bin"));
        QString path = scratch.filePath("data.tar.gz");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        QCOMPARE(Paths::uniqueName(path, false), scratch.filePath("data (1).tar.gz"));
    }
    void rejection()
    {
        Session session({"127.0.0.1", port, "test"}, "fixture", {80, 24});
        QSignalSpy verify(&session, &Session::verifyHost);
        QSignalSpy ready(&session, &Session::ready);
        session.start();
        QVERIFY(verify.wait(6500));
        session.approve(false);
        QVERIFY(session.wait(3000));
        QCOMPARE(ready.count(), 0);
    }
    void authFailure()
    {
        Session session({"127.0.0.1", port, "test"}, "wrong", {80, 24});
        QSignalSpy failed(&session, &Session::failed);
        session.approve(true);
        session.start();
        QVERIFY(failed.wait(6500));
        QVERIFY(failed.first()[0].toString().contains("认证失败"));
    }
    void shellWithoutFiles()
    {
        Session session({"127.0.0.1", shellOnly, "test"}, "fixture", {80, 24});
        QSignalSpy listing(&session, &Session::listing);
        QByteArray text;
        connect(&session, &Session::received, &session,
                [&](QByteArray bytes)
                {
                    text += bytes;
                });
        session.approve(true);
        session.start();
        QVERIFY(listing.wait(6500));
        QVERIFY(!listing.first()[2].toString().isEmpty());
        session.send("whoami\n");
        QTRY_VERIFY(text.contains("result:whoami"));
    }
    void downloads()
    {
        Session session({"127.0.0.1", port, "test"}, "fixture", {80, 24});
        QSignalSpy listing(&session, &Session::listing);
        QSignalSpy done(&session, &Session::completed);
        QSignalSpy progress(&session, &Session::progress);
        QSignalSpy failed(&session, &Session::failed);
        QByteArray text;
        connect(&session, &Session::received, &session,
                [&](QByteArray bytes)
                {
                    text += bytes;
                });
        session.start();
        QVERIFY(listing.wait(6500));
        QCOMPARE(listing.first()[2].toString(), QString());
        QVERIFY(listing.first()[1].value<Entries>().size() >= 3);
        session.browse("/denied");
        QVERIFY(listing.wait(4000));
        QVERIFY(!listing.last()[2].toString().isEmpty());
        auto job = std::make_shared<Download>();
        job->directory = true;
        job->source = "/testdata";
        job->target = scratch.filePath("out");
        session.enqueue(job);
        QVERIFY(done.wait(10000));
        QCOMPARE(done.last()[1].toString(), QString("已完成"));
        QVERIFY(QDir(job->target + "/empty").exists());
        QVERIFY(QFile::exists(job->target + "/.hidden"));
        QFile f(job->target + "/中文.bin");
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray expected;
        for (int i = 0; i < 256; ++i)
        {
            expected += char(i);
        }
        QCOMPARE(f.readAll(), expected.repeated(1000));
        auto single = std::make_shared<Download>();
        single->source = "/testdata/中文.bin";
        single->target = scratch.filePath("single.bin");
        session.enqueue(single);
        QVERIFY(done.wait(5000));
        QFile binary(single->target);
        QVERIFY(binary.open(QIODevice::ReadOnly));
        QCOMPARE(binary.readAll(), expected.repeated(1000));
        session.enqueue(job);
        QVERIFY(done.wait(4000));
        QVERIFY(done.last()[1].toString() != "已完成");
        auto link = std::make_shared<Download>();
        link->source = "/shortcut";
        link->target = scratch.filePath("shortcut");
        session.enqueue(link);
        QVERIFY(done.wait(4000));
        QVERIFY(!QFile::exists(link->target));
        auto large = std::make_shared<Download>();
        large->source = "/large";
        large->target = scratch.filePath("big.bin");
        session.enqueue(large);
        QVERIFY(progress.wait(4000));
        session.resizeTerminal({100, 35});
        session.send("ping\n");
        session.browse("/testdata");
        QVERIFY(listing.wait(4000));
        QTRY_VERIFY(text.contains("result:ping"));
        large->paused = true;
        session.enqueue(single);
        session.cancel(single);
        QCOMPARE(done.last()[0].value<Job>().get(), single.get());
        QCOMPARE(done.last()[1].toString(), QString("已取消"));
        session.cancel(large);
        QVERIFY(done.wait(5000));
        QCOMPARE(done.last()[1].toString(), QString("已取消"));
        QVERIFY(!QFile::exists(large->target));
        large->cancelled = false;
        large->paused = false;
        session.enqueue(large);
        QVERIFY(progress.wait(4000));
        session.send("drop\n");
        QVERIFY(failed.wait(5000));
        QVERIFY(session.wait(2000));
        QVERIFY(!QFile::exists(large->target));
        QVERIFY(QDir(scratch.path()).entryList({".zeroXterm-*"}, QDir::Hidden | QDir::Files).isEmpty());
    }
    void dialogControls()
    {
        QFile theme(":/qss/dark.qss");
        QVERIFY(theme.open(QIODevice::ReadOnly));
        qApp->setStyleSheet(QString::fromUtf8(theme.readAll()));
        Window window;
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        auto dismiss = [this](QString capture)
        {
            QTimer::singleShot(100, this,
                               [this, capture]()
                               {
                                   checkDialog(capture);
                               });
        };
        dismiss("new-connection-dialog");
        window.findChild<QPushButton *>("addTab")->click();
        QCOMPARE(window.findChild<QTabBar *>("sessions")->count(), 0);
        QVERIFY(window.findChild<QPushButton *>("homeTab")->isChecked());
        QSettings().setValue("fontSize", 16);
        QTimer::singleShot(70, this,
                           [this]()
                           {
                               auto modal = QApplication::activeModalWidget();
                               QVERIFY(modal);
                               auto spin = modal->findChild<QSpinBox *>();
                               QVERIFY(spin);
                               spin->setValue(23);
                               checkDialog("settings-dialog");
                           });
        window.findChild<QPushButton *>("settingsButton")->click();
        QCOMPARE(QSettings().value("fontSize").toInt(), 16);
        dismiss("confirm-dialog");
        QVERIFY(!UiKit::Dialog::confirm(&window, "dialog-verify", "首次连接",
                                        "请确认服务器主机密钥指纹\ntest@127.0.0.1\n\n" + fingerprint +
                                            "\n\n核实无误后是否信任并继续？",
                                        "信任并继续"));
        dismiss("info-dialog");
        UiKit::Dialog::inform(&window, "打开失败", "无法打开本地目录");
        dismiss("folder-dialog");
        QVERIFY(UiKit::Dialog::selectDirectory(&window, scratch.path()).isEmpty());
        QTimer::singleShot(100, this,
                           [this]()
                           {
                               auto folder = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                               QVERIFY(folder);
                               QTimer::singleShot(2000, folder, &QDialog::reject);
                               QCOMPARE(folder->directory().absolutePath(), QDir(scratch.path()).absolutePath());
                               auto accept = folder->findChild<QPushButton *>("primary");
                               QVERIFY(accept && accept->isEnabled());
                               QTest::mouseClick(accept, Qt::LeftButton);
                           });
        const QString chosen = UiKit::Dialog::selectDirectory(&window, scratch.path());
        QCOMPARE(QDir::cleanPath(chosen), QDir::cleanPath(scratch.path()));
        Login login({}, &window);
        QTimer::singleShot(60, &login,
                           [&login]()
                           {
                               QTest::keyClick(&login, Qt::Key_Escape);
                           });
        QCOMPARE(login.exec(), int(QDialog::Rejected));
        QTimer::singleShot(60, this,
                           []()
                           {
                               auto dialog = QApplication::activeModalWidget();
                               QVERIFY(dialog);
                               QTest::keyClick(dialog, Qt::Key_Return);
                           });
        QVERIFY(!UiKit::Dialog::confirm(&window, "dialog-disconnect", "断开连接", "确认断开？", "断开"));
        window.close();
    }
    void windowControls()
    {
        QFile theme(":/qss/dark.qss");
        QVERIFY(theme.open(QIODevice::ReadOnly));
        qApp->setStyleSheet(QString::fromUtf8(theme.readAll()));
        Window window;
        const bool windows = QGuiApplication::platformName() == "windows";
        if (windows)
        {
            window.setWindowOpacity(0);
            window.setAttribute(Qt::WA_ShowWithoutActivating);
        }
        window.resize(930, 600);
        window.showNormal();
        QTest::qWait(80);
        QVERIFY(window.windowFlags().testFlag(Qt::FramelessWindowHint));
        auto settings = window.findChild<QPushButton *>("settingsButton");
        auto separator = window.findChild<QFrame *>("windowSeparator");
        auto minimize = window.findChild<QPushButton *>("windowMinimize");
        auto maximize = window.findChild<QPushButton *>("windowMaximize");
        auto closeButton = window.findChild<QPushButton *>("windowClose");
        auto brand = window.findChild<QLabel *>("brand");
        QVERIFY(settings && separator && minimize && maximize && closeButton && brand);
        QCOMPARE(closeButton->cursor().shape(), Qt::PointingHandCursor);
        QVERIFY(settings->geometry().right() < separator->x());
        QVERIFY(separator->geometry().right() < minimize->x());
        QVERIFY(minimize->geometry().right() < maximize->x());
        QVERIFY(maximize->geometry().right() < closeButton->x());
        QVERIFY(closeButton->geometry().right() < window.width());
        QVERIFY(window.grab(QRect(0, 0, window.width(), 65)).save("../build/titlebar.png"));
        for (auto button : {minimize, maximize, closeButton})
        {
            QVERIFY(!button->icon().pixmap(16).isNull());
        }
        if (windows)
        {
            HWND hwnd = reinterpret_cast<HWND>(window.winId());
            auto hit = [&](QPoint pos)
            {
                const QPoint pixels = pos * window.devicePixelRatioF();
                POINT point = {pixels.x(), pixels.y()};
                if (!ClientToScreen(hwnd, &point))
                {
                    return HTERROR;
                }
                return int(SendMessageW(hwnd, WM_NCHITTEST, 0, MAKELPARAM(point.x, point.y)));
            };
            QCOMPARE(hit(brand->mapTo(&window, brand->rect().center())), HTCAPTION);
            QCOMPARE(hit({1, 1}), HTTOPLEFT);
            QCOMPARE(hit({window.width() - 1, window.height() - 1}), HTBOTTOMRIGHT);
            for (auto button : {settings, minimize, maximize, closeButton})
            {
                QCOMPARE(hit(button->mapTo(&window, button->rect().center())), HTCLIENT);
            }
            SendMessageW(hwnd, WM_NCLBUTTONDBLCLK, HTCAPTION, 0);
            QTRY_VERIFY(window.isMaximized());
            SendMessageW(hwnd, WM_NCLBUTTONDBLCLK, HTCAPTION, 0);
            QTRY_VERIFY(!window.isMaximized());
        }
        QTest::mouseClick(maximize, Qt::LeftButton);
        QTRY_VERIFY(window.isMaximized());
        QCOMPARE(maximize->toolTip(), QString("还原"));
        QVERIFY(!maximize->icon().pixmap(16).isNull());
        if (windows)
        {
            QTRY_COMPARE(window.geometry(), window.windowHandle()->screen()->availableGeometry());
        }
        QTest::mouseClick(maximize, Qt::LeftButton);
        QTRY_VERIFY(!window.isMaximized());
        QCOMPARE(maximize->toolTip(), QString("最大化"));
        QTest::mouseClick(minimize, Qt::LeftButton);
        QTRY_VERIFY(window.isMinimized());
        window.showNormal();
        QTest::mouseClick(closeButton, Qt::LeftButton);
        QTRY_VERIFY(!window.isVisible());
    }
    void homeHistory()
    {
        QSettings config;
        config.setValue("host", "192.0.2.10");
        config.setValue("user", "dev");
        {
            Window legacy;
            auto rows = legacy.findChildren<QPushButton *>("recentRow");
            QCOMPARE(rows.size(), 1);
            QCOMPARE(rows.first()->findChild<QLabel *>("recentTitle")->text(), QString("192.0.2.10"));
            QVERIFY(!rows.first()->actions().isEmpty());
            rows.first()->actions().first()->trigger();
            QVERIFY(legacy.findChildren<QPushButton *>("recentRow").isEmpty());
        }
        {
            Window empty;
            QVERIFY(empty.findChildren<QPushButton *>("recentRow").isEmpty());
        }
        config.remove("host");
        config.remove("user");
        config.beginWriteArray("recentConnections", 1);
        config.setArrayIndex(0);
        config.setValue("host", "example.invalid");
        config.setValue("ip", "192.0.2.20");
        config.setValue("user", "dev");
        config.setValue("name", "   ");
        config.endArray();
        {
            Window restored;
            auto rows = restored.findChildren<QPushButton *>("recentRow");
            QCOMPARE(rows.size(), 1);
            QCOMPARE(rows.first()->findChild<QLabel *>("recentTitle")->text(), QString("192.0.2.20"));
        }
        config.remove("recentConnections");
    }
    void languagePreference()
    {
        QSettings config;
        config.setValue("language", "en_US");
        config.sync();
        I18n::loadPreference();
        {
            Window window;
            QCOMPARE(window.findChild<QPushButton *>("homeTab")->text(), QString("Home"));
            QCOMPARE(window.findChild<QPushButton *>("settingsButton")->toolTip(), QString("Settings"));
        }
        config.remove("language");
        config.sync();
        I18n::loadPreference();
        QCOMPARE(I18n::language(), QString("zh_CN"));
    }
    void nativeWindow()
    {
        auto id = QString("127.0.0.1:%1").arg(port);
        QSettings().setValue("knownHosts/" + QString::fromLatin1(id.toUtf8().toHex()), fingerprint);
        QFile theme(":/qss/dark.qss");
        QVERIFY(theme.open(QIODevice::ReadOnly));
        qApp->setStyleSheet(QString::fromUtf8(theme.readAll()));
        Window window;
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.resize(1366, 800);
        window.show();
        QTest::qWait(60);
        QVERIFY(window.grab().save("../build/welcome.png"));
        QVERIFY(!window.windowIcon().pixmap(24).isNull());
        auto tabs = window.findChild<QTabBar *>("sessions");
        QVERIFY(tabs);
        auto home = window.findChild<QPushButton *>("homeTab");
        QVERIFY(home && home->isChecked() && home->isVisible());
        QCOMPARE(home->text(), QString("首页"));
        QVERIFY(tabs->isMovable());
        QCOMPARE(tabs->count(), 0);
        QVERIFY(!window.findChild<QPushButton *>("connectionList")->isEnabled());
        QVERIFY(!window.findChild<Terminal *>());
        QVERIFY(window.findChildren<QPushButton *>("recentRow").isEmpty());
        auto buttons = window.findChildren<QPushButton *>();
        auto first = std::find_if(buttons.cbegin(), buttons.cend(),
                                  [](QPushButton *b)
                                  {
                                      return b->text() == "新建连接";
                                  });
        QVERIFY(first != buttons.cend());
        auto login = [this](QPushButton *action, QString user, QString name, bool prefilled)
        {
            QTimer::singleShot(60,
                               [this, user, name, prefilled]()
                               {
                                   auto modal = QApplication::activeModalWidget();
                                   auto dialog = qobject_cast<QDialog *>(modal);
                                   QVERIFY(dialog);
                                   QTimer::singleShot(2000, dialog, &QDialog::reject);
                                   auto edits = modal->findChildren<QLineEdit *>();
                                   QCOMPARE(edits.size(), 5);
                                   QVERIFY(edits[4]->text().isEmpty());
                                   if (prefilled)
                                   {
                                       QCOMPARE(edits[0]->text(), name);
                                       QCOMPARE(edits[1]->text(), QString("127.0.0.1"));
                                       QCOMPARE(edits[2]->text(), QString::number(port));
                                       QCOMPARE(edits[3]->text(), user);
                                   }
                                   else
                                   {
                                       edits[0]->setText(name);
                                       edits[1]->setText("127.0.0.1");
                                       edits[2]->setText(QString::number(port));
                                       edits[3]->setText(user);
                                   }
                                   QVERIFY(modal->grab().save("../build/login.png"));
                                   edits[4]->setText("fixture");
                                   for (auto b : modal->findChildren<QPushButton *>())
                                   {
                                       if (b->text() == "连接")
                                       {
                                           b->click();
                                           break;
                                       }
                                   }
                               });
            QTest::mouseClick(action, Qt::LeftButton);
        };
        login(*first, "test", "开发服务器", false);
        auto tree = window.findChild<QTreeWidget *>();
        auto term = window.findChild<Terminal *>();
        QTRY_VERIFY(tree->topLevelItemCount() > 0);
        QTRY_VERIFY(term->find("ready"));
        QTest::keyClicks(term, "pwd");
        QTest::keyClick(term, Qt::Key_Return);
        QTRY_VERIFY(term->find("result:pwd"));
        QTest::qWait(120);
        QVERIFY(window.grab().save("../build/native.png"));
        auto firstPath = window.findChild<QLineEdit *>("remotePath");
        QCOMPARE(tabs->currentIndex(), 0);
        QVERIFY(tabs->tabText(0).contains("开发服务器"));
        QTRY_COMPARE(firstPath->text(), QString("/"));
        auto run = [](Terminal *target, QString line)
        {
            QTest::keyClicks(target, line);
            QTest::keyClick(target, Qt::Key_Return);
        };
        run(term, "cd testdata");
        QTRY_COMPARE(firstPath->text(), QString("/testdata"));
        auto changeLanguage = [&window](QString locale)
        {
            QTimer::singleShot(70, &window,
                               [locale]()
                               {
                                   auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                                   QVERIFY(dialog);
                                   QTimer::singleShot(2000, dialog, &QDialog::reject);
                                   auto selector = dialog->findChild<QComboBox *>("languageSelector");
                                   QVERIFY(selector);
                                   QCOMPARE(selector->currentData().toString(), I18n::language());
                                   QVERIFY(
                                       dialog->grab().save("../build/lang-settings-" + I18n::language() + ".png"));
                                   selector->setCurrentIndex(selector->findData(locale));
                                   dialog->accept();
                               });
            window.findChild<QPushButton *>("settingsButton")->click();
            QCOMPARE(I18n::language(), locale);
            QCOMPARE(QSettings().value("language").toString(), locale);
        };
        QTRY_VERIFY(!tree->findItems("中文.bin", Qt::MatchExactly).isEmpty());
        auto file = tree->findItems("中文.bin", Qt::MatchExactly).first();
        tree->setCurrentItem(file);
        changeLanguage("en_US");
        QCOMPARE(home->text(), QString("Home"));
        QCOMPARE(tree->headerItem()->text(0), QString("Name"));
        QCOMPARE(tree->currentItem(), file);
        QCOMPARE(file->text(0), QString("中文.bin"));
        QVERIFY(tabs->tabText(0).contains("开发服务器"));
        QCOMPARE(firstPath->text(), QString("/testdata"));
        {
            Login localized({}, &window);
            localized.setAttribute(Qt::WA_DontShowOnScreen);
            localized.show();
            QCOMPARE(localized.windowTitle(), QString("New SSH connection"));
            QVERIFY(localized.grab().save("../build/lang-login-en.png"));
        }
        home->click();
        QTest::qWait(60);
        QVERIFY(window.grab().save("../build/lang-home-en.png"));
        QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(0).center());
        QTRY_VERIFY(term->isVisible());
        QSettings().setValue("downloadFolder", scratch.path());
        QTimer::singleShot(100, &window,
                           []()
                           {
                               auto picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                               QVERIFY(picker);
                               QTimer::singleShot(2000, picker, &QDialog::reject);
                               auto accept = picker->findChild<QPushButton *>("primary");
                               QVERIFY(accept);
                               accept->click();
                           });
        tree->itemActivated(file, 0);
        auto table = window.findChild<QTableWidget *>();
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 1);
        auto actions = table->cellWidget(0, 4)->findChildren<QPushButton *>();
        QCOMPARE(actions.size(), 2);
        auto pause = actions.first();
        QCOMPARE(pause->toolTip(), QString("Pause download"));
        pause->click();
        changeLanguage("zh_CN");
        QCOMPARE(table->item(0, 3)->text(), QString("已暂停"));
        QCOMPARE(pause->toolTip(), QString("继续下载"));
        changeLanguage("en_US");
        QCOMPARE(table->item(0, 3)->text(), QString("Paused"));
        QCOMPARE(pause->toolTip(), QString("Resume download"));
        pause->click();
        QTRY_COMPARE(table->item(0, 3)->text(), QString("Completed"));
        QCOMPARE(QFileInfo(scratch.filePath("中文.bin")).size(), qint64(256000));
        QTest::qWait(80);
        QVERIFY(window.grab().save("../build/lang-en.png"));
        auto folders = tree->findItems("empty", Qt::MatchExactly);
        QVERIFY(!folders.isEmpty());
        QCOMPARE(folders.first()->text(1), QString("Folder"));
        tree->itemActivated(folders.first(), 0);
        QTRY_COMPARE(firstPath->text(), QString("/testdata/empty"));
        changeLanguage("zh_CN");
        QCOMPARE(home->text(), QString("首页"));
        QCOMPARE(table->item(0, 3)->text(), QString("已完成"));
        QTest::qWait(80);
        QVERIFY(window.grab().save("../build/lang-zh.png"));
        firstPath->setText("/testdata");
        QTest::keyClick(firstPath, Qt::Key_Return);
        QTRY_COMPARE(firstPath->text(), QString("/testdata"));
        run(term, "cd empty");
        QTRY_COMPARE(firstPath->text(), QString("/testdata/empty"));
        run(term, "cd ..");
        QTRY_COMPARE(firstPath->text(), QString("/testdata"));
        login(window.findChild<QPushButton *>("addTab"), "ops", {}, false);
        QCOMPARE(tabs->count(), 2);
        QCOMPARE(tabs->currentIndex(), 1);
        auto consoles = window.findChildren<Terminal *>();
        auto fields = window.findChildren<QLineEdit *>("remotePath");
        QCOMPARE(consoles.size(), 2);
        QCOMPARE(fields.size(), 2);
        auto second = consoles[0] == term ? consoles[1] : consoles[0];
        auto secondPath = fields[0] == firstPath ? fields[1] : fields[0];
        QTRY_VERIFY(second->find("ready"));
        QTRY_COMPARE(secondPath->text(), QString("/"));
        QVERIFY(!firstPath->isVisible());
        QVERIFY(secondPath->isVisible());
        run(second, "cd 'a b'");
        home->click();
        QTRY_COMPARE(secondPath->text(), QString("/a b"));
        QVERIFY(!firstPath->isVisible());
        QVERIFY(!secondPath->isVisible());
        auto rows = window.findChildren<QPushButton *>("recentRow");
        QCOMPARE(rows.size(), 2);
        QVERIFY(rows[0]->height() >= 70);
        QVERIFY(rows[1]->y() >= rows[0]->geometry().bottom());
        QCOMPARE(rows[0]->findChild<QLabel *>("recentTitle")->text(), QString("127.0.0.1"));
        QCOMPARE(rows[1]->findChild<QLabel *>("recentTitle")->text(), QString("开发服务器"));
        QVERIFY(window.grab().save("../build/home.png"));
        tabs->setCurrentIndex(0);
        QCOMPARE(firstPath->text(), QString("/testdata"));
        QVERIFY(firstPath->isVisible());
        QVERIFY(term->isVisible());
        QVERIFY(window.grab().save("../build/tabs.png"));
        run(term, "cd missing");
        QTRY_VERIFY(term->find("no such directory"));
        QTest::qWait(300);
        QCOMPARE(firstPath->text(), QString("/testdata"));
        firstPath->setText("/");
        QTest::keyClick(firstPath, Qt::Key_Return);
        QTRY_VERIFY(tree->topLevelItemCount() >= 4);
        run(term, "pwd");
        QTest::qWait(350);
        QCOMPARE(firstPath->text(), QString("/"));
        run(term, "osc");
        QTRY_COMPARE(firstPath->text(), QString("/a b"));
        run(term, "rapid");
        QTRY_VERIFY(term->find("result:rapid"));
        QTest::qWait(300);
        QCOMPARE(firstPath->text(), QString("/a b"));
        auto disconnectButton = std::find_if(buttons.cbegin(), buttons.cend(),
                                             [](QPushButton *button)
                                             {
                                                 return button->text() == "断开";
                                             });
        QVERIFY(disconnectButton != buttons.cend());
        (*disconnectButton)->click();
        QTRY_VERIFY(!term->isVisible());
        QCOMPARE(tabs->count(), 2);
        QCOMPARE(secondPath->text(), QString("/a b"));
        auto reconnectButton = std::find_if(buttons.cbegin(), buttons.cend(),
                                            [](QPushButton *button)
                                            {
                                                return button->text() == "重新连接" && button->isVisible();
                                            });
        QVERIFY(reconnectButton != buttons.cend());
        login(*reconnectButton, "test", "开发服务器", true);
        QTRY_VERIFY(term->isVisible());
        QTRY_COMPARE(firstPath->text(), QString("/"));
        QCOMPARE(tabs->count(), 2);
        run(term, "cd testdata");
        QTRY_COMPARE(firstPath->text(), QString("/testdata"));
        QCOMPARE(secondPath->text(), QString("/a b"));
        tabs->moveTab(0, 1);
        QCOMPARE(tabs->currentIndex(), 1);
        QVERIFY(term->isVisible() && firstPath->isVisible());
        tabs->setCurrentIndex(0);
        QVERIFY(second->isVisible() && secondPath->isVisible());
        QCOMPARE(secondPath->text(), QString("/a b"));
        auto confirmClose = [&window](QString identifier, bool accept)
        {
            QTimer::singleShot(70, &window,
                               [identifier, accept]()
                               {
                                   auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                                   QVERIFY(dialog);
                                   QTimer::singleShot(2000, dialog, &QDialog::reject);
                                   QCOMPARE(dialog->windowTitle(), QString("关闭连接标签"));
                                   auto cancel = dialog->findChild<QPushButton *>("outline");
                                   auto submit = dialog->findChild<QPushButton *>("primary");
                                   QVERIFY(cancel && cancel->isDefault());
                                   QVERIFY(submit && submit->text() == "确认关闭");
                                   QString message;
                                   for (auto label : dialog->findChildren<QLabel *>())
                                   {
                                       message += label->text();
                                   }
                                   QVERIFY(message.contains(identifier));
                                   if (accept)
                                   {
                                       QTest::mouseClick(submit, Qt::LeftButton);
                                   }
                                   else
                                   {
                                       QVERIFY(dialog->grab().save("../build/close-tab.png"));
                                       QTest::keyClick(dialog, Qt::Key_Escape);
                                   }
                               });
        };
        auto closeButton = tabs->tabButton(1, QTabBar::RightSide);
        QVERIFY(closeButton);
        confirmClose("开发服务器", false);
        QTest::mouseClick(closeButton, Qt::LeftButton);
        QCOMPARE(tabs->count(), 2);
        QCOMPARE(tabs->currentIndex(), 0);
        QCOMPARE(firstPath->text(), QString("/testdata"));
        tabs->setCurrentIndex(1);
        run(term, "cd /");
        QTRY_COMPARE(firstPath->text(), QString("/"));
        tabs->setCurrentIndex(0);
        confirmClose("开发服务器", true);
        tabs->tabCloseRequested(1);
        QCOMPARE(tabs->count(), 1);
        QVERIFY(second->isVisible());
        run(second, "cd /");
        QTRY_COMPARE(secondPath->text(), QString("/"));
        confirmClose("ops@127.0.0.1", true);
        for (auto shortcut : window.findChildren<QShortcut *>())
        {
            if (shortcut->key() == QKeySequence("Ctrl+Shift+W"))
            {
                shortcut->activated();
                break;
            }
        }
        QCOMPARE(tabs->count(), 0);
        QVERIFY(home->isChecked());
        QVERIFY(!window.findChild<Terminal *>());
        window.close();
        Window restored;
        restored.setAttribute(Qt::WA_DontShowOnScreen);
        restored.show();
        rows = restored.findChildren<QPushButton *>("recentRow");
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows[0]->findChild<QLabel *>("recentTitle")->text(), QString("开发服务器"));
        QCOMPARE(rows[1]->findChild<QLabel *>("recentTitle")->text(), QString("127.0.0.1"));
        login(rows.first(), "test", "开发服务器", true);
        QTRY_COMPARE(restored.findChild<QLineEdit *>("remotePath")->text(), QString("/"));
        QCOMPARE(restored.findChildren<QPushButton *>("recentRow").size(), 2);
        auto restoredTabs = restored.findChild<QTabBar *>("sessions");
        auto fixedHome = restored.findChild<QPushButton *>("homeTab");
        fixedHome->click();
        auto removeRow = restored.findChild<QPushButton *>("recentRow");
        QVERIFY(!removeRow->actions().isEmpty());
        removeRow->actions().first()->trigger();
        QCOMPARE(restored.findChildren<QPushButton *>("recentRow").size(), 1);
        QTest::mouseClick(restoredTabs, Qt::LeftButton, {}, restoredTabs->tabRect(0).center());
        QVERIFY(restored.findChild<Terminal *>()->isVisible());
        QCOMPARE(restored.findChild<QLineEdit *>("remotePath")->text(), QString("/"));
        auto add = restored.findChild<QPushButton *>("addTab");
        const QStringList names = {"日志服务", "构建服务器", "集成测试", "开发环境 B", "数据备份", "运维控制台"};
        for (const auto &name : names)
        {
            login(add, "ops", name, false);
        }
        QCOMPARE(restoredTabs->count(), 7);
        QTest::qWait(350);
        QVERIFY(restoredTabs->tabRect(0).left() < 0);
        const int before = restoredTabs->tabRect(0).left();
        const auto homePos = fixedHome->pos();
        const QPoint at = restoredTabs->rect().center();
        QWheelEvent wheel(at, restoredTabs->mapToGlobal(at), {}, QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(restoredTabs, &wheel);
        QVERIFY(restoredTabs->tabRect(0).left() > before);
        QCOMPARE(restoredTabs->currentIndex(), 6);
        QCOMPARE(fixedHome->pos(), homePos);
        QVERIFY(fixedHome->isVisible());
        auto picker = restored.findChild<QPushButton *>("connectionList");
        QVERIFY(picker->isEnabled() && picker->isVisible());
        picker->click();
        QTest::qWait(80);
        auto popup = QApplication::activePopupWidget();
        QVERIFY(popup);
        auto filter = popup->findChild<QLineEdit *>("connectionFilter");
        auto list = popup->findChild<QListWidget *>("openSessions");
        QVERIFY(filter && list);
        QCOMPARE(list->count(), 7);
        QVERIFY(popup->grab().save("../build/session-dropdown.png"));
        filter->setText("no-match");
        QCOMPARE(list->currentRow(), -1);
        filter->setText("127.0.0.1:" + QString::number(port));
        QCOMPARE(list->currentRow(), 0);
        QVERIFY(!list->item(6)->isHidden());
        filter->setText("ops");
        QCOMPARE(list->currentRow(), 1);
        QTest::keyClick(filter, Qt::Key_Down);
        QCOMPARE(list->currentRow(), 2);
        filter->setText("开发服务器");
        QCOMPARE(list->currentRow(), 0);
        QTest::keyClick(filter, Qt::Key_Return);
        QCOMPARE(restoredTabs->currentIndex(), 0);
        QTRY_VERIFY(restoredTabs->tabRect(0).left() >= 0);
        QTest::qWait(80);
        QVERIFY(restored.grab().save("../build/overflow.png"));
        QWheelEvent forward(at, restoredTabs->mapToGlobal(at), {}, QPoint(0, -360), Qt::NoButton, Qt::NoModifier,
                            Qt::NoScrollPhase, false);
        QApplication::sendEvent(restoredTabs, &forward);
        QVERIFY(restoredTabs->tabRect(0).left() < 0);
        QCOMPARE(restoredTabs->currentIndex(), 0);
        picker->click();
        QTest::qWait(50);
        popup = QApplication::activePopupWidget();
        QVERIFY(popup);
        list = popup->findChild<QListWidget *>("openSessions");
        QVERIFY(list);
        QPointer<QWidget> closing = popup;
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(0)).center());
        QTRY_VERIFY(closing.isNull());
        QTRY_VERIFY(!QApplication::activePopupWidget());
        QVERIFY(restoredTabs->tabRect(0).left() >= 0);
        picker->click();
        QTest::qWait(50);
        popup = QApplication::activePopupWidget();
        QVERIFY(popup);
        filter = popup->findChild<QLineEdit *>("connectionFilter");
        QVERIFY(filter);
        QTest::keyClick(filter, Qt::Key_Escape);
        QTRY_VERIFY(!QApplication::activePopupWidget());
        QCOMPARE(restoredTabs->currentIndex(), 0);
        auto choose = [restoredTabs](int index, QString command, bool accept)
        {
            QTimer::singleShot(
                80, restoredTabs,
                [command, accept]()
                {
                    auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                    QVERIFY(menu);
                    QTimer::singleShot(2000, menu, &QMenu::close);
                    QVERIFY(menu->grab().save("../build/session-menu.png"));
                    for (auto action : menu->actions())
                    {
                        if (action->text() == command)
                        {
                            QVERIFY(action->isEnabled());
                            QTimer::singleShot(80,
                                               [accept]()
                                               {
                                                   auto confirmation =
                                                       qobject_cast<QDialog *>(QApplication::activeModalWidget());
                                                   QVERIFY(confirmation);
                                                   if (accept)
                                                   {
                                                       confirmation->accept();
                                                   }
                                                   else
                                                   {
                                                       confirmation->reject();
                                                   }
                                               });
                            QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(action).center());
                            return;
                        }
                    }
                    QFAIL("Missing tab action");
                });
            const QPoint point = restoredTabs->tabRect(index).center();
            QContextMenuEvent context(QContextMenuEvent::Mouse, point, restoredTabs->mapToGlobal(point));
            QApplication::sendEvent(restoredTabs, &context);
        };
        choose(0, "关闭此连接", false);
        QCOMPARE(restoredTabs->count(), 7);
        choose(0, "关闭全部连接", false);
        QCOMPARE(restoredTabs->count(), 7);
        choose(2, "关闭右侧连接", true);
        QCOMPARE(restoredTabs->count(), 3);
        choose(1, "关闭其他连接", true);
        QCOMPARE(restoredTabs->count(), 1);
        QVERIFY(restoredTabs->tabText(0).contains("日志服务"));
        login(add, "test", "开发服务器", false);
        choose(0, "关闭全部连接", true);
        QCOMPARE(restoredTabs->count(), 0);
        QVERIFY(fixedHome->isChecked());
        QVERIFY(!picker->isEnabled());
        restored.close();
    }
    void changedKey()
    {
        QSettings settings;
        auto id = QString("127.0.0.1:%1").arg(port);
        settings.setValue("knownHosts/" + QString::fromLatin1(id.toUtf8().toHex()), "different");
        settings.sync();
        Session session({"127.0.0.1", port, "test"}, "fixture", {80, 24});
        QSignalSpy failed(&session, &Session::failed);
        session.start();
        QVERIFY(failed.wait(6500));
        QVERIFY(failed.first()[0].toString().contains("密钥已变化"));
    }
};
QTEST_MAIN(TestSuite)
#include "integration.moc"
