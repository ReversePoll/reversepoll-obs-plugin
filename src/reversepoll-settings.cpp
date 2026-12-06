#include "reversepoll-settings.hpp"

#include <QCryptographicHash>
#include <QProcess>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#endif

namespace {
QString key(const QString& origin)
{
    return "ReversePoll/OBS/" + QString::fromLatin1(
        QCryptographicHash::hash(origin.toUtf8(), QCryptographicHash::Sha256).toHex());
}
#ifndef Q_OS_WIN
bool run(const QStringList& arguments, const QByteArray& input, QByteArray* output = nullptr)
{
    QProcess process;
    process.start("secret-tool", arguments);
    if (!process.waitForStarted(2000)) return false;
    if (!input.isEmpty()) process.write(input);
    process.closeWriteChannel();
    if (!process.waitForFinished(5000)) { process.kill(); process.waitForFinished(); return false; }
    if (output) *output = process.readAllStandardOutput();
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
#endif
}

QString ReversePollCredentials::read(const QString& origin)
{
#ifdef Q_OS_WIN
    const auto target = key(origin).toStdWString();
    PCREDENTIALW credential = nullptr;
    if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &credential)) return {};
    const auto token = QString::fromUtf8(reinterpret_cast<const char*>(credential->CredentialBlob), credential->CredentialBlobSize);
    CredFree(credential);
    return token;
#else
    QByteArray output;
    if (!run({"lookup", "application", "reversepoll-obs", "origin", key(origin)}, {}, &output)) return {};
    return QString::fromUtf8(output).trimmed();
#endif
}

bool ReversePollCredentials::write(const QString& origin, const QString& token)
{
#ifdef Q_OS_WIN
    const auto target = key(origin).toStdWString();
    auto bytes = token.toUtf8();
    CREDENTIALW credential{};
    credential.Type = CRED_TYPE_GENERIC;
    credential.TargetName = const_cast<wchar_t*>(target.c_str());
    credential.CredentialBlobSize = bytes.size();
    credential.CredentialBlob = reinterpret_cast<LPBYTE>(bytes.data());
    credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
    return CredWriteW(&credential, 0);
#else
    return run({"store", "--label=ReversePoll OBS token", "application", "reversepoll-obs", "origin", key(origin)}, token.toUtf8());
#endif
}

bool ReversePollCredentials::remove(const QString& origin)
{
#ifdef Q_OS_WIN
    const auto target = key(origin).toStdWString();
    return CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
#else
    return run({"clear", "application", "reversepoll-obs", "origin", key(origin)}, {});
#endif
}
