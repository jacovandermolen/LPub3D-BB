#include <QtTest>
#include <QSettings>
#include <QTemporaryDir>

#include "userdatafolder.h"

class TestUserData : public QObject
{
    Q_OBJECT

    QTemporaryDir *temp = nullptr;
    QString root, data;

    static void write(const QString &file, const QByteArray &text)
    {
        QDir().mkpath(QFileInfo(file).absolutePath());
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(text);
    }
    static QByteArray read(const QString &file)
    {
        QFile in(file);
        return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray("<missing>");
    }
    // unpack a version of the program
    void unpack(const QString &folder, const QByteArray &pli = "pli 1\n")
    {
        write(folder + "/extras/pli.mpd", pli);
        write(folder + "/extras/excludedParts.lst", "excluded\n");
    }
    // the data of a version that kept it in the program folder
    void use(const QString &folder, const QString &colour)
    {
        QSettings settings(folder + "/" + UserDataFolder::settingsFile(), QSettings::IniFormat);
        settings.setValue("Settings/LPub3DDataPath", QDir::toNativeSeparators(folder));
        settings.setValue("Settings/Colour", colour);
        settings.setValue("Settings/PliControlFile", QDir::toNativeSeparators(folder + "/extras/pli.mpd"));
        settings.setValue("Settings/LDrawDir", QDir::toNativeSeparators(folder + "/ldraw"));
        settings.setValue("Settings/Dirs", QStringList() << folder + "/LEGOcustom/parts" << "/elsewhere/parts");
        settings.setValue("Settings/Geometry", QByteArray("\x00\x01\xff,;", 5));
        write(folder + "/ldraw/parts/3001.dat", "brick");
        write(folder + "/libraries/complete.zip", "zip");
        write(folder + "/LEGOcustom/parts/textures/a.png", "png");
        write(folder + "/extras/user-snippets.json", "snippets");
    }
    QVariant setting(const QString &key) const
    {
        return QSettings(data + "/" + UserDataFolder::settingsFile(), QSettings::IniFormat).value("Settings/" + key);
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName("LPub3D-BB");
        QCoreApplication::setApplicationName("lpub3d");
    }
    void init()
    {
        temp = new QTemporaryDir;
        root = temp->path();
        data = root + "/AppData/LPub3D-BB";
    }
    void cleanup() { delete temp; }

    void firstUse()
    {
        unpack(root + "/a/new");
        QCOMPARE(UserDataFolder::prepare(root + "/a/new", data), QString());
        QCOMPARE(read(data + "/extras/pli.mpd"), QByteArray("pli 1\n"));
        QVERIFY(!QFile::exists(data + "/" + UserDataFolder::settingsFile()));
    }

    void unpackedOverOldVersion()
    {
        const QString program = root + "/a/lpub";
        unpack(program);
        use(program, "red");
        QCOMPARE(UserDataFolder::prepare(program, data), program);

        QCOMPARE(setting("Colour").toString(), QString("red"));
        QCOMPARE(setting("Geometry").toByteArray(), QByteArray("\x00\x01\xff,;", 5));
        QCOMPARE(setting("PliControlFile").toString(), QDir::toNativeSeparators(data + "/extras/pli.mpd"));
        QCOMPARE(setting("Dirs").toStringList(),
                 QStringList() << QDir::toNativeSeparators(data + "/LEGOcustom/parts") << "/elsewhere/parts");
        // the extracted library is not copied
        QCOMPARE(setting("LDrawDir").toString(), QDir::toNativeSeparators(program + "/ldraw"));
        QCOMPARE(read(data + "/libraries/complete.zip"), QByteArray("zip"));
        QCOMPARE(read(data + "/LEGOcustom/parts/textures/a.png"), QByteArray("png"));
        QCOMPARE(read(data + "/extras/user-snippets.json"), QByteArray("snippets"));
        // the old data is still there
        QVERIFY(QFile::exists(program + "/" + UserDataFolder::settingsFile()));
        QCOMPARE(read(program + "/libraries/complete.zip"), QByteArray("zip"));
    }

    void unpackedInNewFolder()
    {
        unpack(root + "/a/old");
        use(root + "/a/old", "red");
        write(root + "/a/old/extras/excludedParts.lst", "excluded\nmine\n");
        QTest::qWait(1100); // the last used version has the newest settings
        unpack(root + "/a/older name, used later");
        use(root + "/a/older name, used later", "blue");
        write(root + "/a/older name, used later/extras/excludedParts.lst", "excluded\nmine\n");
        unpack(root + "/a/new");
        QCOMPARE(UserDataFolder::prepare(root + "/a/new", data), root + "/a/older name, used later");
        QCOMPARE(setting("Colour").toString(), QString("blue"));
        QCOMPARE(read(data + "/extras/excludedParts.lst"), QByteArray("excluded\nmine\n"));
    }

    void settingsCopiedByHand()
    {
        unpack(root + "/a/old");
        use(root + "/a/old", "red");
        unpack(root + "/b/new");
        QDir().mkpath(root + "/b/new/config/LPub3D-BB");
        QVERIFY(QFile::copy(root + "/a/old/" + UserDataFolder::settingsFile(),
                            root + "/b/new/" + UserDataFolder::settingsFile()));
        QCOMPARE(UserDataFolder::prepare(root + "/b/new", data), root + "/a/old");
        QCOMPARE(read(data + "/libraries/complete.zip"), QByteArray("zip"));
    }

    void newestHasOnlyDefaults()
    {
        // unpacked in a new folder without archives and hardly used
        unpack(root + "/a/old");
        use(root + "/a/old", "red");
        QTest::qWait(1100);
        const QString program = root + "/a/new";
        unpack(program);
        QSettings(program + "/" + UserDataFolder::settingsFile(), QSettings::IniFormat).setValue("Settings/Colour", "default");
        QCOMPARE(UserDataFolder::prepare(program, data), root + "/a/old");
        QCOMPARE(setting("Colour").toString(), QString("red"));
    }

    void choose()
    {
        unpack(root + "/a/old");
        use(root + "/a/old", "red");
        const QString program = root + "/a/new";
        unpack(program);
        QSettings(program + "/" + UserDataFolder::settingsFile(), QSettings::IniFormat).setValue("Settings/Colour", "other");
        const QString chosen = UserDataFolder::prepare(program, data, [&] (const UserDataFolder::Versions &versions) {
            [&] {
                QCOMPARE(int(versions.size()), 2);
                QCOMPARE(versions.at(0).path, root + "/a/old");
                QCOMPARE(versions.at(0).settings, 6);
                QCOMPARE(versions.at(1).settings, 1);
            }();
            return program;
        });
        QCOMPARE(chosen, program);
        QCOMPARE(setting("Colour").toString(), QString("other"));
        // it has no archives: those of the other version are used
        QCOMPARE(read(data + "/libraries/complete.zip"), QByteArray("zip"));
    }

    void selectedArchive()
    {
        // the user's own LDraw archive, outside the program folder
        const QString own = QDir::toNativeSeparators(root + "/LDraw/complete.zip");
        write(own, "own");
        const QString program = root + "/a/lpub";
        unpack(program);
        QSettings(program + "/" + UserDataFolder::settingsFile(), QSettings::IniFormat).setValue("Settings/PartsLibrary", own);
        QVERIFY(UserDataFolder::version(program).archives);
        UserDataFolder::prepare(program, data);
        QCOMPARE(setting("PartsLibrary").toString(), own);
        QVERIFY(!QFile::exists(data + "/libraries/complete.zip"));
    }

    void chooseDefaults()
    {
        unpack(root + "/a/old");
        use(root + "/a/old", "red");
        unpack(root + "/a/new");
        QCOMPARE(UserDataFolder::prepare(root + "/a/new", data, [] (const UserDataFolder::Versions &) { return QString(); }), QString());
        QVERIFY(!QFile::exists(data + "/" + UserDataFolder::settingsFile()));
        QCOMPARE(read(data + "/libraries/complete.zip"), QByteArray("zip"));
    }

    void onlyOnce()
    {
        const QString program = root + "/a/lpub";
        unpack(program);
        use(program, "red");
        UserDataFolder::prepare(program, data);
        QSettings(data + "/" + UserDataFolder::settingsFile(), QSettings::IniFormat).setValue("Settings/Colour", "green");
        QCOMPARE(UserDataFolder::prepare(program, data), QString());
        QCOMPARE(setting("Colour").toString(), QString("green"));
    }

    void extrasRemovedFromProgram()
    {
        const QString program = root + "/a/lpub";
        unpack(program);
        use(program, "red");
        UserDataFolder::prepare(program, data);
        QVERIFY(QDir(program + "/extras").removeRecursively());
        QVERIFY(QDir(program + "/config").removeRecursively());
        QCOMPARE(UserDataFolder::prepare(program, data), QString());
        QCOMPARE(setting("Colour").toString(), QString("red"));
        QCOMPARE(read(data + "/extras/pli.mpd"), QByteArray("pli 1\n"));
    }

    void updateSuppliedFiles()
    {
        const QString program = root + "/a/lpub";
        unpack(program);
        UserDataFolder::prepare(program, data);
        // not changed by the user: follows the new version, also with other line endings
        unpack(program, "pli 2\r\n");
        UserDataFolder::prepare(program, data);
        QCOMPARE(read(data + "/extras/pli.mpd"), QByteArray("pli 2\r\n"));
        // changed by the user: kept
        write(data + "/extras/pli.mpd", "mine\n");
        unpack(program, "pli 3\n");
        UserDataFolder::prepare(program, data);
        QCOMPARE(read(data + "/extras/pli.mpd"), QByteArray("mine\n"));
        QCOMPARE(read(data + "/extras/excludedParts.lst"), QByteArray("excluded\n"));
    }
};

QTEST_GUILESS_MAIN(TestUserData)
#include "tst_userdata.moc"
