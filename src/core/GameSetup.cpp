#include "GameSetup.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace rl::game {

const char* const APP_ID = "252950";
const char* const PREFIX_FILE =
    "steamapps/compatdata/252950/pfx/drive_c/users/steamuser/Documents/"
    "My Games/Rocket League/TAGame/Config/TAStatsAPI.ini";
const char* const INSTALL_FILE = "steamapps/common/rocketleague/TAGame/Config/DefaultStatsAPI.ini";
const char* const USER_FILE = "My Games/Rocket League/TAGame/Config/TAStatsAPI.ini";
const char* const GAME_EXE = "RocketLeague.exe";

namespace {

const char* const HOME_STEAM_ROOTS[] = {".local/share/Steam", ".steam/steam",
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

QStringList steamRoots(const QString& home)
{
    QStringList roots;
#ifdef Q_OS_WIN
    Q_UNUSED(home);
    const QSettings steam("HKEY_CURRENT_USER\\Software\\Valve\\Steam", QSettings::NativeFormat);
    const QString path = steam.value("SteamPath").toString();
    if (!path.isEmpty())
        roots << QDir::fromNativeSeparators(path);
    roots << "C:/Program Files (x86)/Steam" << "C:/Program Files/Steam";
#else
    for (const char* root : HOME_STEAM_ROOTS)
        roots << QDir(home).filePath(root);
#endif
    return roots;
}

QStringList steamLibraries(const QStringList& roots)
{
    QStringList libraries;
    static const QRegularExpression pathLine(R"re("path"\s+"([^"]+)")re");
    for (const QString& base : roots) {
        QByteArray vdf;
        if (readFile(base + "/steamapps/libraryfolders.vdf", &vdf)) {
            auto it = pathLine.globalMatch(QString::fromUtf8(vdf));
            while (it.hasNext())
                libraries << QDir::fromNativeSeparators(it.next().captured(1).replace("\\\\", "\\"));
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

QString findSettings(const QStringList& roots, const QString& documents, const QStringList& installs)
{
    // The user's copy in Documents is what the game reads on Windows.
    if (!documents.isEmpty() && QFileInfo::exists(QDir(documents).filePath(USER_FILE)))
        return QDir(documents).filePath(USER_FILE);
    for (const QString& library : steamLibraries(roots))
        for (const char* name : {PREFIX_FILE, INSTALL_FILE})
            if (QFileInfo::exists(QDir(library).filePath(name)))
                return QDir(library).filePath(name);
    for (const QString& install : installs) {
        const QString file = QDir(install).filePath("TAGame/Config/DefaultStatsAPI.ini");
        if (QFileInfo::exists(file))
            return file;
    }
    return QString();
}

QString findSettings()
{
#ifdef Q_OS_WIN
    return findSettings(steamRoots(QString()),
                        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
                        {"C:/Program Files/Epic Games/rocketleague"});
#else
    return findSettings(steamRoots(QDir::homePath()));
#endif
}

bool running(const QString& proc, const QString& exe)
{
#if defined(Q_OS_WIN)
    Q_UNUSED(proc);
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(entry);
    bool found = false;
    for (BOOL more = Process32FirstW(snapshot, &entry); more && !found;
         more = Process32NextW(snapshot, &entry))
        found = QString::fromWCharArray(entry.szExeFile).compare(exe, Qt::CaseInsensitive) == 0;
    CloseHandle(snapshot);
    return found;
#elif defined(Q_OS_LINUX)
    const QDir dir(proc);
    const QByteArray name = exe.toUtf8();
    for (const QString& pid : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (pid.isEmpty() || !pid[0].isDigit())
            continue;
        QByteArray cmdline;
        if (readFile(dir.filePath(pid + "/cmdline"), &cmdline) && cmdline.contains(name))
            return true;
    }
    return false;
#else
    Q_UNUSED(proc);
    Q_UNUSED(exe);
    return false;
#endif
}

bool isOn(const QString& path)
{
    QByteArray raw;
    if (!readFile(path, &raw))
        return false;
    const QRegularExpressionMatch match = rateLine().match(QString::fromLatin1(raw));
    return match.hasMatch() && match.captured(2).toDouble() > 0;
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
