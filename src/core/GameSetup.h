// Finds Rocket League's Stats API settings file, switches the API on, and back.
#pragma once

#include <QString>
#include <QStringList>

namespace rl::game {

extern const char* const APP_ID;
extern const char* const PREFIX_FILE;  // the user's copy, inside Proton's prefix
extern const char* const INSTALL_FILE;  // the game's default
extern const char* const USER_FILE;  // the user's copy on Windows, in Documents
extern const char* const GAME_EXE;

struct Result {
    bool ok = false;
    QString message;
};

// Where Steam may be: folders in the home folder on Linux, the registry and
// the usual install folders on Windows.
QStringList steamRoots(const QString& home);
QStringList steamLibraries(const QStringList& roots);
// The file the game reads: the user's copy if it exists, else the default.
// Searches Documents (Windows), the Steam libraries, then other installs
// (folders with TAGame in them). Empty if Rocket League was not found.
QString findSettings(const QStringList& roots, const QString& documents = QString(),
                     const QStringList& installs = {});
// The same, in this computer's usual places.
QString findSettings();
// Whether the game runs. proc is only used on Linux.
bool running(const QString& proc = "/proc", const QString& exe = GAME_EXE);

// Whether the file has the Stats API on (PacketSendRate above 0).
bool isOn(const QString& path);
// Sets PacketSendRate; keeps the original next to it as .bak.
Result enable(const QString& path, int rate = 2);
// Puts the .bak back.
Result restore(const QString& path);

}  // namespace rl::game
