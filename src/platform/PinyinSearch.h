#pragma once

#include <QString>

namespace macglass {

class PinyinSearch {
public:
    struct Index {
        QString lower;
        QString initials;
        QString full;
        QString engInit;
    };

    static Index buildIndex(const QString& text);
    static int score(const QString& text, const QString& query);
    static bool match(const QString& text, const QString& query) { return score(text, query) > 0; }
};

} // namespace macglass
