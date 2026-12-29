#pragma once

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace ExportDestination {
// Run on the export worker. Resolving a parent directory can block, particularly
// when the destination is a network share. Check new names as well as existing
// files because WHAT loads every YAML file inside its profiles directory.
inline bool isWorkingFile(const QString &path, const QString &desktopDirectory)
{
    const QFileInfo destination(path);
    const QDir desktop(QDir::cleanPath(desktopDirectory));
    const auto folder = [](const QDir &dir) {
        const auto canonical = dir.canonicalPath();
        return QDir::cleanPath(canonical.isEmpty() ? dir.absolutePath() : canonical).toCaseFolded();
    };
    const auto managed = [&](const QFileInfo &file) {
        const auto name = file.fileName().toCaseFolded();
        const auto parent = folder(file.dir());
        if (name.endsWith(".yaml") && parent == folder(QDir(desktop.filePath("profiles")))) return true;
        if ((name == "global.yaml" || name == "widgets.ini") && parent == folder(desktop)) return true;
        // Only the embedded Desktop lives directly under WHAT's settings root.
        if (desktop.dirName().compare("desktop", Qt::CaseInsensitive) != 0) return false;
        const auto root = folder(QDir(desktop.absoluteFilePath("..")));
        if (parent == root) {
            static const QRegularExpression reserved(
                R"(^(?:test-)?(?:settings\.yaml(?:\.import\.yaml|\.before-import)?|certificate\.pem|private-key\.(?:dpapi|pem))$)");
            return reserved.match(name).hasMatch();
        }
        if (!parent.startsWith(root + "/desktop.before-import-")) return false;
        static const QRegularExpression rollback(
            R"(^/desktop\.before-import-[0-9a-f]{32}(/profiles)?$)");
        const auto match = rollback.match(parent.mid(root.size()));
        return match.hasMatch() && (match.hasCaptured(1) ? name.endsWith(".yaml")
                                                          : name == "global.yaml" || name == "widgets.ini");
    };
    if (managed(destination)) return true;
    // The final filename can itself be a link to a managed file.
    const auto target = destination.canonicalFilePath();
    return !target.isEmpty() && target != destination.absoluteFilePath() && managed(QFileInfo(target));
}
} // namespace ExportDestination
