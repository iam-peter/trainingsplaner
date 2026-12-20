#include "bakimport.h"

#include "database.h"
#include "steps.h"
#include "tables.h"

#include <QFile>
#include <QRegularExpression>
#include <QHash>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

#include <algorithm>
#include <cmath>

namespace {

// Minimal scanner for the statements the old program wrote.
class Scanner
{
public:
    // Only files of this program (Tables::fileMark) have \uXXXX for a
    // character Windows-1252 lacks; elsewhere \u is a plain u
    explicit Scanner(const QString &text) : m_text(text), m_unicodeEscapes(text.contains(Tables::fileMark())) {}

    bool atEnd() const { return m_pos >= m_text.size(); }

    void skipSpace()
    {
        while (!atEnd() && m_text.at(m_pos).isSpace())
            ++m_pos;
    }

    bool keyword(const QString &word)
    {
        skipSpace();
        if (m_text.mid(m_pos, word.size()).compare(word, Qt::CaseInsensitive) != 0)
            return false;
        const int end = m_pos + word.size();
        if (end < m_text.size() && (m_text.at(end).isLetterOrNumber() || m_text.at(end) == QLatin1Char('_')))
            return false;
        m_pos = end;
        return true;
    }

    // Consumes `c` (after optional whitespace); leaves the position untouched
    // when it does not match, so a line break ending a statement is kept.
    bool symbol(QChar c)
    {
        const qsizetype saved = m_pos;
        skipSpace();
        if (!atEnd() && m_text.at(m_pos) == c) {
            ++m_pos;
            return true;
        }
        m_pos = saved;
        return false;
    }

    QString identifier()
    {
        skipSpace();
        const bool quoted = !atEnd() && m_text.at(m_pos) == QLatin1Char('`');
        if (quoted)
            ++m_pos;
        const int start = m_pos;
        while (!atEnd() && (m_text.at(m_pos).isLetterOrNumber() || m_text.at(m_pos) == QLatin1Char('_')))
            ++m_pos;
        const QString id = m_text.mid(start, m_pos - start);
        if (quoted && !atEnd() && m_text.at(m_pos) == QLatin1Char('`'))
            ++m_pos;
        return id;
    }

    // Reads one value; returns false on a syntax error.
    bool value(QVariant *out, const QString &nowStamp)
    {
        skipSpace();
        if (atEnd())
            return false;
        const QChar c = m_text.at(m_pos);
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            ++m_pos;
            QString s;
            while (!atEnd()) {
                const QChar ch = m_text.at(m_pos++);
                if (ch == QLatin1Char('\\') && !atEnd()) {
                    const QChar esc = m_text.at(m_pos++);
                    switch (esc.unicode()) {
                    case 'n': s += QLatin1Char('\n'); break;
                    case 'r': s += QLatin1Char('\r'); break;
                    case 't': s += QLatin1Char('\t'); break;
                    case '0': s += QChar(0); break;
                    case 'Z': s += QChar(26); break;
                    case 'u': {
                        bool ok = false;
                        const ushort u = m_unicodeEscapes && m_pos + 4 <= m_text.size()
                                             ? QStringView(m_text).mid(m_pos, 4).toUShort(&ok, 16) : ushort(0);
                        if (ok) {
                            s += QChar(u);
                            m_pos += 4;
                        } else {
                            s += esc;
                        }
                        break;
                    }
                    default: s += esc; break;
                    }
                } else if (ch == c) {
                    if (!atEnd() && m_text.at(m_pos) == c) { // doubled quote
                        s += c;
                        ++m_pos;
                    } else {
                        *out = s;
                        return true;
                    }
                } else {
                    s += ch;
                }
            }
            return false; // unterminated string
        }
        const int start = m_pos;
        int depth = 0;
        while (!atEnd()) {
            const QChar ch = m_text.at(m_pos);
            if (ch == QLatin1Char('('))
                ++depth;
            else if (ch == QLatin1Char(')')) {
                if (depth == 0)
                    break;
                --depth;
            } else if (ch == QLatin1Char(',') && depth == 0)
                break;
            ++m_pos;
        }
        const QString token = m_text.mid(start, m_pos - start).trimmed();
        if (token.compare(QLatin1String("NULL"), Qt::CaseInsensitive) == 0)
            *out = QVariant();
        else if (token.compare(QLatin1String("NOW()"), Qt::CaseInsensitive) == 0)
            *out = nowStamp;
        else
            *out = token;
        return !token.isEmpty();
    }

    // Skips to the end of the current statement (a newline or ';' outside quotes).
    void skipStatement()
    {
        QChar quote;
        while (!atEnd()) {
            const QChar ch = m_text.at(m_pos++);
            if (!quote.isNull()) {
                if (ch == QLatin1Char('\\'))
                    ++m_pos;
                else if (ch == quote)
                    quote = QChar();
            } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                quote = ch;
            } else if (ch == QLatin1Char('\n') || ch == QLatin1Char(';')) {
                return;
            }
        }
    }

    // Counted on from the last call: from the start each time, a file took
    // four times as long for twice the rows
    int line()
    {
        for (; m_counted < qMin(m_pos, m_text.size()); ++m_counted) {
            if (m_text.at(m_counted) == QLatin1Char('\n'))
                ++m_line;
        }
        return m_line;
    }

private:
    const QString &m_text;
    const bool m_unicodeEscapes;
    qsizetype m_pos = 0;
    qsizetype m_counted = 0; // up to here m_line is right
    int m_line = 1;
};

bool execQuery(QSqlQuery &q, QStringList *errors)
{
    if (q.exec())
        return true;
    errors->append(q.lastError().text());
    return false;
}

} // namespace

namespace BakImport {

QString Result::summary() const
{
    QStringList lines;
    for (auto it = tables.cbegin(); it != tables.cend(); ++it) {
        const TableCount &c = it.value();
        lines.append(QStringLiteral("%1: %2 neu, %3 aktualisiert, %4 entfernt, %5 unverändert")
                         .arg(Tables::label(it.key()))
                         .arg(c.added)
                         .arg(c.updated)
                         .arg(c.removed)
                         .arg(c.skipped));
    }
    if (ignoredStatements > 0)
        lines.append(QStringLiteral("%1 Anweisungen übersprungen").arg(ignoredStatements));
    lines += notes;
    for (const QString &e : errors.mid(0, 10))
        lines.append(QStringLiteral("Fehler: ") + e);
    if (errors.size() > 10)
        lines.append(QStringLiteral("… und %1 weitere Fehler").arg(errors.size() - 10));
    return lines.join(QLatin1Char('\n'));
}

QString decode(const QByteArray &bytes)
{
    // Windows-1252 differs from Latin-1 only in 0x80-0x9F.
    static const char16_t cp1252[32] = {
        0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
        0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178};
    QString out;
    out.reserve(bytes.size());
    for (const char ch : bytes) {
        const uchar b = uchar(ch);
        out.append(b >= 0x80 && b < 0xA0 ? QChar(cp1252[b - 0x80]) : QChar(b));
    }
    return out;
}

QList<Row> parse(const QString &text, int *ignoredStatements, QStringList *errors)
{
    QList<Row> rows;
    int ignored = 0;
    QStringList errs;
    const QString nowStamp = Database::stampText(Database::now());

    Scanner sc(text);
    while (true) {
        sc.skipSpace();
        if (sc.atEnd())
            break;
        const int line = sc.line();
        bool isInsert = false;
        if (sc.keyword(QStringLiteral("INSERT"))) {
            sc.keyword(QStringLiteral("IGNORE"));
            isInsert = sc.keyword(QStringLiteral("INTO"));
        } else if (sc.keyword(QStringLiteral("REPLACE"))) {
            isInsert = sc.keyword(QStringLiteral("INTO"));
        }
        if (!isInsert) {
            // DELETE statements only guard the following INSERT; the merge
            // by timestamp below does the same job.
            if (!sc.keyword(QStringLiteral("DELETE")))
                ++ignored;
            sc.skipStatement();
            continue;
        }
        const QString table = sc.identifier();
        if (table.isEmpty() || !sc.keyword(QStringLiteral("VALUES"))) {
            errs.append(QStringLiteral("Zeile %1: unbekanntes Format").arg(line));
            sc.skipStatement();
            continue;
        }
        bool ok = true;
        do {
            if (!sc.symbol(QLatin1Char('('))) {
                ok = false;
                break;
            }
            Row row;
            row.table = table.toLower();
            do {
                QVariant v;
                if (!sc.value(&v, nowStamp)) {
                    ok = false;
                    break;
                }
                row.values.append(v);
            } while (sc.symbol(QLatin1Char(',')));
            if (!ok || !sc.symbol(QLatin1Char(')'))) {
                ok = false;
                break;
            }
            rows.append(row);
        } while (sc.symbol(QLatin1Char(',')));
        if (!ok)
            errs.append(QStringLiteral("Zeile %1: Werte nicht lesbar").arg(line));
        sc.skipStatement();
    }
    if (ignoredStatements)
        *ignoredStatements = ignored;
    if (errors)
        *errors += errs;
    return rows;
}

namespace {

// A row to merge, by the files' column names
struct Incoming
{
    const TableSpec *spec;
    QVariantMap v;
    bool scaled = true; // numbers as the old program wrote them
};

QSet<QString> idsOf(const char *table)
{
    QSet<QString> ids;
    QSqlQuery q;
    if (q.exec(QStringLiteral("SELECT id FROM %1").arg(QLatin1String(table)))) {
        while (q.next())
            ids.insert(q.value(0).toString());
    }
    return ids;
}

bool isDeleted(const QVariantMap &v)
{
    return v.value(QStringLiteral("del")).toString() == QLatin1String("Y");
}

// The decimals of the kinds the coach added, as the file states them
QHash<QString, int> decimalsIn(const QString &text)
{
    QHash<QString, int> map;
    static const QRegularExpression mark(QLatin1Char('"') + Tables::decimalsMark() + QStringLiteral(" ([0-3]) ([^\"\\\\]+)\""));
    if (!text.contains(Tables::fileMark()))
        return map;
    for (auto it = mark.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        map.insert(m.captured(2), m.captured(1).toInt());
    }
    return map;
}

// From the old program's form to this one's:
//  - a framework plan's rows carry the macrocycle's plain id, here '#' + id
//  - ueb 101-107 are the complexes K1-K7, here -1..-7; 115 and 117 their
//    totals K1-5 and K1-7, which follow from them
//  - planned weight steps are te_ueb rows with spi "S", several per week
//    and exercise; here one row of planned_steps
//  - weights and the numbers of athlete_info are whole tenths or hundredths
// Files this program wrote before layout 3 (no mark) mix both: the rows
// saved here (user "local") are as stored, those once imported as they came.
QList<Incoming> convert(const QList<Row> &rows, bool marked, const QHash<QString, int> &fileDecimals,
                        Result &r)
{
    QList<Incoming> list;
    QSet<QString> athletes = idsOf("athletes"), mazs = idsOf("macrocycles");
    // One deleted here is still a MAZ: its rows are to be known as such,
    // also in a file that does not have the MAZ itself
    for (const Database::Deletion &d : Database::deletions(QStringLiteral("macrocycles")))
        mazs.insert(d.key.value(0));
    for (const Row &row : rows) {
        const TableSpec *spec = Tables::findFile(row.table);
        if (!spec) {
            ++r.ignoredStatements;
            continue;
        }
        if (row.values.size() != spec->fileColumns.size()) {
            r.errors.append(QStringLiteral("%1: %2 Werte statt %3")
                                .arg(row.table)
                                .arg(row.values.size())
                                .arg(spec->fileColumns.size()));
            continue;
        }
        Incoming in{spec, {}};
        for (int i = 0; i < spec->fileColumns.size(); ++i)
            in.v.insert(spec->fileColumns[i], row.values[i]);
        if (in.v.contains(QStringLiteral("art")) && !in.v.value(QStringLiteral("art")).isValid())
            in.v.insert(QStringLiteral("art"), 0);
        const QVariant user = in.v.value(QStringLiteral("user"));
        in.scaled = marked || !(user.toString() == QLatin1String("local") || (!user.isValid() && isDeleted(in.v)));
        if (spec->name == QLatin1String("athletes"))
            athletes.insert(in.v.value(QStringLiteral("spid")).toString());
        else if (spec->name == QLatin1String("macrocycles"))
            mazs.insert(in.v.value(QStringLiteral("id")).toString());
        list.append(in);
    }

    struct Plan
    {
        QVariantMap v;
        QMap<QPair<int, int>, QString> steps; // by tag and te: the weeks' and the weights' order
        QDateTime stamp;
    };
    QMap<QStringList, Plan> plans;
    QSet<QStringList> totals, complexes; // owner, week
    QList<Incoming> result;
    for (Incoming &in : list) {
        const QString &name = in.spec->name;
        const bool planned = name == QLatin1String("session_entries")
                             && in.v.value(QStringLiteral("spi")).toString() == QLatin1String("S");
        if (in.scaled && (planned || name == QLatin1String("weeks") || name == QLatin1String("week_targets"))) {
            const QString id = in.v.value(QStringLiteral("spid")).toString();
            if (mazs.contains(id) && !athletes.contains(id))
                in.v.insert(QStringLiteral("spid"), QString(QLatin1Char('#') + id));
        }
        const QStringList week{in.v.value(QStringLiteral("spid")).toString(), in.v.value(QStringLiteral("wodate")).toString()};
        if (planned) {
            // pos is the exercise too; a deletion may have no ueb
            QVariant exercise = in.v.value(QStringLiteral("ueb"));
            if (!exercise.isValid())
                exercise = in.v.value(QStringLiteral("pos"));
            Plan &p = plans[week + QStringList{exercise.toString()}];
            const QDateTime stamp = Database::stampTime(in.v.value(QStringLiteral("korrektur")).toString());
            if (p.v.isEmpty() || !p.stamp.isValid() || stamp > p.stamp) {
                p.stamp = stamp;
                p.v = {{QStringLiteral("spid"), week[0]}, {QStringLiteral("wodate"), week[1]},
                       {QStringLiteral("ueb"), exercise}, {QStringLiteral("korrektur"), in.v.value(QStringLiteral("korrektur"))},
                       {QStringLiteral("user"), in.v.value(QStringLiteral("user"))}};
            }
            if (!isDeleted(in.v))
                p.steps.insert({in.v.value(QStringLiteral("tag")).toInt(), in.v.value(QStringLiteral("te")).toInt()},
                               in.v.value(QStringLiteral("lststbem")).toString());
            continue;
        }
        if (name == QLatin1String("week_targets") && in.scaled) {
            const int ueb = in.v.value(QStringLiteral("ueb")).toInt();
            if (ueb >= 101 && ueb <= 107) {
                in.v.insert(QStringLiteral("ueb"), 100 - ueb);
                if (!isDeleted(in.v))
                    complexes.insert(week);
            } else if (ueb > 100) {
                if (!isDeleted(in.v) && in.v.value(QStringLiteral("wh")).toInt() > 0)
                    totals.insert(week);
                continue;
            }
        }
        if (name == QLatin1String("athlete_info") && in.scaled && in.v.value(QStringLiteral("info_zahl")).isValid()) {
            const QString kind = in.v.value(QStringLiteral("art")).toString();
            const int decimals = fileDecimals.contains(kind) ? fileDecimals.value(kind) : Tables::infoDecimals(kind);
            if (decimals > 0)
                in.v.insert(QStringLiteral("info_zahl"),
                            in.v.value(QStringLiteral("info_zahl")).toDouble() / std::pow(10.0, decimals));
        }
        // Steps this program once wrote with three digits of reps
        if (!in.scaled && (name == QLatin1String("planned_steps")
                           || (name == QLatin1String("session_entries") && in.v.value(QStringLiteral("art")).toInt() == 0))) {
            const QVariant steps = in.v.value(QStringLiteral("lststbem"));
            if (steps.isValid())
                in.v.insert(QStringLiteral("lststbem"), Steps::fromWholeKilos(steps.toString()));
        }
        result.append(in);
    }
    for (Plan &p : plans) {
        // The old program also keeps a row per weight without reps
        QList<Step> steps;
        for (const QString &text : std::as_const(p.steps)) {
            for (const Step &s : Steps::parse(text)) {
                if (s.reps > 0 && s.sets > 0)
                    steps.append(s);
            }
        }
        p.v.insert(QStringLiteral("del"), steps.isEmpty() ? QStringLiteral("Y") : QStringLiteral("N"));
        p.v.insert(QStringLiteral("lststbem"), Steps::format(steps));
        result.append({Tables::find(QStringLiteral("planned_steps")), p.v});
    }
    totals.subtract(complexes);
    if (!totals.isEmpty())
        r.notes.append(QStringLiteral("%1 Wochen haben nur die Summe K1-5 oder K1-7 ohne Werte je K1 bis K7; "
                                      "diese Summen wurden nicht übernommen.").arg(totals.size()));
    return result;
}

} // namespace

Result importText(const QString &text, bool ignoreTimestamps)
{
    Result r;
    const QList<Row> parsed = parse(text, &r.ignoredStatements, &r.errors);

    QSqlDatabase d = QSqlDatabase::database();
    d.transaction();
    QList<Incoming> rows = convert(parsed, text.contains(Tables::fileMark()), decimalsIn(text), r);
    // Athletes and MAZ first: whether their rows come in depends on them
    std::stable_partition(rows.begin(), rows.end(), [](const Incoming &row) {
        return row.spec->name == QLatin1String("athletes") || row.spec->name == QLatin1String("macrocycles");
    });

    // When a row was deleted here, by its key as the log has it; a table's
    // log is read once
    QHash<QString, QHash<QString, QDateTime>> logs;
    const auto deletedAt = [&logs](const QString &table, const QVariantList &key) {
        auto log = logs.find(table);
        if (log == logs.end()) {
            log = logs.insert(table, {});
            for (const Database::Deletion &d : Database::deletions(table))
                log->insert(d.key.join(QChar(0x1f)), d.stamp);
        }
        QStringList parts;
        for (const QVariant &k : key)
            parts.append(k.toString());
        return log->value(parts.join(QChar(0x1f)));
    };
    // An athlete or MAZ that was deleted here and did not come back with the
    // file. Rows of one would belong to nobody and be seen nowhere.
    QHash<QString, bool> gone;
    const auto parentGone = [&](const QString &table, const QString &id) {
        const QString k = table + QChar(0x1f) + id;
        if (const auto it = gone.constFind(k); it != gone.cend())
            return *it;
        QSqlQuery q(d);
        q.prepare(QStringLiteral("SELECT 1 FROM %1 WHERE id = ?").arg(table));
        q.addBindValue(id);
        const bool missing = execQuery(q, &r.errors) && !q.next() && deletedAt(table, {id}).isValid();
        gone.insert(k, missing);
        return missing;
    };
    const auto ownerGone = [&](const TableSpec &spec, const QVariantMap &v) {
        for (const QString &c : spec.fileColumns) {
            const QString column = spec.column(c);
            const QString id = v.value(c).toString();
            if (column == QLatin1String("owner") && id.startsWith(QLatin1Char('#'))) {
                if (parentGone(QStringLiteral("macrocycles"), id.mid(1)))
                    return true;
            } else if (column == QLatin1String("owner") || column == QLatin1String("athlete_id")) {
                if (parentGone(QStringLiteral("athletes"), id))
                    return true;
            } else if (column == QLatin1String("macrocycle_id")) {
                if (parentGone(QStringLiteral("macrocycles"), id))
                    return true;
            }
        }
        return false;
    };
    const auto cameIn = [&r](const QDateTime &stamp) {
        if (!stamp.isValid())
            r.undated = true;
        else if (!r.oldest.isValid() || stamp < r.oldest)
            r.oldest = stamp;
    };
    int stayDeleted = 0;
    for (const Incoming &row : std::as_const(rows)) {
        const TableSpec *spec = row.spec;
        QVariantMap v = row.v;

        TableCount &count = r.tables[spec->name];
        QStringList where;
        for (const QString &k : spec->keys())
            where.append(k + QStringLiteral(" = ?"));
        const QString whereSql = where.join(QStringLiteral(" AND "));
        QVariantList key;
        for (const QString &k : spec->fileKeys)
            key.append(v.value(k));

        QSqlQuery sel(d);
        sel.prepare(QStringLiteral("SELECT changed_at FROM %1 WHERE %2").arg(spec->name, whereSql));
        for (const QVariant &k : std::as_const(key))
            sel.addBindValue(k);
        if (!execQuery(sel, &r.errors))
            continue;
        const bool exists = sel.next();
        const QDateTime incoming = Database::stampTime(v.value(QStringLiteral("korrektur")).toString());
        if (incoming.isValid())
            v.insert(QStringLiteral("korrektur"), Database::stampText(incoming));
        // Same or newer local row: nothing to do (also makes re-imports
        // no-ops). A row without a readable stamp is older than any.
        const QDateTime local = exists ? Database::stampTime(sel.value(0).toString()) : QDateTime();
        if (exists && !ignoreTimestamps && (!incoming.isValid() || (local.isValid() && local >= incoming))) {
            ++count.skipped;
            continue;
        }

        if (isDeleted(v)) {
            if (exists) {
                if (Database::deleteRows(spec->name, whereSql, key, incoming)) {
                    ++count.removed;
                    cameIn(incoming);
                } else {
                    r.errors.append(Database::lastError());
                }
            } else {
                ++count.skipped;
            }
            continue;
        }

        // Deleted here since: the file is from before
        if (!exists && !ignoreTimestamps) {
            const QDateTime deleted = deletedAt(spec->name, key);
            if (deleted.isValid() && (!incoming.isValid() || deleted >= incoming)) {
                ++count.skipped;
                ++stayDeleted;
                continue;
            }
        }

        if (!exists && ownerGone(*spec, v)) {
            ++count.skipped;
            ++stayDeleted;
            continue;
        }

        const QStringList columns = spec->stored();
        QStringList marks;
        for (int i = 0; i < columns.size(); ++i)
            marks.append(QStringLiteral("?"));
        QSqlQuery ins(d);
        ins.prepare(QStringLiteral("INSERT OR REPLACE INTO %1 (%2) VALUES (%3)")
                        .arg(spec->name, columns.join(QStringLiteral(", ")), marks.join(QStringLiteral(", "))));
        for (const QString &c : spec->fileColumns) {
            const QString column = spec->column(c);
            if (!column.isEmpty())
                ins.addBindValue(spec->toStored(column, v.value(c), row.scaled));
        }
        if (execQuery(ins, &r.errors)) {
            cameIn(incoming);
            if (exists)
                ++count.updated;
            else
                ++count.added;
        }
    }
    if (stayDeleted > 0)
        r.notes.append((stayDeleted == 1 ? QStringLiteral("1 Eintrag der Datei wurde hier später gelöscht und bleibt gelöscht.")
                                         : QStringLiteral("%1 Einträge der Datei wurden hier später gelöscht und bleiben gelöscht.")
                                               .arg(stayDeleted))
                       + QStringLiteral("\n„Zeitstempel nicht berücksichtigen“ beim Import holt sie zurück."));
    r.ok = Database::commit();
    if (!r.ok)
        r.errors.append(Database::lastError());
    return r;
}

Result importFile(const QString &path, bool ignoreTimestamps)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        Result r;
        r.errors.append(QStringLiteral("Datei kann nicht gelesen werden: ") + f.errorString());
        return r;
    }
    return importText(decode(f.readAll()), ignoreTimestamps);
}

} // namespace BakImport
