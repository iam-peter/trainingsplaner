#include "analysis.h"

#include "catalog.h"
#include "competition.h"
#include "database.h"

#include <QMap>
#include <QSet>
#include <QSqlQuery>

#include <algorithm>

namespace {

using namespace Analysis;

// What one row collects in one week
struct WeekBucket
{
    QList<Step> steps;
    QSet<int> sessions; // day * 10 + number, the sessions it is in
    QList<WeekTarget> targets; // ITP basis
    int wh15 = 0; // the reps of K1-5 among them
};

// The complex of an exercise or of a complex's own number, 0 outside K1-7
int groupOf(int exercise)
{
    if (exercise < 0)
        return -exercise;
    const Exercise *e = Catalog::find(exercise);
    return e && e->group >= 1 && e->group <= Catalog::summaryGroups ? e->group : 0;
}

// The rows an exercise counts in; for an ITP also a complex (-1..-7).
// inComplex is false for a target its complex does not count
QList<int> keysFor(int exercise, const Params &p, bool inComplex = true)
{
    if (!p.groups)
        return exercise > 0 ? QList<int>{exercise} : QList<int>();
    const int g = groupOf(exercise);
    if (g == 0)
        return {};
    QList<int> keys;
    if (inComplex) {
        keys.append(-g);
        if (p.sums) {
            keys.append(K17);
            if (g <= 5)
                keys.append(K15);
        }
    }
    const Exercise *e = p.sums && exercise > 0 ? Catalog::find(exercise) : nullptr;
    if (e && e->lift == Exercise::Snatch)
        keys.append(SnatchLift);
    else if (e && e->lift == Exercise::CleanAndJerk)
        keys.append(CleanJerkLift);
    return keys;
}

QString nameFor(int key)
{
    switch (key) {
    case K15:
        return QStringLiteral("K1-5");
    case K17:
        return QStringLiteral("K1-7");
    case SnatchLift:
        return QStringLiteral("Reißen");
    case CleanJerkLift:
        return QStringLiteral("Stoßen");
    }
    if (key < 0)
        return QStringLiteral("K%1").arg(-key);
    return QStringLiteral("%1 %2").arg(key).arg(Catalog::name(key));
}

// The lines with only the steps at or above `percent` of their
// exercise's best weight of the week (IDA's "Min zum WoBW"); lines left
// without steps go
QList<Database::WeightLine> fromWeekBest(QList<Database::WeightLine> lines, int percent)
{
    if (percent <= 0)
        return lines;
    QMap<QPair<QDate, int>, double> best;
    for (const Database::WeightLine &l : std::as_const(lines)) {
        double &b = best[{l.monday, l.exercise}];
        for (const Step &st : l.steps) {
            if (Steps::validReps(st) > 0)
                b = qMax(b, st.kg);
        }
    }
    QList<Database::WeightLine> kept;
    for (Database::WeightLine l : std::as_const(lines)) {
        const double b = best.value({l.monday, l.exercise});
        QList<Step> steps;
        for (const Step &st : std::as_const(l.steps)) {
            if (st.kg * 100 >= percent * b)
                steps.append(st);
        }
        if (!steps.isEmpty()) {
            l.steps = steps;
            kept.append(l);
        }
    }
    return kept;
}

double maxOf(const QList<double> &v)
{
    double m = none;
    for (double x : v) {
        if (has(x) && (!has(m) || x > m))
            m = x;
    }
    return m;
}

} // namespace

namespace Analysis {

double slope(const QList<double> &values)
{
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int i = 0; i < values.size(); ++i) {
        if (!has(values[i]))
            continue;
        n += 1;
        sx += i;
        sy += values[i];
        sxx += double(i) * i;
        sxy += i * values[i];
    }
    const double d = n * sxx - sx * sx;
    if (n < 2 || d == 0)
        return none;
    return (n * sxy - sx * sy) / d;
}

Section section(const Params &p)
{
    Section s;
    for (int i = 0; i < p.weeks; ++i) {
        const QDate m = p.from.addDays(7 * i);
        s.weeks.append(m);
        const bool comp = !p.includeCompetitionWeeks && Competitions::inWeek(p.athleteId, m);
        s.excluded.append(comp);
        if (!comp)
            ++s.countedWeeks;
    }
    if (p.weeks <= 0)
        return s;
    const QDate to = p.from.addDays(7 * (p.weeks - 1));

    // Collect per row and week
    QMap<int, QMap<int, WeekBucket>> buckets; // key -> week index -> bucket
    QMap<int, QSet<int>> exercises;           // key -> the exercises in it
    QList<int> all15(p.weeks, 0), all17(p.weeks, 0); // WH of K1-5 and K1-7, for the shares
    if (p.basis == Basis::Itp) {
        // A complex planned by itself does not count its exercises again
        const QList<WeekTarget> targets = Planning::targets(p.athleteId, p.from, to);
        QSet<QPair<QDate, int>> inComplex;
        for (const WeekTarget &t : Planning::complexTargets(targets))
            inComplex.insert({t.monday, t.exercise});
        for (const WeekTarget &t : targets) {
            const int i = int(p.from.daysTo(t.monday) / 7);
            const int g = groupOf(t.exercise);
            const bool counts = inComplex.contains({t.monday, t.exercise});
            if (counts) {
                all17[i] += t.wh;
                all15[i] += g <= 5 ? t.wh : 0;
            }
            for (int key : keysFor(t.exercise, p, counts)) {
                WeekBucket &b = buckets[key][i];
                b.targets.append(t);
                b.wh15 += g >= 1 && g <= 5 ? t.wh : 0;
                if (t.exercise > 0 && !s.excluded[i])
                    exercises[key].insert(t.exercise);
            }
        }
    } else {
        const Variant v = p.basis == Basis::Plan ? Variant::Plan : Variant::Actual;
        for (const Database::WeightLine &l : fromWeekBest(Database::weightLines(p.athleteId, v, p.from, to), p.minWeekBest)) {
            const int i = int(p.from.daysTo(l.monday) / 7);
            const int g = groupOf(l.exercise);
            const int wh = Steps::compute(l.steps).wh;
            all17[i] += g >= 1 ? wh : 0;
            all15[i] += g >= 1 && g <= 5 ? wh : 0;
            for (int key : keysFor(l.exercise, p)) {
                WeekBucket &b = buckets[key][i];
                b.steps += l.steps;
                b.sessions.insert(l.day * 10 + l.number);
                b.wh15 += g >= 1 && g <= 5 ? wh : 0;
                if (!s.excluded[i])
                    exercises[key].insert(l.exercise);
            }
        }
        for (int i = 0; i < p.weeks; ++i) {
            if (s.excluded[i])
                continue;
            const Week w = Database::loadWeek(p.athleteId, s.weeks[i], v);
            for (const Session &ses : w.sessions) {
                if (!ses.entries.isEmpty())
                    s.sessions += 1;
            }
        }
    }

    // Reference values for percent
    MazAthlete ref;
    bool hasRef = false;
    if (p.reference != Reference::Absolute && !p.mazId.isEmpty()) {
        for (const MazAthlete &a : Planning::mazAthletes(p.mazId)) {
            if (a.athleteId == p.athleteId) {
                ref = a;
                hasRef = true;
            }
        }
        if (p.reference == Reference::MazCompetition) {
            ref.targetSnatch = ref.compSnatch;
            ref.targetCleanJerk = ref.compCleanJerk;
        }
    }

    for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
        Row r;
        r.key = it.key();
        r.name = nameFor(r.key);
        r.exercises = int(exercises.value(r.key).size());
        const double refKg = !hasRef                  ? 0
                             : r.key == SnatchLift    ? ref.targetSnatch
                             : r.key == CleanJerkLift ? ref.targetCleanJerk
                                                      : Planning::targetFor(ref, r.key);
        r.percent = refKg > 0;
        auto scale = [&](double kg) { return has(kg) && r.percent ? kg * 100.0 / refKg : kg; };

        QList<Step> allSteps;
        double whSum = 0, tonnage = 0, sets = 0, setReps = 0, anwSum = 0;
        double weighted = 0; // ITP: the reps with a MHG
        double wh15 = 0, sum15 = 0, sum17 = 0;
        auto noValue = [&r] {
            for (QList<double> *l : {&r.wh, &r.mhg, &r.bw, &r.sg, &r.anw, &r.t, &r.share15, &r.share17})
                l->append(none);
            r.bwReps.append(0);
            r.bwSets.append(0);
        };
        // The shares of a week; the period's are those of its sums
        auto shares = [&](int i, int wh, int of15) {
            r.share17.append(all17[i] > 0 ? wh * 100.0 / all17[i] : none);
            r.share15.append(all15[i] > 0 && of15 > 0 ? of15 * 100.0 / all15[i] : none);
            wh15 += of15;
        };
        QList<QPair<double, int>> attempts; // (kg, set size), one per valid repetition
        for (int i = 0; i < p.weeks; ++i) {
            const WeekBucket b = it.value().value(i);
            if (s.excluded[i]) {
                noValue();
                continue;
            }
            sum15 += all15[i];
            sum17 += all17[i];
            if (p.basis == Basis::Itp) {
                // Of several targets: their reps, the mean weight of those
                // with one, the heaviest
                int wh = 0, weightedWeek = 0;
                double kg = 0, best = 0, mean = 0;
                WeekTarget top;
                for (const WeekTarget &t : b.targets) {
                    wh += t.wh;
                    mean = qMax(mean, t.mhg);
                    if (t.mhg > 0) {
                        weightedWeek += t.wh;
                        kg += t.wh * t.mhg;
                    }
                    if (t.bw > best) {
                        best = t.bw;
                        top = t;
                    }
                }
                if (wh == 0 && mean == 0 && best == 0) {
                    noValue();
                    continue;
                }
                r.wh.append(wh > 0 ? double(wh) : none);
                r.mhg.append(weightedWeek > 0 ? scale(kg / weightedWeek) : mean > 0 ? scale(mean) : none);
                r.bw.append(best > 0 ? scale(best) : none);
                r.bwReps.append(top.bwReps);
                r.bwSets.append(top.bwSets);
                r.sg.append(none);
                r.anw.append(none);
                r.t.append(kg > 0 ? kg / 1000 : none);
                if (wh > 0)
                    shares(i, wh, b.wh15);
                else {
                    r.share15.append(none);
                    r.share17.append(none);
                }
                whSum += wh;
                tonnage += kg;
                weighted += weightedWeek;
                continue;
            }
            const Stats st = Steps::compute(b.steps);
            allSteps += b.steps;
            // The set size is that of the sets done, failed attempts and all,
            // as in the old program
            int weekSets = 0, weekReps = 0;
            for (const Step &x : b.steps) {
                weekSets += x.sets;
                weekReps += x.reps * x.sets;
                for (int k = 0; k < Steps::validReps(x); ++k)
                    attempts.append({x.kg, x.reps});
            }
            sets += weekSets;
            setReps += weekReps;
            if (st.wh == 0) {
                noValue();
                continue;
            }
            whSum += st.wh;
            tonnage += st.tonnage;
            r.wh.append(st.wh);
            r.mhg.append(scale(st.tonnage / st.wh));
            r.bw.append(scale(st.bw));
            r.bwReps.append(st.bwReps);
            r.bwSets.append(st.bwSets);
            r.t.append(st.tonnage / 1000);
            shares(i, st.wh, b.wh15);
            r.sg.append(weekSets > 0 ? double(weekReps) / weekSets : none);
            r.anw.append(double(b.sessions.size()));
            anwSum += b.sessions.size();
        }
        // An ITP or RO can plan a weight without its reps
        if (whSum <= 0 && !has(maxOf(r.mhg)) && !has(maxOf(r.bw)))
            continue;

        r.whTotal = whSum;
        r.whPerWeek = s.countedWeeks > 0 ? whSum / s.countedWeeks : none;
        r.whTrend = slope(r.wh);
        r.mhgMax = maxOf(r.mhg);
        r.mhgPeriod = tonnage > 0 ? scale(tonnage / (p.basis == Basis::Itp ? weighted : whSum)) : none;
        r.tTotal = tonnage > 0 ? tonnage / 1000 : none;
        r.tPerWeek = tonnage > 0 && s.countedWeeks > 0 ? tonnage / 1000 / s.countedWeeks : none;
        r.tTrend = slope(r.t);
        r.share15Period = sum15 > 0 && wh15 > 0 ? wh15 * 100 / sum15 : none;
        r.share15Trend = slope(r.share15);
        r.share17Period = sum17 > 0 && whSum > 0 ? whSum * 100 / sum17 : none;
        r.share17Trend = slope(r.share17);
        r.mhgTrend = slope(r.mhg);
        r.bwMax = maxOf(r.bw);
        r.bwTrend = slope(r.bw);
        if (p.basis != Basis::Itp) {
            std::sort(attempts.begin(), attempts.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
            const int n = qMin(30, int(attempts.size()));
            double kgSum = 0, sgSum = 0;
            for (int i = 0; i < n; ++i) {
                kgSum += attempts[i].first;
                sgSum += attempts[i].second;
            }
            r.mhgTop30 = n > 0 ? scale(kgSum / n) : none;
            r.sgTop30 = n > 0 ? sgSum / n : none;
            r.sgMean = sets > 0 ? setReps / sets : none;
            int failed = 0;
            for (const Step &x : allSteps)
                failed += x.failed;
            r.failed = failed;
            r.anwTotal = anwSum;
            r.anwPerWeek = s.countedWeeks > 0 ? anwSum / s.countedWeeks : none;
            r.anwShare = s.sessions > 0 ? anwSum * 100.0 / s.sessions : none;
        }
        s.rows.append(r);
    }
    // Groups in order K1..K7, exercises by number
    std::sort(s.rows.begin(), s.rows.end(), [](const Row &a, const Row &b) {
        if ((a.key < 0) != (b.key < 0))
            return a.key < 0;
        return a.key < 0 ? a.key > b.key : a.key < b.key;
    });
    return s;
}

LoadTable loadTable(const QString &athleteId, Variant variant, int exercise, const QDate &from, int weeks,
                    const QList<QDate> &skip)
{
    LoadTable t;
    struct Line { QList<int> reps, setSize, failed; };
    QMap<double, Line> byKg;
    for (int i = 0; i < weeks; ++i)
        t.weeks.append(from.addDays(7 * i));
    if (weeks <= 0)
        return t;
    for (const Database::ExerciseUse &u : Database::exerciseUses(athleteId, variant, exercise, from,
                                                                  from.addDays(7 * (weeks - 1)))) {
        const int w = int(from.daysTo(u.monday) / 7);
        if (skip.contains(u.monday))
            continue;
        for (const Step &s : u.steps) {
            if (Steps::validReps(s) == 0)
                continue;
            Line &line = byKg[s.kg];
            if (line.reps.isEmpty())
                line.reps = line.setSize = line.failed = QList<int>(weeks, 0);
            line.reps[w] += Steps::validReps(s);
            line.setSize[w] = qMax(line.setSize[w], s.reps);
            line.failed[w] += s.failed;
        }
    }
    for (auto it = byKg.cend(); it != byKg.cbegin();) {
        --it;
        t.kg.append(it.key());
        t.reps.append(it.value().reps);
        t.setSize.append(it.value().setSize);
        t.failed.append(it.value().failed);
        int sum = 0;
        for (int v : it.value().reps)
            sum += v;
        t.totals.append(sum);
    }
    return t;
}

QList<SetSizeBests> bestBySetSize(const QString &athleteId, Variant variant, const QDate &from, int weeks,
                                  const QList<QDate> &skip, int minWeekBest)
{
    QMap<int, QList<double>> best;
    if (weeks <= 0)
        return {};
    for (const Database::WeightLine &l : fromWeekBest(
             Database::weightLines(athleteId, variant, from, from.addDays(7 * (weeks - 1))), minWeekBest)) {
        if (skip.contains(l.monday) || !Catalog::isWeightExercise(l.exercise))
            continue;
        for (const Step &st : l.steps) {
            if (st.reps < 1 || st.reps > 10 || st.kg <= 0 || st.sets <= st.failed)
                continue;
            QList<double> &kg = best[l.exercise];
            if (kg.isEmpty())
                kg = QList<double>(10, 0);
            kg[st.reps - 1] = qMax(kg[st.reps - 1], st.kg);
        }
    }
    QList<SetSizeBests> list;
    for (auto it = best.cbegin(); it != best.cend(); ++it)
        list.append({it.key(), it.value()});
    return list;
}

QList<int> sessionCounts(const QString &athleteId, const QDate &from, int weeks, Variant variant)
{
    QList<int> counts(qMax(0, weeks), 0);
    if (weeks <= 0)
        return counts;
    QSqlQuery q;
    q.prepare(QStringLiteral("SELECT monday, COUNT(DISTINCT day || '-' || number) FROM session_entries"
                             " WHERE athlete_id = ? AND variant = ? AND monday BETWEEN ? AND ? GROUP BY monday"));
    q.addBindValue(athleteId);
    q.addBindValue(QString(variantCode(variant)));
    q.addBindValue(from.toString(Qt::ISODate));
    q.addBindValue(from.addDays(7 * (weeks - 1)).toString(Qt::ISODate));
    if (!q.exec())
        return counts;
    while (q.next()) {
        const int w = int(from.daysTo(QDate::fromString(q.value(0).toString(), Qt::ISODate)) / 7);
        if (w >= 0 && w < weeks)
            counts[w] = q.value(1).toInt();
    }
    return counts;
}

} // namespace Analysis
