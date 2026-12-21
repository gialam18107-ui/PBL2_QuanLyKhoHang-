#ifndef SEARCH_MATCH_HELPER_H
#define SEARCH_MATCH_HELPER_H

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <initializer_list>

namespace SearchMatch {

/**
 * @brief Split a query into lowercased whitespace-delimited tokens.
 * Uses Qt Unicode toLower() so Vietnamese diacritics are preserved while ignoring case.
 */
inline QStringList tokenize(const QString& query) {
    const QString trimmed = query.trimmed().toLower();
    if (trimmed.isEmpty()) return {};
    static const QRegularExpression wsRe("\\s+");
    return trimmed.split(wsRe, Qt::SkipEmptyParts);
}

/**
 * @brief Check whether every token appears in at least one of the provided fields.
 * Order-independent, non-contiguous multi-token AND, case-insensitive, diacritic-sensitive.
 */
inline bool matchesTokens(const QStringList& tokens, std::initializer_list<QString> fields) {
    if (tokens.isEmpty()) return true;

    if (tokens.size() == 1) {
        const QString& tok = tokens[0];
        for (const QString& f : fields) {
            if (f.toLower().contains(tok)) return true;
        }
        return false;
    }

    QStringList loweredFields;
    loweredFields.reserve(static_cast<int>(fields.size()));
    for (const QString& f : fields) {
        loweredFields.push_back(f.toLower());
    }

    for (const QString& tok : tokens) {
        bool found = false;
        for (const QString& lf : loweredFields) {
            if (lf.contains(tok)) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

/**
 * @brief Check whether every token appears in at least one cell across all columns of a row.
 */
inline bool rowMatchesAllColumns(const QTableWidget* table, int row, const QStringList& tokens) {
    if (tokens.isEmpty()) return true;
    if (!table || row < 0 || row >= table->rowCount()) return false;

    const int colCount = table->columnCount();
    if (tokens.size() == 1) {
        const QString& tok = tokens[0];
        for (int c = 0; c < colCount; ++c) {
            const QTableWidgetItem* item = table->item(row, c);
            if (item && item->text().toLower().contains(tok)) return true;
        }
        return false;
    }

    QStringList loweredCells;
    loweredCells.reserve(colCount);
    for (int c = 0; c < colCount; ++c) {
        const QTableWidgetItem* item = table->item(row, c);
        if (item) {
            loweredCells.push_back(item->text().toLower());
        }
    }

    for (const QString& tok : tokens) {
        bool found = false;
        for (const QString& cell : loweredCells) {
            if (cell.contains(tok)) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

/**
 * @brief Check whether every token appears in at least one cell among the specified columns of a row.
 */
inline bool rowMatchesColumns(
    const QTableWidget* table,
    int row,
    const QStringList& tokens,
    std::initializer_list<int> cols
) {
    if (tokens.isEmpty()) return true;
    if (!table || row < 0 || row >= table->rowCount()) return false;

    if (tokens.size() == 1) {
        const QString& tok = tokens[0];
        for (int c : cols) {
            const QTableWidgetItem* item = table->item(row, c);
            if (item && item->text().toLower().contains(tok)) return true;
        }
        return false;
    }

    QStringList loweredCells;
    loweredCells.reserve(static_cast<int>(cols.size()));
    for (int c : cols) {
        const QTableWidgetItem* item = table->item(row, c);
        if (item) {
            loweredCells.push_back(item->text().toLower());
        }
    }

    for (const QString& tok : tokens) {
        bool found = false;
        for (const QString& cell : loweredCells) {
            if (cell.contains(tok)) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

} // namespace SearchMatch

#endif // SEARCH_MATCH_HELPER_H
