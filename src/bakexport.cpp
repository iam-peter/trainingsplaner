#include "bakexport.h"

#include "database.h"
#include "tables.h"

#include <QFile>
#include <QMap>
#include <QSaveFile>
#include <QSet>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

#include <cmath>

namespace {

const char16_t kCp1252High[32] = {
    0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039,
    0x0152, 0, 0x017D, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};

// The byte Windows-1252 has for a character, or -1
int toCp1252(char16_t u)
{
    if (u < 0x80 || (u >= 0xA0 && u <= 0xFF))
        return u;
    for (int i = 0; i < 32; ++i) {
        if (kCp1252High[i] != 0 && kCp1252High[i] == u)
            return 0x80 + i;
    }
    return -1;
}

QString quote(const QVariant &v)
{
    if (!v.isValid() || v.isNull())
        return QStringLiteral("NULL");
    QString s = v.toString();
    QString out;
    out.reserve(s.size() + 2);
    out += QLatin1Char('"');
    for (const QChar c : std::as_const(s)) {
        switch (c.unicode()) {
        case '\\': out += QStringLiteral("\\\\"); break;
        case '"': out += QStringLiteral("\\\""); break;
        case '\n': out += QStringLiteral("\\n"); break;
        case '\r': out += QStringLiteral("\\r"); break;
        case '\t': out += QStringLiteral("\\t"); break;
        case 0: out += QStringLiteral("\\0"); break;
        default:
            // What Windows-1252 lacks ("ş", "ł") goes out as \uXXXX, which
            // BakImport reads back: as "?" it would change names, and the
            // ids made from them into other athletes'
            if (toCp1252(c.unicode()) < 0)
                out += QStringLiteral("\\u%1").arg(uint(c.unicode()), 4, 16, QLatin1Char('0'));
            else
                out += c;
        }
    }
    out += QLatin1Char('"');
    return out;
}

// Which rows of a table the filter selects
bool whereFor(const TableSpec &t, const BakExport::Filter &f, QString *where, QVariantList *binds)
{
    using F = BakExport::Filter;
    switch (f.mode) {
    case F::All:
        *where = QStringLiteral("1");
        return true;
    case F::ChangedSince:
        *where = QStringLiteral("changed_at >= ?");
        binds->append(Database::stampText(f.since));
        return true;
    case F::AthleteWeeks: {
        const QString from = f.fromMonday.toString(Qt::ISODate);
        const QString to = f.toMonday.addDays(6).toString(Qt::ISODate);
        if (t.name == QLatin1String("athletes")) {
            *where = QStringLiteral("id = ?");
            *binds = {f.athleteId};
        } else if (t.name == QLatin1String("sessions") || t.name == QLatin1String("session_entries")
                   || t.name == QLatin1String("entry_notes")) {
            *where = QStringLiteral("athlete_id = ? AND monday BETWEEN ? AND ?");
            *binds = {f.athleteId, from, to};
        } else if (t.name == QLatin1String("weeks") || t.name == QLatin1String("week_targets")
                   || t.name == QLatin1String("planned_steps")) {
            *where = QStringLiteral("owner = ? AND monday BETWEEN ? AND ?");
            *binds = {f.athleteId, from, to};
        } else if (t.name == QLatin1String("competitions")) {
            *where = QStringLiteral("athlete_id = ? AND date BETWEEN ? AND ?");
            *binds = {f.athleteId, from, to};
        } else if (t.name == QLatin1String("calendar_events")) {
            *where = QStringLiteral("athlete_id = ? AND first_date <= ? AND COALESCE(last_date, first_date) >= ?");
            *binds = {f.athleteId, to, from};
        } else if (t.name == QLatin1String("athlete_info")) {
            *where = QStringLiteral("athlete_id = ?"); // attributes span weeks; all of them
            *binds = {f.athleteId};
        } else {
            return false; // reference totals, macrocycles, ... are not one athlete's data
        }
        return true;
    }
    case F::Maz:
        if (t.name == QLatin1String("macrocycles")) {
            *where = QStringLiteral("id = ?");
            *binds = {f.mazId};
        } else if (t.name == QLatin1String("macrocycle_athletes")) {
            *where = QStringLiteral("macrocycle_id = ?");
            *binds = {f.mazId};
        } else if (t.name == QLatin1String("week_targets") || t.name == QLatin1String("planned_steps")
                   || t.name == QLatin1String("weeks")) {
            *where = QStringLiteral("owner = ?");
            *binds = {QLatin1Char('#') + f.mazId};
        } else {
            return false;
        }
        return true;
    }
    return false;
}

// A database row (by database column) as the old program has it, by the
// files' columns; BakImport's convert() is the way back
QVariantMap toFileRow(const TableSpec &t, const QVariantMap &row)
{
    QVariantMap v;
    for (const QString &c : t.fileColumns) {
        const QString column = t.column(c);
        if (!column.isEmpty())
            v.insert(c, t.toFile(column, row.value(column)));
    }
    if (t.column(QStringLiteral("spid")) == QLatin1String("owner")) {
        const QString owner = v.value(QStringLiteral("spid")).toString();
        if (owner.startsWith(QLatin1Char('#')))
            v.insert(QStringLiteral("spid"), owner.mid(1));
    }
    if (t.name == QLatin1String("week_targets")) {
        const int exercise = v.value(QStringLiteral("ueb")).toInt();
        if (exercise < 0)
            v.insert(QStringLiteral("ueb"), 100 - exercise);
    } else if (t.name == QLatin1String("athlete_info")) {
        const QVariant number = v.value(QStringLiteral("info_zahl"));
        if (number.isValid() && !number.isNull())
            // A value finer than the files' whole numbers keeps its
            // decimals (172.5 cm): the old program rounds it, this one not
            v.insert(QStringLiteral("info_zahl"),
                     std::round(number.toDouble() * 1000 * std::pow(10.0, Tables::infoDecimals(v.value(QStringLiteral("art")).toString())))
                         / 1000);
    } else if (t.name == QLatin1String("planned_steps")) {
        // te_ueb rows with spi "S": pos is the exercise
        v.insert(QStringLiteral("spi"), QStringLiteral("S"));
        v.insert(QStringLiteral("tag"), 1);
        v.insert(QStringLiteral("te"), 1);
        v.insert(QStringLiteral("pos"), v.value(QStringLiteral("ueb")));
        v.insert(QStringLiteral("art"), 0);
        v.insert(QStringLiteral("kombi"), 0);
    }
    return v;
}

// The two statements of a row. `del` writes it as a deletion.
void appendRow(QStringList &lines, const TableSpec &t, QVariantMap v, const QString &stamp, bool del)
{
    const bool planned = t.name == QLatin1String("planned_steps");
    const TableSpec &f = planned ? *Tables::find(QStringLiteral("session_entries")) : t;
    // The old program keeps planned steps in several rows per week and
    // exercise: the one written here replaces them all
    const QStringList keys = planned ? QStringList{QStringLiteral("spid"), QStringLiteral("wodate"),
                                                   QStringLiteral("pos"), QStringLiteral("spi")}
                                     : f.fileKeys;
    v.insert(QStringLiteral("del"), del ? QStringLiteral("Y") : QStringLiteral("N"));
    v.insert(QStringLiteral("korrektur"), stamp);
    QStringList keyCond, values;
    for (const QString &k : keys)
        keyCond.append(QStringLiteral("%1=%2").arg(k, quote(v.value(k))));
    for (const QString &c : f.fileColumns)
        values.append(c == QLatin1String("korrektur2") ? QStringLiteral("NOW()") : quote(v.value(c)));
    lines.append(QStringLiteral("DELETE FROM %1 WHERE %2 AND korrektur<%3")
                     .arg(f.fileName, keyCond.join(QStringLiteral(" AND ")), quote(stamp)));
    lines.append(QStringLiteral("INSERT IGNORE INTO %1 VALUES (%2)").arg(f.fileName, values.join(QLatin1Char(','))));
}

// The old program's totals of a week's complexes: 115 for K1-5, 117 for
// K1-7. They follow the complexes; with none left they are deletions.
void appendTotals(QStringList &lines, const QString &owner, const QString &monday, const QString &stamp)
{
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT SUM(CASE WHEN exercise >= -5 THEN reps END), SUM(reps) FROM week_targets"
                             " WHERE owner = ? AND monday = ? AND variant = 'S' AND exercise BETWEEN -7 AND -1"));
    q.addBindValue(owner);
    q.addBindValue(monday);
    if (!q.exec() || !q.next())
        return;
    const TableSpec &t = *Tables::find(QStringLiteral("week_targets"));
    for (int i = 0; i < 2; ++i) {
        const int wh = q.value(i).toInt();
        QVariantMap v = toFileRow(t, {{QStringLiteral("owner"), owner}, {QStringLiteral("monday"), monday},
                                      {QStringLiteral("variant"), QStringLiteral("S")},
                                      {QStringLiteral("changed_by"), QStringLiteral("local")}});
        v.insert(QStringLiteral("ueb"), i == 0 ? 115 : 117);
        v.insert(QStringLiteral("wh"), wh > 0 ? QVariant(wh) : QVariant());
        appendRow(lines, t, v, stamp, wh <= 0);
    }
}

// Whether a deleted row, of which only the key is left, was one of the
// athlete's in the weeks, as whereFor selects the rows. An event's key
// does not say whose it was: those are only in the other exports.
bool inWeeks(const QVariantMap &key, const BakExport::Filter &f)
{
    const QString owner = key.value(key.contains(QStringLiteral("owner")) ? QStringLiteral("owner")
                                                                          : QStringLiteral("athlete_id")).toString();
    if (owner.isEmpty() || owner != f.athleteId)
        return false;
    for (const QString &c : {QStringLiteral("monday"), QStringLiteral("date")}) {
        const QDate day = QDate::fromString(key.value(c).toString(), Qt::ISODate);
        if (key.contains(c) && (day < f.fromMonday || day > f.toMonday.addDays(6)))
            return false;
    }
    return true;
}

} // namespace

namespace BakExport {

QString Result::summary() const
{
    QStringList lines;
    int total = 0;
    for (auto it = rows.cbegin(); it != rows.cend(); ++it) {
        total += it.value();
        const int del = deleted.value(it.key());
        lines.append(QStringLiteral("%1: %2 Zeilen%3")
                         .arg(Tables::label(it.key()))
                         .arg(it.value())
                         .arg(del > 0 ? QStringLiteral(", davon %1 gelöscht").arg(del) : QString()));
    }
    if (total == 0)
        lines.prepend(QStringLiteral("Keine Daten für diese Auswahl."));
    if (!error.isEmpty())
        lines.append(QStringLiteral("Fehler: ") + error);
    return lines.join(QLatin1Char('\n'));
}

QByteArray encode(const QString &text)
{
    QByteArray out;
    out.reserve(text.size());
    for (const QChar c : text) {
        const int b = toCp1252(c.unicode());
        out.append(b < 0 ? '?' : char(b));
    }
    return out;
}

QString exportText(const Filter &filter, Result *result)
{
    Result local;
    Result &r = result ? *result : local;
    QStringList lines;

    for (const TableSpec &t : Tables::all()) {
        QString where;
        QVariantList binds;
        if (!whereFor(t, filter, &where, &binds))
            continue;

        const QStringList stored = t.stored();
        QSqlQuery q;
        q.prepare(QStringLiteral("SELECT %1 FROM %2 WHERE %3")
                      .arg(stored.join(QStringLiteral(", ")), t.name, where));
        for (const QVariant &b : binds)
            q.addBindValue(b);
        if (!q.exec()) {
            r.error = Database::lastError();
            continue;
        }
        // Rows go out in the old program's form
        QSet<QString> liveKeys;
        QMap<QStringList, QString> complexWeeks; // owner, week -> newest change of its complexes
        auto complexWeek = [&](const QString &owner, const QString &monday, int exercise, const QString &stamp) {
            if (t.name == QLatin1String("week_targets") && exercise < 0) {
                QString &newest = complexWeeks[{owner, monday}];
                newest = qMax(newest, stamp);
            }
        };
        while (q.next()) {
            QVariantMap row; // by database column
            for (int i = 0; i < stored.size(); ++i)
                row.insert(stored[i], q.value(i));
            QStringList keyParts;
            for (const QString &k : t.keys())
                keyParts.append(row.value(k).toString());
            liveKeys.insert(keyParts.join(QChar(0x1f)));
            const QString stamp = row.value(QStringLiteral("changed_at")).toString();
            complexWeek(row.value(QStringLiteral("owner")).toString(), row.value(QStringLiteral("monday")).toString(),
                        row.value(QStringLiteral("exercise")).toInt(), stamp);
            appendRow(lines, t, toFileRow(t, row), stamp, false);
            ++r.rows[t.name];
        }

        // Deletions, unless the row exists again: also when it came back
        // with an import and its time, so that the filter leaves it out
        QSqlQuery live;
        live.prepare(QStringLiteral("SELECT 1 FROM %1 WHERE %2 = ?")
                         .arg(t.name, t.keys().join(QStringLiteral(" = ? AND "))));
        const auto exists = [&live](const QStringList &key) {
            for (int i = 0; i < key.size(); ++i)
                live.bindValue(i, key[i]);
            return live.exec() && live.next();
        };
        if (filter.mode != Filter::Maz) {
            const QDateTime since = filter.mode == Filter::ChangedSince ? filter.since : QDateTime();
            for (const Database::Deletion &d : Database::deletions(t.name, since)) {
                if (d.key.size() != t.fileKeys.size() || liveKeys.contains(d.key.join(QChar(0x1f)))
                    || exists(d.key))
                    continue;
                const QString stamp = Database::stampText(d.stamp);
                QVariantMap row;
                for (int i = 0; i < d.key.size(); ++i)
                    row.insert(t.keys().at(i), d.key[i]);
                if (filter.mode == Filter::AthleteWeeks && !inWeeks(row, filter))
                    continue;
                complexWeek(row.value(QStringLiteral("owner")).toString(), row.value(QStringLiteral("monday")).toString(),
                            row.value(QStringLiteral("exercise")).toInt(), stamp);
                // Only the key: the rest goes out as NULL
                const QVariantMap file = toFileRow(t, row);
                QVariantMap key;
                for (const QString &k : t.fileKeys)
                    key.insert(k, file.value(k));
                if (t.name == QLatin1String("planned_steps"))
                    key = file;
                appendRow(lines, t, key, stamp, true);
                ++r.rows[t.name];
                ++r.deleted[t.name];
            }
        }
        for (auto it = complexWeeks.cbegin(); it != complexWeeks.cend(); ++it)
            appendTotals(lines, it.key()[0], it.key()[1], it.value());
    }
    // Last, so the pairs of statements before it stay in step
    QSqlQuery kinds(QStringLiteral("SELECT DISTINCT kind FROM athlete_info WHERE number IS NOT NULL"));
    while (!lines.isEmpty() && kinds.next()) {
        const QString kind = kinds.value(0).toString();
        if (!Tables::isOldInfoKind(kind))
            lines.append(QStringLiteral("DELETE FROM sp WHERE spid=%1 AND korrektur<\"1970-01-01 00:00:00\"")
                             .arg(quote(QStringLiteral("%1 %2 %3").arg(Tables::decimalsMark())
                                            .arg(Tables::infoDecimals(kind)).arg(kind))));
    }
    if (!lines.isEmpty())
        lines.append(QStringLiteral("DELETE FROM sp WHERE spid=%1 AND korrektur<\"1970-01-01 00:00:00\"")
                         .arg(quote(Tables::fileMark())));
    r.ok = r.error.isEmpty();
    return lines.isEmpty() ? QString() : lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

Result exportFile(const QString &path, const Filter &filter)
{
    Result r;
    const QString text = exportText(filter, &r);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        r.ok = false;
        r.error = f.errorString();
        return r;
    }
    f.write(encode(text));
    if (!f.commit()) {
        r.ok = false;
        r.error = f.errorString();
    }
    return r;
}

} // namespace BakExport
