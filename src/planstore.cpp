#include "planstore.h"

#include "bakexport.h"
#include "catalog.h"
#include "competition.h"
#include "database.h"
#include "development.h"
#include "planhistory.h"
#include "planning.h"
#include "report.h"
#include "rtk.h"
#include "tmk.h"
#include "weekreport.h"
#include "youth.h"

#include <QSet>

namespace {

QDate fromLabel(const QString &label)
{
    return Weeks::fromLabel(label);
}

QString label(const QDate &d)
{
    return d.isValid() ? Weeks::label(d) : QString();
}

QDate isoDate(const QString &s)
{
    return QDate::fromString(s, Qt::ISODate);
}

QVariantMap mazMap(const Maz &m)
{
    return {{QStringLiteral("id"), m.id},
            {QStringLiteral("name"), m.name},
            {QStringLiteral("shortName"), m.shortName},
            {QStringLiteral("sex"), int(m.sex)},
            {QStringLiteral("from"), label(m.from)},
            {QStringLiteral("to"), label(m.to)},
            {QStringLiteral("fromMonday"), m.from.toString(Qt::ISODate)},
            {QStringLiteral("buildUp"), label(m.buildUp)},
            {QStringLiteral("peakPhase"), label(m.peakPhase)},
            {QStringLiteral("weeks"), m.weeks()},
            {QStringLiteral("note"), m.note},
            {QStringLiteral("displayName"), m.shortName.isEmpty() ? m.name : m.shortName + QStringLiteral(" – ") + m.name}};
}

QVariantMap placeMap(const PlanHistory::Place &p)
{
    return {{QStringLiteral("monday"), p.monday.toString(Qt::ISODate)},
            {QStringLiteral("exercise"), p.exercise},
            {QStringLiteral("steps"), p.steps}};
}

} // namespace

Plan::Plan(QObject *parent) : QObject(parent)
{
    connect(&PlanHistory::instance(), &PlanHistory::stepsChanged, this, [this] {
        ++m_undoRevision;
        emit undoChanged();
    });
}

void Plan::refresh()
{
    // The steps belong to the data that was there before
    PlanHistory::instance().clear();
    emit changed();
}

QString Plan::undoLabel(const QString &owner) const
{
    return PlanHistory::instance().undoLabel(owner);
}

QString Plan::redoLabel(const QString &owner) const
{
    return PlanHistory::instance().redoLabel(owner);
}

QVariantMap Plan::undo(const QString &owner)
{
    PlanHistory::Place p;
    if (!PlanHistory::instance().undo(owner, &p)) {
        if (!undoLabel(owner).isEmpty())
            emit undoFailed(Database::lastError());
        return {};
    }
    emit changed();
    return placeMap(p);
}

QVariantMap Plan::redo(const QString &owner)
{
    PlanHistory::Place p;
    if (!PlanHistory::instance().redo(owner, &p)) {
        if (!redoLabel(owner).isEmpty())
            emit undoFailed(Database::lastError());
        return {};
    }
    emit changed();
    return placeMap(p);
}

QVariantList Plan::mazList() const
{
    QVariantList list;
    for (const Maz &m : Planning::mazList())
        list.append(mazMap(m));
    return list;
}

QVariantList Plan::exerciseSets() const
{
    // The sets the old program offered, by lift and kind
    auto set = [](const QString &name, const QList<int> &ids) {
        QVariantList l;
        for (int i : ids)
            l.append(i);
        return QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("exercises"), l}};
    };
    return {set(QStringLiteral("Hauptübungen (1, 3, 5, 26, 13, 14, 19, 20)"), {1, 3, 5, 26, 13, 14, 19, 20}),
            set(QStringLiteral("Reißen-Varianten (2, 6, 7, 8, 15, 18, 22, 23)"), {2, 6, 7, 8, 15, 18, 22, 23}),
            set(QStringLiteral("Stoßen-Varianten (4, 9, 10, 11, 12, 16, 17)"), {4, 9, 10, 11, 12, 16, 17}),
            set(QStringLiteral("Kraft und Kombinationen (21, 24, 25, 27, 28, 29)"), {21, 24, 25, 27, 28, 29}),
            set(QStringLiteral("Allgemeine Kraft (30, 31, 34, 35, 36)"), {30, 31, 34, 35, 36}),
            set(QStringLiteral("Komplexe K1–K7"), {-1, -2, -3, -4, -5, -6, -7})};
}

QVariantMap Plan::maz(const QString &id) const
{
    return mazMap(Planning::maz(id));
}

QVariantMap Plan::saveMaz(const QVariantMap &v)
{
    Maz m;
    m.id = v.value(QStringLiteral("id")).toString();
    m.name = v.value(QStringLiteral("name")).toString().trimmed();
    m.shortName = v.value(QStringLiteral("shortName")).toString().trimmed();
    m.sex = sexFromInt(v.value(QStringLiteral("sex")).toInt());
    m.from = fromLabel(v.value(QStringLiteral("from")).toString());
    m.to = fromLabel(v.value(QStringLiteral("to")).toString());
    m.buildUp = fromLabel(v.value(QStringLiteral("buildUp")).toString());
    m.peakPhase = fromLabel(v.value(QStringLiteral("peakPhase")).toString());
    m.note = v.value(QStringLiteral("note")).toString();
    // What is wrong, and in which field ("name", "from", "to", "buildUp",
    // "peak"), so the form can say it there
    QString error, field;
    const bool buildUpTyped = !v.value(QStringLiteral("buildUp")).toString().trimmed().isEmpty();
    const bool peakTyped = !v.value(QStringLiteral("peakPhase")).toString().trimmed().isEmpty();
    if (m.name.isEmpty()) {
        error = QStringLiteral("Bitte eine Bezeichnung eingeben.");
        field = QStringLiteral("name");
    } else if (!m.from.isValid()) {
        error = QStringLiteral("Bitte die erste Woche angeben, z.B. 10/2027.");
        field = QStringLiteral("from");
    } else if (!m.to.isValid()) {
        error = QStringLiteral("Bitte die letzte Woche angeben, z.B. 22/2027.");
        field = QStringLiteral("to");
    } else if (m.to < m.from) {
        error = QStringLiteral("„bis“ liegt vor „von“.");
        field = QStringLiteral("to");
    } else if (m.weeks() > 104) {
        error = QStringLiteral("Ein MAZ kann höchstens 104 Wochen lang sein.");
        field = QStringLiteral("to");
    } else if (buildUpTyped && !m.buildUp.isValid()) {
        error = QStringLiteral("Die Woche der Aufbauphase ist keine Woche, z.B. 16/2027.");
        field = QStringLiteral("buildUp");
    } else if (peakTyped && !m.peakPhase.isValid()) {
        error = QStringLiteral("Die Woche der Leistungsausprägung ist keine Woche, z.B. 20/2027.");
        field = QStringLiteral("peak");
    } else if (m.buildUp.isValid() && (m.buildUp < m.from || m.buildUp > m.to)) {
        error = QStringLiteral("Die Aufbauphase muss zwischen „von“ und „bis“ beginnen.");
        field = QStringLiteral("buildUp");
    } else if (m.peakPhase.isValid() && (m.peakPhase < m.from || m.peakPhase > m.to)) {
        error = QStringLiteral("Die Leistungsausprägung muss zwischen „von“ und „bis“ beginnen.");
        field = QStringLiteral("peak");
    } else if (m.buildUp.isValid() && m.peakPhase.isValid() && m.peakPhase < m.buildUp) {
        error = QStringLiteral("Die Leistungsausprägung beginnt vor der Aufbauphase.");
        field = QStringLiteral("peak");
    }
    if (!error.isEmpty())
        return {{QStringLiteral("id"), m.id}, {QStringLiteral("error"), error}, {QStringLiteral("field"), field}};
    const bool isNew = m.id.isEmpty();
    const QString id = Planning::saveMaz(m);
    // A new MAZ from a template: its RO as the RTK's
    const QString templateKey = v.value(QStringLiteral("template")).toString();
    if (isNew && !id.isEmpty() && !templateKey.isEmpty() && !Rtk::fillRo(id, templateKey))
        error = QStringLiteral("Die Rahmenorientierung der Vorlage ließ sich nicht eintragen.");
    emit changed();
    if (id.isEmpty())
        error = QStringLiteral("Speichern fehlgeschlagen.");
    return {{QStringLiteral("id"), id}, {QStringLiteral("error"), error}};
}

QVariantList Plan::rtkTemplates() const
{
    QVariantList list;
    for (const Rtk::Template &t : Rtk::templates())
        list.append(QVariantMap{{QStringLiteral("key"), t.key}, {QStringLiteral("text"), t.title},
                                {QStringLiteral("weeks"), t.weeks}, {QStringLiteral("buildUp"), t.buildUp},
                                {QStringLiteral("peak"), t.peak}});
    return list;
}

bool Plan::removeMaz(const QString &id)
{
    const bool ok = Planning::removeMaz(id);
    if (ok)
        PlanHistory::instance().clear(Planning::roOwner(id));
    emit changed();
    return ok;
}

QVariantList Plan::mazAthletes(const QString &mazId) const
{
    QVariantList list;
    for (const MazAthlete &a : Planning::mazAthletes(mazId)) {
        list.append(QVariantMap{
            {QStringLiteral("mazId"), a.mazId},
            {QStringLiteral("athleteId"), a.athleteId},
            {QStringLiteral("displayName"), Database::athlete(a.athleteId).displayName()},
            {QStringLiteral("weightClass"), a.weightClass},
            {QStringLiteral("targetSnatch"), a.targetSnatch},
            {QStringLiteral("targetCleanJerk"), a.targetCleanJerk},
            {QStringLiteral("compSnatch"), a.compSnatch},
            {QStringLiteral("compCleanJerk"), a.compCleanJerk},
            {QStringLiteral("selected"), a.selected},
            {QStringLiteral("note"), a.note},
        });
    }
    return list;
}

bool Plan::saveMazAthlete(const QVariantMap &v)
{
    MazAthlete a;
    a.mazId = v.value(QStringLiteral("mazId")).toString();
    a.athleteId = v.value(QStringLiteral("athleteId")).toString();
    a.weightClass = v.value(QStringLiteral("weightClass")).toInt();
    a.targetSnatch = Steps::roundKg(v.value(QStringLiteral("targetSnatch")).toDouble());
    a.targetCleanJerk = Steps::roundKg(v.value(QStringLiteral("targetCleanJerk")).toDouble());
    a.compSnatch = Steps::roundKg(v.value(QStringLiteral("compSnatch")).toDouble());
    a.compCleanJerk = Steps::roundKg(v.value(QStringLiteral("compCleanJerk")).toDouble());
    a.note = v.value(QStringLiteral("note")).toString();
    if (a.mazId.isEmpty() || a.athleteId.isEmpty())
        return false;
    // Without a choice in the map the stored one stays
    if (v.contains(QStringLiteral("selected"))) {
        a.selected = v.value(QStringLiteral("selected")).toBool();
    } else {
        for (const MazAthlete &old : Planning::mazAthletes(a.mazId)) {
            if (old.athleteId == a.athleteId)
                a.selected = old.selected;
        }
    }
    const bool ok = Planning::saveMazAthlete(a);
    emit changed();
    return ok;
}

bool Plan::removeMazAthlete(const QString &mazId, const QString &athleteId)
{
    const bool ok = Planning::removeMazAthlete(mazId, athleteId);
    emit changed();
    return ok;
}

QVariantList Plan::mazForAthlete(const QString &athleteId) const
{
    QVariantList list;
    for (const Maz &m : Planning::mazForAthlete(athleteId))
        list.append(mazMap(m));
    return list;
}

QString Plan::roOwner(const QString &mazId) const
{
    return Planning::roOwner(mazId);
}

QString Plan::itpFromRoProblem(const QString &mazId, const QString &athleteId) const
{
    const QStringList missing = Planning::missingTargets(mazId, athleteId);
    if (missing.isEmpty())
        return QString();
    return QStringLiteral("Für %1 fehlt im MAZ die Zielleistung im %2. Ohne sie lassen sich die Prozente der "
                          "Rahmenorientierung nicht in kg umrechnen; sie steht unter „MAZ“ bei den Sportlern.")
        .arg(Database::athlete(athleteId).fullName(), missing.join(QStringLiteral(" und im ")));
}

bool Plan::itpFromRo(const QString &mazId, const QString &athleteId)
{
    const Maz m = Planning::maz(mazId);
    const bool ok = PlanHistory::instance().change(
        athleteId, m.from, m.to, QStringLiteral("Vorlage aus der RO"), {m.from},
        [&] { return Planning::itpFromRo(mazId, athleteId, Planning::weightStep()); });
    emit changed();
    return ok;
}

int Plan::scaleTargets(const QVariantMap &p)
{
    const QString owner = p.value(QStringLiteral("owner")).toString();
    QList<int> exercises;
    for (const QVariant &e : p.value(QStringLiteral("exercises")).toList())
        exercises.append(e.toInt());
    const int values = (p.value(QStringLiteral("wh")).toBool() ? Planning::ScaleWh : 0)
                       | (p.value(QStringLiteral("mhg")).toBool() ? Planning::ScaleMhg : 0)
                       | (p.value(QStringLiteral("bw")).toBool() ? Planning::ScaleBw : 0);
    const int percent = p.value(QStringLiteral("percent")).toInt();
    if (percent <= 0 || percent > 500)
        return -1;
    const double step = Planning::isRoOwner(owner) ? 1.0 : Planning::weightStep();
    const QDate from = isoDate(p.value(QStringLiteral("from")).toString());
    const QDate to = isoDate(p.value(QStringLiteral("to")).toString());
    int n = -1;
    PlanHistory::instance().change(owner, from, to, QStringLiteral("Skalieren auf %1 %").arg(percent), {from}, [&] {
        n = Planning::scaleTargets(owner, from, to, exercises, values, percent / 100.0, step);
        return n >= 0;
    });
    if (n > 0)
        emit changed();
    return n;
}

bool Plan::copyPlan(const QString &fromOwner, const QString &fromMonday, const QString &toOwner,
                    const QString &toMonday, int weeks)
{
    const QDate to = isoDate(toMonday);
    const bool ok = PlanHistory::instance().change(
        toOwner, to, to.addDays(7 * qMax(0, weeks - 1)), QStringLiteral("Vorlage"), {to},
        [&] { return Planning::copyPlan(fromOwner, isoDate(fromMonday), toOwner, to, weeks); });
    emit changed();
    return ok;
}

QVariantMap Plan::loadCourse(const QString &athleteId, const QString &mazId, const QString &fromMonday,
                             int weeks, int exercise, const QString &reference, const QString &compareMaz,
                             const QString &compareBasis) const
{
    QVariantMap result;
    if (athleteId.isEmpty() || exercise == 0)
        return result;
    QDate from = isoDate(fromMonday);
    int n = qBound(1, weeks, 104);
    MazAthlete ma;
    bool inMaz = false;
    if (!mazId.isEmpty()) {
        const Maz z = Planning::maz(mazId);
        if (z.from.isValid() && z.weeks() > 0) {
            from = z.from;
            n = qMin(z.weeks(), 104);
        }
        for (const MazAthlete &a : Planning::mazAthletes(mazId)) {
            if (a.athleteId == athleteId) {
                ma = a;
                inMaz = true;
            }
        }
    }
    if (!from.isValid())
        return result;
    const QDate to = from.addDays(7 * (n - 1));

    // What the weights are measured against
    QString unit = QStringLiteral("kg");
    auto referenceOf = [&](const MazAthlete &a) {
        if (reference == QLatin1String("ziel"))
            return Planning::targetFor(a, exercise);
        if (reference != QLatin1String("wk"))
            return 0.0;
        const Exercise *e = Catalog::find(exercise);
        return e && e->lift == Exercise::Snatch ? a.compSnatch : a.compCleanJerk;
    };
    const double ref = inMaz ? referenceOf(ma) : 0;
    if (ref > 0)
        unit = QStringLiteral("%");
    auto weightOf = [](double kg, double reference) -> QVariant {
        if (kg <= 0)
            return QVariant();
        return reference > 0 ? QVariant(qRound(kg * 100.0 / reference)) : QVariant(kg);
    };
    auto weight = [&](double kg) { return weightOf(kg, ref); };

    // Targets: the exercise's, and K1-7 per week (a complex's own target,
    // else the sum of its exercises')
    struct Targets { QMap<QDate, WeekTarget> exercise; QMap<QDate, int> wh17; };
    auto targetsOf = [&](const QString &owner, const QDate &first, const QDate &last) {
        Targets result;
        const QList<WeekTarget> targets = Planning::targets(owner, first, last);
        for (const WeekTarget &t : targets) {
            if (t.exercise == exercise)
                result.exercise.insert(t.monday, t);
        }
        const auto reps = Planning::complexReps(targets);
        for (auto it = reps.cbegin(); it != reps.cend(); ++it) {
            for (int wh : it.value())
                result.wh17[it.key()] += wh;
        }
        return result;
    };
    const Targets target = targetsOf(athleteId, from, to);
    QMap<QDate, int> load;
    QMap<QDate, QString> position;
    for (const WeekMeta &m : Planning::meta(athleteId, from, to)) {
        load.insert(m.monday, m.load);
        position.insert(m.monday, m.position);
    }
    // Tr.-Wo.: in a MAZ, the weeks to its main competition
    const Maz cycle = inMaz ? Planning::maz(mazId) : Maz();
    const QDate mainWeek = Planning::mainCompetitionWeek(cycle, athleteId);

    // Done and planned: the exercise, and the reps of K1-7
    struct Done { QMap<QDate, QList<Step>> exercise; QMap<QDate, int> wh17; };
    auto collect = [&](Variant v, const QDate &first, const QDate &last) {
        Done d;
        for (const Database::WeightLine &l : Database::weightLines(athleteId, v, first, last)) {
            if (l.exercise == exercise)
                d.exercise[l.monday] += l.steps;
            const Exercise *e = Catalog::find(l.exercise);
            if (e && e->group >= 1 && e->group <= Catalog::summaryGroups)
                d.wh17[l.monday] += Steps::compute(l.steps).wh;
        }
        return d;
    };
    const Done actual = collect(Variant::Actual, from, to);
    const Done planned = collect(Variant::Plan, from, to);

    // Another MAZ beside this one (or this one's RO), week by week from
    // the first, its weights against its own reference
    QVariantList cMhg, cBw, cWh;
    QString compareName;
    const Maz other = compareMaz.isEmpty() ? Maz() : Planning::maz(compareMaz);
    if (other.from.isValid()) {
        MazAthlete oa;
        for (const MazAthlete &a : Planning::mazAthletes(other.id)) {
            if (a.athleteId == athleteId)
                oa = a;
        }
        const bool framework = compareBasis == QLatin1String("R");
        const bool done = compareBasis == QLatin1String("I");
        compareName = (other.shortName.isEmpty() ? other.name : other.shortName)
                      + (framework ? QStringLiteral(" RO") : done ? QStringLiteral(" Ist") : QStringLiteral(" ITP"));
        const Targets t = done ? Targets() : targetsOf(framework ? Planning::roOwner(other.id) : athleteId, other.from, other.to);
        const Done d = done ? collect(Variant::Actual, other.from, other.to) : Done();
        const double otherRef = ref > 0 ? referenceOf(oa) : 0;
        for (int i = 0; i < n; ++i) {
            const QDate m = other.from.addDays(7 * i);
            if (m > other.to) {
                cMhg.append(QVariant()); cBw.append(QVariant()); cWh.append(QVariant());
                continue;
            }
            double mhg = 0, bw = 0;
            int wh = 0;
            if (done) {
                const Stats st = Steps::compute(d.exercise.value(m));
                mhg = st.mhg;
                bw = st.bw;
                wh = d.wh17.value(m);
            } else {
                WeekTarget x = t.exercise.value(m);
                if (framework) {
                    x.exercise = exercise;
                    x = Planning::fromRo(x, oa, Planning::weightStep());
                }
                mhg = x.mhg;
                bw = x.bw;
                wh = t.wh17.value(m);
            }
            // In %, without a reference of that MAZ there is no weight
            const bool comparable = ref <= 0 || otherRef > 0;
            cMhg.append(comparable ? weightOf(mhg, otherRef) : QVariant());
            cBw.append(comparable ? weightOf(bw, otherRef) : QVariant());
            cWh.append(wh > 0 ? QVariant(wh) : QVariant());
        }
    }

    const QDate todayMonday = Weeks::mondayOf(QDate::currentDate());
    int todayIndex = -1;
    QVariantList labels, mondays, loads, norms, positions, countdowns;
    QVariantList zMhg, zBw, zWh, iMhg, iBw, iWh, pMhg, pBw, pWh;
    // The TMK's K1-7 a week for the athlete's age in each week
    const QDate born = Database::athlete(athleteId).born;
    QStringList normTexts;
    auto opt = [](int v) { return v > 0 ? QVariant(v) : QVariant(); };
    Report::Document doc;
    const QString exName = Catalog::name(exercise);
    doc.title = QStringLiteral("Belastungsverlauf TÜ %1 %2").arg(exercise).arg(exName);
    QList<Report::Cells> rows;
    QStringList head({QStringLiteral("KW"), QStringLiteral("Tr.-Wo."), QStringLiteral("WK"), QStringLiteral("Bel."),
                               QStringLiteral("BW Ziel"), QStringLiteral("BW Ist"), QStringLiteral("BW Plan"),
                               QStringLiteral("MHG Ziel"), QStringLiteral("MHG Ist"), QStringLiteral("MHG Plan"),
                               QStringLiteral("WH K1-7 Ziel"), QStringLiteral("WH K1-7 Ist"), QStringLiteral("WH K1-7 Plan")});
    if (!compareName.isEmpty())
        head << QStringLiteral("BW Vgl.") << QStringLiteral("MHG Vgl.") << QStringLiteral("WH K1-7 Vgl.");
    rows.append(Report::cells(head));
    auto text = [](const QVariant &v) { return v.isValid() ? Steps::kgText(v.toDouble()) : QString(); };
    for (int i = 0; i < n; ++i) {
        const QDate m = from.addDays(7 * i);
        if (m == todayMonday)
            todayIndex = i;
        labels.append(QString::number(m.weekNumber()));
        mondays.append(m.toString(Qt::ISODate));
        loads.append(Planning::loadText(load.value(m)));
        positions.append(position.value(m));
        const int countdown = Planning::trainingWeek(cycle, mainWeek, m);
        countdowns.append(countdown > 0 ? QVariant(countdown) : QVariant());
        if (born.isValid()) {
            // By the Thursday: the year a week belongs to
            const Tmk::Stage stage = Tmk::stage(Youth::ageClass(born, m.addDays(3)));
            norms.append(Tmk::weeklyWh(0, stage));
            const QString text = QStringLiteral("%1: %2 WH").arg(Tmk::stageName(stage)).arg(Tmk::weeklyWh(0, stage));
            if (!normTexts.contains(text))
                normTexts.append(text);
        } else {
            norms.append(QVariant());
        }
        const WeekTarget t = target.exercise.value(m);
        const int z17 = target.wh17.value(m);
        const Stats a = Steps::compute(actual.exercise.value(m));
        const Stats p = Steps::compute(planned.exercise.value(m));
        zMhg.append(weight(t.mhg));
        zBw.append(weight(t.bw));
        zWh.append(opt(z17));
        iMhg.append(weight(a.mhg));
        iBw.append(weight(a.bw));
        iWh.append(opt(actual.wh17.value(m)));
        pMhg.append(weight(p.mhg));
        pBw.append(weight(p.bw));
        pWh.append(opt(planned.wh17.value(m)));
        QStringList row({QString::number(m.weekNumber()), text(countdowns.last()), position.value(m),
                                   Planning::loadText(load.value(m)),
                                   text(zBw.last()), text(iBw.last()), text(pBw.last()),
                                   text(zMhg.last()), text(iMhg.last()), text(pMhg.last()),
                                   text(zWh.last()), text(iWh.last()), text(pWh.last())});
        if (!compareName.isEmpty())
            row << text(cBw[i]) << text(cMhg[i]) << text(cWh[i]);
        rows.append(Report::cells(row));
    }
    doc.note(QStringLiteral("Gewichte in %1").arg(ref > 0 ? (reference == QLatin1String("ziel")
                                                               ? QStringLiteral("% des MAZ-Ziels (%1 kg)").arg(Steps::kgText(ref))
                                                               : QStringLiteral("% des MAZ-Wettkampfs (%1 kg)").arg(Steps::kgText(ref)))
                                                         : QStringLiteral("kg")));
    const QString normText = normTexts.isEmpty()
                                 ? QString()
                                 : QStringLiteral("Richtwert K1-7 nach TMK 2018 im Mittel je Woche, %1")
                                       .arg(normTexts.join(QStringLiteral(", ")));
    if (!normText.isEmpty())
        doc.note(normText);
    if (!compareName.isEmpty())
        doc.note(QStringLiteral("Vgl.: %1, von der ersten Woche an verglichen").arg(compareName));
    doc.table(rows);
    result = {{QStringLiteral("labels"), labels},
              {QStringLiteral("norm"), norms}, {QStringLiteral("normText"), normText},
              {QStringLiteral("position"), positions}, {QStringLiteral("countdown"), countdowns}, {QStringLiteral("mondays"), mondays}, {QStringLiteral("load"), loads},
              {QStringLiteral("todayIndex"), todayIndex}, {QStringLiteral("unit"), unit},
              {QStringLiteral("reference"), ref},
              {QStringLiteral("target"), QVariantMap{{QStringLiteral("mhg"), zMhg}, {QStringLiteral("bw"), zBw}, {QStringLiteral("wh"), zWh}}},
              {QStringLiteral("actual"), QVariantMap{{QStringLiteral("mhg"), iMhg}, {QStringLiteral("bw"), iBw}, {QStringLiteral("wh"), iWh}}},
              {QStringLiteral("planned"), QVariantMap{{QStringLiteral("mhg"), pMhg}, {QStringLiteral("bw"), pBw}, {QStringLiteral("wh"), pWh}}},
              {QStringLiteral("report"), Report::toVariant(doc)}};
    if (!compareName.isEmpty())
        result.insert(QStringLiteral("compare"), QVariantMap{{QStringLiteral("mhg"), cMhg}, {QStringLiteral("bw"), cBw},
                                                             {QStringLiteral("wh"), cWh}, {QStringLiteral("name"), compareName}});
    return result;
}

bool Plan::setWeekTarget(const QVariantMap &p)
{
    const QString owner = p.value(QStringLiteral("owner")).toString();
    const QDate m = isoDate(p.value(QStringLiteral("monday")).toString());
    const int exercise = p.value(QStringLiteral("exercise")).toInt();
    if (owner.isEmpty() || !m.isValid() || exercise == 0)
        return false;
    WeekTarget t;
    for (const WeekTarget &x : Planning::targets(owner, m, m)) {
        if (x.exercise == exercise)
            t = x;
    }
    t.monday = m;
    t.exercise = exercise;
    t.wh = qBound(0, p.value(QStringLiteral("wh")).toInt(), 9999);
    t.mhg = Steps::roundKg(p.value(QStringLiteral("mhg")).toDouble());
    t.bw = Steps::roundKg(p.value(QStringLiteral("bw")).toDouble());
    if (!PlanHistory::instance().change(owner, m, m, QStringLiteral("Ziel TÜ %1, Woche %2").arg(exercise).arg(label(m)),
                                        {m, exercise}, [&] { return Planning::setTarget(owner, t); }))
        return false;
    emit changed();
    return true;
}

double Plan::roundWeight(double kg) const
{
    return Planning::roundToStep(kg, Planning::weightStep());
}

QVariantMap Plan::planReport(const QVariantMap &p) const
{
    Report::Document doc;
    const QString owner = p.value(QStringLiteral("owner")).toString();
    const bool ro = Planning::isRoOwner(owner);
    const Maz maz = Planning::maz(p.value(QStringLiteral("mazId")).toString());
    const bool inMaz = maz.from.isValid();
    const QDate from = inMaz ? maz.from : isoDate(p.value(QStringLiteral("from")).toString());
    const int weeks = inMaz ? maz.weeks() : qBound(0, p.value(QStringLiteral("weeks")).toInt(), 260);
    if (owner.isEmpty() || !from.isValid() || weeks <= 0)
        return Report::toVariant(doc);
    const QDate to = from.addDays(7 * (weeks - 1));
    doc.title = QStringLiteral("%1 (%2 Wochen)")
                    .arg(ro ? QStringLiteral("Rahmenorientierung") : QStringLiteral("Individueller Trainingsplan"))
                    .arg(weeks);
    const QString range = QStringLiteral("%1 bis %2").arg(label(from), label(to));
    if (ro)
        doc.heading(maz.name + QStringLiteral(", ") + range);
    else
        doc.heading(Database::athlete(owner).fullName() + (inMaz ? QStringLiteral(", ") + maz.name : QString())
                    + QStringLiteral(", ") + range);
    doc.note(WeekReport::createdText(QDate::currentDate()));

    QMap<QPair<QDate, int>, WeekTarget> targets;
    QSet<int> planned;
    const QList<WeekTarget> all = Planning::targets(owner, from, to);
    for (const WeekTarget &t : all) {
        targets.insert({t.monday, t.exercise}, t);
        planned.insert(t.exercise);
    }
    const auto complexReps = Planning::complexReps(all);
    QMap<QDate, WeekMeta> meta;
    for (const WeekMeta &m : Planning::meta(owner, from, to))
        meta.insert(m.monday, m);
    // Only exercises with a target: an empty column says nothing on paper
    QList<int> exercises;
    QStringList names;
    for (const QVariant &v : p.value(QStringLiteral("exercises")).toList()) {
        const int e = v.toInt();
        if (!planned.contains(e))
            continue;
        exercises.append(e);
        if (e > 0)
            names.append(QStringLiteral("%1 %2").arg(e).arg(Catalog::name(e)));
    }
    if (!names.isEmpty())
        doc.note(QStringLiteral("TÜ: ") + names.join(QStringLiteral(", ")));
    if (ro)
        doc.note(QStringLiteral("MHG und BW in % der Zielleistung"));

    QStringList head{QStringLiteral("Tr.-Wo."), QStringLiteral("Datum"), QStringLiteral("KW"), QStringLiteral("Bel."),
                     QStringLiteral("LG/WK")};
    for (int e : std::as_const(exercises)) {
        if (e < 0) {
            head.append(QStringLiteral("K%1 WH").arg(-e));
            continue;
        }
        for (const char *what : {"WH", "MHG", "BW"})
            head.append(QStringLiteral("%1 %2").arg(e).arg(QLatin1String(what)));
    }
    head << QStringLiteral("K1-7") << QStringLiteral("K1-5");
    QList<Report::Cells> rows{Report::cells(head)};

    // The sums of the complexes, as the grid has them
    auto complexes = [&](const QDate &monday, int last) {
        const QMap<int, int> reps = complexReps.value(monday);
        int sum = 0;
        for (int k = 1; k <= last; ++k)
            sum += reps.value(k);
        return sum;
    };
    auto number = [](int v) { return v > 0 ? QString::number(v) : QString(); };
    const QDate mainWeek = Planning::mainCompetitionWeek(maz, owner);
    for (int i = 0; i < weeks; ++i) {
        const QDate m = from.addDays(7 * i);
        QStringList row{number(Planning::trainingWeek(maz, mainWeek, m)), m.toString(QStringLiteral("dd.MM.yyyy")),
                        QString::number(m.weekNumber()), Planning::loadText(meta.value(m).load), meta.value(m).position};
        for (int e : std::as_const(exercises)) {
            const WeekTarget t = targets.value({m, e});
            row.append(number(t.wh));
            if (e < 0)
                continue;
            row.append(t.mhg > 0 ? Steps::kgText(t.mhg) : QString());
            // With its reps and sets where the plan has them: 100/2/3
            QString bw = t.bw > 0 ? Steps::kgText(t.bw) : QString();
            if (t.bw > 0 && t.bwReps > 0)
                bw += QStringLiteral("/%1").arg(t.bwReps) + (t.bwSets > 1 ? QStringLiteral("/%1").arg(t.bwSets) : QString());
            row.append(bw);
        }
        row << number(complexes(m, 7)) << number(complexes(m, 5));
        Report::Cells cells = Report::cells(row);
        cells[cells.size() - 2].bold = true;
        rows.append(cells);
    }
    doc.table(rows);

    // K1-7 and K1-5 a week in each phase, of the weeks with a value
    struct Phase { QString name; QDate from; QDate to; };
    QList<Phase> phases;
    if (inMaz) {
        // A phase not set belongs to the one before it
        const QDate lap = maz.peakPhase, abp = maz.buildUp;
        const QDate abpEnd = lap.isValid() ? lap.addDays(-7) : to;
        const QDate glpEnd = abp.isValid() ? abp.addDays(-7) : abpEnd;
        if (abp.isValid() || lap.isValid()) {
            phases.append({QStringLiteral("GLP"), from, glpEnd});
            if (abp.isValid())
                phases.append({QStringLiteral("ABP"), abp, abpEnd});
            if (lap.isValid())
                phases.append({QStringLiteral("LAP"), lap, to});
        }
        phases.append({QStringLiteral("MAZ"), from, to});
    } else {
        phases.append({QStringLiteral("Zeitraum"), from, to});
    }
    QList<Report::Cells> phaseRows{Report::cells({QStringLiteral("WH je Woche"), QStringLiteral("Wo"),
                                                  QStringLiteral("K1-7"), QStringLiteral("K1-5")})};
    for (const Phase &phase : std::as_const(phases)) {
        if (phase.to < phase.from)
            continue;
        auto mean = [&](int last) {
            int sum = 0, n = 0;
            for (QDate m = phase.from; m <= phase.to; m = m.addDays(7)) {
                const int v = complexes(m, last);
                sum += v;
                n += v > 0 ? 1 : 0;
            }
            return n > 0 ? QString::number(qRound(double(sum) / n)) : QString();
        };
        phaseRows.append(Report::cells({phase.name, QString::number(phase.from.daysTo(phase.to) / 7 + 1), mean(7), mean(5)}));
    }
    if (phaseRows.size() > 1)
        doc.table(phaseRows);
    if (phases.size() > 1)
        doc.note(QStringLiteral("GLP Grundlagenphase, ABP Aufbauphase, LAP Phase der Leistungsausprägung"));

    QString note = ro ? maz.note : QString();
    if (!ro && inMaz) {
        for (const MazAthlete &a : Planning::mazAthletes(maz.id)) {
            if (a.athleteId == owner)
                note = a.note;
        }
    }
    if (!note.trimmed().isEmpty())
        doc.note(QStringLiteral("Bemerkung: ") + note.trimmed());
    return Report::toVariant(doc);
}

QVariantMap Plan::intensityBand(int exercise) const
{
    const Rtk::IntensityBand b = Rtk::intensityBand(exercise);
    if (b.name.isEmpty())
        return {{QStringLiteral("has"), false}};
    return {{QStringLiteral("has"), true}, {QStringLiteral("name"), b.name},
            {QStringLiteral("low"), b.low}, {QStringLiteral("high"), b.high},
            {QStringLiteral("text"), QStringLiteral("%1: %2–%3 % des Wettkampfziels (RTK, Aufbautraining)")
                                         .arg(b.name).arg(b.low).arg(b.high)}};
}

QVariantMap Plan::targetCheck(const QString &mazId, const QString &athleteId, double targetSnatch,
                              double targetCleanJerk) const
{
    QVariantMap result{{QStringLiteral("has"), false}};
    const Maz m = Planning::maz(mazId);
    if (!m.from.isValid() || athleteId.isEmpty())
        return result;
    // The yearly bests before the MAZ: what the planning could know
    QList<Competition> before;
    for (const Competition &c : Competitions::forAthlete(athleteId)) {
        if (c.date < m.from)
            before.append(c);
    }
    const QList<Competitions::Point> points = Competitions::bestResults(before, 2);
    QList<double> t, y;
    const Competitions::Point *latest = nullptr;
    for (const Competitions::Point &p : points) {
        if (p.total > 0) {
            t.append(p.date.year());
            y.append(p.total);
            if (p.snatch > 0 && p.cleanJerk > 0)
                latest = &p;
        }
    }
    const Development::Fit f = Development::gompertz(t, y);
    if (!f.ok)
        return result;
    const int year = Planning::mainCompetitionWeek(m, athleteId).addDays(5).year();
    const double expected = Development::value(f, year);
    const double tolerance = qMax(qMax(2 * f.se, 0.03 * expected), 3.0);
    const int total = qRound(expected);
    // Split as the athlete's latest yearly best was
    const double share = latest ? latest->snatch / latest->total : 0.44;
    const int snatch = qRound(total * share);
    result = {{QStringLiteral("has"), true},
              {QStringLiteral("expected"), qRound(expected * 10) / 10.0},
              {QStringLiteral("tolerance"), qRound(tolerance * 10) / 10.0},
              {QStringLiteral("year"), year},
              {QStringLiteral("proposedSnatch"), snatch},
              {QStringLiteral("proposedCleanJerk"), total - snatch}};
    const QString curve = QStringLiteral("Entwicklungskurve (%1 kg für %2)").arg(total).arg(year);
    if (targetSnatch <= 0 || targetCleanJerk <= 0) {
        result.insert(QStringLiteral("verdict"), QString());
        result.insert(QStringLiteral("text"), QStringLiteral("Nach der %1: Vorschlag %2 / %3 kg.")
                                                  .arg(curve).arg(snatch).arg(total - snatch));
        return result;
    }
    const double target = targetSnatch + targetCleanJerk;
    const double diff = target - expected;
    QString verdict, text;
    if (diff > tolerance) {
        verdict = QStringLiteral("high");
        text = QStringLiteral("Zweikampf-Ziel %1 kg liegt %2 kg über der %3.").arg(Steps::kgText(target)).arg(qRound(diff)).arg(curve);
    } else if (diff < -tolerance) {
        verdict = QStringLiteral("low");
        text = QStringLiteral("Zweikampf-Ziel %1 kg liegt %2 kg unter der %3.").arg(Steps::kgText(target)).arg(qRound(-diff)).arg(curve);
    } else {
        verdict = QStringLiteral("ok");
        text = QStringLiteral("Zweikampf-Ziel %1 kg passt zur %2.").arg(Steps::kgText(target)).arg(curve);
    }
    result.insert(QStringLiteral("verdict"), verdict);
    result.insert(QStringLiteral("text"), text);
    return result;
}

QVariantList Plan::plannedSteps(const QString &owner, int exercise, const QString &fromMonday, int weeks) const
{
    const QDate from = isoDate(fromMonday);
    const int n = qBound(0, weeks, 260);
    const QMap<QDate, QList<Step>> steps =
        Planning::plannedSteps(owner, exercise, from, from.addDays(7 * qMax(0, n - 1)));
    QVariantList list;
    for (int i = 0; i < n; ++i) {
        const QDate m = from.addDays(7 * i);
        const QList<Step> s = steps.value(m);
        const Stats st = Steps::compute(s);
        list.append(QVariantMap{{QStringLiteral("monday"), m.toString(Qt::ISODate)},
                                {QStringLiteral("label"), Weeks::label(m)},
                                {QStringLiteral("text"), Planning::stepsText(s)},
                                {QStringLiteral("wh"), st.wh},
                                {QStringLiteral("mhg"), st.mhg},
                                {QStringLiteral("bw"), st.bw},
                                {QStringLiteral("bwText"), Steps::kgText(st.bw)}});
    }
    return list;
}

QString Plan::setPlannedSteps(const QString &owner, int exercise, const QString &monday, const QString &text)
{
    bool ok = false;
    const QList<Step> steps = Planning::parseStepsText(text, &ok);
    if (!ok)
        return QStringLiteral("Bitte Laststufen als kg/Wdh/Sätze eingeben, durch Leerzeichen getrennt, z.B. 80/3/2 82,5/3/2");
    const QDate m = isoDate(monday);
    if (!PlanHistory::instance().change(
            owner, m, m, QStringLiteral("Laststufen TÜ %1, Woche %2").arg(exercise).arg(label(m)), {m, exercise, true},
            [&] { return Planning::setPlannedSteps(owner, exercise, m, steps); }))
        return QStringLiteral("Speichern fehlgeschlagen.");
    emit changed();
    return QString();
}

bool Plan::setWeekLoad(const QString &athleteId, const QString &monday, const QString &load)
{
    const QDate m = isoDate(monday);
    const int value = Planning::loadFromText(load);
    if (athleteId.isEmpty() || !m.isValid() || value < 0)
        return false;
    WeekMeta meta;
    meta.monday = m;
    for (const WeekMeta &w : Planning::meta(athleteId, m, m))
        meta = w;
    if (meta.load == value)
        return true;
    meta.load = value;
    if (!PlanHistory::instance().change(athleteId, m, m, QStringLiteral("Belastung, Woche %1").arg(label(m)), {m},
                                        [&] { return Planning::setMeta(athleteId, meta); }))
        return false;
    emit changed();
    return true;
}

QVariantMap Plan::itpForWeek(const QString &athleteId, const QString &monday, int exercise) const
{
    const QDate m = isoDate(monday);
    WeekTarget t;
    for (const WeekTarget &x : Planning::targets(athleteId, m, m)) {
        if (x.exercise == exercise)
            t = x;
    }
    const QList<Step> steps = Planning::plannedSteps(athleteId, exercise, m, m).value(m);
    return {{QStringLiteral("has"), !t.isEmpty() || !steps.isEmpty()},
            {QStringLiteral("wh"), t.wh},
            {QStringLiteral("mhg"), t.mhg},
            {QStringLiteral("bw"), t.bw},
            {QStringLiteral("mhgText"), Steps::kgText(t.mhg)},
            {QStringLiteral("bwText"), Steps::kgText(t.bw)},
            {QStringLiteral("repsSets"), t.bwReps > 0 ? QStringLiteral("%1/%2").arg(t.bwReps).arg(t.bwSets) : QString()},
            {QStringLiteral("steps"), Planning::stepsText(steps)}};
}

QString Plan::exportMaz(const QUrl &file, const QString &mazId)
{
    BakExport::Filter f;
    f.mode = BakExport::Filter::Maz;
    f.mazId = mazId;
    return BakExport::exportFile(file.toLocalFile(), f).summary();
}

QString Plan::weekLabel(const QString &monday) const
{
    return label(isoDate(monday));
}

QString Plan::mondayFromLabel(const QString &l) const
{
    const QDate d = fromLabel(l);
    return d.isValid() ? d.toString(Qt::ISODate) : QString();
}
