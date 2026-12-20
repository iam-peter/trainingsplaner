#pragma once

#include "planning.h"

#include <QDate>
#include <QList>
#include <QString>

#include <cmath>
#include <limits>

// Training analyses as the old program offered them: per exercise or
// group the weekly figures of a period and their summaries.
namespace Analysis {

enum class Basis { Plan, Actual, Itp };
enum class Reference { Absolute, MazTarget, MazCompetition };

constexpr double none = std::numeric_limits<double>::quiet_NaN();
inline bool has(double v) { return !std::isnan(v); }

// Rows that gather several complexes, beside K1..K7 (-1..-7): the old
// program's K 1-5, K 1-7, Reissen and Stossen (each the exercises of one
// lift in K1-7, as the catalogue sorts them)
enum SumKey { K15 = -15, K17 = -17, SnatchLift = -101, CleanJerkLift = -102 };

struct Params
{
    QString athleteId;
    QDate from;  // Monday
    int weeks = 0;
    Basis basis = Basis::Actual;
    bool groups = false;          // rows K1..K7 instead of exercises
    bool sums = false;            // with groups: the SumKey rows as well
    bool includeCompetitionWeeks = false;
    Reference reference = Reference::Absolute;
    QString mazId;                // for the reference values
    // IDA's "Min zum WoBW": only steps at or above this percent of their
    // exercise's best weight of the week count; 0 all
    int minWeekBest = 0;
};

// One exercise or group over the weeks of a period
struct Row
{
    int key = 0;      // exercise, -1..-7 for K1..K7, or a SumKey
    QString name;
    QList<double> wh, mhg, bw, sg; // per week, none = no value
    QList<double> anw;             // sessions with the row a week (IDA's "Anw")
    QList<int> bwReps, bwSets;     // reps and sets at the week's BW, 0 unknown
    // Per week: tonnage in t, and the share ("Ant") of the WH of K1-5 and
    // of K1-7 in percent; of K1-5 only exercises of K1-5 count
    QList<double> t, share15, share17;
    // Summaries, as the old program's legend:
    // WH:  total, per week, trend per week
    // MHG: best week, period MHG, trend per week
    // BW:  best, MHG of the 30 heaviest attempts, trend per week
    // SG:  mean set size, mean set size of the 30 heaviest, invalid attempts
    double whTotal = none, whPerWeek = none, whTrend = none;
    double mhgMax = none, mhgPeriod = none, mhgTrend = none;
    double bwMax = none, mhgTop30 = none, bwTrend = none;
    double sgMean = none, sgTop30 = none, failed = none;
    // Anw: sessions with it, per week, share of all sessions in percent
    double anwTotal = none, anwPerWeek = none, anwShare = none;
    double tTotal = none, tPerWeek = none, tTrend = none;
    double share15Period = none, share15Trend = none;
    double share17Period = none, share17Trend = none;
    int exercises = 0;    // how many different ones are in it
    bool percent = false; // MHG/BW values in percent of the reference
};

struct Section
{
    QString title;
    QList<QDate> weeks;
    QList<bool> excluded; // competition weeks left out
    int countedWeeks = 0;
    double sessions = 0;  // training sessions in the counted weeks
    QList<Row> rows;
};

// For a framework plan (RO) the athlete is its owner ("#" + MAZ) and the
// basis Itp: MHG and BW are then its own percent values
Section section(const Params &p);

// Least-squares slope through the defined values (per index step)
double slope(const QList<double> &values);

// Reps at each weight per week for one exercise: rows by kg (heaviest
// first), columns the weeks; plus totals
struct LoadTable
{
    QList<QDate> weeks;
    QList<double> kg;
    QList<QList<int>> reps; // [kg index][week index]
    QList<QList<int>> setSize; // the largest set there
    QList<QList<int>> failed;
    QList<int> totals;      // per kg
};
LoadTable loadTable(const QString &athleteId, Variant variant, int exercise, const QDate &from, int weeks,
                    const QList<QDate> &skip = {});

// The heaviest weight per set size (1 to 10 reps a set) of each weight
// exercise in a period, as IDA's "BW/SG": steps whose every attempt
// failed do not count. Weeks in `skip` (competition weeks) are left out.
struct SetSizeBests
{
    int exercise = 0;
    QList<double> kg; // [reps - 1], 0 = no set of that size
};
QList<SetSizeBests> bestBySetSize(const QString &athleteId, Variant variant, const QDate &from, int weeks,
                                  const QList<QDate> &skip = {}, int minWeekBest = 0);

// Sessions with entries per athlete and week: [athlete][week]
QList<int> sessionCounts(const QString &athleteId, const QDate &from, int weeks, Variant variant);

} // namespace Analysis
