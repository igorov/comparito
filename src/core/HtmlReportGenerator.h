#pragma once

#include "core/DiffTypes.h"
#include "core/FolderEntry.h"

#include <QString>

namespace comparito {

class HtmlReportGenerator {
public:
    static QString generateFileDiffHtml(const FileDiffResult &diff,
                                        const QString &leftTitle = QString(),
                                        const QString &rightTitle = QString());

    static QString generateFolderDiffHtml(const FolderEntry *root,
                                          const QString &leftRoot,
                                          const QString &rightRoot);
};

} // namespace comparito
