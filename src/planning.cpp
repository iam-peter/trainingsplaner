#include "planning.h"

#include "catalog.h"
#include "database.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <cmath>

namespace {

const QString kUser = QStringLiteral("local");

QString iso(const QDate &d)
{
    return d.isValid() ? d.toString(Qt::ISODate) : QString();
}

QVariant isoOrNull(const QDate &d)
{
    return d.isValid() ? QVariant(d.toString(Qt::ISODate)) : QVariant();
}

QDate date(const QVariant &v)
{
    return QDate::fromString(v.toString(), Qt::ISODate);
}

QVariant intOrNull(int v)
{
    return v == 0 ? QVariant() : QVariant(v);
}

QVariant kgOrNull(double v)
{
    return v == 0 ? QVariant() : QVariant(v);
}

bool exec(QSqlQuery &q)
{
    if (q.exec())
        return true;
    qWarning("SQL error: %s", qPrintable(q.lastError().text()));
    return false;
}

} // namespace

namespace Planning {

QString loadText(int load)
{
    switch (load) {
    case 0:
        return QString();
    case 1:
        return QStringLiteral("g");
    case 2:
        return QStringLiteral("m");
    case 3:
        return QStringLiteral("h");
    default:
        return QString::number(load);
    }
}

int loadFromText(const QString &text)
{
    const QString t = text.trimmed().toLower();
    if (t.isEmpty())
        return 0;
    if (t == QLatin1String("g"))
        return 1;
    if (t == QLatin1String("m"))
        return 2;
    if (t == QLatin1String("h"))
        return 3;
    bool ok = false;
    const int n = t.toInt(&ok);
    return ok && n >= 0 && n <= 99 ? n : -1;
}

QString roOwner(const QString &mazId)
{
    return QLatin1Char('#') + mazId;
}

bool isRoOwner(const QString &owner)
{
    return owner.startsWith(QLatin1Char('#'));
}

QList<Maz> mazList()
{
    QList<Maz> list;
    QSqlQuery q;
    if (!q.exec(QStringLiteral("SELECT id, sex, name, short_name, first_monday, last_monday, build_up_monday,"
                               " peak_monday, note FROM macrocycles ORDER BY first_monday DESC, name")))
        return list;
    while (q.next()) {
        Maz m;
        m.id = q.value(0).toString();
        m.sex = sexFromInt(q.value(1).toInt());
        m.name = q.value(2).toString();
        m.shortName = q.value(3).toString();
        m.from = date(q.value(4));
        m.to = date(q.value(5));
        m.buildUp = date(q.value(6));
        m.peakPhase = date(q.value(7));
        m.note = q.value(8).toString();
        list.append(m);
    }
    return list;
}

Maz maz(const QString &id)
{
    for (const Maz &m : mazList()) {
        if (m.id == id)
            return m;
    }
    return Maz();
}

QString saveMaz(const Maz &m)
{
    QString id = m.id;
    if (id.isEmpty()) {
        // The time in ms, one up while taken: two made in the same
        // millisecond must not share an id, or the second replaces the first
        qint64 n = QDateTime::currentMSecsSinceEpoch();
        do
            id = QStringLiteral("maz_") + QString::number(n++);
        while (!maz(id).id.isEmpty());
    }
    QSqlQuery q;
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO macrocycles (id, sex, name, short_name, first_monday,"
                             " last_monday, build_up_monday, peak_monday, note, changed_by, changed_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(id);
    q.addBindValue(int(m.sex));
    q.addBindValue(m.name);
    q.addBindValue(m.shortName);
    q.addBindValue(isoOrNull(m.from));
    q.addBindValue(isoOrNull(m.to));
    q.addBindValue(isoOrNull(m.buildUp));
    q.addBindValue(isoOrNull(m.peakPhase));
    q.addBindValue(m.note);
    q.addBindValue(kUser);
    q.addBindValue(Database::stampText(Database::now()));
    return exec(q) ? id : QString();
}

bool removeMaz(const QString &id)
{
    QSqlDatabase d = QSqlDatabase::database();
    d.transaction();
    const QDateTime stamp = Database::now();
    const bool ok = Database::deleteRows(QStringLiteral("macrocycle_athletes"), QStringLiteral("macrocycle_id = ?"), {id}, stamp)
                    && Database::deleteRows(QStringLiteral("week_targets"), QStringLiteral("owner = ?"), {roOwner(id)}, stamp)
                    && Database::deleteRows(QStringLiteral("planned_steps"), QStringLiteral("owner = ?"), {roOwner(id)}, stamp)
                    && Database::deleteRows(QStringLiteral("weeks"), QStringLiteral("owner = ?"), {roOwner(id)}, stamp)
                    && Database::deleteRows(QStringLiteral("macrocycles"), QStringLiteral("id = ?"), {id}, stamp);
    if (!ok) {
        d.rollback();
        return false;
    }
    return Database::commit();
}

QList<MazAthlete> mazAthletes(const QString &mazId)
{
    QList<MazAthlete> list;
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT m.macrocycle_id, m.athlete_id, m.weight_class, m.target_snatch,"
                             " m.target_clean_jerk, m.competition_snatch, m.competition_clean_jerk, m.note,"
                             " m.selected FROM macrocycle_athletes m LEFT JOIN athletes a ON a.id = m.athlete_id"
                             " WHERE m.macrocycle_id = ?"
                             " ORDER BY a.last_name COLLATE NOCASE, a.first_name COLLATE NOCASE"));
    q.addBindValue(mazId);
    if (!exec(q))
        return list;
    while (q.next()) {
        MazAthlete a;
        a.mazId = q.value(0).toString();
        a.athleteId = q.value(1).toString();
        a.weightClass = q.value(2).toInt();
        a.targetSnatch = q.value(3).toDouble();
        a.targetCleanJerk = q.value(4).toDouble();
        a.compSnatch = q.value(5).toDouble();
        a.compCleanJerk = q.value(6).toDouble();
        a.note = q.value(7).toString();
        a.selected = q.value(8).isNull() || q.value(8).toBool();
        list.append(a);
    }
    return list;
}

bool saveMazAthlete(const MazAthlete &a)
{
    QSqlQuery q;
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO macrocycle_athletes (macrocycle_id, athlete_id, weight_class,"
                             " target_snatch, target_clean_jerk, competition_snatch, competition_clean_jerk,"
                             " selected, note, changed_by, changed_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(a.mazId);
    q.addBindValue(a.athleteId);
    q.addBindValue(intOrNull(a.weightClass));
    q.addBindValue(kgOrNull(a.targetSnatch));
    q.addBindValue(kgOrNull(a.targetCleanJerk));
    q.addBindValue(kgOrNull(a.compSnatch));
    q.addBindValue(kgOrNull(a.compCleanJerk));
    q.addBindValue(a.selected ? 1 : 0);
    q.addBindValue(a.note);
    q.addBindValue(kUser);
    q.addBindValue(Database::stampText(Database::now()));
    return exec(q);
}

bool removeMazAthlete(const QString &mazId, const QString &athleteId)
{
    return Database::deleteRows(QStringLiteral("macrocycle_athletes"), QStringLiteral("macrocycle_id = ? AND athlete_id = ?"),
                                {mazId, athleteId}, Database::now());
}

QList<Maz> mazForAthlete(const QString &athleteId)
{
    QList<Maz> list;
    for (const Maz &m : mazList()) {
        for (const MazAthlete &a : mazAthletes(m.id)) {
            if (a.athleteId == athleteId) {
                list.append(m);
                break;
            }
        }
    }
    return list;
}

static int complexOf(int exercise)
{
    const Exercise *e = exercise > 0 ? Catalog::find(exercise) : nullptr;
    const int k = exercise < 0 ? -exercise : e ? e->group : 0;
    return k >= 1 && k <= Catalog::summaryGroups ? k : 0;
}

QList<WeekTarget> complexTargets(const QList<WeekTarget> &targets)
{
    QSet<QPair<QDate, int>> own;
    for (const WeekTarget &t : targets) {
        if (t.exercise < 0 && t.wh > 0)
            own.insert({t.monday, complexOf(t.exercise)});
    }
    QList<WeekTarget> result;
    for (const WeekTarget &t : targets) {
        const int k = complexOf(t.exercise);
        if (k > 0 && own.contains({t.monday, k}) == (t.exercise < 0))
            result.append(t);
    }
    return result;
}

QMap<QDate, QMap<int, int>> complexReps(const QList<WeekTarget> &targets)
{
    QMap<QDate, QMap<int, int>> result;
    for (const WeekTarget &t : complexTargets(targets))
        result[t.monday][complexOf(t.exercise)] += t.wh;
    return result;
}

QList<WeekTarget> targets(const QString &owner, const QDate &fromMonday, const QDate &toMonday)
{
    QList<WeekTarget> list;
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT monday, exercise, reps, mean_weight, top_weight, top_weight_reps, top_weight_sets"
                             " FROM week_targets WHERE owner = ? AND variant = 'S' AND monday BETWEEN ? AND ?"
                             " ORDER BY monday, exercise"));
    q.addBindValue(owner);
    q.addBindValue(iso(fromMonday));
    q.addBindValue(iso(toMonday));
    if (!exec(q))
        return list;
    while (q.next()) {
        WeekTarget t;
        t.monday = date(q.value(0));
        t.exercise = q.value(1).toInt();
        t.wh = q.value(2).toInt();
        t.mhg = q.value(3).toDouble();
        t.bw = q.value(4).toDouble();
        t.bwReps = q.value(5).toInt();
        t.bwSets = q.value(6).toInt();
        list.append(t);
    }
    return list;
}

bool setTarget(const QString &owner, const WeekTarget &t)
{
    if (t.isEmpty()) {
        return Database::deleteRows(QStringLiteral("week_targets"),
                                    QStringLiteral("owner = ? AND monday = ? AND exercise = ? AND variant = 'S'"),
                                    {owner, iso(t.monday), t.exercise}, Database::now());
    }
    QSqlQuery q;
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO week_targets (owner, monday, exercise, variant, reps, mean_weight,"
                             " top_weight, top_weight_reps, top_weight_sets, changed_by, changed_at) VALUES (?, ?, ?, 'S', ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(owner);
    q.addBindValue(iso(t.monday));
    q.addBindValue(t.exercise);
    q.addBindValue(intOrNull(t.wh));
    q.addBindValue(kgOrNull(t.mhg));
    q.addBindValue(kgOrNull(t.bw));
    q.addBindValue(intOrNull(t.bwReps));
    q.addBindValue(intOrNull(t.bwSets));
    q.addBindValue(kUser);
    q.addBindValue(Database::stampText(Database::now()));
    return exec(q);
}

QList<WeekMeta> meta(const QString &owner, const QDate &fromMonday, const QDate &toMonday)
{
    QList<WeekMeta> list;
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT monday, load, competition_position, target_note FROM weeks"
                             " WHERE owner = ? AND monday BETWEEN ? AND ? ORDER BY monday"));
    q.addBindValue(owner);
    q.addBindValue(iso(fromMonday));
    q.addBindValue(iso(toMonday));
    if (!exec(q))
        return list;
    while (q.next())
        list.append({date(q.value(0)), q.value(1).toInt(), q.value(2).toString(), q.value(3).toString()});
    return list;
}

bool setMeta(const QString &owner, const WeekMeta &m)
{
    QSqlQuery ins;
    ins.prepare(QStringLiteral("INSERT OR IGNORE INTO weeks (owner, monday) VALUES (?, ?)"));
    ins.addBindValue(owner);
    ins.addBindValue(iso(m.monday));
    QSqlQuery upd;
    upd.prepare(QStringLiteral("UPDATE weeks SET load = ?, competition_position = ?, target_note = ?, changed_by = ?,"
                               " changed_at = ? WHERE owner = ? AND monday = ?"));
    upd.addBindValue(intOrNull(m.load));
    upd.addBindValue(m.position);
    upd.addBindValue(m.note);
    upd.addBindValue(kUser);
    upd.addBindValue(Database::stampText(Database::now()));
    upd.addBindValue(owner);
    upd.addBindValue(iso(m.monday));
    return exec(ins) && exec(upd);
}

QMap<QDate, QList<Step>> plannedSteps(const QString &owner, int exercise, const QDate &fromMonday,
                                      const QDate &toMonday)
{
    QMap<QDate, QList<Step>> map;
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT monday, steps FROM planned_steps WHERE owner = ? AND exercise = ?"
                             " AND monday BETWEEN ? AND ?"));
    q.addBindValue(owner);
    q.addBindValue(exercise);
    q.addBindValue(iso(fromMonday));
    q.addBindValue(iso(toMonday));
    if (!exec(q))
        return map;
    while (q.next())
        map.insert(date(q.value(0)), Steps::parse(q.value(1).toString()));
    return map;
}

QMap<QPair<QDate, int>, QList<Step>> allPlannedSteps(const QString &owner, const QDate &fromMonday,
                                                     const QDate &toMonday)
{
    QMap<QPair<QDate, int>, QList<Step>> map;
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT monday, exercise, steps FROM planned_steps WHERE owner = ? AND monday BETWEEN ? AND ?"));
    q.addBindValue(owner);
    q.addBindValue(iso(fromMonday));
    q.addBindValue(iso(toMonday));
    if (!exec(q))
        return map;
    while (q.next())
        map.insert({date(q.value(0)), q.value(1).toInt()}, Steps::parse(q.value(2).toString()));
    return map;
}

bool setPlannedSteps(const QString &owner, int exercise, const QDate &monday, const QList<Step> &steps)
{
    if (steps.isEmpty()) {
        return Database::deleteRows(QStringLiteral("planned_steps"), QStringLiteral("owner = ? AND monday = ? AND exercise = ?"),
                                    {owner, iso(monday), exercise}, Database::now());
    }
    QSqlQuery q;
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO planned_steps (owner, monday, exercise, steps, changed_by, changed_at)"
                             " VALUES (?, ?, ?, ?, ?, ?)"));
    q.addBindValue(owner);
    q.addBindValue(iso(monday));
    q.addBindValue(exercise);
    q.addBindValue(Steps::format(steps));
    q.addBindValue(kUser);
    q.addBindValue(Database::stampText(Database::now()));
    return exec(q);
}

namespace {

// copyPlan without a transaction of its own
bool copyRows(const QString &fromOwner, const QDate &fromMonday, const QString &toOwner, const QDate &toMonday, int weeks)
{
    const QDate fromEnd = fromMonday.addDays(7 * (weeks - 1));
    const QDate toEnd = toMonday.addDays(7 * (weeks - 1));
    const qint64 offset = fromMonday.daysTo(toMonday);
    const QDateTime stamp = Database::now();
    const QList<WeekMeta> copied = meta(fromOwner, fromMonday, fromEnd);
    bool ok = Database::deleteRows(QStringLiteral("week_targets"),
                                   QStringLiteral("owner = ? AND variant = 'S' AND monday BETWEEN ? AND ?"),
                                   {toOwner, iso(toMonday), iso(toEnd)}, stamp)
              && Database::deleteRows(QStringLiteral("planned_steps"), QStringLiteral("owner = ? AND monday BETWEEN ? AND ?"),
                                      {toOwner, iso(toMonday), iso(toEnd)}, stamp);
    for (WeekTarget t : targets(fromOwner, fromMonday, fromEnd)) {
        t.monday = t.monday.addDays(offset);
        ok = ok && setTarget(toOwner, t);
    }
    // Load and position of the old plan go too, also where the new one has
    // none: a HWK left over would count as the main competition
    QMap<QDate, WeekMeta> weeksMeta;
    for (WeekMeta m : meta(toOwner, toMonday, toEnd)) {
        if (m.load == 0 && m.position.isEmpty())
            continue;
        m.load = 0;
        m.position.clear();
        weeksMeta.insert(m.monday, m);
    }
    for (WeekMeta m : copied) {
        m.monday = m.monday.addDays(offset);
        weeksMeta.insert(m.monday, m);
    }
    for (const WeekMeta &m : std::as_const(weeksMeta))
        ok = ok && setMeta(toOwner, m);
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT monday, exercise, steps FROM planned_steps WHERE owner = ? AND monday BETWEEN ? AND ?"));
    q.addBindValue(fromOwner);
    q.addBindValue(iso(fromMonday));
    q.addBindValue(iso(fromEnd));
    ok = ok && exec(q);
    while (ok && q.next())
        ok = setPlannedSteps(toOwner, q.value(1).toInt(), date(q.value(0)).addDays(offset),
                             Steps::parse(q.value(2).toString()));
    return ok;
}

// The athlete's plan of the weeks, copied from the RO, from percent to kg
bool convertRows(const Maz &m, const MazAthlete &athlete, double weightStep)
{
    bool ok = true;
    for (const WeekTarget &t : targets(athlete.athleteId, m.from, m.to))
        ok = ok && setTarget(athlete.athleteId, fromRo(t, athlete, weightStep));
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT monday, exercise, steps FROM planned_steps WHERE owner = ? AND monday BETWEEN ? AND ?"));
    q.addBindValue(athlete.athleteId);
    q.addBindValue(iso(m.from));
    q.addBindValue(iso(m.to));
    ok = ok && exec(q);
    QList<QPair<QPair<QDate, int>, QList<Step>>> converted;
    while (ok && q.next()) {
        const int exercise = q.value(1).toInt();
        const double target = targetFor(athlete, exercise);
        QList<Step> steps = Steps::parse(q.value(2).toString());
        for (Step &s : steps)
            s.kg = roundToStep(s.kg * target / 100.0, weightStep);
        converted.append({{date(q.value(0)), exercise}, steps});
    }
    for (const auto &c : std::as_const(converted))
        ok = ok && setPlannedSteps(athlete.athleteId, c.first.second, c.first.first, c.second);
    return ok;
}

} // namespace

bool copyPlan(const QString &fromOwner, const QDate &fromMonday, const QString &toOwner,
              const QDate &toMonday, int weeks)
{
    if (weeks <= 0)
        return true;
    QSqlDatabase d = QSqlDatabase::database();
    d.transaction();
    if (!copyRows(fromOwner, fromMonday, toOwner, toMonday, weeks)) {
        d.rollback();
        return false;
    }
    return Database::commit();
}

int scaleTargets(const QString &owner, const QDate &fromMonday, const QDate &toMonday, const QList<int> &exercises,
                 int values, double factor, double step)
{
    if (owner.isEmpty() || !fromMonday.isValid() || toMonday < fromMonday || factor <= 0 || values == 0)
        return -1;
    auto reps = [factor](int v) { return v > 0 ? qMax(1, qRound(v * factor)) : 0; };
    auto weight = [factor, step](double v) { return v > 0 ? qMax(1.0, roundToStep(v * factor, step)) : 0.0; };
    QSqlDatabase d = QSqlDatabase::database();
    d.transaction();
    bool ok = true;
    int changed = 0;
    for (WeekTarget t : targets(owner, fromMonday, toMonday)) {
        if (!exercises.contains(t.exercise))
            continue;
        const WeekTarget before = t;
        if (values & ScaleWh)
            t.wh = reps(t.wh);
        // A complex has its WH only
        if (t.exercise > 0) {
            if (values & ScaleMhg)
                t.mhg = weight(t.mhg);
            if (values & ScaleBw)
                t.bw = weight(t.bw);
        }
        if (t.wh == before.wh && t.mhg == before.mhg && t.bw == before.bw)
            continue;
        ok = ok && setTarget(owner, t);
        ++changed;
    }
    if (!ok) {
        d.rollback();
        return -1;
    }
    return Database::commit() ? changed : -1;
}

QDate mainCompetitionWeek(const Maz &m, const QString &owner)
{
    if (!m.from.isValid() || !m.to.isValid())
        return {};
    for (const QString &o : {owner, roOwner(m.id)}) {
        if (o.isEmpty())
            continue;
        QDate last;
        for (const WeekMeta &w : meta(o, m.from, m.to)) {
            if (w.position.trimmed().compare(QLatin1String("HWK"), Qt::CaseInsensitive) == 0 && w.monday > last)
                last = w.monday;
        }
        if (last.isValid())
            return last;
    }
    return m.to;
}

int trainingWeek(const Maz &m, const QDate &mainWeek, const QDate &monday)
{
    if (!m.from.isValid() || !mainWeek.isValid() || monday < m.from || monday > mainWeek)
        return 0;
    return int(monday.daysTo(mainWeek) / 7) + 1;
}

double roundToStep(double kg, double step)
{
    if (step <= 0)
        step = 1;
    return Steps::roundKg(std::round(kg / step) * step);
}

double weightStep()
{
    return QSettings().value(QStringLiteral("general/weightStep"), 2.5).toDouble() == 1.0 ? 1.0 : 2.5;
}

// The target a percentage of the framework plan refers to. As the BVDG
// sets it (Rahmentrainingskonzeption 2019, p. 57): exercises with a wide
// grip refer to the snatch target, those with a narrow grip and the squats
// to the clean & jerk target, which the catalogue's lift says. Complexes
// (negative numbers) take the mean of both: not confirmed yet.
double targetFor(const MazAthlete &a, int exercise)
{
    if (exercise < 0)
        return (a.targetSnatch + a.targetCleanJerk) / 2;
    const Exercise *e = Catalog::find(exercise);
    if (e && e->lift == Exercise::Snatch)
        return a.targetSnatch;
    return a.targetCleanJerk;
}

WeekTarget fromRo(WeekTarget ro, const MazAthlete &a, double weightStep)
{
    const double target = targetFor(a, ro.exercise);
    ro.mhg = ro.mhg > 0 ? roundToStep(ro.mhg * target / 100.0, weightStep) : 0.0;
    ro.bw = ro.bw > 0 ? roundToStep(ro.bw * target / 100.0, weightStep) : 0.0;
    return ro;
}

QStringList missingTargets(const QString &mazId, const QString &athleteId)
{
    const Maz m = maz(mazId);
    MazAthlete athlete;
    for (const MazAthlete &a : mazAthletes(mazId)) {
        if (a.athleteId == athleteId)
            athlete = a;
    }
    // The exercises the RO has percentages for
    QSet<int> exercises;
    for (const WeekTarget &t : targets(roOwner(mazId), m.from, m.to)) {
        if (t.mhg > 0 || t.bw > 0)
            exercises.insert(t.exercise);
    }
    const auto steps = allPlannedSteps(roOwner(mazId), m.from, m.to);
    for (auto it = steps.cbegin(); it != steps.cend(); ++it) {
        if (!it.value().isEmpty())
            exercises.insert(it.key().second);
    }
    bool snatch = false, cleanJerk = false;
    for (int exercise : std::as_const(exercises)) {
        const Exercise *e = Catalog::find(exercise);
        const bool ofSnatch = e && e->lift == Exercise::Snatch;
        snatch = snatch || exercise < 0 || ofSnatch; // a complex needs both
        cleanJerk = cleanJerk || exercise < 0 || !ofSnatch;
    }
    QStringList missing;
    if (snatch && athlete.targetSnatch <= 0)
        missing.append(QStringLiteral("Reißen"));
    if (cleanJerk && athlete.targetCleanJerk <= 0)
        missing.append(QStringLiteral("Stoßen"));
    return missing;
}

bool itpFromRo(const QString &mazId, const QString &athleteId, double weightStep)
{
    const Maz m = maz(mazId);
    if (!m.from.isValid())
        return false;
    MazAthlete athlete;
    bool found = false;
    for (const MazAthlete &a : mazAthletes(mazId)) {
        if (a.athleteId == athleteId) {
            athlete = a;
            found = true;
        }
    }
    // Without a target every weight would be 0 kg
    if (!found || !missingTargets(mazId, athleteId).isEmpty())
        return false;

    if (m.weeks() <= 0)
        return true;

    // The structure first (weeks, load, steps in percent), then converted.
    // One transaction: stopped in between, the percentages would stand in
    // the athlete's plan as kg, and the plan from before would be gone.
    QSqlDatabase d = QSqlDatabase::database();
    d.transaction();
    if (!copyRows(roOwner(mazId), m.from, athleteId, m.from, m.weeks()) || !convertRows(m, athlete, weightStep)) {
        d.rollback();
        return false;
    }
    return Database::commit();
}

QMap<QDate, Stats> actualWeekly(const QString &athleteId, Variant variant, int exercise,
                                const QDate &fromMonday, const QDate &toMonday)
{
    QMap<QDate, QList<Step>> perWeek;
    for (const Database::WeightLine &l : Database::weightLines(athleteId, variant, fromMonday, toMonday)) {
        bool match = l.exercise == exercise;
        if (exercise < 0) {
            const Exercise *e = Catalog::find(l.exercise);
            match = e && e->group == -exercise;
        }
        if (match)
            perWeek[l.monday] += l.steps;
    }
    QMap<QDate, Stats> result;
    for (auto it = perWeek.cbegin(); it != perWeek.cend(); ++it)
        result.insert(it.key(), Steps::compute(it.value()));
    return result;
}

QList<Step> parseStepsText(const QString &text, bool *ok)
{
    QList<Step> steps;
    bool good = true;
    // A comma between the steps separates them; one in a weight ("62,5/3/2")
    // is its decimal comma. As in StepsEditor.qml.
    static const QRegularExpression decimal(QStringLiteral("(^|[\\s;,])(\\d+),(\\d)(?=$|[\\s;,/])"));
    // "62,50/3/2" can be 62.5 kg or two steps: refused, not guessed
    static const QRegularExpression unclear(QStringLiteral("(^|[\\s;,])\\d+,\\d{2,}(?=/)"));
    if (unclear.match(text).hasMatch())
        good = false;
    static const QRegularExpression separator(QStringLiteral("[\\s;,]+"));
    const QStringList parts = QString(text).replace(decimal, QStringLiteral("\\1\\2.\\3")).split(separator, Qt::SkipEmptyParts);
    for (const QString &p : parts) {
        const QStringList n = p.split(QLatin1Char('/'));
        Step s;
        bool a = false, b = true, c = true;
        s.kg = Steps::kgValue(n.value(0), &a);
        s.reps = n.size() > 1 ? n[1].toInt(&b) : 1;
        s.sets = n.size() > 2 ? n[2].toInt(&c) : 1;
        if (!a || !b || !c || n.size() > 3 || s.kg <= 0 || s.reps <= 0 || s.reps > 99
            || s.sets <= 0 || s.sets > 99) {
            good = false;
            continue;
        }
        steps.append(s);
    }
    if (ok)
        *ok = good;
    return steps;
}

QString stepsText(const QList<Step> &steps)
{
    QStringList parts;
    for (const Step &s : steps)
        parts.append(QStringLiteral("%1/%2/%3").arg(Steps::kgText(s.kg)).arg(s.reps).arg(qMax(1, s.sets)));
    return parts.join(QLatin1Char(' '));
}

} // namespace Planning
