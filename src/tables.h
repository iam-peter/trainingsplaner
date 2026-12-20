#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>

// Where a column's values in the old program's files differ from the
// stored ones
enum class ColumnFormat {
    Plain,
    YesNo,        // file "Y" or "N", stored 1 or 0
    OptionalTime, // file 00:00:00 for none, stored NULL
    Tenths,       // file 625, stored 62.5
    Hundredths,   // file 8350, stored 83.5
};

// A table of the database and how it appears in the old program's data
// files, which name tables and columns in German (sp, te, wodate, ...).
// Shared by the importer, the exporter and the deletion log.
struct TableSpec
{
    QString name;            // in the database, e.g. "sessions"
    QString fileName;        // in the files, e.g. "te"
    QStringList fileColumns; // in the order of the files' statements
    QStringList fileKeys;    // the files' key columns
    QMap<QString, QString> columnOf;     // file column -> database column
    QMap<QString, ColumnFormat> formats; // database columns that are not Plain

    // The database column of a file column; empty for the files' own
    // columns del and korrektur2, which are not stored
    QString column(const QString &fileColumn) const { return columnOf.value(fileColumn); }
    QStringList keys() const;   // database key columns, in the files' order
    QStringList stored() const; // database columns, in the files' order

    // Without `scaled` the numbers come as they are stored, as this
    // program's own files had them before layout 3
    QVariant toStored(const QString &column, const QVariant &fileValue, bool scaled = true) const;
    QVariant toFile(const QString &column, const QVariant &storedValue) const;
};

namespace Tables {

const QList<TableSpec> &all();
const TableSpec *find(const QString &name);         // by database name
const TableSpec *findFile(const QString &fileName); // by the files' name
// athlete_info: how many decimals of a kind's number the files hold in
// their whole numbers (KG 8350 for 83.5 kg)
int infoDecimals(const QString &kind);
// Whether the kind came with the old program, so every file holds it alike
bool isOldInfoKind(const QString &kind);
// Before a kind the coach added in a statement that deletes nothing, with
// its decimals: another computer may have it with others, or not at all
const QString &decimalsMark();
// In every file this program writes since layout 3, in a statement that
// deletes nothing: its rows are in the old program's form throughout
const QString &fileMark();
QString label(const QString &name); // for people: "Trainingseinheiten"

} // namespace Tables
