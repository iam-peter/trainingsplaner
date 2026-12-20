#pragma once

#include <QObject>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

// QML API for long-term planning (MAZ, RO, ITP). Weeks cross the boundary
// as ISO dates of their Monday, or as labels "10/2027" where typed.
class Plan : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QVariantList mazList READ mazList NOTIFY changed)
    Q_PROPERTY(QVariantList exerciseSets READ exerciseSets CONSTANT)
    // Counts up when there is something else to undo or redo; read with
    // undoLabel(owner) and redoLabel(owner) in a binding
    Q_PROPERTY(int undoRevision READ undoRevision NOTIFY undoChanged)

public:
    explicit Plan(QObject *parent = nullptr);
    // Everything changed outside (Store.dataReplaced): the MAZ list and
    // the grids read again
    Q_INVOKABLE void refresh();

    QVariantList mazList() const;
    QVariantList exerciseSets() const;

    Q_INVOKABLE QVariantMap maz(const QString &id) const;
    // m: {id, name, shortName, sex, from, to, buildUp, peakPhase (week labels), note}
    // and for a new MAZ maybe template: an RTK template's key, its RO then
    // filled in. Returns {id, error}
    Q_INVOKABLE QVariantMap saveMaz(const QVariantMap &m);
    // The RTK's templates for a new MAZ: [{key, text, weeks, buildUp, peak}],
    // buildUp and peak the week of the MAZ they begin in (1 the first), 0 none
    Q_INVOKABLE QVariantList rtkTemplates() const;
    // The RTK's intensity band of an exercise (Aufbautraining): {has, name,
    // low, high (percent of the competition target), text}
    Q_INVOKABLE QVariantMap intensityBand(int exercise) const;
    // A MAZ target against the athlete's development curve (Sandau 2018,
    // from the competitions before the MAZ) for the year of its main
    // competition. A hint, never a block:
    //   {has, expected, tolerance, year, verdict ("ok", "high", "low", ""
    //    without both targets), text, proposedSnatch, proposedCleanJerk}
    // has is false without a curve (fewer than four years of results).
    Q_INVOKABLE QVariantMap targetCheck(const QString &mazId, const QString &athleteId, double targetSnatch,
                                        double targetCleanJerk) const;
    Q_INVOKABLE bool removeMaz(const QString &id);
    Q_INVOKABLE QVariantList mazAthletes(const QString &mazId) const;
    Q_INVOKABLE bool saveMazAthlete(const QVariantMap &a);
    Q_INVOKABLE bool removeMazAthlete(const QString &mazId, const QString &athleteId);
    Q_INVOKABLE QVariantList mazForAthlete(const QString &athleteId) const;

    // Undo and redo the changes to an owner's plan (cells, Vorlage,
    // Skalieren, proposals, Laststufen, Bel.), each owner by itself. The
    // label of the next step is "" without one. undo() and redo() return
    // {monday, exercise (0: several), steps (Laststufen)}, empty when
    // there was nothing.
    int undoRevision() const { return m_undoRevision; }
    Q_INVOKABLE QString undoLabel(const QString &owner) const;
    Q_INVOKABLE QString redoLabel(const QString &owner) const;
    Q_INVOKABLE QVariantMap undo(const QString &owner);
    Q_INVOKABLE QVariantMap redo(const QString &owner);

    Q_INVOKABLE QString roOwner(const QString &mazId) const;
    // Why it cannot be made ("Für … fehlt im MAZ …"), "" when it can
    Q_INVOKABLE QString itpFromRoProblem(const QString &mazId, const QString &athleteId) const;
    // ITP of an athlete from the MAZ's RO
    Q_INVOKABLE bool itpFromRo(const QString &mazId, const QString &athleteId);
    // Scales the plan of an owner: {owner, from, to (Mondays), exercises,
    // wh, mhg, bw (bools), percent (90 = -10 %)}. Returns the number of
    // week targets changed, -1 on error.
    Q_INVOKABLE int scaleTargets(const QVariantMap &p);
    Q_INVOKABLE bool copyPlan(const QString &fromOwner, const QString &fromMonday, const QString &toOwner,
                              const QString &toMonday, int weeks);

    // The plan as a report to print (the old program's "Ansicht"): p is
    // {owner, mazId ("" = the weeks below), from (Monday), weeks,
    // exercises (as in the grid)}. A row per week with Tr.-Wo., Datum,
    // Kal.-Wo., Bel. and WK, the targets of the exercises that have some,
    // K1-7 and K1-5; then K1-7 and K1-5 a week in the MAZ's phases, and
    // the note.
    Q_INVOKABLE QVariantMap planReport(const QVariantMap &p) const;

    // The load chart: an athlete's weeks of a MAZ (mazId), or of weeks
    // from fromMonday, for one exercise. Per week: label, load (h/m/g),
    // the ITP's target and the Ist and the Plan of the exercise (mhg, bw),
    // and of K1-7 (wh); null where there is none. With reference "ziel" or
    // "wk" the weights are in % of the athlete's MAZ target or of the
    // result the MAZ started from. todayIndex: the week of today, -1
    // outside. report: the same numbers as a table.
    // With compareMaz the weeks of that MAZ beside them, its first week at
    // the first: compare {mhg, bw, wh, name}, from compareBasis "R" (its
    // RO, in the athlete's kg), "T" (the ITP) or "I" (Ist).
    Q_INVOKABLE QVariantMap loadCourse(const QString &athleteId, const QString &mazId, const QString &fromMonday,
                                       int weeks, int exercise, const QString &reference,
                                       const QString &compareMaz = QString(),
                                       const QString &compareBasis = QString()) const;
    // A week's target of one exercise in an owner's plan, as one step to
    // undo: {owner, monday, exercise, wh, mhg, bw}. BW's reps and sets stay.
    Q_INVOKABLE bool setWeekTarget(const QVariantMap &p);
    // kg rounded to the weight step of the settings (2.5 or 1 kg)
    Q_INVOKABLE double roundWeight(double kg) const;

    // Planned weight steps per week: [{monday, label, text, wh, mhg, bw}]
    Q_INVOKABLE QVariantList plannedSteps(const QString &owner, int exercise, const QString &fromMonday,
                                          int weeks) const;
    // Returns an error message, empty on success
    Q_INVOKABLE QString setPlannedSteps(const QString &owner, int exercise, const QString &monday,
                                        const QString &text);

    // The ITP of an athlete for one week and exercise, for the week plan:
    // {has, wh, mhg, bw, repsSets, steps}
    Q_INVOKABLE QVariantMap itpForWeek(const QString &athleteId, const QString &monday, int exercise) const;
    // The load of an athlete's week (h, m, g or "" for none), as the ITP's
    // Bel. column; from the week plan. The ITP's other week values stay.
    Q_INVOKABLE bool setWeekLoad(const QString &athleteId, const QString &monday, const QString &load);

    // Exports a MAZ with its athletes and RO; returns a summary
    Q_INVOKABLE QString exportMaz(const QUrl &file, const QString &mazId);

    Q_INVOKABLE QString weekLabel(const QString &monday) const;
    Q_INVOKABLE QString mondayFromLabel(const QString &label) const;

signals:
    void undoFailed(const QString &reason); // as Store's
    void changed();
    void undoChanged();

private:
    int m_undoRevision = 0;
};
