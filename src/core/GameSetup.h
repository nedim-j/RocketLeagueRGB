// Finds Rocket League's Stats API settings file, switches the API on, and back.
//
// A port of src/rocketleague_rgb/game_setup.py, plus undo.
#pragma once

#include <QString>
#include <QStringList>

namespace rl::game {

extern const char* const APP_ID;
extern const char* const PREFIX_FILE;  // the user's copy, inside Proton's prefix
extern const char* const INSTALL_FILE;  // the game's default

struct Result {
    bool ok = false;
    QString message;
};

QStringList steamLibraries(const QString& home);
// The file the game reads: the user's copy if it exists, else the default.
// Empty if Rocket League was not found.
QString findSettings(const QString& home);
bool running(const QString& proc = "/proc");

// Sets PacketSendRate; keeps the original next to it as .bak.
Result enable(const QString& path, int rate = 2);
// Puts the .bak back.
Result restore(const QString& path);

}  // namespace rl::game
