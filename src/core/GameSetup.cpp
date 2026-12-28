#include "GameSetup.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

namespace rl::game {

const char* const APP_ID = "252950";
const char* const PREFIX_FILE =
    "steamapps/compatdata/252950/pfx/drive_c/users/steamuser/Documents/"
    "My Games/Rocket League/TAGame/Config/TAStatsAPI.ini";
const char* const INSTALL_FILE = "steamapps/common/rocketleague/TAGame/Config/DefaultStatsAPI.ini";

namespace {

const char* const STEAM_ROOTS[] = {".local/share/Steam", ".steam/steam",
                                   ".var/app/com.valvesoftware.Steam/.local/share/Steam"};

const QRegularExpression& rateLine()
{
    static const QRegularExpression re(R"(^(PacketSendRate\s*=\s*)([0-9.]+))",
                                       QRegularExpression::MultilineOption);
    return re;
}

bool readFile(const QString& path, QByteArray* out)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *out = file.readAll();
    return true;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(data) == data.size();
}

}  // namespace

QStringList steamLibraries(const QString& home)
{
    QStringList libraries;
    static const QRegularExpression pathLine(R"re("path"\s+"([^"]+)")re");
    for (const char* root : STEAM_ROOTS) {
        const QString base = QDir(home).filePath(root);
        QByteArray vdf;
        if (readFile(base + "/steamapps/libraryfolders.vdf", &vdf)) {
            auto it = pathLine.globalMatch(QString::fromUtf8(vdf));
            while (it.hasNext())
                libraries << it.next().captured(1).replace("\\\\", "\\");
        }
        libraries << base;
    }
    QStringList unique, seen;
    for (const QString& library : libraries) {
        const QFileInfo info(library);
        if (!info.exists())
            continue;
        const QString real = info.canonicalFilePath();
        if (seen.contains(real))
            continue;
        seen << real;
        unique << library;
    }
    return unique;
}

QString findSettings(const QString& home)
{
    for (const QString& library : steamLibraries(home))
        for (const char* name : {PREFIX_FILE, INSTALL_FILE})
            if (QFileInfo::exists(QDir(library).filePath(name)))
                return QDir(library).filePath(name);
#ifdef Q_OS_WIN
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString user = documents + "/My Games/Rocket League/TAGame/Config/TAStatsAPI.ini";
    if (QFileInfo::exists(user))
        return user;
#endif
    return QString();
}

bool running(const QString& proc)
{
#ifdef Q_OS_LINUX
    const QDir dir(proc);
    for (const QString& pid : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (pid.isEmpty() || !pid[0].isDigit())
            continue;
        QByteArray cmdline;
        if (readFile(dir.filePath(pid + "/cmdline"), &cmdline) &&
            cmdline.contains("RocketLeague.exe"))
            return true;
    }
#else
    Q_UNUSED(proc);
#endif
    return false;
}

Result enable(const QString& path, int rate)
{
    QByteArray raw;
    if (!readFile(path, &raw))
        return {false, QString("Can't read the game's file: %1").arg(path)};
    // Latin-1 keeps every byte as it is, whatever the file's encoding.
    QString text = QString::fromLatin1(raw);
    const QRegularExpressionMatch match = rateLine().match(text);
    if (!match.hasMatch())
        return {false, QString("The game's file has no PacketSendRate line: %1").arg(path)};
    if (match.captured(2).toDouble() > 0)
        return {true, QString("The Stats API was already on (PacketSendRate=%1).")
                          .arg(match.captured(2))};
    const QString backup = path + ".bak";
    if (!QFileInfo::exists(backup) && !QFile::copy(path, backup))
        return {false, QString("Can't make a backup of the game's file: %1").arg(backup)};
    text.replace(match.capturedStart(2), match.capturedLength(2), QString::number(rate));
    if (!writeFile(path, text.toLatin1()))
        return {false, QString("Can't change the game's file: %1").arg(path)};
    return {true, QString("The Stats API is now on (PacketSendRate=%1).").arg(rate)};
}

Result restore(const QString& path)
{
    const QString backup = path + ".bak";
    if (!QFileInfo::exists(backup))
        return {true, "The game's file has no backup, so there was nothing to undo."};
    QByteArray original;
    if (!readFile(backup, &original) || !writeFile(path, original))
        return {false, QString("Can't put the game's file back: %1").arg(path)};
    QFile::remove(backup);
    return {true, "The game's file is back as it was."};
}

}  // namespace rl::game
