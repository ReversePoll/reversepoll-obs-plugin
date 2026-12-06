#pragma once

#include <QString>

// Credentials never pass through QSettings, OBS scene data or command arguments.
namespace ReversePollCredentials {
QString read(const QString& origin);
bool write(const QString& origin, const QString& token);
bool remove(const QString& origin);
}
