#pragma once

#include "Effects.h"
#include "Engine.h"
#include "Layout.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QtTest>

namespace t {

extern const QJsonObject ME;
extern const QJsonObject FOE;

rl::Layout cherry();
rl::Rgb C(const char* key);  // default colour
QHash<QString, rl::Rgb> colors();
QHash<QString, bool> allOff();

rl::EngineConfig config(const QHash<QString, bool>& enabled = {}, const QString& name = "me",
                        const QString& primaryId = {});
QJsonObject state(int team = 1, bool overtime = false, const QString& guid = "A");
QJsonObject json(const char* text);
QStringList names(const std::vector<rl::Action>& actions);
QJsonObject with(QJsonObject object, const QJsonObject& extra);

// Lines of tests/data/bot_match.jsonl as (event, data).
std::vector<std::pair<QString, QJsonObject>> recording();

}  // namespace t
