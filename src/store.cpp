#include "store.h"

#include "bakexport.h"
#include "bakimport.h"
#include "calendarevents.h"
#include "competition.h"
#include "colorscheme.h"
#include "database.h"
#include "demo.h"
#include "development.h"
#include "exerciseweek.h"
#include "ket.h"
#include "planhistory.h"
#include "planning.h"
#include "printpreview.h"
#include "report.h"
#include "tmk.h"
#include "youth.h"
#include "weekreport.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPageLayout>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include <filesystem>

#include <algorithm>
#include <cmath>

namespace {

Variant toVariant(const QString &v)
{
    return v == QLatin1String("I") ? Variant::Actual : Variant::Plan;
}

QDate toDate(const QString &iso)
{
    return QDate::fromString(iso, Qt::ISODate);
}

QVariantMap statsMap(const Stats &s)
{
    return {
        {QStringLiteral("wh"), s.wh},
        {QStringLiteral("mhg"), s.mhg},
        {QStringLiteral("bw"), s.bw},
        {QStringLiteral("bwText"), Steps::kgText(s.bw)},
        {QStringLiteral("repsSets"), s.bwRepsSets()},
        {QStringLiteral("tonnage"), s.tonnage},
        {QStringLiteral("empty"), s.isEmpty()},
    };
}

QVariantList stepsToList(const QList<Step> &steps)
{
    QVariantList list;
    for (const Step &s : steps) {
        list.append(QVariantMap{{QStringLiteral("kg"), s.kg},
                                {QStringLiteral("reps"), s.reps},
                                {QStringLiteral("sets"), s.sets},
                                {QStringLiteral("failed"), s.failed}});
    }
    return list;
}

QList<Step> stepsFromList(const QVariantList &list)
{
    QList<Step> steps;
    for (const QVariant &v : list) {
        const QVariantMap m = v.toMap();
        Step s;
        s.kg = Steps::roundKg(m.value(QStringLiteral("kg")).toDouble());
        s.reps = m.value(QStringLiteral("reps")).toInt();
        s.sets = m.value(QStringLiteral("sets")).toInt();
        s.failed = m.value(QStringLiteral("failed")).toInt();
        // A step needs a weight and a number of reps; one set is the default.
        if (s.kg <= 0 || s.reps <= 0)
            continue;
        if (s.sets <= 0)
            s.sets = 1;
        steps.append(s);
    }
    return steps;
}

QVariantMap entryToMap(const Entry &e)
{
    const Stats st = e.stats();
    QString line;
    switch (e.kind) {
    case Entry::Weights:
        line = st.isEmpty() ? QString()
                            : QStringLiteral("%1  %2  %3  %4").arg(st.wh).arg(st.mhg).arg(Steps::kgText(st.bw)).arg(st.bwRepsSets());
        break;
    case Entry::ExerciseText:
        line = e.text;
        if (e.totalReps > 0)
            line += QStringLiteral("  (%1)").arg(e.totalReps);
        break;
    case Entry::FreeText:
        line = e.text;
        break;
    }
    return {
        {QStringLiteral("kind"), int(e.kind)},
        {QStringLiteral("exercise"), e.exercise},
        {QStringLiteral("name"), Catalog::name(e.exercise)},
        // The complex (1..7), 8 and 9 the general strength exercises, 0 none
        {QStringLiteral("group"), Catalog::find(e.exercise) ? Catalog::find(e.exercise)->group : 0},
        {QStringLiteral("steps"), stepsToList(e.steps)},
        {QStringLiteral("text"), e.text},
        {QStringLiteral("totalReps"), e.totalReps},
        {QStringLiteral("combination"), e.combination},
        {QStringLiteral("note"), e.note},
        {QStringLiteral("stats"), statsMap(st)},
        {QStringLiteral("line"), line},
    };
}

Entry entryFromMap(const QVariantMap &m)
{
    Entry e;
    e.kind = Entry::Kind(qBound(0, m.value(QStringLiteral("kind")).toInt(), 2));
    e.exercise = m.value(QStringLiteral("exercise")).toInt();
    e.steps = stepsFromList(m.value(QStringLiteral("steps")).toList());
    e.text = m.value(QStringLiteral("text")).toString().trimmed();
    e.text.remove(QLatin1Char('\n'));
    e.totalReps = m.value(QStringLiteral("totalReps")).toInt();
    e.combination = m.value(QStringLiteral("combination")).toInt();
    // A line's note; a free text line is a note itself
    e.note = m.value(QStringLiteral("note")).toString().simplified();
    if (e.kind == Entry::FreeText) {
        e.exercise = 0;
        e.note.clear();
    }
    if (e.kind == Entry::ExerciseText)
        e.text.remove(QLatin1Char(';'));
    return e;
}

bool entryIsBlank(const Entry &e)
{
    switch (e.kind) {
    case Entry::Weights:
        return e.exercise <= 0;
    case Entry::ExerciseText:
        return e.exercise <= 0 && e.text.isEmpty();
    case Entry::FreeText:
        return e.text.isEmpty();
    }
    return true;
}

QString sessionTitle(int day, int number)
{
    return QStringLiteral("%1 %2. TE").arg(Weeks::dayName(day)).arg(number);
}

QVariantMap sessionToMap(const Session &s, bool exists)
{
    QVariantList entries;
    for (const Entry &e : s.entries)
        entries.append(entryToMap(e));
    return {
        {QStringLiteral("day"), s.day},
        {QStringLiteral("number"), s.number},
        {QStringLiteral("from"), Times::text(s.from)},
        {QStringLiteral("to"), Times::text(s.to)},
        {QStringLiteral("note"), s.note},
        {QStringLiteral("entries"), entries},
        {QStringLiteral("exists"), exists},
        {QStringLiteral("title"), sessionTitle(s.day, s.number)},
    };
}

Session sessionFromMap(const QVariantMap &m)
{
    Session s;
    s.day = qBound(1, m.value(QStringLiteral("day")).toInt(), 7);
    s.number = qBound(1, m.value(QStringLiteral("number")).toInt(), 3);
    s.from = Times::parse(m.value(QStringLiteral("from")).toString());
    s.to = Times::parse(m.value(QStringLiteral("to")).toString());
    s.note = m.value(QStringLiteral("note")).toString();
    for (const QVariant &v : m.value(QStringLiteral("entries")).toList()) {
        const Entry e = entryFromMap(v.toMap());
        if (!entryIsBlank(e))
            s.entries.append(e);
    }
    return s;
}

// The time of a record keyed by date and time, from QML: empty for none,
// which is stored as midnight; invalid for unreadable text
QTime keyTime(const QString &text)
{
    return text.trimmed().isEmpty() ? QTime(0, 0) : Times::parse(text);
}

QSettings settings()
{
    return QSettings();
}

// A MAZ's phase: its name, and as IDA writes it over its calendar (GLP,
// ABP, LAP)
struct Phase {
    QString name;
    QString abbreviation;
};

// The MAZ's phase in the week of monday; none when the MAZ has no phase
// dates
Phase phaseOf(const Maz &z, const QDate &monday)
{
    if (z.peakPhase.isValid() && monday >= z.peakPhase)
        return {QStringLiteral("Leistungsausprägung"), QStringLiteral("LAP")};
    if (z.buildUp.isValid() && monday >= z.buildUp)
        return {QStringLiteral("Aufbauphase"), QStringLiteral("ABP")};
    if (z.buildUp.isValid() || z.peakPhase.isValid())
        return {QStringLiteral("Grundlagenphase"), QStringLiteral("GLP")};
    return {};
}

// The MAZ on its narrow band in the month: its Kurzbezeichnung; without
// one its name, a long one as the initials of its words (a number whole),
// which still reads over a single week
QString bandLabel(const Maz &z)
{
    if (!z.shortName.isEmpty() || z.name.size() <= 8)
        return z.shortName.isEmpty() ? z.name : z.shortName;
    QString label;
    const QStringList words = z.name.split(QRegularExpression(QStringLiteral("[\\s\\-–/]+")), Qt::SkipEmptyParts);
    for (const QString &word : words) {
        if (word.at(0).isDigit())
            label += QLatin1Char(' ') + word;
        else if (word.at(0).isLetter())
            label += word.at(0).toUpper();
    }
    label = label.trimmed();
    return label.isEmpty() ? z.name : label;
}

} // namespace

Store::Store(QObject *parent) : QObject(parent) {}

void Store::bump()
{
    ++m_dataVersion;
    m_jumpCache.clear();
    m_stepsCache.clear();
    emit dataChanged();
}

namespace {

const QStringList kAttributes = {
    QStringLiteral("Kader"), QStringLiteral("Verein"), QStringLiteral("BSP"),
    QStringLiteral("Bundeswehr"), QStringLiteral("Heimtrainer"), QStringLiteral("Landestrainer"),
    QStringLiteral("BSP-Trainer"), QStringLiteral("Bundestrainer")};

int ageOn(const QDate &born, const QDate &day)
{
    if (!born.isValid())
        return -1;
    int age = day.year() - born.year();
    if (QDate(day.year(), born.month(), qMin(born.day(), QDate(day.year(), born.month(), 1).daysInMonth())) > day)
        --age;
    return age;
}

} // namespace

QVariantList Store::athletes() const
{
    const QDate today = QDate::currentDate();
    QMap<QString, QList<Database::InfoRecord>> info;
    for (const Database::InfoRecord &r : Database::infoRecords(kAttributes))
        info[r.athleteId + QLatin1Char('\x1f') + r.art].append(r);

    QVariantList list;
    for (const Athlete &a : Database::athletes()) {
        QVariantMap attributes;
        for (const QString &art : kAttributes) {
            const Database::InfoRecord *r = Database::infoAt(info.value(a.id + QLatin1Char('\x1f') + art), today);
            attributes.insert(art, r ? r->text : QString());
        }
        const int age = ageOn(a.born, today);
        list.append(QVariantMap{
            {QStringLiteral("id"), a.id},
            {QStringLiteral("lastName"), a.lastName},
            {QStringLiteral("firstName"), a.firstName},
            {QStringLiteral("displayName"), a.displayName()},
            {QStringLiteral("sex"), int(a.sex)},
            {QStringLiteral("born"), Dates::text(a.born)},
            {QStringLiteral("age"), age},
            // AK: the age the athlete reaches this year
            {QStringLiteral("ageClass"), a.born.isValid() ? Youth::ageClass(a.born, today) : -1},
            // The training stage of this year's age class
            {QStringLiteral("etappe"), Tmk::etappe(Youth::ageClass(a.born, today)).code},
            {QStringLiteral("etappeText"), Tmk::etappeText(Youth::ageClass(a.born, today))},
            {QStringLiteral("address"), a.address},
            {QStringLiteral("phone"), a.phone},
            {QStringLiteral("attributes"), attributes},
        });
    }
    return list;
}

QVariantList Store::selectableAthletes() const
{
    const QString kader = filterKader();
    const int sex = filterSex();
    QVariantList list;
    for (const QVariant &v : athletes()) {
        const QVariantMap a = v.toMap();
        if (sex >= 0 && a.value(QStringLiteral("sex")).toInt() != sex)
            continue;
        if (!kader.isEmpty()
            && a.value(QStringLiteral("attributes")).toMap().value(QStringLiteral("Kader")).toString() != kader)
            continue;
        list.append(a);
    }
    return list;
}

QStringList Store::attributeNames() const
{
    return kAttributes;
}

QString Store::filterKader() const
{
    return QSettings().value(QStringLiteral("filter/kader")).toString();
}

void Store::setFilterKader(const QString &v)
{
    QSettings().setValue(QStringLiteral("filter/kader"), v);
    emit athletesChanged();
}

int Store::filterSex() const
{
    return QSettings().value(QStringLiteral("filter/sex"), -1).toInt();
}

void Store::setFilterSex(int v)
{
    QSettings().setValue(QStringLiteral("filter/sex"), qBound(-1, v, 1));
    emit athletesChanged();
}

namespace {

// The categories the old program came with
QVariantList defaultInfoCategories()
{
    auto c = [](const char *name, const char *code, const char *unit, int decimals, const char *agg) {
        return QVariantMap{{QStringLiteral("name"), QString::fromUtf8(name)},
                           {QStringLiteral("code"), QString::fromLatin1(code)},
                           {QStringLiteral("unit"), QString::fromUtf8(unit)},
                           {QStringLiteral("decimals"), decimals},
                           {QStringLiteral("aggregate"), QString::fromLatin1(agg)}};
    };
    return {c("Körpergewicht", "KG", "kg", 1, "MAX"), c("Körperhöhe", "KH", "cm", 0, "MAX"),
            c("Körperfett", "KF", "%", 1, "MIN"), c("Creatin", "CRE", "g", 0, "SUM"),
            c("Glutaplast", "GPL", "g", 0, "SUM"), c("Protiplast", "PPL", "g", 0, "SUM"),
            c("Regenaplast", "RPL", "g", 0, "SUM"), c("Energoplast", "EPL", "g", 0, "SUM"),
            c("Protipur", "PP", "g", 0, "SUM"), c("Omega 3", "OM3", "g", 0, "SUM"),
            c("CH alpha", "CHA", "g", 0, "SUM")};
}

// With more decimals when the number has them (imported ones can): the
// text goes back into the form's field and is what gets saved
QString formatNumber(double v, int decimals)
{
    const auto whole = [v](int d) {
        const double x = v * std::pow(10.0, d);
        return std::abs(x - std::round(x)) < 1e-6;
    };
    while (decimals < 3 && !whole(decimals))
        ++decimals;
    return QLocale(QLocale::German).toString(v, 'f', qBound(0, decimals, 3));
}

} // namespace

QVariantList Store::infoCategories() const
{
    const QVariant v = QSettings().value(QStringLiteral("info/categories"));
    const QVariantList list = v.toList();
    return list.isEmpty() ? defaultInfoCategories() : list;
}

void Store::setInfoCategories(const QVariantList &v)
{
    QVariantList clean;
    QStringList codes;
    for (const QVariant &item : v) {
        QVariantMap m = item.toMap();
        const QString code = m.value(QStringLiteral("code")).toString().trimmed().toUpper();
        const QString name = m.value(QStringLiteral("name")).toString().trimmed();
        // Codes must not collide with attribute names or each other
        if (code.isEmpty() || name.isEmpty() || codes.contains(code) || kAttributes.contains(code, Qt::CaseInsensitive))
            continue;
        codes.append(code);
        m.insert(QStringLiteral("code"), code);
        m.insert(QStringLiteral("name"), name);
        const QString agg = m.value(QStringLiteral("aggregate")).toString().toUpper();
        m.insert(QStringLiteral("aggregate"), agg == QLatin1String("MIN") || agg == QLatin1String("SUM") ? agg : QStringLiteral("MAX"));
        m.insert(QStringLiteral("decimals"), qBound(0, m.value(QStringLiteral("decimals")).toInt(), 3));
        clean.append(m);
    }
    QSettings().setValue(QStringLiteral("info/categories"), clean);
    emit settingsChanged();
}

QVariantList Store::dayInfo(const QString &athleteId, const QString &monday) const
{
    const QVariantList cats = infoCategories();
    QMap<QString, QVariantMap> byCode;
    QStringList codes;
    for (const QVariant &c : cats) {
        const QVariantMap m = c.toMap();
        byCode.insert(m.value(QStringLiteral("code")).toString(), m);
        codes.append(m.value(QStringLiteral("code")).toString());
    }
    const QDate from = QDate::fromString(monday, Qt::ISODate);
    QVariantList list;
    for (const Database::InfoRecord &r : Database::infoRecordsBetween(athleteId, codes, from, from.addDays(6))) {
        const QVariantMap c = byCode.value(r.art);
        list.append(QVariantMap{
            {QStringLiteral("date"), r.from.toString(Qt::ISODate)},
            {QStringLiteral("dateText"), Weeks::dayName(r.from.dayOfWeek()) + r.from.toString(QStringLiteral(", dd.MM."))},
            {QStringLiteral("time"), Times::optional(r.time)},
            {QStringLiteral("code"), r.art},
            {QStringLiteral("name"), c.value(QStringLiteral("name"))},
            {QStringLiteral("unit"), c.value(QStringLiteral("unit"))},
            {QStringLiteral("value"), r.number},
            {QStringLiteral("valueText"), formatNumber(r.number, c.value(QStringLiteral("decimals")).toInt())},
        });
    }
    return list;
}

QString Store::saveWeekInfo(const QString &athleteId, const QString &monday,
                            const QVariantList &rows)
{
    const QDate from = QDate::fromString(monday, Qt::ISODate);
    const QDate to = from.addDays(6);
    QStringList codes;
    for (const QVariant &c : infoCategories())
        codes.append(c.toMap().value(QStringLiteral("code")).toString());
    QList<Database::InfoRecord> records;
    for (int i = 0; i < rows.size(); ++i) {
        const QVariantMap row = rows.at(i).toMap();
        const QString value = row.value(QStringLiteral("value")).toString().trimmed();
        if (value.isEmpty())
            continue;
        const QString line = QStringLiteral("Zeile %1: ").arg(i + 1);
        Database::InfoRecord r;
        bool ok = false;
        r.number = QLocale(QLocale::German).toDouble(value, &ok);
        if (!ok)
            r.number = value.toDouble(&ok);
        if (!ok)
            return line + QStringLiteral("Bitte eine Zahl eingeben.");
        r.hasNumber = true;
        r.from = QDate::fromString(row.value(QStringLiteral("date")).toString(), Qt::ISODate);
        if (!r.from.isValid() || r.from < from || r.from > to)
            return line + QStringLiteral("Bitte einen Tag der Woche wählen.");
        r.art = row.value(QStringLiteral("code")).toString();
        if (!codes.contains(r.art))
            return line + QStringLiteral("Bitte eine Kategorie wählen.");
        const QString time = row.value(QStringLiteral("time")).toString();
        r.time = keyTime(time);
        if (!r.time.isValid())
            return line + QStringLiteral("Zeit ungültig: ") + time.trimmed();
        for (const Database::InfoRecord &other : std::as_const(records)) {
            if (other.art == r.art && other.from == r.from && other.time == r.time)
                return line + QStringLiteral("Dieselbe Kategorie steht schon für diesen Tag und diese Zeit da.");
        }
        records.append(r);
    }
    if (!Database::replaceInfoRecordsBetween(athleteId, codes, from, to, records))
        return QStringLiteral("Speichern fehlgeschlagen: ") + Database::lastError();
    bump();
    return QString();
}

QString Store::weekInfoSummary(const QString &athleteId, const QString &monday) const
{
    const QVariantList entries = dayInfo(athleteId, monday);
    QStringList parts;
    for (const QVariant &c : infoCategories()) {
        const QVariantMap cat = c.toMap();
        const QString code = cat.value(QStringLiteral("code")).toString();
        const QString agg = cat.value(QStringLiteral("aggregate")).toString();
        bool any = false;
        double v = 0;
        for (const QVariant &e : entries) {
            const QVariantMap m = e.toMap();
            if (m.value(QStringLiteral("code")).toString() != code)
                continue;
            const double x = m.value(QStringLiteral("value")).toDouble();
            if (!any)
                v = x;
            else if (agg == QLatin1String("SUM"))
                v += x;
            else if (agg == QLatin1String("MIN"))
                v = qMin(v, x);
            else
                v = qMax(v, x);
            any = true;
        }
        if (any) {
            parts.append(QStringLiteral("%1 %2 %3")
                             .arg(cat.value(QStringLiteral("name")).toString(),
                                  formatNumber(v, cat.value(QStringLiteral("decimals")).toInt()),
                                  cat.value(QStringLiteral("unit")).toString())
                             .trimmed());
        }
    }
    return parts.join(QStringLiteral("  ·  "));
}

QStringList Store::attributeValues(const QString &art) const
{
    return Database::infoValues(art);
}

bool Store::setAthleteAttributes(const QString &athleteId, const QVariantMap &values)
{
    bool ok = true;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (kAttributes.contains(it.key()))
            ok = Database::setAttribute(athleteId, it.key(), it.value().toString(), QDate::currentDate()) && ok;
    }
    emit athletesChanged();
    return ok;
}

QVariantList Store::attributeHistory(const QString &athleteId, const QString &art) const
{
    QVariantList list;
    for (const Database::InfoRecord &r : Database::infoRecords(athleteId, art)) {
        list.append(QVariantMap{
            {QStringLiteral("from"), Dates::text(r.from)},
            {QStringLiteral("to"), Dates::text(r.to)},
            {QStringLiteral("text"), r.text},
        });
    }
    return list;
}

QString Store::saveAttributeHistory(const QString &athleteId, const QString &art,
                                   const QVariantList &rows)
{
    QList<Database::InfoRecord> records;
    for (int i = 0; i < rows.size(); ++i) {
        const QVariantMap row = rows.at(i).toMap();
        const QString from = row.value(QStringLiteral("from")).toString().trimmed();
        const QString to = row.value(QStringLiteral("to")).toString().trimmed();
        Database::InfoRecord r;
        r.text = row.value(QStringLiteral("text")).toString().trimmed();
        if (from.isEmpty() && to.isEmpty() && r.text.isEmpty())
            continue;
        const QString line = QStringLiteral("Zeile %1: ").arg(i + 1);
        r.from = Dates::parse(from);
        r.to = Dates::parse(to);
        if (!r.from.isValid())
            return line + QStringLiteral("„von“ ist kein gültiges Datum.");
        if (!to.isEmpty() && !r.to.isValid())
            return line + QStringLiteral("„bis“ ist kein gültiges Datum.");
        if (r.to.isValid() && r.to < r.from)
            return line + QStringLiteral("„bis“ liegt vor „von“.");
        for (const Database::InfoRecord &other : std::as_const(records)) {
            if (other.from == r.from)
                return line + QStringLiteral("Ein anderer Eintrag beginnt am selben Tag.");
        }
        records.append(r);
    }
    if (!Database::replaceInfoRecords(athleteId, art, records))
        return QStringLiteral("Speichern fehlgeschlagen: ") + Database::lastError();
    emit athletesChanged();
    return QString();
}

QVariantList Store::catalog() const
{
    QVariantList list;
    for (const Exercise &e : Catalog::all()) {
        list.append(QVariantMap{
            {QStringLiteral("id"), e.id},
            {QStringLiteral("name"), e.name},
            {QStringLiteral("group"), e.group},
            {QStringLiteral("text"), e.input == Exercise::Text},
        });
    }
    return list;
}

QString Store::trainer() const
{
    return settings().value(QStringLiteral("report/trainer")).toString();
}

void Store::setTrainer(const QString &v)
{
    if (v == trainer())
        return;
    QSettings s;
    s.setValue(QStringLiteral("report/trainer"), v);
    emit settingsChanged();
}

QString Store::organisation() const
{
    return settings().value(QStringLiteral("report/organisation")).toString();
}

void Store::setOrganisation(const QString &v)
{
    if (v == organisation())
        return;
    QSettings s;
    s.setValue(QStringLiteral("report/organisation"), v);
    emit settingsChanged();
}

namespace {

const char *kPrintBool[] = {"weekNote", "weekNoteCentered", "figures", "tonnage", "sessionNoteCentered", "landscape"};
const char *kPrintInt[] = {"blankHeader", "blankPerSession", "blankAfterNote", "marginTop", "marginLeft",
                           "marginRight", "marginBottom"};
const char *kPrintReal[] = {"fontSmall", "fontNormal", "fontLarge"};
// The paper sizes offered, by the name stored and shown
const QList<std::pair<QString, QPageSize::PageSizeId>> kPapers = {
    {QStringLiteral("A4"), QPageSize::A4}, {QStringLiteral("A5"), QPageSize::A5}, {QStringLiteral("A3"), QPageSize::A3}};

WeekReport::Options readPrintOptions()
{
    QSettings s;
    s.beginGroup(QStringLiteral("print"));
    WeekReport::Options o;
    o.weekNote = s.value(QStringLiteral("weekNote"), o.weekNote).toBool();
    o.weekNoteCentered = s.value(QStringLiteral("weekNoteCentered"), o.weekNoteCentered).toBool();
    o.figures = s.value(QStringLiteral("figures"), o.figures).toBool();
    o.tonnage = s.value(QStringLiteral("tonnage"), o.tonnage).toBool();
    o.sessionNoteCentered = s.value(QStringLiteral("sessionNoteCentered"), o.sessionNoteCentered).toBool();
    o.landscape = s.value(QStringLiteral("landscape"), o.landscape).toBool();
    const QString paper = s.value(QStringLiteral("paper")).toString();
    for (const auto &[name, id] : kPapers) {
        if (name == paper)
            o.paper = id;
    }
    o.notation = s.value(QStringLiteral("notation")).toString() == QLatin1String("slash")
                     ? WeekReport::Options::Slash : WeekReport::Options::Fraction;
    o.blankHeader = qBound(0, s.value(QStringLiteral("blankHeader"), 0).toInt(), 20);
    o.blankPerSession = qBound(0, s.value(QStringLiteral("blankPerSession"), 0).toInt(), 20);
    o.blankAfterNote = qBound(0, s.value(QStringLiteral("blankAfterNote"), 0).toInt(), 40);
    o.fontSmall = qBound(5.0, s.value(QStringLiteral("fontSmall"), o.fontSmall).toDouble(), 24.0);
    o.fontNormal = qBound(6.0, s.value(QStringLiteral("fontNormal"), o.fontNormal).toDouble(), 28.0);
    o.fontLarge = qBound(6.0, s.value(QStringLiteral("fontLarge"), o.fontLarge).toDouble(), 36.0);
    o.marginTop = qBound(0, s.value(QStringLiteral("marginTop"), o.marginTop).toInt(), 80);
    o.marginLeft = qBound(0, s.value(QStringLiteral("marginLeft"), o.marginLeft).toInt(), 80);
    o.marginRight = qBound(0, s.value(QStringLiteral("marginRight"), o.marginRight).toInt(), 80);
    o.marginBottom = qBound(0, s.value(QStringLiteral("marginBottom"), o.marginBottom).toInt(), 80);
    o.logoPath = s.value(QStringLiteral("logoPath")).toString();
    const QColor c(s.value(QStringLiteral("sessionColor"), QStringLiteral("#ffffff")).toString());
    o.sessionColor = c.isValid() ? c : QColor(Qt::white);
    return o;
}

} // namespace

QVariantMap Store::printOptions() const
{
    const WeekReport::Options o = readPrintOptions();
    return {
        {QStringLiteral("weekNote"), o.weekNote},
        {QStringLiteral("weekNoteCentered"), o.weekNoteCentered},
        {QStringLiteral("figures"), o.figures},
        {QStringLiteral("tonnage"), o.tonnage},
        {QStringLiteral("sessionNoteCentered"), o.sessionNoteCentered},
        {QStringLiteral("landscape"), o.landscape},
        {QStringLiteral("paper"), std::find_if(kPapers.begin(), kPapers.end(), [&](const auto &p) {
                                      return p.second == o.paper;
                                  })->first},
        {QStringLiteral("notation"), o.notation == WeekReport::Options::Slash ? QStringLiteral("slash")
                                                                              : QStringLiteral("fraction")},
        {QStringLiteral("blankHeader"), o.blankHeader},
        {QStringLiteral("blankPerSession"), o.blankPerSession},
        {QStringLiteral("blankAfterNote"), o.blankAfterNote},
        {QStringLiteral("fontSmall"), o.fontSmall},
        {QStringLiteral("fontNormal"), o.fontNormal},
        {QStringLiteral("fontLarge"), o.fontLarge},
        {QStringLiteral("marginTop"), o.marginTop},
        {QStringLiteral("marginLeft"), o.marginLeft},
        {QStringLiteral("marginRight"), o.marginRight},
        {QStringLiteral("marginBottom"), o.marginBottom},
        {QStringLiteral("logoPath"), o.logoPath},
        {QStringLiteral("sessionColor"), o.sessionColor.name()},
    };
}

void Store::setPrintOptions(const QVariantMap &v)
{
    QSettings s;
    s.beginGroup(QStringLiteral("print"));
    for (const char *k : kPrintBool) {
        if (v.contains(QLatin1String(k)))
            s.setValue(QLatin1String(k), v.value(QLatin1String(k)).toBool());
    }
    for (const char *k : kPrintInt) {
        if (v.contains(QLatin1String(k)))
            s.setValue(QLatin1String(k), v.value(QLatin1String(k)).toInt());
    }
    for (const char *k : kPrintReal) {
        if (v.contains(QLatin1String(k)))
            s.setValue(QLatin1String(k), v.value(QLatin1String(k)).toDouble());
    }
    for (const char *k : {"notation", "logoPath", "sessionColor", "paper"}) {
        if (v.contains(QLatin1String(k)))
            s.setValue(QLatin1String(k), v.value(QLatin1String(k)).toString());
    }
    s.endGroup();
    emit settingsChanged();
}

namespace {

// The default start ("from") or end ("to") of the 1st to 3rd session of a
// day; invalid if none is set
QString timeKey(int number, const char *which)
{
    return QStringLiteral("times/%1/%2").arg(number).arg(QLatin1String(which));
}

QTime defaultTime(int number, const char *which)
{
    return QSettings().value(timeKey(number, which)).toTime();
}

void setDefaultTime(QSettings &s, int number, const char *which, const QTime &time)
{
    if (time.isValid())
        s.setValue(timeKey(number, which), time);
    else
        s.remove(timeKey(number, which));
}

} // namespace

QVariantList Store::sessionTimes() const
{
    QVariantList list;
    for (int n = 1; n <= 3; ++n) {
        list.append(QVariantMap{
            {QStringLiteral("from"), Times::text(defaultTime(n, "from"))},
            {QStringLiteral("to"), Times::text(defaultTime(n, "to"))},
        });
    }
    return list;
}

void Store::setSessionTimes(const QVariantList &v)
{
    QSettings s;
    for (int n = 1; n <= 3 && n <= v.size(); ++n) {
        const QVariantMap m = v.at(n - 1).toMap();
        setDefaultTime(s, n, "from", Times::parse(m.value(QStringLiteral("from")).toString()));
        setDefaultTime(s, n, "to", Times::parse(m.value(QStringLiteral("to")).toString()));
    }
    emit settingsChanged();
}

double Store::weightStep() const
{
    return Planning::weightStep();
}

void Store::setWeightStep(double v)
{
    QSettings().setValue(QStringLiteral("general/weightStep"), v == 1.0 ? 1.0 : 2.5);
    emit settingsChanged();
}

int Store::sessionsPerDay() const
{
    return qBound(1, QSettings().value(QStringLiteral("week/sessionsPerDay"), 2).toInt(), 3);
}

void Store::setSessionsPerDay(int n)
{
    n = qBound(1, n, 3);
    if (n == sessionsPerDay())
        return;
    QSettings().setValue(QStringLiteral("week/sessionsPerDay"), n);
    emit settingsChanged();
}

// The norms of the DM Nachwuchs as edited. "youth/dmNorms" held those of
// the DM Jugend, for weight classes there are no more: they are not read.
QVariantList Store::dmNorms() const
{
    const QVariant stored = QSettings().value(QStringLiteral("youth/dmNorms2026"));
    if (stored.isValid() && !stored.toList().isEmpty())
        return stored.toList();
    return defaultDmNorms();
}

QVariantList Store::defaultDmNorms() const
{
    QVariantList list;
    for (const Youth::Norm &n : Youth::defaultDmNorms())
        list.append(QVariantMap{{QStringLiteral("sex"), n.sex}, {QStringLiteral("ageClass"), n.ageClass},
                                {QStringLiteral("weightClass"), n.weightClass}, {QStringLiteral("total"), n.total}});
    return list;
}

void Store::setDmNorms(const QVariantList &norms)
{
    // An empty list goes back to the DGJ's
    QSettings settings;
    settings.remove(QStringLiteral("youth/dmNorms"));
    if (norms.isEmpty())
        settings.remove(QStringLiteral("youth/dmNorms2026"));
    else
        settings.setValue(QStringLiteral("youth/dmNorms2026"), norms);
    emit settingsChanged();
}

QVariantList Store::youthCompetitions() const
{
    QVariantList list;
    for (const Youth::Template &t : Youth::competitionTemplates())
        list.append(QVariantMap{{QStringLiteral("text"), t.name}, {QStringLiteral("type"), t.type},
                                {QStringLiteral("note"), t.when}});
    return list;
}

bool Store::showPreviousWeek() const
{
    return QSettings().value(QStringLiteral("week/showPrevious"), false).toBool();
}

void Store::setShowPreviousWeek(bool on)
{
    if (on == showPreviousWeek())
        return;
    QSettings().setValue(QStringLiteral("week/showPrevious"), on);
    emit settingsChanged();
}

double Store::stepWeight(double kg, int direction) const
{
    return Steps::nextWeight(kg, weightStep(), direction);
}

double Store::usualJump(const QString &athleteId, const QString &monday, int exercise) const
{
    const QDate to = toDate(monday);
    if (athleteId.isEmpty() || !to.isValid())
        return 5;
    const QString key = athleteId + QLatin1Char('|') + monday + QLatin1Char('|') + QString::number(exercise);
    if (const auto it = m_jumpCache.constFind(key); it != m_jumpCache.cend())
        return *it;
    const QDate from = to.addDays(-7 * 26);
    QList<QList<Step>> same;
    QList<QList<Step>> all;
    for (const Variant v : {Variant::Plan, Variant::Actual}) {
        for (const Database::WeightLine &l : Database::weightLines(athleteId, v, from, to)) {
            all.append(l.steps);
            if (l.exercise == exercise)
                same.append(l.steps);
        }
    }
    double jump = Steps::usualJump(same);
    if (jump == 0)
        jump = Steps::usualJump(all);
    if (jump <= 0)
        jump = 5;
    m_jumpCache.insert(key, jump);
    return jump;
}

QString Store::databasePath() const
{
    return QDir::toNativeSeparators(Database::path());
}

namespace {

const QString kProjectSuffix = QStringLiteral("trainingsplaner");
constexpr int kRecentProjects = 6;

// A path from QML: a plain path or a file: URL from a file dialog
QString localPath(const QString &file)
{
    const QString path = file.startsWith(QLatin1String("file:")) ? QUrl(file).toLocalFile() : file;
    return path.isEmpty() ? QString() : QFileInfo(path).absoluteFilePath();
}

bool sameFile(const QString &a, const QString &b)
{
    return QFileInfo(a).canonicalFilePath() == QFileInfo(b).canonicalFilePath()
           && !QFileInfo(a).canonicalFilePath().isEmpty();
}

// The same file, or the same place where no file is (yet)
bool samePlace(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    const auto place = [](const QString &p) { return QDir::cleanPath(QFileInfo(p).absoluteFilePath()); };
    return sameFile(a, b) || place(a).compare(place(b), cs) == 0;
}

QString shownName(const QString &path)
{
    return QFileInfo(path).completeBaseName();
}

// When each project was last exported as a whole, by its file
QDateTime lastFullExport(const QString &path)
{
    return QSettings().value(QStringLiteral("export/lastFull")).toMap().value(QFileInfo(path).absoluteFilePath()).toDateTime();
}

void setLastFullExport(const QString &path, const QDateTime &time)
{
    QSettings s;
    QVariantMap all = s.value(QStringLiteral("export/lastFull")).toMap();
    all.insert(QFileInfo(path).absoluteFilePath(), time);
    s.setValue(QStringLiteral("export/lastFull"), all);
}

} // namespace

QString Store::projectName() const
{
    return shownName(Database::path());
}

QString Store::projectFolder() const
{
    return QUrl::fromLocalFile(QFileInfo(Database::path()).absolutePath()).toString();
}

void Store::noteImport(const BakImport::Result &r)
{
    const QString path = Database::path();
    const QDateTime last = lastFullExport(path);
    if (r.undated)
        setLastFullExport(path, QDateTime());
    else if (last.isValid() && r.oldest.isValid() && r.oldest < last)
        setLastFullExport(path, r.oldest);
}

QVariantList Store::recentProjects() const
{
    QVariantList list;
    for (const QString &path : QSettings().value(QStringLiteral("project/recent")).toStringList()) {
        if (QFileInfo(path).isFile() && !sameFile(path, Database::path()))
            list.append(QVariantMap{{QStringLiteral("path"), QDir::toNativeSeparators(path)},
                                    {QStringLiteral("name"), shownName(path)}});
    }
    return list;
}

Store::Start Store::openStartProject(const QString &usual)
{
    Start s;
    const QString last = QSettings().value(QStringLiteral("project/last")).toString();
    if (!last.isEmpty() && !samePlace(last, usual)) {
        s.path = last;
        // Only a file that exists: opening would create an empty one
        if (Database::open(last, &s.reason, true)) {
            s.ok = true;
            return s;
        }
        s.missing = last;
    }
    s.path = usual;
    s.ok = Database::open(usual, &s.error);
    if (s.ok && s.missing.isEmpty())
        rememberProject(usual);
    return s;
}

void Store::keepProject()
{
    rememberProject(Database::path());
    emit projectChanged(); // the recent ones
}

void Store::rememberProject(const QString &path)
{
    const QString file = QFileInfo(path).absoluteFilePath();
    QSettings s;
    QStringList recent = s.value(QStringLiteral("project/recent")).toStringList();
    recent.removeIf([&](const QString &p) { return p == file || sameFile(p, file); });
    recent.prepend(file);
    s.setValue(QStringLiteral("project/recent"), recent.mid(0, kRecentProjects));
    s.setValue(QStringLiteral("project/last"), file);
}

QString Store::switchProject(const QString &path, bool existingOnly)
{
    const QString old = Database::path();
    Database::close();
    QString error;
    if (!Database::open(path, &error, existingOnly)) {
        Database::open(old);
        return QStringLiteral("„%1“ lässt sich nicht öffnen.\n\n%2")
            .arg(QDir::toNativeSeparators(path), error);
    }
    rememberProject(path);
    // Undo, the copied week and session belong to the other file
    m_undo.clear();
    m_redo.clear();
    m_clip.reset();
    m_sessionClip.reset();
    m_sessionClipLabel.clear();
    emit undoChanged();
    emit clipboardChanged();
    emit projectChanged();
    emit settingsChanged();
    emit athletesChanged();
    emit dataReplaced();
    bump();
    return {};
}

QString Store::newProject(const QString &file)
{
    QString path = localPath(file);
    if (path.isEmpty())
        return QStringLiteral("Kein Dateiname angegeben.");
    if (QFileInfo(path).suffix().isEmpty())
        path += QLatin1Char('.') + kProjectSuffix;
    if (QFileInfo::exists(path))
        return QStringLiteral("„%1“ gibt es schon. Ein neues Projekt braucht einen neuen Dateinamen; "
                              "ein gespeichertes Projekt öffnet „Öffnen…“.")
            .arg(QDir::toNativeSeparators(path));
    return switchProject(path, false);
}

QString Store::openProject(const QString &file)
{
    const QString path = localPath(file);
    if (path.isEmpty())
        return QStringLiteral("Kein Dateiname angegeben.");
    if (sameFile(path, Database::path()))
        return {};
    return switchProject(path, true);
}

QString Store::saveProjectAs(const QString &file)
{
    QString path = localPath(file);
    if (path.isEmpty())
        return QStringLiteral("Kein Dateiname angegeben.");
    if (QFileInfo(path).suffix().isEmpty())
        path += QLatin1Char('.') + kProjectSuffix;
    if (sameFile(path, Database::path()))
        return {};
    // The file dialog has asked before replacing a file. The old one goes
    // only once the copy is complete: on a full disk it would be lost.
    const QString part = path + QStringLiteral(".neu");
    QFile::remove(part); // left over from a crash
    QString error;
    if (!Database::copyTo(part, &error)) {
        QFile::remove(part);
        return QStringLiteral("Die Kopie „%1“ lässt sich nicht anlegen.\n\n%2")
            .arg(QDir::toNativeSeparators(path), error);
    }
    std::error_code failed;
    std::filesystem::rename(QFileInfo(part).filesystemFilePath(), QFileInfo(path).filesystemFilePath(), failed);
    if (failed) {
        QFile::remove(part);
        return QStringLiteral("„%1“ lässt sich nicht ersetzen.").arg(QDir::toNativeSeparators(path));
    }
    setLastFullExport(path, lastFullExport(Database::path())); // the copy has the same data
    return switchProject(path, true);
}

QString Store::clipboardLabel() const
{
    if (!m_clip)
        return QString();
    const Athlete a = Database::athlete(m_clip->athleteId);
    return QStringLiteral("%1, Woche %2 (%3)")
        .arg(a.displayName(), Weeks::label(m_clip->monday),
             m_clip->variant == Variant::Plan ? QStringLiteral("Plan") : QStringLiteral("Ist"));
}

Week Store::loadWeek(const QString &athleteId, const QString &monday, const QString &variant) const
{
    return Database::loadWeek(athleteId, toDate(monday), toVariant(variant));
}

QVariantMap Store::week(const QString &athleteId, const QString &monday,
                        const QString &variant) const
{
    const Week w = loadWeek(athleteId, monday, variant);
    QVariantList sessions;
    for (const Session &s : w.sessions)
        sessions.append(sessionToMap(s, true));

    const WeekSummary sum = w.summary();
    QVariantList groups;
    for (const GroupSummary &g : sum.groups) {
        QVariantList lines;
        for (const ExerciseSummary &ex : g.exercises) {
            // Fixed widths so the columns line up in a monospace font.
            lines.append(QStringLiteral("%1 %2 %3 %4 %5")
                             .arg(ex.exercise, 2)
                             .arg(ex.stats.wh, 3)
                             .arg(ex.stats.mhg, 3)
                             .arg(Steps::kgText(ex.stats.bw), 3)
                             .arg(ex.stats.bwRepsSets(), 5));
        }
        groups.append(QVariantMap{
            {QStringLiteral("title"), g.stats.wh > 0 ? QStringLiteral("K%1: %2").arg(g.group).arg(g.stats.wh)
                                                     : QStringLiteral("K%1:").arg(g.group)},
            {QStringLiteral("lines"), lines},
            {QStringLiteral("wh"), g.stats.wh},
        });
    }

    return {
        {QStringLiteral("monday"), monday},
        {QStringLiteral("label"), Weeks::label(w.monday)},
        {QStringLiteral("sessions"), sessions},
        {QStringLiteral("note"), w.note},
        {QStringLiteral("injured"), w.injured},
        {QStringLiteral("k17"), QStringLiteral("K1-7: ") + sum.groups1to7.summary()},
        {QStringLiteral("k15"), QStringLiteral("K1-5: ") + sum.groups1to5.summary()},
        {QStringLiteral("k17Stats"), statsMap(sum.groups1to7)},
        {QStringLiteral("groups"), groups},
        {QStringLiteral("empty"), w.sessions.isEmpty()},
    };
}

QVariantMap Store::session(const QString &athleteId, const QString &monday,
                           const QString &variant, int day, int number) const
{
    const Week w = loadWeek(athleteId, monday, variant);
    if (const Session *s = w.session(day, number))
        return sessionToMap(*s, true);
    Session s;
    s.day = day;
    s.number = number;
    // The times of another session with the same number this week, else the
    // default times from the settings.
    for (const Session &other : w.sessions) {
        if (other.number == number && other.from.isValid()) {
            s.from = other.from;
            s.to = other.to;
            break;
        }
    }
    if (!s.from.isValid() && number >= 1 && number <= 3) {
        s.from = defaultTime(number, "from");
        s.to = defaultTime(number, "to");
    }
    return sessionToMap(s, false);
}

QString Store::saveError() const
{
    return QStringLiteral("Speichern fehlgeschlagen; die Änderungen stehen noch hier. (%1)").arg(Database::lastError());
}

bool Store::saveSession(const QString &athleteId, const QString &monday, const QString &variant,
                        const QVariantMap &session)
{
    const Session s = sessionFromMap(session);
    // Nothing in it: no session, which the week would not show either. One
    // that was there goes, as with TE löschen.
    if (s.entries.isEmpty() && !s.from.isValid() && !s.to.isValid() && s.note.trimmed().isEmpty()) {
        if (!loadWeek(athleteId, monday, variant).session(s.day, s.number))
            return true;
        return removeSession(athleteId, monday, variant, s.day, s.number);
    }
    return changeWeek(sessionTitle(s.day, s.number) + QStringLiteral(" speichern"), athleteId, monday,
                      variant, [&] {
        return Database::saveSession(athleteId, toDate(monday), toVariant(variant), s);
    });
}

bool Store::removeSession(const QString &athleteId, const QString &monday,
                          const QString &variant, int day, int number)
{
    return changeWeek(sessionTitle(day, number) + QStringLiteral(" löschen"), athleteId, monday,
                      variant, [&] {
        return Database::removeSession(athleteId, toDate(monday), toVariant(variant), day, number);
    });
}

bool Store::moveSession(const QString &athleteId, const QString &monday, const QString &variant,
                        int fromDay, int fromNumber, int toDay, int toNumber, bool copy)
{
    if (toDay < 1 || toDay > 7 || toNumber < 1 || toNumber > 3
        || (fromDay == toDay && fromNumber == toNumber))
        return false;
    const Week w = loadWeek(athleteId, monday, variant);
    const Session *s = w.session(fromDay, fromNumber);
    if (!s || w.session(toDay, toNumber))
        return false;
    Session moved = *s;
    moved.day = toDay;
    moved.number = toNumber;
    const QString label = sessionTitle(fromDay, fromNumber)
                          + (copy ? QStringLiteral(" kopiert nach ") : QStringLiteral(" verschoben nach "))
                          + sessionTitle(toDay, toNumber);
    return changeWeek(label, athleteId, monday, variant, [&] {
        QList<QPair<int, int>> gone;
        if (!copy)
            gone.append({fromDay, fromNumber});
        return Database::changeSessions(athleteId, toDate(monday), toVariant(variant), {moved}, gone);
    });
}

void Store::copySession(const QString &athleteId, const QString &monday, const QString &variant,
                        int day, int number)
{
    const Week w = loadWeek(athleteId, monday, variant);
    const Session *s = w.session(day, number);
    if (!s)
        return;
    m_sessionClip = *s;
    m_sessionClipLabel = QStringLiteral("%1, Woche %2 (%3)")
                             .arg(sessionTitle(day, number), Weeks::label(toDate(monday)),
                                  toVariant(variant) == Variant::Plan ? QStringLiteral("Plan") : QStringLiteral("Ist"));
    emit clipboardChanged();
}

bool Store::pasteSession(const QString &athleteId, const QString &monday, const QString &variant,
                         int day, int number)
{
    if (!m_sessionClip || day < 1 || day > 7 || number < 1 || number > 3)
        return false;
    Session s = *m_sessionClip;
    s.day = day;
    s.number = number;
    return changeWeek(sessionTitle(day, number) + QStringLiteral(" einfügen"), athleteId, monday,
                      variant, [&] {
        return Database::saveSession(athleteId, toDate(monday), toVariant(variant), s);
    });
}

bool Store::planToActual(const QString &athleteId, const QString &monday, int day, int number)
{
    const Week plan = loadWeek(athleteId, monday, QStringLiteral("P"));
    const Session *s = plan.session(day, number);
    if (!s)
        return false;
    const Session copy = *s;
    return changeWeek(sessionTitle(day, number) + QStringLiteral(": Ist = Plan"), athleteId, monday,
                      QStringLiteral("I"), [&] {
        return Database::saveSession(athleteId, toDate(monday), Variant::Actual, copy);
    });
}

QVariantList Store::openSessions(const QString &athleteId, const QString &monday,
                                const QString &until) const
{
    const QDate first = toDate(monday);
    const QDate last = toDate(until);
    if (!first.isValid() || !last.isValid() || last < first)
        return {};
    const Week plan = loadWeek(athleteId, monday, QStringLiteral("P"));
    const Week actual = loadWeek(athleteId, monday, QStringLiteral("I"));
    QVariantList open;
    for (const Session &s : plan.sessions) {
        if (first.addDays(s.day - 1) > last || actual.session(s.day, s.number))
            continue;
        open.append(QVariantMap{{QStringLiteral("day"), s.day}, {QStringLiteral("number"), s.number}});
    }
    return open;
}

int Store::openToActual(const QString &athleteId, const QString &monday, const QString &until)
{
    const QVariantList open = openSessions(athleteId, monday, until);
    if (open.isEmpty())
        return 0;
    const Week plan = loadWeek(athleteId, monday, QStringLiteral("P"));
    int taken = 0;
    const QString label = open.size() == 1 ? QStringLiteral("1 Einheit: Ist = Plan")
                                           : QString::number(open.size()) + QStringLiteral(" Einheiten: Ist = Plan");
    changeWeek(label, athleteId, monday, QStringLiteral("I"), [&] {
        for (const QVariant &v : open) {
            const QVariantMap m = v.toMap();
            const Session *s = plan.session(m.value(QStringLiteral("day")).toInt(),
                                            m.value(QStringLiteral("number")).toInt());
            if (s && Database::saveSession(athleteId, toDate(monday), Variant::Actual, *s))
                ++taken;
        }
        return taken > 0;
    });
    return taken;
}

namespace {

bool sameSessions(const QList<Session> &a, const QList<Session> &b)
{
    if (a.size() != b.size())
        return false;
    for (qsizetype i = 0; i < a.size(); ++i) {
        if (sessionToMap(a.at(i), true) != sessionToMap(b.at(i), true))
            return false;
    }
    return true;
}

constexpr qsizetype kUndoLimit = 100;

} // namespace

bool Store::changeWeek(const QString &label, const QString &athleteId, const QString &monday,
                       const QString &variant, const std::function<bool()> &op)
{
    WeekChange c;
    c.label = label;
    c.athleteId = athleteId;
    c.monday = toDate(monday);
    c.variant = toVariant(variant);
    c.before = Database::loadWeek(athleteId, c.monday, c.variant).sessions;
    const bool ok = op();
    c.after = Database::loadWeek(athleteId, c.monday, c.variant).sessions;
    if (!sameSessions(c.before, c.after)) {
        m_undo.append(c);
        if (m_undo.size() > kUndoLimit)
            m_undo.removeFirst();
        m_redo.clear();
        emit undoChanged();
    }
    bump();
    return ok;
}

QVariantMap Store::restore(bool back)
{
    QList<WeekChange> &from = back ? m_undo : m_redo;
    if (from.isEmpty())
        return {};
    const WeekChange c = from.last();
    if (!Database::replaceSessions(c.athleteId, c.monday, c.variant, back ? c.before : c.after)) {
        emit undoFailed(Database::lastError());
        return {};
    }
    // Only now: the steps stay as they are while the week does
    from.removeLast();
    (back ? m_redo : m_undo).append(c);
    emit undoChanged();
    bump();
    return {
        {QStringLiteral("athleteId"), c.athleteId},
        {QStringLiteral("monday"), c.monday.toString(Qt::ISODate)},
        {QStringLiteral("variant"), c.variant == Variant::Plan ? QStringLiteral("P") : QStringLiteral("I")},
        {QStringLiteral("label"), c.label},
    };
}

QVariantMap Store::undo()
{
    return restore(true);
}

QVariantMap Store::redo()
{
    return restore(false);
}

QString Store::colorScheme() const
{
    return ColorScheme::saved();
}

bool Store::classicColors() const
{
    return ColorScheme::active() == QLatin1String("classic");
}

void Store::setColorScheme(const QString &scheme)
{
    if (scheme == colorScheme())
        return;
    ColorScheme::save(scheme);
    ColorScheme::apply(ColorScheme::saved());
    emit settingsChanged();
}

bool Store::firstStart() const
{
    return !QSettings().value(QStringLiteral("start/welcomed")).toBool() && Database::athletes().isEmpty();
}

void Store::finishFirstStart()
{
    QSettings().setValue(QStringLiteral("start/welcomed"), true);
    emit settingsChanged();
}

bool Store::hasDemoData() const
{
    const QStringList ids = QSettings().value(QStringLiteral("demo/athletes")).toStringList();
    for (const Athlete &a : Database::athletes()) {
        if (ids.contains(a.id))
            return true;
    }
    return false;
}

QString Store::createDemoData()
{
    const QStringList ids = Demo::create(QDate::currentDate());
    QSettings s;
    s.setValue(QStringLiteral("demo/athletes"),
               s.value(QStringLiteral("demo/athletes")).toStringList() + ids);
    emit athletesChanged();
    emit dataReplaced();
    bump();
    return ids.value(0);
}

void Store::removeDemoData()
{
    QSettings s;
    for (const QString &id : s.value(QStringLiteral("demo/athletes")).toStringList())
        removeAthlete(id);
    s.remove(QStringLiteral("demo/athletes"));
    // Their MAZ, once no athlete is left in it
    for (const Maz &z : Planning::mazList()) {
        if (Demo::isDemoMaz(z) && Planning::mazAthletes(z.id).isEmpty())
            Planning::removeMaz(z.id);
    }
    emit athletesChanged();
    emit dataReplaced();
}

QString Store::undoLabel() const
{
    return m_undo.isEmpty() ? QString() : m_undo.last().label;
}

QString Store::redoLabel() const
{
    return m_redo.isEmpty() ? QString() : m_redo.last().label;
}

// Forgets the changes of one athlete, or all changes
void Store::clearUndo(const QString &athleteId)
{
    const auto match = [&](const WeekChange &c) { return athleteId.isEmpty() || c.athleteId == athleteId; };
    const qsizetype n = m_undo.removeIf(match) + m_redo.removeIf(match);
    if (n > 0)
        emit undoChanged();
}

bool Store::saveWeekNote(const QString &athleteId, const QString &monday, const QString &variant,
                         const QString &note, bool injured)
{
    const Week w = loadWeek(athleteId, monday, variant);
    if (w.note == note && w.injured == injured)
        return true;
    return Database::saveWeekNote(athleteId, toDate(monday), toVariant(variant), note, injured);
}

void Store::copyWeek(const QString &athleteId, const QString &monday, const QString &variant)
{
    m_clip = Clip{athleteId, toDate(monday), toVariant(variant)};
    emit clipboardChanged();
}

int Store::pasteWeek(const QString &athleteId, const QString &monday, const QString &variant)
{
    if (!m_clip)
        return -1;
    int n = -1;
    changeWeek(QStringLiteral("Woche %1 einfügen").arg(Weeks::label(toDate(monday))), athleteId,
               monday, variant, [&] {
        n = Database::copyWeek(m_clip->athleteId, m_clip->monday, m_clip->variant, athleteId,
                               toDate(monday), toVariant(variant));
        return n >= 0;
    });
    return n;
}

QVariantMap Store::exerciseWeek(const QString &athleteId, const QString &monday,
                                const QString &variant, int exercise) const
{
    QVariantList rows;
    for (const ExerciseRow &r : ExerciseWeek::rows(loadWeek(athleteId, monday, variant), exercise)) {
        rows.append(QVariantMap{
            {QStringLiteral("origDay"), r.origDay},
            {QStringLiteral("origNumber"), r.origNumber},
            {QStringLiteral("origIndex"), r.origIndex},
            {QStringLiteral("day"), r.day},
            {QStringLiteral("number"), r.number},
            {QStringLiteral("steps"), stepsToList(r.steps)},
        });
    }
    return {
        {QStringLiteral("exercise"), exercise},
        {QStringLiteral("name"), Catalog::name(exercise)},
        {QStringLiteral("valid"), Catalog::isWeightExercise(exercise)},
        {QStringLiteral("rows"), rows},
    };
}

bool Store::saveExerciseWeek(const QString &athleteId, const QString &monday,
                             const QString &variant, int exercise, const QVariantList &rows)
{
    if (!Catalog::isWeightExercise(exercise))
        return false;
    QList<ExerciseRow> edited;
    for (const QVariant &v : rows) {
        const QVariantMap m = v.toMap();
        ExerciseRow r;
        r.origDay = m.value(QStringLiteral("origDay")).toInt();
        r.origNumber = m.value(QStringLiteral("origNumber")).toInt();
        r.origIndex = m.value(QStringLiteral("origIndex"), -1).toInt();
        r.day = qBound(1, m.value(QStringLiteral("day")).toInt(), 7);
        r.number = qBound(1, m.value(QStringLiteral("number")).toInt(), 3);
        r.steps = stepsFromList(m.value(QStringLiteral("steps")).toList());
        edited.append(r);
    }

    const QDate date = toDate(monday);
    const Variant v = toVariant(variant);
    return changeWeek(QStringLiteral("Übung %1 bearbeiten").arg(exercise), athleteId, monday, variant, [&] {
        Week w = Database::loadWeek(athleteId, date, v);
        // Together: half of a move stored would lose a line, and the rows
        // in the panel would no longer name the lines they came from
        QList<Session> save;
        QList<QPair<int, int>> gone;
        for (const auto &key : ExerciseWeek::apply(w, exercise, edited)) {
            const Session *s = w.session(key.first, key.second);
            if (!s)
                continue;
            // A session that lost its last line and has no note is gone.
            if (s->entries.isEmpty() && s->note.trimmed().isEmpty())
                gone.append({s->day, s->number});
            else
                save.append(*s);
        }
        return Database::changeSessions(athleteId, date, v, save, gone);
    });
}

namespace {

QString stepsText(const QList<Step> &steps)
{
    QStringList parts;
    for (const Step &s : steps)
        parts.append(QStringLiteral("%1/%2/%3").arg(Steps::kgText(s.kg)).arg(s.reps).arg(qMax(1, s.sets))
                     + (s.failed > 0 ? QStringLiteral("/%1").arg(s.failed) : QString()));
    return parts.join(QStringLiteral("  "));
}

} // namespace

QStringList Store::competitionTypes() const
{
    return Competitions::typeNames();
}

QVariantList Store::competitions(const QString &athleteId) const
{
    QVariantList list;
    for (const Competition &c : Competitions::forAthlete(athleteId)) {
        QVariantList sn, cj;
        for (int i = 0; i < 3; ++i) {
            sn.append(c.snatch[i]);
            cj.append(c.cleanJerk[i]);
        }
        list.append(QVariantMap{
            {QStringLiteral("athleteId"), c.athleteId},
            {QStringLiteral("date"), c.date.toString(Qt::ISODate)},
            {QStringLiteral("dateText"), Dates::text(c.date)},
            {QStringLiteral("time"), Times::optional(c.time)},
            {QStringLiteral("type"), c.type},
            {QStringLiteral("typeName"), Competitions::typeShortNames().value(c.type)},
            {QStringLiteral("name"), c.name},
            {QStringLiteral("place"), c.place},
            {QStringLiteral("bodyWeight"), c.bodyWeight},
            {QStringLiteral("snatch"), sn},
            {QStringLiteral("cleanJerk"), cj},
            {QStringLiteral("bestSnatch"), c.bestSnatch()},
            {QStringLiteral("bestCleanJerk"), c.bestCleanJerk()},
            {QStringLiteral("total"), c.total()},
            {QStringLiteral("note"), c.note},
        });
    }
    return list;
}

QString Store::saveCompetition(const QVariantMap &m, const QString &oldDate, const QString &oldTime)
{
    Competition c;
    c.athleteId = m.value(QStringLiteral("athleteId")).toString();
    c.date = Dates::parse(m.value(QStringLiteral("date")).toString());
    if (!c.date.isValid())
        c.date = QDate::fromString(m.value(QStringLiteral("date")).toString(), Qt::ISODate);
    if (c.athleteId.isEmpty())
        return QStringLiteral("Bitte einen Sportler wählen.");
    if (!c.date.isValid())
        return QStringLiteral("Datum ungültig.");
    c.time = keyTime(m.value(QStringLiteral("time")).toString());
    if (!c.time.isValid())
        return QStringLiteral("Zeit ungültig.");
    c.type = qBound(0, m.value(QStringLiteral("type")).toInt(), int(Competitions::typeNames().size()) - 1);
    c.name = m.value(QStringLiteral("name")).toString().trimmed();
    c.place = m.value(QStringLiteral("place")).toString().trimmed();
    // "63,4" or "63.4"
    const QString weight = m.value(QStringLiteral("bodyWeight")).toString().trimmed();
    bool readable = weight.isEmpty();
    if (!readable)
        c.bodyWeight = QString(weight).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&readable);
    if (!readable || !(c.bodyWeight >= 0 && c.bodyWeight < 500))
        return QStringLiteral("Körpergewicht ungültig: ") + weight;
    const QVariantList sn = m.value(QStringLiteral("snatch")).toList();
    const QVariantList cj = m.value(QStringLiteral("cleanJerk")).toList();
    for (int i = 0; i < 3; ++i) {
        c.snatch[i] = Steps::roundKg(qBound(-999.0, sn.value(i).toDouble(), 999.0));
        c.cleanJerk[i] = Steps::roundKg(qBound(-999.0, cj.value(i).toDouble(), 999.0));
    }
    c.note = m.value(QStringLiteral("note")).toString().trimmed();
    const QDate od = QDate::fromString(oldDate, Qt::ISODate);
    const QTime ot = keyTime(oldTime);
    const bool rekeyed = od.isValid() && (od != c.date || ot != c.time);
    // A competition is keyed by athlete, date and time: saving over
    // another one would replace it, results and all
    if (!od.isValid() || rekeyed) {
        for (const Competition &x : Competitions::forAthlete(c.athleteId)) {
            if (x.date == c.date && x.time == c.time)
                return QStringLiteral("Am %1 ist %2 schon ein Wettkampf eingetragen (%3). Bitte ein anderes Datum oder "
                                      "eine andere Zeit angeben oder jenen Wettkampf bearbeiten.")
                    .arg(Dates::text(c.date),
                         c.time == QTime(0, 0) ? QStringLiteral("ohne Zeit") : QStringLiteral("um %1").arg(Times::text(c.time)),
                         x.name.isEmpty() ? Competitions::typeShortNames().value(x.type) : x.name);
        }
    }
    // Saved under the new key before the old one goes, so a failure
    // loses nothing
    if (!Competitions::save(c))
        return QStringLiteral("Speichern fehlgeschlagen.");
    if (rekeyed)
        Competitions::remove(c.athleteId, od, ot);
    bump();
    return QString();
}

bool Store::removeCompetition(const QString &athleteId, const QString &date, const QString &time)
{
    const bool ok = Competitions::remove(athleteId, QDate::fromString(date, Qt::ISODate), keyTime(time));
    bump();
    return ok;
}

QVariantMap Store::competitionTrend(const QString &athleteId, int fromYear, int toYear, int period,
                                    const QVariantList &types, bool curve) const
{
    QList<Competition> list;
    for (const Competition &c : Competitions::between(athleteId, QDate(fromYear, 1, 1), QDate(toYear, 12, 31))) {
        for (const QVariant &t : types) {
            if (t.toInt() == c.type) {
                list.append(c);
                break;
            }
        }
    }
    QVariantList labels, total, snatch, cleanJerk, bodyWeight;
    const QList<Competitions::Point> points = Competitions::bestResults(list, period);
    for (const Competitions::Point &p : points) {
        labels.append(p.label);
        total.append(p.total > 0 ? QVariant(p.total) : QVariant());
        snatch.append(p.snatch > 0 ? QVariant(p.snatch) : QVariant());
        cleanJerk.append(p.cleanJerk > 0 ? QVariant(p.cleanJerk) : QVariant());
        bodyWeight.append(p.bodyWeight > 0 ? QVariant(qRound(p.bodyWeight * 10) / 10.0) : QVariant());
    }
    QVariantMap result;
    if (curve && period == 2 && !points.isEmpty()) {
        // Years as the time, two more ahead
        const int last = points.last().date.year();
        QList<int> years;
        for (const Competitions::Point &p : points)
            years.append(p.date.year());
        years << last + 1 << last + 2;
        auto fitOf = [&](auto value, const QString &what, QVariantList *line, QVariantList *lower,
                         QVariantList *upper, QString *text) {
            QList<double> t, y;
            for (const Competitions::Point &p : points) {
                const double v = value(p);
                if (v > 0) {
                    t.append(p.date.year());
                    y.append(v);
                }
            }
            const Development::Fit f = Development::gompertz(t, y);
            if (!f.ok) {
                *text = t.size() < 4 ? QStringLiteral("Für die Entwicklungskurve braucht es Werte aus mindestens vier "
                                                      "Jahren, hier sind es %1.").arg(t.size())
                                     : QStringLiteral("%1 lässt noch keine Entwicklungskurve erkennen.").arg(what);
                return false;
            }
            const int first = int(t.first());
            for (int year : std::as_const(years)) {
                if (year < first) {
                    line->append(QVariant());
                    lower->append(QVariant());
                    upper->append(QVariant());
                    continue;
                }
                const double v = Development::value(f, year);
                line->append(qRound(v * 10) / 10.0);
                lower->append(qRound((v - f.se) * 10) / 10.0);
                upper->append(qRound((v + f.se) * 10) / 10.0);
            }
            const QLocale de(QLocale::German);
            *text = QStringLiteral("Entwicklungskurve nach Sandau (2018) aus %1 Jahren, Standardfehler ±%2 kg; "
                                   "Prognose %3: %4 kg, %5: %6 kg")
                        .arg(t.size())
                        .arg(de.toString(f.se, 'f', 1))
                        .arg(last + 1)
                        .arg(de.toString(qRound(Development::value(f, last + 1) * 10) / 10.0, 'f', 1))
                        .arg(last + 2)
                        .arg(de.toString(qRound(Development::value(f, last + 2) * 10) / 10.0, 'f', 1));
            return true;
        };
        QVariantList line, lower, upper, bLine, bLower, bUpper;
        QString text, bText;
        const bool totalOk = fitOf([](const Competitions::Point &p) { return double(p.total); },
                                   QStringLiteral("Der Zweikampf"), &line, &lower, &upper, &text);
        const bool bodyOk = fitOf([](const Competitions::Point &p) { return p.bodyWeight; },
                                  QStringLiteral("Das Körpergewicht"), &bLine, &bLower, &bUpper, &bText);
        // The years ahead only with a curve to show in them
        if (totalOk || bodyOk) {
            for (int y = last + 1; y <= last + 2; ++y) {
                labels.append(QString::number(y));
                total.append(QVariant());
                snatch.append(QVariant());
                cleanJerk.append(QVariant());
                bodyWeight.append(QVariant());
            }
        }
        // The weight classes around the body weight and its curve, of the
        // age in the last forecast year
        const Athlete a = Database::athlete(athleteId);
        double lo = 1e9, hi = 0;
        for (const QVariant &v : bodyWeight + bLine) {
            if (v.isValid() && v.toDouble() > 0) {
                lo = qMin(lo, v.toDouble());
                hi = qMax(hi, v.toDouble());
            }
        }
        QVariantList limits;
        if (hi > 0) {
            const QList<int> all = Youth::weightClassLimits(int(a.sex), Youth::ageClass(a.born, QDate(last + 2, 12, 31)));
            for (int i = 0; i < all.size(); ++i) {
                // Those between, the one below and the one above
                const bool above = all[i] >= hi && (i == 0 || all[i - 1] < hi);
                const bool below = all[i] <= lo && (i + 1 == all.size() || all[i + 1] > lo);
                if ((all[i] > lo && all[i] < hi) || above || below)
                    limits.append(all[i]);
            }
        }
        result.insert(QStringLiteral("curve"), line);
        result.insert(QStringLiteral("curveLower"), lower);
        result.insert(QStringLiteral("curveUpper"), upper);
        result.insert(QStringLiteral("curveText"), text);
        result.insert(QStringLiteral("bodyCurve"), bLine);
        result.insert(QStringLiteral("bodyLower"), bLower);
        result.insert(QStringLiteral("bodyUpper"), bUpper);
        result.insert(QStringLiteral("bodyText"), bText);
        result.insert(QStringLiteral("classLimits"), limits);
    }
    // The reference totals for the age and body weight of the latest
    // competition with a body weight: the BVDG's KET 2026 for NK1 and PK, and the old program's
    // table of 2005 (reference_totals, its weight classes up to 2018)
    QVariantList norms;
    {
        int age = 0;
        double weight = 0;
        Sex sex = Sex::Male;
        QString basis;
        // The latest with a body weight: an upcoming one has none yet
        auto weighed = std::find_if(list.crbegin(), list.crend(), [](const Competition &c) { return c.bodyWeight > 0; });
        if (weighed != list.crend()) {
            const Competition &last = *weighed;
            const Athlete a = Database::athlete(athleteId);
            sex = a.sex;
            age = a.born.isValid() ? last.date.year() - a.born.year() : 0;
            weight = last.bodyWeight;
            if (age > 0 && weight > 0)
                basis = QStringLiteral("Alter %1 (Jahr des Wettkampfs minus Geburtsjahr), %2 kg Körpergewicht "
                                       "im letzten Wettkampf (%3)")
                            .arg(age)
                            .arg(QLocale(QLocale::German).toString(weight, 'f', 1),
                                 last.date.toString(QStringLiteral("dd.MM.yyyy")));
        }
        auto add = [&](const QString &key, const QString &name, int value, const QString &tip) {
            norms.append(QVariantMap{{QStringLiteral("key"), key},
                                     {QStringLiteral("name"), name},
                                     {QStringLiteral("value"), value},
                                     {QStringLiteral("tip"), tip}});
        };
        const QString cls = Youth::weightClassFor(int(sex), age, weight);
        for (Ket::Level level : {Ket::NK1, Ket::PK}) {
            const int value = Ket::norm(level, sex, age, weight);
            QString tip = QStringLiteral("Kader- und Entwicklungstabelle des BVDG, Normsystem 2026 (Stand 05.12.2025). ");
            if (basis.isEmpty())
                tip += QStringLiteral("Ohne Geburtsdatum oder Körpergewicht keine Norm.");
            else if (value == 0)
                tip += QStringLiteral("Nur für %1 bis %2 Jahre; ").arg(Ket::firstAge(level)).arg(Ket::lastAge(level)) + basis + QLatin1Char('.');
            else
                tip += QStringLiteral("Klasse %1 kg; ").arg(cls) + basis + QLatin1Char('.');
            if (value > 0 && cls.startsWith(QLatin1Char('+')) && age >= 18)
                tip += QStringLiteral(" Die KET gibt für %1 kg drei Werte (Ü1, Ü2); dies ist der erste.").arg(cls);
            add(level == Ket::NK1 ? QStringLiteral("nk1") : QStringLiteral("pk"), Ket::name(level), value, tip);
        }
        const int old = Competitions::norm(sex, age, weight);
        add(QStringLiteral("winwota"), QStringLiteral("WinWoTA 2005"), old,
            QStringLiteral("Normtabelle des alten Programms (IAT, 15.08.2005), Gewichtsklassen bis 2018. ")
                + (basis.isEmpty() ? QStringLiteral("Ohne Geburtsdatum oder Körpergewicht keine Norm.")
                   : old == 0      ? QStringLiteral("Keine Normtabelle geladen (Daten › Importieren aus WinWoTA).")
                                   : basis + QLatin1Char('.')));
    }
    result.insert(QStringLiteral("labels"), labels);
    result.insert(QStringLiteral("total"), total);
    result.insert(QStringLiteral("snatch"), snatch);
    result.insert(QStringLiteral("cleanJerk"), cleanJerk);
    result.insert(QStringLiteral("bodyWeight"), bodyWeight);
    result.insert(QStringLiteral("norms"), norms);
    return result;
}

QVariantMap Store::athleteListReport(const QVariantList &ids) const
{
    const QDate today = QDate::currentDate();
    Report::Document doc;
    doc.title = QStringLiteral("Sportlerliste");
    doc.note(QStringLiteral("Stand: %1. AK und Gewichtsklasse für %2; die Klasse nach dem letzten Körpergewicht im "
                            "Wettkampf, die Bestleistungen aus allen Wettkämpfen.")
                 .arg(Dates::text(today))
                 .arg(today.year()));
    QList<Report::Cells> rows;
    rows.append(Report::cells({QStringLiteral("Name"), QStringLiteral("geb."), QStringLiteral("AK"),
                               QStringLiteral("Kader"), QStringLiteral("Verein"), QStringLiteral("Klasse"),
                               QStringLiteral("Reißen"), QStringLiteral("Stoßen"), QStringLiteral("Zweikampf")}));
    QMap<QString, QVariantMap> byId;
    for (const QVariant &v : athletes()) {
        const QVariantMap a = v.toMap();
        byId.insert(a.value(QStringLiteral("id")).toString(), a);
    }
    for (const QVariant &idValue : ids) {
        const QString id = idValue.toString();
        if (!byId.contains(id))
            continue;
        const QVariantMap a = byId.value(id);
        const QVariantMap attributes = a.value(QStringLiteral("attributes")).toMap();
        const Athlete athlete = Database::athlete(id);
        const int ak = Youth::ageClass(athlete.born, today);
        double snatch = 0, cleanJerk = 0, total = 0;
        int totalYear = 0;
        double bodyWeight = 0;
        for (const Competition &c : Competitions::forAthlete(id)) { // newest first
            if (bodyWeight <= 0 && c.bodyWeight > 0 && c.date <= today)
                bodyWeight = c.bodyWeight;
            snatch = qMax(snatch, c.bestSnatch());
            cleanJerk = qMax(cleanJerk, c.bestCleanJerk());
            if (c.total() > total) {
                total = c.total();
                totalYear = c.date.year();
            }
        }
        auto kg = [](double v) { return v > 0 ? Steps::kgText(v) : QString(); };
        Report::Cells row = Report::cells({a.value(QStringLiteral("displayName")).toString(), Dates::text(athlete.born),
                                           ak > 0 ? QString::number(ak) : QString(),
                                           attributes.value(QStringLiteral("Kader")).toString(),
                                           attributes.value(QStringLiteral("Verein")).toString(),
                                           Youth::weightClassFor(int(athlete.sex), ak, bodyWeight), kg(snatch),
                                           kg(cleanJerk),
                                           total > 0 ? QStringLiteral("%1 (%2)").arg(Steps::kgText(total)).arg(totalYear) : QString()});
        row[0].bold = true;
        rows.append(row);
    }
    if (rows.size() == 1)
        doc.note(QStringLiteral("Keine Sportler."));
    else
        doc.table(rows);
    return Report::toVariant(doc);
}

QString Store::lastEntryWeek(const QString &athleteId, const QString &variant) const
{
    if (athleteId.isEmpty())
        return {};
    const QDate m = Database::lastSessionWeek(athleteId, variant == QLatin1String("I") ? Variant::Actual : Variant::Plan);
    return m.isValid() ? m.toString(Qt::ISODate) : QString();
}

QVariantMap Store::weekContext(const QString &athleteId, const QString &monday) const
{
    QVariantMap result;
    const QDate m = toDate(monday);
    if (athleteId.isEmpty() || !m.isValid())
        return result;

    // Last week: what was done, else what was planned
    const QDate prevMonday = m.addDays(-7);
    Week prev = Database::loadWeek(athleteId, prevMonday, Variant::Actual);
    WeekSummary prevSum = prev.summary();
    QString prevVariant = QStringLiteral("I");
    if (prevSum.groups1to7.isEmpty() && prevSum.perExercise.isEmpty()) {
        prev = Database::loadWeek(athleteId, prevMonday, Variant::Plan);
        prevSum = prev.summary();
        prevVariant = QStringLiteral("P");
    }
    QVariantMap prevPer;
    for (auto it = prevSum.perExercise.cbegin(); it != prevSum.perExercise.cend(); ++it)
        prevPer.insert(QString::number(it.key()), statsMap(it.value()));
    QVariantList prevGroups;
    for (const GroupSummary &g : prevSum.groups)
        prevGroups.append(statsMap(g.stats));
    result.insert(QStringLiteral("previous"), QVariantMap{
        {QStringLiteral("has"), !prevPer.isEmpty()},
        {QStringLiteral("label"), Weeks::label(prevMonday)},
        {QStringLiteral("variant"), prevVariant},
        {QStringLiteral("perExercise"), prevPer},
        {QStringLiteral("k17"), statsMap(prevSum.groups1to7)},
        {QStringLiteral("k15"), statsMap(prevSum.groups1to5)},
        {QStringLiteral("groups"), prevGroups},
    });

    // The ITP's targets: per exercise, and per complex (its own target, else
    // the sum of its exercises')
    QVariantMap targetPer;
    int groupWh[Catalog::summaryGroups] = {};
    double weighted = 0;
    int whSum = 0;
    double bwMax = 0;
    const QList<WeekTarget> targets = Planning::targets(athleteId, m, m);
    for (const WeekTarget &t : targets) {
        if (t.isEmpty())
            continue;
        targetPer.insert(QString::number(t.exercise), QVariantMap{
            {QStringLiteral("wh"), t.wh}, {QStringLiteral("mhg"), t.mhg}, {QStringLiteral("bw"), t.bw},
            {QStringLiteral("mhgText"), Steps::kgText(t.mhg)}, {QStringLiteral("bwText"), Steps::kgText(t.bw)},
            {QStringLiteral("repsSets"), t.bwReps > 0 ? QStringLiteral("%1/%2").arg(t.bwReps).arg(t.bwSets) : QString()}});
    }
    const QMap<int, int> complexReps = Planning::complexReps(targets).value(m);
    for (auto it = complexReps.cbegin(); it != complexReps.cend(); ++it)
        groupWh[it.key() - 1] = it.value();
    for (const WeekTarget &t : Planning::complexTargets(targets)) {
        if (t.wh > 0 && t.mhg > 0) {
            weighted += t.wh * t.mhg;
            whSum += t.wh;
        }
        bwMax = qMax(bwMax, t.bw);
    }
    QVariantList targetGroups;
    int k17 = 0;
    for (int g = 0; g < Catalog::summaryGroups; ++g) {
        targetGroups.append(groupWh[g]);
        k17 += groupWh[g];
    }
    result.insert(QStringLiteral("target"), QVariantMap{
        {QStringLiteral("has"), !targetPer.isEmpty()},
        {QStringLiteral("perExercise"), targetPer},
        {QStringLiteral("k17"), QVariantMap{{QStringLiteral("wh"), k17},
                                            {QStringLiteral("mhg"), whSum > 0 ? int(std::floor(weighted / whSum + 0.5)) : 0},
                                            {QStringLiteral("bw"), bwMax}}},
        {QStringLiteral("groups"), targetGroups},
    });

    // The MAZ around the week, its phase, and the ITP's load and position
    QVariantMap maz{{QStringLiteral("has"), false}};
    for (const Maz &z : Planning::mazForAthlete(athleteId)) {
        if (z.from.isValid() && z.to.isValid() && m >= z.from && m <= z.to) {
            const QString phase = phaseOf(z, m).name;
            maz = {{QStringLiteral("has"), true}, {QStringLiteral("name"), z.name},
                   {QStringLiteral("shortName"), z.shortName},
                   {QStringLiteral("week"), int(z.from.daysTo(m) / 7) + 1},
                   {QStringLiteral("weeks"), z.weeks()}, {QStringLiteral("phase"), phase},
                   {QStringLiteral("countdown"),
                    Planning::trainingWeek(z, Planning::mainCompetitionWeek(z, athleteId), m)}};
            break;
        }
    }
    result.insert(QStringLiteral("maz"), maz);
    // Lehrgänge and Diagnostik in the week
    QVariantList events;
    for (const CalendarEvents::Event &e : CalendarEvents::between(athleteId, m, m.addDays(6)))
        events.append(QVariantMap{{QStringLiteral("id"), e.id}, {QStringLiteral("kind"), e.kind},
                                  {QStringLiteral("text"), e.title + QStringLiteral(" (") + CalendarEvents::daysText(e)
                                                           + (e.place.isEmpty() ? QString() : QStringLiteral(", ") + e.place)
                                                           + QLatin1Char(')')}});
    result.insert(QStringLiteral("events"), events);
    int load = 0;
    QString position;
    for (const WeekMeta &w : Planning::meta(athleteId, m, m)) {
        load = w.load;
        position = w.position;
    }
    result.insert(QStringLiteral("load"), load);
    result.insert(QStringLiteral("loadText"), Planning::loadText(load));
    result.insert(QStringLiteral("position"), position);

    // The next competition from the week on (for a past week: the one in
    // or after it, so its own competition shows)
    QVariantMap next{{QStringLiteral("has"), false}};
    const QDate from = m;
    const QList<Competition> comps = Competitions::forAthlete(athleteId);
    for (auto it = comps.crbegin(); it != comps.crend(); ++it) {
        if (it->date >= from) {
            next = {{QStringLiteral("has"), true},
                    {QStringLiteral("name"), it->name.isEmpty() ? Competitions::typeShortNames().value(it->type) : it->name},
                    {QStringLiteral("date"), Dates::text(it->date)},
                    {QStringLiteral("days"), int(QDate::currentDate().daysTo(it->date))}};
            break;
        }
    }
    result.insert(QStringLiteral("next"), next);
    return result;
}

QVariantMap Store::month(const QString &athleteId, const QString &firstOfMonth, bool allAthletes) const
{
    QVariantMap result;
    const QDate first0 = toDate(firstOfMonth);
    if (!first0.isValid())
        return result;
    const QDate first(first0.year(), first0.month(), 1);
    const QDate last = first.addMonths(1).addDays(-1);
    const QDate today = QDate::currentDate();
    static const QStringList months = {QStringLiteral("Januar"), QStringLiteral("Februar"), QStringLiteral("März"),
                                       QStringLiteral("April"), QStringLiteral("Mai"), QStringLiteral("Juni"),
                                       QStringLiteral("Juli"), QStringLiteral("August"), QStringLiteral("September"),
                                       QStringLiteral("Oktober"), QStringLiteral("November"), QStringLiteral("Dezember")};
    const QString title = months.at(first.month() - 1) + QLatin1Char(' ') + QString::number(first.year());
    result.insert(QStringLiteral("title"), title);

    // Whose competitions: the athlete, or all athletes of the filter
    QList<QPair<QString, QString>> who; // id, name
    if (allAthletes) {
        for (const QVariant &v : selectableAthletes()) {
            const QVariantMap a = v.toMap();
            who.append({a.value(QStringLiteral("id")).toString(), a.value(QStringLiteral("displayName")).toString()});
        }
    } else if (!athleteId.isEmpty()) {
        who.append({athleteId, Database::athlete(athleteId).displayName()});
    }
    QMap<QDate, QVariantList> compsByDate;
    QList<QVariantMap> upcoming;
    for (const auto &[id, name] : std::as_const(who)) {
        const QDate born = Database::athlete(id).born;
        const QList<Competition> comps = Competitions::forAthlete(id);
        for (const Competition &c : comps) {
            const bool hasResult = c.bodyWeight > 0 || c.bestSnatch() > 0 || c.bestCleanJerk() > 0;
            QVariantMap m{{QStringLiteral("athleteId"), id}, {QStringLiteral("athlete"), name},
                          {QStringLiteral("date"), c.date.toString(Qt::ISODate)},
                          {QStringLiteral("dateText"), Dates::text(c.date)},
                          {QStringLiteral("time"), Times::optional(c.time)},
                          {QStringLiteral("type"), c.type},
                          {QStringLiteral("typeName"), Competitions::typeShortNames().value(c.type)},
                          {QStringLiteral("name"), c.name.isEmpty() ? Competitions::typeShortNames().value(c.type) : c.name},
                          {QStringLiteral("place"), c.place}, {QStringLiteral("hasResult"), hasResult},
                          {QStringLiteral("days"), int(today.daysTo(c.date))}};
            if (c.date >= today) {
                // For a DM: the norm (youthStatus says when there is one)
                const bool dm = c.type == 1 || c.name.contains(QStringLiteral("DM"));
                m.insert(QStringLiteral("norm"),
                         dm ? youthStatus(id, c.date.toString(Qt::ISODate))
                                  .value(QStringLiteral("dm")).toMap().value(QStringLiteral("text")).toString()
                            : QString());
                // Up to AK 17: another competition in the same week
                bool twoInWeek = false;
                if (born.isValid() && Youth::limitedToOnePerWeek(Youth::ageClass(born, c.date))) {
                    const QDate monday = Weeks::mondayOf(c.date);
                    for (const Competition &x : comps) {
                        if (!(x.date == c.date && x.time == c.time) && Weeks::mondayOf(x.date) == monday) {
                            twoInWeek = true;
                            break;
                        }
                    }
                }
                m.insert(QStringLiteral("warning"),
                         twoInWeek ? QStringLiteral("Zwei Wettkämpfe in KW %1 (bis AK 17 nur einer pro Woche)")
                                         .arg(c.date.weekNumber())
                                   : QString());
                upcoming.append(m);
            }
            compsByDate[c.date].append(m);
        }
    }
    // Lehrgänge and Diagnostik: on each of their days in the month, and
    // with the dates to come while not over
    QMap<QDate, QVariantList> eventsByDate;
    {
        const QDate gridFrom = Weeks::mondayOf(first), gridTo = Weeks::mondayOf(last).addDays(6);
        for (const auto &[id, name] : std::as_const(who)) {
            for (const CalendarEvents::Event &e : CalendarEvents::between(id, qMin(gridFrom, today), gridTo.addYears(1))) {
                const QString kindName = CalendarEvents::kindNames().value(e.kind - 1);
                QVariantMap m{{QStringLiteral("isEvent"), true}, {QStringLiteral("id"), e.id},
                              {QStringLiteral("athleteId"), id}, {QStringLiteral("athlete"), name},
                              {QStringLiteral("kind"), e.kind}, {QStringLiteral("kindName"), kindName},
                              {QStringLiteral("name"), e.title}, {QStringLiteral("place"), e.place},
                              {QStringLiteral("dateText"), CalendarEvents::daysText(e)},
                              {QStringLiteral("date"), e.first.toString(Qt::ISODate)},
                              {QStringLiteral("days"), int(today.daysTo(e.first))}};
                if (e.last >= today)
                    upcoming.append(m);
                for (QDate d = qMax(e.first, gridFrom); d <= e.last && d <= gridTo; d = d.addDays(1)) {
                    QVariantMap day = m;
                    day.insert(QStringLiteral("firstDay"), d == e.first);
                    eventsByDate[d].append(day);
                }
            }
        }
    }
    std::sort(upcoming.begin(), upcoming.end(), [](const QVariantMap &a, const QVariantMap &b) {
        return a.value(QStringLiteral("date")).toString() < b.value(QStringLiteral("date")).toString();
    });
    QVariantList upcomingList;
    for (int i = 0; i < upcoming.size() && i < 12; ++i)
        upcomingList.append(upcoming.at(i));
    result.insert(QStringLiteral("upcoming"), upcomingList);

    // The athlete's MAZ, for the phases
    QList<Maz> mazs;
    if (!allAthletes && !athleteId.isEmpty())
        mazs = Planning::mazForAthlete(athleteId);

    Report::Document doc;
    doc.title = title + (allAthletes ? QStringLiteral(" – alle Sportler")
                                     : (who.isEmpty() ? QString() : QStringLiteral(" – ") + who.first().second));
    QList<Report::Cells> rows;
    // The phase only for one athlete: everyone's MAZ differ
    QStringList head{QStringLiteral("KW")};
    if (!allAthletes)
        head.append(QStringLiteral("Phase"));
    head.append({QStringLiteral("Bel."), QStringLiteral("WH Plan/Ist"),
                 QStringLiteral("Mo"), QStringLiteral("Di"), QStringLiteral("Mi"), QStringLiteral("Do"),
                 QStringLiteral("Fr"), QStringLiteral("Sa"), QStringLiteral("So")});
    rows.append(Report::cells(head));

    QVariantList weeks;
    for (QDate monday = Weeks::mondayOf(first); monday <= last; monday = monday.addDays(7)) {
        QVariantMap w{{QStringLiteral("monday"), monday.toString(Qt::ISODate)},
                      {QStringLiteral("label"), QString::number(monday.weekNumber())}};
        Week plan, actual;
        if (!allAthletes && !athleteId.isEmpty()) {
            plan = Database::loadWeek(athleteId, monday, Variant::Plan);
            actual = Database::loadWeek(athleteId, monday, Variant::Actual);
        }
        const int whPlan = plan.summary().groups1to7.wh;
        const int whActual = actual.summary().groups1to7.wh;
        int load = 0;
        QString position;
        if (!allAthletes && !athleteId.isEmpty()) {
            for (const WeekMeta &m : Planning::meta(athleteId, monday, monday)) {
                load = m.load;
                position = m.position;
            }
        }
        Phase phase;
        int countdown = 0;
        // The MAZ the week lies in, as the band over the phases
        QVariantMap maz;
        for (const Maz &z : std::as_const(mazs)) {
            if (z.from.isValid() && z.to.isValid() && monday >= z.from && monday <= z.to) {
                maz = {{QStringLiteral("id"), z.id}, {QStringLiteral("name"), z.name},
                       {QStringLiteral("short"), bandLabel(z)},
                       {QStringLiteral("weeks"), Weeks::label(z.from) + QStringLiteral(" – ") + Weeks::label(z.to)}};
                phase = phaseOf(z, monday);
                countdown = Planning::trainingWeek(z, Planning::mainCompetitionWeek(z, athleteId), monday);
                break;
            }
        }
        w.insert(QStringLiteral("load"), Planning::loadText(load));
        w.insert(QStringLiteral("position"), position);
        w.insert(QStringLiteral("countdown"), countdown);
        w.insert(QStringLiteral("whPlan"), whPlan);
        w.insert(QStringLiteral("whActual"), whActual);
        w.insert(QStringLiteral("phase"), phase.name);
        w.insert(QStringLiteral("phaseShort"), phase.abbreviation);
        w.insert(QStringLiteral("maz"), maz);

        QStringList lead{QString::number(monday.weekNumber())};
        if (!allAthletes)
            lead.append(phase.abbreviation);
        lead.append({Planning::loadText(load),
                     (whPlan > 0 ? QString::number(whPlan) : QStringLiteral("–"))
                         + QStringLiteral(" / ")
                         + (whActual > 0 ? QString::number(whActual) : QStringLiteral("–"))});
        Report::Cells row = Report::cells(lead);
        QVariantList days;
        for (int d = 1; d <= 7; ++d) {
            const QDate date = monday.addDays(d - 1);
            QVariantList sessions;
            QStringList printed;
            for (int n = 1; n <= 3; ++n) {
                const Session *p = plan.session(d, n);
                const Session *a = actual.session(d, n);
                if (!p && !a)
                    continue;
                // K1-7 only, as the week's figure, so the days add up to it
                auto whOf = [](const Session *s) {
                    int wh = 0;
                    for (const Entry &e : s->entries) {
                        const Exercise *ex = e.kind == Entry::Weights ? Catalog::find(e.exercise) : nullptr;
                        if (ex && ex->group >= 1 && ex->group <= Catalog::summaryGroups)
                            wh += e.stats().wh;
                    }
                    return wh;
                };
                QString state;
                if (a)
                // K1-7 only, as the week's figure, so the days add up to it
                    state = p ? QStringLiteral("done") : QStringLiteral("free");
                else
                    state = date < today ? QStringLiteral("open") : QStringLiteral("planned");
                const int wh = whOf(a ? a : p);
                // Its reps per complex K1..K7, for the coloured bar
                QVariantList groups;
                {
                    QList<int> perGroup(Catalog::summaryGroups, 0);
                    for (const Entry &e : (a ? a : p)->entries) {
                        const Exercise *ex = e.kind == Entry::Weights ? Catalog::find(e.exercise) : nullptr;
                        if (ex && ex->group >= 1 && ex->group <= Catalog::summaryGroups)
                            perGroup[ex->group - 1] += e.stats().wh;
                    }
                    for (int g : std::as_const(perGroup))
                        groups.append(g);
                }
                sessions.append(QVariantMap{{QStringLiteral("number"), n}, {QStringLiteral("state"), state},
                                            {QStringLiteral("wh"), wh}, {QStringLiteral("groups"), groups}});
                const QString mark = state == QLatin1String("done") ? QStringLiteral("●")
                                     : state == QLatin1String("free") ? QStringLiteral("◆")
                                     : state == QLatin1String("open") ? QStringLiteral("offen") : QStringLiteral("○");
                printed.append(mark + QLatin1Char(' ') + QString::number(wh));
            }
            const QVariantList events = eventsByDate.value(date);
            for (const QVariant &v : events) {
                const QVariantMap m = v.toMap();
                if (m.value(QStringLiteral("firstDay")).toBool())
                    printed.append(QStringLiteral("▭ ") + m.value(QStringLiteral("name")).toString()
                                   + (allAthletes ? QStringLiteral(" (") + m.value(QStringLiteral("athlete")).toString() + QLatin1Char(')') : QString()));
            }
            const QVariantList comps = compsByDate.value(date);
            for (const QVariant &c : comps) {
                const QVariantMap m = c.toMap();
                printed.append(QStringLiteral("★ ") + m.value(QStringLiteral("name")).toString()
                               + (allAthletes ? QStringLiteral(" (") + m.value(QStringLiteral("athlete")).toString() + QLatin1Char(')') : QString()));
            }
            days.append(QVariantMap{{QStringLiteral("date"), date.toString(Qt::ISODate)},
                                    {QStringLiteral("day"), date.day()},
                                    {QStringLiteral("inMonth"), date.month() == first.month()},
                                    {QStringLiteral("today"), date == today},
                                    {QStringLiteral("sessions"), sessions},
                                    {QStringLiteral("competitions"), comps},
                                    {QStringLiteral("events"), events}});
            Report::Cell cell;
            cell.text = QString::number(date.day()) + (printed.isEmpty() ? QString() : QStringLiteral(": ") + printed.join(QStringLiteral(" · ")));
            cell.muted = date.month() != first.month();
            row.append(cell);
        }
        w.insert(QStringLiteral("days"), days);
        weeks.append(w);
        rows.append(row);
    }
    result.insert(QStringLiteral("weeks"), weeks);
    doc.table(rows);
    if (!allAthletes)
        doc.note(QStringLiteral("● Ist nach Plan   ◆ Ist ohne Plan   ○ geplant   offen: geplant, ohne Ist   ★ Wettkampf"));
    result.insert(QStringLiteral("report"), Report::toVariant(doc));
    return result;
}

QVariantMap Store::youthStatus(const QString &athleteId, const QString &date) const
{
    QDate at = Dates::parse(date);
    if (!at.isValid())
        at = QDate::fromString(date, Qt::ISODate);
    const Athlete a = Database::athlete(athleteId);
    if (athleteId.isEmpty() || !at.isValid() || a.id.isEmpty())
        return {};
    const int sex = int(a.sex);
    const int ak = Youth::ageClass(a.born, at);

    // The weight class: the MAZ's around the date, else the last body weight
    QString weightClass;
    int mazLimit = 0;
    for (const Maz &z : Planning::mazForAthlete(athleteId)) {
        if (z.from.isValid() && z.to.isValid() && at >= z.from && at <= z.to.addDays(6)) {
            for (const MazAthlete &m : Planning::mazAthletes(z.id))
                if (m.athleteId == athleteId && m.weightClass > 0)
                    mazLimit = m.weightClass;
        }
    }
    weightClass = Youth::weightClassFromLimit(sex, mazLimit);
    const QList<Competition> comps = Competitions::forAthlete(athleteId); // newest first
    // (the last one up to the date, else the first one after it)
    double bodyWeight = 0;
    for (int pass = 0; pass < 2 && bodyWeight <= 0; ++pass) {
        for (const Competition &c : comps) {
            if ((pass == 1 || c.date <= at) && c.bodyWeight > 0) {
                bodyWeight = c.bodyWeight;
                if (pass == 0)
                    break;
            }
        }
    }
    if (weightClass.isEmpty())
        weightClass = Youth::weightClassFor(sex, bodyWeight);

    // DM Nachwuchs: the norm of the class (AK 16-17) or of the body weight
    // (AK 14-15, else the MAZ's class limit), against the best total since
    // 1 January
    const bool applies = Youth::dmAge(ak);
    QVariantMap dm{{QStringLiteral("applies"), applies}};
    const int group = Youth::normGroup(ak);
    const QString row = group == 16 ? weightClass : Youth::normRow(sex, ak, bodyWeight > 0 ? bodyWeight : mazLimit);
    int norm = 0;
    if (applies && !row.isEmpty()) {
        for (const QVariant &v : dmNorms()) {
            const QVariantMap n = v.toMap();
            if (n.value(QStringLiteral("sex")).toInt() == sex && n.value(QStringLiteral("ageClass")).toInt() == group
                && n.value(QStringLiteral("weightClass")).toString() == row)
                norm = n.value(QStringLiteral("total")).toInt();
        }
    }
    double best = 0;
    QDate bestDate;
    for (const Competition &c : comps) {
        if (c.date.year() == at.year() && c.date <= at && c.total() > best) {
            best = c.total();
            bestDate = c.date;
        }
    }
    const bool reached = norm > 0 && best >= norm;
    QString text;
    if (norm > 0) {
        // "-65 kg"; for AK 14-15 "AK 15 bis 46 kg", "AK 15 über 102 kg"
        const QString where = group == 16 ? row + QStringLiteral(" kg")
                              : row.startsWith(QLatin1Char('+'))
                                  ? QStringLiteral("AK %1 über %2 kg").arg(ak).arg(row.mid(1))
                                  : QStringLiteral("AK %1 bis %2 kg").arg(ak).arg(row);
        text = QStringLiteral("Norm DM Nachwuchs %1: %2 kg").arg(where).arg(norm);
        if (reached)
            text += QStringLiteral(" – erfüllt (%1 kg, %2)").arg(Steps::kgText(best)).arg(Dates::text(bestDate));
        else if (best > 0)
            text += QStringLiteral(" – noch %1 kg (bisher %2 kg)").arg(Steps::kgText(norm - best)).arg(Steps::kgText(best));
        else
            text += QStringLiteral(" – in %1 noch kein Zweikampf").arg(at.year());
    }
    dm.insert(QStringLiteral("norm"), norm);
    dm.insert(QStringLiteral("best"), best);
    dm.insert(QStringLiteral("bestDate"), bestDate.isValid() ? Dates::text(bestDate) : QString());
    dm.insert(QStringLiteral("reached"), reached);
    dm.insert(QStringLiteral("text"), text);
    return {{QStringLiteral("ageClass"), ak}, {QStringLiteral("youth"), Youth::limitedToOnePerWeek(ak)},
            {QStringLiteral("weightClass"), weightClass}, {QStringLiteral("dm"), dm}};
}

QString Store::weekConflict(const QString &athleteId, const QString &date, const QString &oldDate,
                            const QString &oldTime) const
{
    QDate at = Dates::parse(date);
    if (!at.isValid())
        at = QDate::fromString(date, Qt::ISODate);
    const QDate old = QDate::fromString(oldDate, Qt::ISODate);
    const QTime oldAt = keyTime(oldTime);
    const Athlete a = Database::athlete(athleteId);
    if (!at.isValid() || a.id.isEmpty() || !Youth::limitedToOnePerWeek(Youth::ageClass(a.born, at)))
        return QString();
    const QDate monday = Weeks::mondayOf(at);
    for (const Competition &c : Competitions::forAthlete(athleteId)) {
        // Only the competition being moved is left out; another on the
        // same day counts too
        if (c.date == old && c.time == oldAt)
            continue;
        if (Weeks::mondayOf(c.date) == monday)
            return QStringLiteral("In dieser Woche ist schon ein Wettkampf: %1 am %2. Für Schüler und Jugend "
                                  "(bis AK 17) ist nur einer pro Woche erlaubt.")
                .arg(c.name.isEmpty() ? Competitions::typeShortNames().value(c.type) : c.name, Dates::text(c.date));
    }
    return QString();
}

QStringList Store::eventKinds() const
{
    return CalendarEvents::kindNames();
}

QString Store::saveEvent(const QVariantMap &m)
{
    CalendarEvents::Event e;
    e.id = m.value(QStringLiteral("id")).toString();
    e.athleteId = m.value(QStringLiteral("athleteId")).toString();
    if (e.athleteId.isEmpty())
        return QStringLiteral("Bitte einen Sportler wählen.");
    e.kind = m.value(QStringLiteral("kind")).toInt() == CalendarEvents::Diagnostik ? CalendarEvents::Diagnostik
                                                                                  : CalendarEvents::Lehrgang;
    e.first = Dates::parse(m.value(QStringLiteral("from")).toString());
    if (!e.first.isValid())
        return QStringLiteral("Datum „von“ ungültig.");
    const QString to = m.value(QStringLiteral("to")).toString().trimmed();
    e.last = to.isEmpty() || e.kind == CalendarEvents::Diagnostik ? e.first : Dates::parse(to);
    if (!e.last.isValid())
        return QStringLiteral("Datum „bis“ ungültig.");
    if (e.last < e.first)
        return QStringLiteral("„bis“ liegt vor „von“.");
    if (e.first.daysTo(e.last) > 90)
        return QStringLiteral("Ein Lehrgang dauert höchstens 90 Tage.");
    e.title = m.value(QStringLiteral("title")).toString().simplified();
    if (e.title.isEmpty())
        e.title = CalendarEvents::kindNames().value(e.kind - 1);
    e.place = m.value(QStringLiteral("place")).toString();
    e.note = m.value(QStringLiteral("note")).toString().trimmed();
    if (CalendarEvents::save(e).isEmpty())
        return QStringLiteral("Speichern fehlgeschlagen.");
    bump();
    return QString();
}

bool Store::removeEvent(const QString &id)
{
    const bool ok = CalendarEvents::remove(id);
    if (ok)
        bump();
    return ok;
}

QVariantMap Store::event(const QString &id) const
{
    const CalendarEvents::Event e = CalendarEvents::find(id);
    if (e.id.isEmpty())
        return {};
    return {{QStringLiteral("id"), e.id}, {QStringLiteral("athleteId"), e.athleteId},
            {QStringLiteral("kind"), e.kind}, {QStringLiteral("from"), Dates::text(e.first)},
            {QStringLiteral("to"), e.last != e.first ? Dates::text(e.last) : QString()},
            {QStringLiteral("title"), e.title}, {QStringLiteral("place"), e.place}, {QStringLiteral("note"), e.note}};
}

QString Store::saveCompetitionDate(const QString &athleteId, const QString &date, int type, const QString &name,
                                   const QString &place, const QString &oldDate, const QString &oldTime)
{
    if (athleteId.isEmpty())
        return QStringLiteral("Bitte einen Sportler wählen.");
    QDate d = Dates::parse(date);
    if (!d.isValid())
        d = QDate::fromString(date, Qt::ISODate);
    if (!d.isValid())
        return QStringLiteral("Datum ungültig.");
    Competition c;
    c.athleteId = athleteId;
    const QDate od = QDate::fromString(oldDate, Qt::ISODate);
    const QTime ot = keyTime(oldTime);
    const QList<Competition> all = Competitions::forAthlete(athleteId);
    if (od.isValid()) {
        for (const Competition &x : all) {
            if (x.date == od && x.time == ot) {
                c = x;
                break;
            }
        }
    }
    const bool moved = od.isValid() && od != d;
    // A competition is keyed by athlete, date and time: saving over
    // another one would replace it, results and all
    for (const Competition &x : all) {
        if (x.date == d && x.time == c.time && !(x.date == od && x.time == ot))
            return QStringLiteral("Am %1 ist schon ein Wettkampf eingetragen (%2). Bitte einen anderen Tag "
                                  "wählen oder den Wettkampf unter Wettkämpfe bearbeiten.")
                .arg(Dates::text(d), x.name.isEmpty() ? Competitions::typeShortNames().value(x.type) : x.name);
    }
    c.date = d;
    c.type = qBound(0, type, int(Competitions::typeNames().size()) - 1);
    c.name = name.trimmed();
    c.place = place.trimmed();
    // Saved under the new date before the old one goes, so a failure
    // loses nothing
    if (!Competitions::save(c))
        return QStringLiteral("Speichern fehlgeschlagen.");
    if (moved) {
        Competitions::remove(athleteId, od, ot);
        emit competitionMoved(athleteId, od.toString(Qt::ISODate), Times::optional(ot), d.toString(Qt::ISODate));
    }
    bump();
    return QString();
}

QVariantList Store::recentTexts(const QString &athleteId, int kind, int exercise) const
{
    QVariantList list;
    QSet<QString> seen;
    const int k = kind == Entry::FreeText ? Entry::FreeText : Entry::ExerciseText;
    for (const QString &content : Database::recentContents(athleteId, k, k == Entry::FreeText ? -1 : exercise, 80)) {
        const Entry e = Entry::decode(k, exercise, content, 0);
        const QString text = e.text.trimmed();
        if (text.isEmpty() || seen.contains(text))
            continue;
        seen.insert(text);
        list.append(QVariantMap{{QStringLiteral("text"), text}, {QStringLiteral("totalReps"), e.totalReps}});
        if (list.size() >= 40)
            break;
    }
    return list;
}

QVariantList Store::recentSteps(const QString &athleteId, int exercise) const
{
    const QString key = athleteId + QLatin1Char('|') + QString::number(exercise);
    if (const auto it = m_stepsCache.constFind(key); it != m_stepsCache.cend())
        return *it;
    QVariantList list;
    QSet<QString> seen;
    for (const QString &content : Database::recentContents(athleteId, Entry::Weights, exercise, 60)) {
        QList<Step> steps = Steps::parse(content);
        QVariantList stepList;
        for (Step &st : steps) {
            st.sets = qMax(1, st.sets);
            st.failed = 0;
            stepList.append(QVariantMap{{QStringLiteral("kg"), st.kg}, {QStringLiteral("reps"), st.reps},
                                        {QStringLiteral("sets"), st.sets}, {QStringLiteral("failed"), 0}});
        }
        const QString text = stepsText(steps);
        if (steps.isEmpty() || seen.contains(text))
            continue;
        seen.insert(text);
        list.append(QVariantMap{{QStringLiteral("text"), text}, {QStringLiteral("steps"), stepList}});
        if (list.size() >= 12)
            break;
    }
    m_stepsCache.insert(key, list);
    return list;
}

QVariantList Store::exerciseHistory(const QString &athleteId, const QString &monday,
                                    const QString &variant, int exercise, int weeks) const
{
    const QDate to = toDate(monday);
    const QDate from = to.addDays(-7 * (qMax(1, weeks) - 1));
    QList<Database::ExerciseUse> uses = Database::exerciseUses(athleteId, toVariant(variant), exercise, from, to);
    QVariantList list;
    for (auto it = uses.crbegin(); it != uses.crend(); ++it) {
        const Stats st = Steps::compute(it->steps);
        list.append(QVariantMap{
            {QStringLiteral("week"), Weeks::label(it->monday)},
            {QStringLiteral("monday"), it->monday.toString(Qt::ISODate)},
            {QStringLiteral("day"), Weeks::dayName(it->day) + QStringLiteral(" (%1. TE)").arg(it->number)},
            {QStringLiteral("date"), Dates::text(it->monday.addDays(it->day - 1))},
            {QStringLiteral("bw"), st.bw},
            {QStringLiteral("bwText"), Steps::kgText(st.bw)},
            {QStringLiteral("mhg"), st.mhg},
            {QStringLiteral("wh"), st.wh},
            {QStringLiteral("repsSets"), st.bwRepsSets()},
            {QStringLiteral("steps"), stepsText(it->steps)},
        });
    }
    return list;
}

QVariantMap Store::exerciseTrend(const QString &athleteId, const QString &monday, const QString &variant,
                                 int exercise, int weeks) const
{
    const int n = qBound(1, weeks, 260);
    const QDate to = toDate(monday);
    const QDate from = to.addDays(-7 * (n - 1));
    QMap<QDate, QList<Step>> perWeek;
    for (const Database::ExerciseUse &u : Database::exerciseUses(athleteId, toVariant(variant), exercise, from, to))
        perWeek[u.monday] += u.steps;
    QVariantList labels, wh, mhg, bw;
    for (int i = 0; i < n; ++i) {
        const QDate m = from.addDays(7 * i);
        const Stats st = Steps::compute(perWeek.value(m));
        labels.append(Weeks::label(m));
        wh.append(st.wh);
        // No training that week: no point on the intensity lines
        mhg.append(st.wh > 0 ? QVariant(st.mhg) : QVariant());
        bw.append(st.wh > 0 ? QVariant(st.bw) : QVariant());
    }
    return {{QStringLiteral("labels"), labels}, {QStringLiteral("wh"), wh},
            {QStringLiteral("mhg"), mhg}, {QStringLiteral("bw"), bw}};
}

QVariantMap Store::stats(const QVariantList &steps) const
{
    return statsMap(Steps::compute(stepsFromList(steps)));
}

QVariantMap Store::weekStats(const QString &athleteId, const QString &monday,
                             const QString &variant, int day, int number,
                             const QVariantList &entries) const
{
    Week w = loadWeek(athleteId, monday, variant);
    Session edited;
    edited.day = day;
    edited.number = number;
    for (const QVariant &v : entries)
        edited.entries.append(entryFromMap(v.toMap()));
    bool replaced = false;
    for (Session &s : w.sessions) {
        if (s.day == day && s.number == number) {
            s = edited;
            replaced = true;
        }
    }
    if (!replaced)
        w.sessions.append(edited);

    QVariantMap result;
    const WeekSummary sum = w.summary();
    for (auto it = sum.perExercise.cbegin(); it != sum.perExercise.cend(); ++it)
        result.insert(QString::number(it.key()), statsMap(it.value()));
    return result;
}

QString Store::saveAthlete(const QVariantMap &m)
{
    Athlete a;
    a.id = m.value(QStringLiteral("id")).toString();
    a.lastName = m.value(QStringLiteral("lastName")).toString().trimmed();
    a.firstName = m.value(QStringLiteral("firstName")).toString().trimmed();
    a.sex = sexFromInt(m.value(QStringLiteral("sex")).toInt());
    a.born = Dates::parse(m.value(QStringLiteral("born")).toString());
    a.address = m.value(QStringLiteral("address")).toString();
    a.phone = m.value(QStringLiteral("phone")).toString();
    if (a.lastName.isEmpty())
        return QString();
    const QString id = Database::saveAthlete(a);
    emit athletesChanged();
    return id;
}

bool Store::removeAthlete(const QString &athleteId)
{
    const bool ok = Database::removeAthlete(athleteId);
    clearUndo(athleteId);
    PlanHistory::instance().clear(athleteId);
    if (m_clip && m_clip->athleteId == athleteId) {
        m_clip.reset();
        emit clipboardChanged();
    }
    emit athletesChanged();
    bump();
    return ok;
}

int Store::sessionCount(const QString &athleteId) const
{
    return Database::sessionCount(athleteId);
}

QString Store::today() const
{
    return QDate::currentDate().toString(Qt::ISODate);
}

QString Store::mondayOf(const QString &date) const
{
    return Weeks::mondayOf(toDate(date)).toString(Qt::ISODate);
}

QString Store::addWeeks(const QString &monday, int weeks) const
{
    return toDate(monday).addDays(7 * weeks).toString(Qt::ISODate);
}

QString Store::weekLabel(const QString &monday) const
{
    return Weeks::label(toDate(monday));
}

QString Store::weekFromLabel(const QString &label) const
{
    const QDate d = Weeks::fromLabel(label);
    return d.isValid() ? d.toString(Qt::ISODate) : QString();
}

QString Store::weekRange(const QString &monday) const
{
    const QDate d = toDate(monday);
    return d.toString(QStringLiteral("dd.MM.")) + QStringLiteral(" – ")
           + d.addDays(6).toString(QStringLiteral("dd.MM.yyyy"));
}

QString Store::dayName(int day) const
{
    return Weeks::dayName(day);
}

QString Store::dayDate(const QString &monday, int day) const
{
    return toDate(monday).addDays(day - 1).toString(QStringLiteral("dd.MM."));
}

QString Store::formatDate(const QString &isoDate) const
{
    return Dates::text(toDate(isoDate));
}

QString Store::parseDate(const QString &text) const
{
    const QDate d = Dates::parse(text);
    return d.isValid() ? d.toString(Qt::ISODate) : QString();
}

QString Store::exerciseName(int id) const
{
    return Catalog::name(id);
}

QVariant Store::exerciseInfo(int id) const
{
    const Exercise *e = Catalog::find(id);
    if (!e)
        return QVariant::fromValue(nullptr);
    return QVariantMap{{QStringLiteral("id"), e->id}, {QStringLiteral("name"), e->name},
                       {QStringLiteral("group"), e->group},
                       {QStringLiteral("text"), e->input == Exercise::Text}};
}

QString Store::exportBak(const QUrl &file, const QString &mode, const QString &sinceDate,
                         const QString &sinceTime, const QString &athleteId, const QString &fromWeek,
                         const QString &toWeek)
{
    BakExport::Filter f;
    if (mode == QLatin1String("since")) {
        const QDate d = Dates::parse(sinceDate);
        QTime t = Times::parse(sinceTime);
        if (!d.isValid())
            return QStringLiteral("Datum ungültig: ") + sinceDate;
        if (!t.isValid())
            t = QTime(0, 0);
        f.mode = BakExport::Filter::ChangedSince;
        f.since = QDateTime(d, t);
    } else if (mode == QLatin1String("athlete")) {
        f.mode = BakExport::Filter::AthleteWeeks;
        f.athleteId = athleteId;
        f.fromMonday = Weeks::fromLabel(fromWeek);
        f.toMonday = Weeks::fromLabel(toWeek);
        if (athleteId.isEmpty() || !f.fromMonday.isValid() || !f.toMonday.isValid())
            return QStringLiteral("Bitte Sportler und Wochen angeben.");
        if (f.toMonday < f.fromMonday)
            std::swap(f.fromMonday, f.toMonday);
    }
    // From before reading: what changes meanwhile belongs to the next one
    const QDateTime started = Database::now();
    const BakExport::Result r = BakExport::exportFile(file.toLocalFile(), f);
    if (r.ok) {
        // Only an export up to which nothing is missing: all data, or the
        // changes from the one before on. Without one before, nobody knows
        // what the changes since some day leave out.
        const QDateTime last = lastFullExport(Database::path());
        if (f.mode == BakExport::Filter::All
            || (f.mode == BakExport::Filter::ChangedSince && last.isValid() && f.since <= last))
            setLastFullExport(Database::path(), started);
    }
    return r.summary();
}

QUrl Store::suggestedExportUrl() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QUrl::fromLocalFile(QDir(dir).filePath(
        QStringLiteral("trainingsplaner_%1.bak").arg(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")))));
}

QString Store::lastExport() const
{
    const QDateTime t = lastFullExport(Database::path());
    return t.isValid() ? t.toString(QStringLiteral("dd.MM.yyyy HH:mm")) : QString();
}

QString Store::importBak(const QUrl &file, bool ignoreTimestamps)
{
    const BakImport::Result r = BakImport::importFile(file.toLocalFile(), ignoreTimestamps);
    noteImport(r);
    clearUndo();
    emit athletesChanged();
    emit dataReplaced();
    bump();
    QString text = r.summary();
    if (!r.ok && r.errors.isEmpty())
        text += QStringLiteral("\nImport fehlgeschlagen.");
    return text;
}

bool Store::printImage(const QImage &image, const QString &title)
{
    if (image.isNull())
        return false;
    QPrinter printer(QPrinter::HighResolution);
    printer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4),
                                      image.width() > image.height() ? QPageLayout::Landscape : QPageLayout::Portrait,
                                      QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter));
    printer.setDocName(title);
    return PrintPreview::show(&printer, title, [&image, &title](QPrinter *device) {
        QPainter p(device);
        const QRect page(0, 0, device->width(), device->height());
        p.setFont(QFont(QStringLiteral("Inter"), 12, QFont::Bold));
        const int titleH = p.fontMetrics().height() * 2;
        p.drawText(QRect(0, 0, page.width(), titleH), Qt::AlignLeft | Qt::AlignVCenter, title);
        const QSize fitted = image.size().scaled(page.width(), page.height() - titleH, Qt::KeepAspectRatio);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(QRect(0, titleH, fitted.width(), fitted.height()), image);
    });
}

namespace {

// Trainer, organisation, athlete, and the week's load from the ITP
WeekReport::Header printHeader(const Store &store, const QString &athleteId, const QDate &monday)
{
    WeekReport::Header h{store.trainer(), store.organisation(), Database::athlete(athleteId).fullName()};
    for (const WeekMeta &w : Planning::meta(athleteId, monday, monday))
        h.load = w.load;
    return h;
}

} // namespace

bool Store::printWeek(const QString &athleteId, const QString &monday, const QString &variant)
{
    const WeekReport::Options options = readPrintOptions();
    QPrinter printer(QPrinter::HighResolution);
    printer.setPageLayout(options.pageLayout());
    const Athlete a = Database::athlete(athleteId);
    const QString title = QStringLiteral("Wochenplan %1 %2").arg(a.fullName(), weekLabel(monday));
    printer.setDocName(title);
    const Week week = loadWeek(athleteId, monday, variant);
    const WeekReport::Header header = printHeader(*this, athleteId, toDate(monday));
    return PrintPreview::show(&printer, title, [&](QPrinter *device) {
        WeekReport::render(device, week, header, options);
    });
}

QUrl Store::suggestedPdfUrl(const QString &athleteId, const QString &monday) const
{
    const Athlete a = Database::athlete(athleteId);
    QString name = QStringLiteral("Wochenplan_%1_%2.pdf")
                       .arg(a.lastName.isEmpty() ? athleteId : a.lastName + QLatin1Char('_') + a.firstName,
                            weekLabel(monday).replace(QLatin1Char('/'), QLatin1Char('-')));
    name.replace(QLatin1Char(' '), QLatin1Char('_'));
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QUrl::fromLocalFile(QDir(dir).filePath(name));
}

QString Store::exportPdf(const QString &athleteId, const QString &monday, const QString &variant,
                         const QUrl &file, bool open)
{
    const QString path = file.toLocalFile();
    if (path.isEmpty())
        return QStringLiteral("Kein Dateiname angegeben.");
    if (!WeekReport::writePdf(path, loadWeek(athleteId, monday, variant), printHeader(*this, athleteId, toDate(monday)),
                              readPrintOptions()))
        return QStringLiteral("PDF konnte nicht geschrieben werden.");
    if (!QFileInfo::exists(path))
        return QStringLiteral("PDF konnte nicht geschrieben werden: ") + QDir::toNativeSeparators(path);
    if (open)
        QDesktopServices::openUrl(file);
    return QString();
}
