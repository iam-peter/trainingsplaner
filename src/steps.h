#pragma once

#include <QList>
#include <QString>

// One weight step of an exercise: `sets` sets of `reps` repetitions at `kg`.
// `failed` counts invalid attempts (only meaningful for actual training).
struct Step
{
    double kg = 0; // to 0.1 kg, see Steps::roundKg
    int reps = 0;
    int sets = 0;
    int failed = 0;

    bool isEmpty() const { return kg == 0 && reps == 0 && sets == 0 && failed == 0; }
    bool operator==(const Step &o) const
    {
        return kg == o.kg && reps == o.reps && sets == o.sets && failed == o.failed;
    }
};

// Load figures as the trainers know them:
//   WH  - valid repetitions: sets * reps without the failed attempts
//   MHG - mean bar weight (tonnage / WH, rounded)
//   BW  - best (highest) weight with a valid repetition, with the reps/sets
//         done at it
//   t   - tonnage in kg
struct Stats
{
    int wh = 0;
    double tonnage = 0;
    int mhg = 0;
    double bw = 0;
    int bwReps = 0;
    int bwSets = 0;

    bool isEmpty() const { return wh == 0; }
    QString bwRepsSets() const;
    // "18Wh / 14kg / 0,2t"
    QString summary() const;
};

namespace Steps {

// A weight is kept to 0.1 kg, as the old program stored it
double roundKg(double kg);
// For people: "62,5", "70"
QString kgText(double kg);
// Reads "62,5", "62.5" and "70"; 0 and *ok false when it is no weight
// from 0 to 999.9 kg
double kgValue(const QString &text, bool *ok = nullptr);

// The old program's storage format: steps separated by ';', each nine
// digits KKKK RR SS F (kg * 10, reps per set, sets, failed attempts).
// Sets of more than 99 reps are written as several steps of the same WH.
QList<Step> parse(const QString &text);
QString format(const QList<Step> &steps);
// Until table layout 3 this program wrote KKK RRR SS F, which reads the
// same below 100 reps; text with a set of more is rewritten
QString fromWholeKilos(const QString &text);

// The repetitions of a step that count: none of the failed ones
int validReps(const Step &s);

Stats compute(const QList<Step> &steps);

// The next weight up (direction > 0) or down from `kg` in steps of `step`
// kg: with 2.5 that is 100, 102.5, 105 ...
double nextWeight(double kg, double step, int direction);

// The jump an athlete usually makes from one weight step to the next: the
// most frequent rise between neighbouring steps of the given lines, the
// smaller one on a tie; 0 when no line has two rising steps. Lines from
// before half kilos were stored have a 2.5 kg grid as whole kg (70, 72,
// 75, 77), so their rises alternate 2 and 3 (or 7 and 8): seen both, they
// count as 2.5 (7.5).
double usualJump(const QList<QList<Step>> &lines);

// The weight proposed after kg with that jump. With a jump of halves a
// whole 72 stands for the 72.5 of such an old line: 72 + 2.5 gives 75
double proposedWeight(double kg, double jump);

} // namespace Steps
