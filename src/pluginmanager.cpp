// SPDX-License-Identifier: MIT
#include "pluginmanager.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace plugins {
namespace {

constexpr const char *kManifestJson = "plugin.json";
constexpr const char *kManifestIni = "plugin.ini";

// Find the first regular expression match among a folder's entries.
QString firstMatch(const QDir &dir, const QStringList &patterns)
{
    const QFileInfoList entries = dir.entryInfoList(
        patterns, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
        QDir::Name | QDir::DirsLast);
    return entries.isEmpty() ? QString() : entries.first().absoluteFilePath();
}

// A VST3 bundle is a directory ending in .vst3 containing a shared object,
// or (rarely) a bare .so that exports the VST3 entry points.
QString findVst3Module(const QString &bundle)
{
    const QFileInfo info(bundle);
    if (info.isFile() && info.suffix().compare(QStringLiteral("so"), Qt::CaseInsensitive) == 0)
        return bundle;
    if (!info.isDir())
        return QString();

    QDirIterator it(bundle, {QStringLiteral("*.so")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString candidate = it.next();
        // Prefer a native x86_64 build.
        if (candidate.contains(QStringLiteral("x86_64")) || !it.hasNext())
            return candidate;
    }
    return QString();
}

QString findSoundFont(const QDir &dir)
{
    return firstMatch(dir, {QStringLiteral("*.sf2"), QStringLiteral("*.sf3"),
                            QStringLiteral("*.sfz"), QStringLiteral("*.dls")});
}

Kind kindFor(const QString &manifestKind, const QString &modulePath)
{
    const QString k = manifestKind.toLower();
    if (k.contains(QStringLiteral("vst3")) || k.contains(QStringLiteral("vst")))
        return Kind::Vst3;
    if (k.contains(QStringLiteral("soundfont")) || k.contains(QStringLiteral("sf2")))
        return Kind::SoundFont;

    if (modulePath.endsWith(QStringLiteral(".vst3"), Qt::CaseInsensitive)
        || modulePath.endsWith(QStringLiteral(".so"))) {
        return Kind::Vst3;
    }
    return Kind::SoundFont;
}

void readJsonManifest(PluginInfo &plugin, const QJsonObject &root)
{
    plugin.name = root.value(QStringLiteral("name")).toString();
    plugin.version = root.value(QStringLiteral("version")).toString();
    plugin.author = root.value(QStringLiteral("author")).toString();
    plugin.description = root.value(QStringLiteral("description")).toString();

    const QString declaredKind = root.value(QStringLiteral("kind")).toString();
    QString declaredModule = root.value(QStringLiteral("module")).toString();

    if (!declaredModule.isEmpty())
        declaredModule = QDir(plugin.directory).absoluteFilePath(declaredModule);

    if (declaredModule.isEmpty()) {
        declaredModule = findVst3Module(
                             firstMatch(QDir(plugin.directory),
                                        {QStringLiteral("*.vst3"), QStringLiteral("*.so")}));
        if (declaredModule.isEmpty())
            declaredModule = findSoundFont(QDir(plugin.directory));
    }
    plugin.modulePath = declaredModule;
    plugin.kind = kindFor(declaredKind, declaredModule);

    const QJsonArray params = root.value(QStringLiteral("parameters")).toArray();
    for (const QJsonValue &value : params) {
        const QJsonObject object = value.toObject();
        PluginInfo::Param param;
        param.id = object.value(QStringLiteral("id")).toString();
        param.label = object.value(QStringLiteral("label")).toString(param.id);
        param.minimum = object.value(QStringLiteral("min")).toInt(0);
        param.maximum = object.value(QStringLiteral("max")).toInt(127);
        param.value = object.value(QStringLiteral("value")).toInt(param.minimum);
        if (!param.id.isEmpty())
            plugin.parameters.append(param);
    }
}

void readIniManifest(PluginInfo &plugin, const QString &path)
{
    QSettings settings(path, QSettings::IniFormat);
    plugin.name = settings.value(QStringLiteral("plugin/name")).toString();
    plugin.version = settings.value(QStringLiteral("plugin/version")).toString();
    plugin.author = settings.value(QStringLiteral("plugin/author")).toString();
    plugin.description = settings.value(QStringLiteral("plugin/description")).toString();

    const QString declaredModule = settings.value(QStringLiteral("plugin/module")).toString();
    plugin.modulePath = declaredModule.isEmpty()
                            ? QString()
                            : QDir(plugin.directory).absoluteFilePath(declaredModule);
    if (plugin.modulePath.isEmpty()) {
        plugin.modulePath = findVst3Module(
            firstMatch(QDir(plugin.directory),
                       {QStringLiteral("*.vst3"), QStringLiteral("*.so")}));
        if (plugin.modulePath.isEmpty())
            plugin.modulePath = findSoundFont(QDir(plugin.directory));
    }
    plugin.kind = kindFor(settings.value(QStringLiteral("plugin/kind")).toString(),
                          plugin.modulePath);
}

PluginInfo inspect(const QString &directory)
{
    PluginInfo plugin;
    plugin.directory = directory;
    const QDir dir(directory);

    const QString jsonPath = dir.absoluteFilePath(QString::fromLatin1(kManifestJson));
    const QString iniPath = dir.absoluteFilePath(QString::fromLatin1(kManifestIni));

    if (QFileInfo::exists(jsonPath)) {
        QFile file(jsonPath);
        if (file.open(QIODevice::ReadOnly)) {
            const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
            if (document.isObject())
                readJsonManifest(plugin, document.object());
        }
    } else if (QFileInfo::exists(iniPath)) {
        readIniManifest(plugin, iniPath);
    }

    // No manifest: auto-detect by contents so a dropped-in VST3 bundle or
    // SoundFont still shows up.
    if (plugin.name.isEmpty()) {
        plugin.name = dir.dirName();
        const QString vst = findVst3Module(
            firstMatch(dir, {QStringLiteral("*.vst3"), QStringLiteral("*.so")}));
        if (!vst.isEmpty()) {
            plugin.modulePath = vst;
            plugin.kind = Kind::Vst3;
        } else {
            const QString sf = findSoundFont(dir);
            if (!sf.isEmpty()) {
                plugin.modulePath = sf;
                plugin.kind = Kind::SoundFont;
            } else {
                plugin.kind = Kind::Unknown;
            }
        }
    }
    return plugin;
}

bool hasManifest(const QString &directory)
{
    const QDir dir(directory);
    return QFileInfo::exists(dir.absoluteFilePath(QString::fromLatin1(kManifestJson)))
           || QFileInfo::exists(dir.absoluteFilePath(QString::fromLatin1(kManifestIni)));
}

// Archives frequently wrap everything in an extra top-level folder.  If the
// plugin sits one level down, surface that inner folder instead.
QString unwrapPlugin(const QString &directory)
{
    if (hasManifest(directory))
        return directory;

    const QDir dir(directory);
    const QFileInfoList children = dir.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    int matches = 0;
    QString candidate;
    for (const QFileInfo &child : children) {
        if (hasManifest(child.absoluteFilePath())) {
            ++matches;
            candidate = child.absoluteFilePath();
        }
    }
    // Only unwrap when it is unambiguous.
    if (matches == 1)
        return candidate;

    // Otherwise look for a VST3 bundle / SoundFont directly inside a
    // single subfolder.
    if (children.size() == 1) {
        const QString inner = children.first().absoluteFilePath();
        if (!findVst3Module(inner).isEmpty() || !findSoundFont(QDir(inner)).isEmpty())
            return inner;
    }
    return directory;
}

} // namespace

QString PluginInfo::kindName() const
{
    switch (kind) {
    case Kind::Vst3:
        return QStringLiteral("VST3");
    case Kind::SoundFont:
        return QStringLiteral("SoundFont");
    case Kind::Unknown:
        break;
    }
    return QStringLiteral("Unknown");
}

QString pluginDirectory()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(base).absoluteFilePath(QStringLiteral("everyonepiano-linux/plugins"));
}

void ensurePluginDirectory()
{
    QDir().mkpath(pluginDirectory());
}

QVector<PluginInfo> scan(const QStringList &extraDirectories)
{
    QVector<PluginInfo> result;

    QStringList roots;
    roots << pluginDirectory();
    for (const QString &extra : extraDirectories) {
        if (!extra.isEmpty() && !roots.contains(extra))
            roots << extra;
    }

    for (const QString &root : roots) {
        const QDir dir(root);
        if (!dir.exists())
            continue;
        const QFileInfoList children = dir.entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &child : children) {
            const PluginInfo info = inspect(unwrapPlugin(child.absoluteFilePath()));
            if (info.kind != Kind::Unknown && info.modulePath.isEmpty())
                continue;   // ignore empty folders
            result.append(info);
        }
        // Also accept a bundle sitting directly in the root.
        const QFileInfoList bundles = dir.entryInfoList(
            {QStringLiteral("*.vst3")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &bundle : bundles) {
            PluginInfo info;
            info.directory = bundle.absoluteFilePath();
            info.modulePath = findVst3Module(bundle.absoluteFilePath());
            info.kind = info.modulePath.isEmpty() ? Kind::Unknown : Kind::Vst3;
            info.name = bundle.completeBaseName();
            result.append(info);
        }
    }

    std::sort(result.begin(), result.end(), [](const PluginInfo &a, const PluginInfo &b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return result;
}

QString installFromZip(const QString &zipPath, QString *error)
{
    const QFileInfo zip(zipPath);
    if (!zip.exists() || !zip.isFile()) {
        if (error)
            *error = QStringLiteral("no such file: %1").arg(zipPath);
        return QString();
    }

    ensurePluginDirectory();

    // Folder name from the archive name, stripped of version noise.
    QString folder = zip.completeBaseName();
    folder.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._ -]+")),
                   QStringLiteral("_"));
    if (folder.trimmed().isEmpty())
        folder = QStringLiteral("plugin");
    const QString target = QDir(pluginDirectory()).absoluteFilePath(folder);
    QDir().mkpath(target);

    QString program;
    QStringList arguments;
    if (zipPath.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive)) {
        program = QStringLiteral("unzip");
        arguments = {QStringLiteral("-o"), QStringLiteral("-q"), zipPath, QStringLiteral("-d"), target};
    } else if (zipPath.endsWith(QStringLiteral(".tar.gz"), Qt::CaseInsensitive)
               || zipPath.endsWith(QStringLiteral(".tgz"), Qt::CaseInsensitive)) {
        program = QStringLiteral("tar");
        arguments = {QStringLiteral("-xzf"), zipPath, QStringLiteral("-C"), target};
    } else {
        if (error)
            *error = QStringLiteral("only .zip and .tar.gz archives are supported");
        return QString();
    }

    QProcess process;
    process.start(program, arguments);
    if (!process.waitForFinished(120000)) {
        if (error)
            *error = QStringLiteral("%1 did not finish").arg(program);
        return QString();
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            *error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
            if (error->isEmpty())
                *error = QStringLiteral("%1 failed with code %2")
                             .arg(program)
                             .arg(process.exitCode());
        }
        return QString();
    }
    return target;
}

QString summary(const PluginInfo &plugin)
{
    QString text = plugin.name;
    if (!plugin.version.isEmpty())
        text += QStringLiteral(" ") + plugin.version;
    text += QStringLiteral(" · ") + plugin.kindName();
    return text;
}

} // namespace plugins
