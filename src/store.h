#pragma once

#include "bakimport.h"
#include "model.h"

#include <QHash>
#include <QImage>
#include <QObject>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <optional>

// The QML-facing API. Dates cross the boundary as ISO strings
// ("2026-11-09"), the week variant as "P" (plan) or "I" (actual).
class Store : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QVariantList athletes READ athletes NOTIFY athletesChanged)
    Q_PROPERTY(QVariantList catalog READ catalog CONSTANT)
    // Athletes after the filter from the settings (Kader, sex)
    Q_PROPERTY(QVariantList selectableAthletes READ selectableAthletes NOTIFY athletesChanged)
    // Kader, Verein, ...: attributes with a history
    Q_PROPERTY(QStringList attributeNames READ attributeNames CONSTANT)
    Q_PROPERTY(QStringList competitionTypes READ competitionTypes CONSTANT)
    // Kinds of calendar entries beside competitions: Lehrgang, Diagnostik/Test
    Q_PROPERTY(QStringList eventKinds READ eventKinds CONSTANT)
    Q_PROPERTY(QString filterKader READ filterKader WRITE setFilterKader NOTIFY athletesChanged)
    Q_PROPERTY(int filterSex READ filterSex WRITE setFilterSex NOTIFY athletesChanged)
    // Categories of extra info: [{name, code, unit, decimals, aggregate (MAX/MIN/SUM)}]
    Q_PROPERTY(QVariantList infoCategories READ infoCategories WRITE setInfoCategories NOTIFY settingsChanged)
    Q_PROPERTY(QString trainer READ trainer WRITE setTrainer NOTIFY settingsChanged)
    Q_PROPERTY(QString organisation READ organisation WRITE setOrganisation NOTIFY settingsChanged)
    Q_PROPERTY(QString databasePath READ databasePath NOTIFY projectChanged)
    // The open project (its file's name without the folder and ending) and
    // the ones opened before it, newest first: [{ path, name }]
    Q_PROPERTY(QString projectName READ projectName NOTIFY projectChanged)
    Q_PROPERTY(QString projectFolder READ projectFolder NOTIFY projectChanged)
    Q_PROPERTY(QVariantList recentProjects READ recentProjects NOTIFY projectChanged)
    // Print options as in WeekReport::Options, margins in whole mm
    Q_PROPERTY(QVariantMap printOptions READ printOptions WRITE setPrintOptions NOTIFY settingsChanged)
    // Default times of the 1st-3rd session: [{from, to}, ...]
    Q_PROPERTY(QVariantList sessionTimes READ sessionTimes WRITE setSessionTimes NOTIFY settingsChanged)
    // Steps for the arrow keys in weight fields and for computed weights: 2.5 or 1
    Q_PROPERTY(double weightStep READ weightStep WRITE setWeightStep NOTIFY settingsChanged)
    // Rows of sessions the week plan shows at least: 1-3, WinWoTA's 2 unless set
    Q_PROPERTY(int sessionsPerDay READ sessionsPerDay WRITE setSessionsPerDay NOTIFY settingsChanged)
    // The week plan shows the week before above the week ("Vorwoche")
    Q_PROPERTY(bool showPreviousWeek READ showPreviousWeek WRITE setShowPreviousWeek NOTIFY settingsChanged)
    // The DM Nachwuchs norms, editable: [{sex, ageClass 14/15/16,
    // weightClass "-65" or body weight "46", total}], the DGJ's of August
    // 2026 until changed
    Q_PROPERTY(QVariantList dmNorms READ dmNorms WRITE setDmNorms NOTIFY settingsChanged)
    // The DGJ's national youth competitions to pick: [{text, type, note}]
    Q_PROPERTY(QVariantList youthCompetitions READ youthCompetitions CONSTANT)
    Q_PROPERTY(QString clipboardLabel READ clipboardLabel NOTIFY clipboardChanged)
    Q_PROPERTY(QString sessionClipboardLabel READ sessionClipboardLabel NOTIFY clipboardChanged)
    // What Ctrl+Z / Ctrl+Y would do, "" when there is nothing
    Q_PROPERTY(QString undoLabel READ undoLabel NOTIFY undoChanged)
    Q_PROPERTY(QString redoLabel READ redoLabel NOTIFY undoChanged)
    // No data yet and the welcome dialog not answered
    Q_PROPERTY(bool firstStart READ firstStart NOTIFY settingsChanged)
    Q_PROPERTY(bool hasDemoData READ hasDemoData NOTIFY athletesChanged)
    // "system", "light", "dark" or "classic"; changes the colours at once
    Q_PROPERTY(QString colorScheme READ colorScheme WRITE setColorScheme NOTIFY settingsChanged)
    // The old program's colours are in use (chosen, or --farbschema klassisch)
    Q_PROPERTY(bool classicColors READ classicColors NOTIFY settingsChanged)
    Q_PROPERTY(int dataVersion READ dataVersion NOTIFY dataChanged)

public:
    explicit Store(QObject *parent = nullptr);

    QVariantList athletes() const;
    QVariantList catalog() const;
    QVariantList selectableAthletes() const;
    QStringList attributeNames() const;
    QStringList competitionTypes() const;
    QStringList eventKinds() const;
    QString filterKader() const;
    void setFilterKader(const QString &v);
    int filterSex() const; // -1 all, 0 men, 1 women
    void setFilterSex(int v);
    QVariantList infoCategories() const;
    void setInfoCategories(const QVariantList &v);
    QString trainer() const;
    void setTrainer(const QString &v);
    QString organisation() const;
    void setOrganisation(const QString &v);
    QString databasePath() const;
    QString projectName() const;
    QString projectFolder() const;
    QVariantList recentProjects() const;

    // Projects: one database file each. Every change is saved at once, so
    // there is no "save"; these switch the program to another file and
    // return "" or why they could not. file is a path or a file: URL.
    // A new project starts empty; the file must not exist yet
    Q_INVOKABLE QString newProject(const QString &file);
    // A project saved before
    Q_INVOKABLE QString openProject(const QString &file);
    // A copy of the open project, which the program then works in
    Q_INVOKABLE QString saveProjectAs(const QString &file);
    // Opens the project at start: the last one, else the usual file in the
    // user profile. When the last one is not there (a USB stick not plugged
    // in) or cannot be opened, missing names it and reason says why; it
    // stays the last one until the user decides otherwise (keepProject).
    struct Start
    {
        bool ok = false;
        QString path, error; // what was opened, or why nothing could be
        QString missing, reason;
    };
    static Start openStartProject(const QString &usual);
    // The open project is the one to start with from now on
    Q_INVOKABLE void keepProject();
    static void rememberProject(const QString &path);
    // After an import into the open project: what came in keeps the time of
    // its change, so the next export of changes has to start before it
    static void noteImport(const BakImport::Result &r);
    QVariantMap printOptions() const;
    void setPrintOptions(const QVariantMap &v);
    QVariantList sessionTimes() const;
    void setSessionTimes(const QVariantList &v);
    double weightStep() const;
    void setWeightStep(double v);
    int sessionsPerDay() const;
    void setSessionsPerDay(int n);
    bool showPreviousWeek() const;
    void setShowPreviousWeek(bool on);
    QVariantList dmNorms() const;
    void setDmNorms(const QVariantList &norms);
    QVariantList youthCompetitions() const;
    // The DGJ's norms of January 2020, for going back to them
    Q_INVOKABLE QVariantList defaultDmNorms() const;
    // Next weight up or down by weightStep, rounded to whole kg (100, 102, 105, 107 ...)
    Q_INVOKABLE double stepWeight(double kg, int direction) const;
    // How much this athlete usually adds from one weight step to the next
    // in this exercise, from the half year up to the week (Plan and Ist);
    // without such steps the athlete's usual jump in any exercise, else 5
    Q_INVOKABLE double usualJump(const QString &athleteId, const QString &monday, int exercise) const;
    // A weight as text ("62,5") and back, 0 for what is none
    Q_INVOKABLE QString kgText(double kg) const { return Steps::kgText(kg); }
    Q_INVOKABLE double kgValue(const QString &text) const { return Steps::kgValue(text); }
    // The weight after kg with that jump (Steps::proposedWeight)
    Q_INVOKABLE double proposedWeight(double kg, double jump) const { return Steps::proposedWeight(kg, jump); }
    QString clipboardLabel() const;
    QString sessionClipboardLabel() const { return m_sessionClipLabel; }
    QString undoLabel() const;
    bool firstStart() const;
    QString colorScheme() const;
    bool classicColors() const;
    void setColorScheme(const QString &scheme);
    bool hasDemoData() const;
    Q_INVOKABLE void finishFirstStart();
    // Invented athletes with a few weeks around today, to try the program.
    // Returns the id of the first one.
    Q_INVOKABLE QString createDemoData();
    Q_INVOKABLE void removeDemoData();
    QString redoLabel() const;
    int dataVersion() const { return m_dataVersion; }

    // Weeks and sessions
    Q_INVOKABLE QVariantMap week(const QString &athleteId, const QString &monday,
                                 const QString &variant) const;
    Q_INVOKABLE QVariantMap session(const QString &athleteId, const QString &monday,
                                    const QString &variant, int day, int number) const;
    // A session with nothing in it (no exercise, time or note) is not
    // kept: saving it removes the one there was
    // Why a save returned false, for people
    Q_INVOKABLE QString saveError() const;
    Q_INVOKABLE bool saveSession(const QString &athleteId, const QString &monday,
                                 const QString &variant, const QVariantMap &session);
    Q_INVOKABLE bool removeSession(const QString &athleteId, const QString &monday,
                                   const QString &variant, int day, int number);
    // A session dragged to another place of the same week, or copied there
    // (Ctrl held); only onto a place without a session. One step to undo.
    Q_INVOKABLE bool moveSession(const QString &athleteId, const QString &monday,
                                 const QString &variant, int fromDay, int fromNumber, int toDay,
                                 int toNumber, bool copy = false);
    Q_INVOKABLE bool saveWeekNote(const QString &athleteId, const QString &monday,
                                  const QString &variant, const QString &note, bool injured);
    Q_INVOKABLE void copyWeek(const QString &athleteId, const QString &monday,
                              const QString &variant);
    // Returns the number of sessions pasted, -1 on error.
    Q_INVOKABLE int pasteWeek(const QString &athleteId, const QString &monday,
                              const QString &variant);
    // One session: copied as it is now, pasted in place of the target session
    Q_INVOKABLE void copySession(const QString &athleteId, const QString &monday,
                                 const QString &variant, int day, int number);
    Q_INVOKABLE bool pasteSession(const QString &athleteId, const QString &monday,
                                  const QString &variant, int day, int number);
    // Takes the planned session over as the actual one ("Ist = Plan")
    Q_INVOKABLE bool planToActual(const QString &athleteId, const QString &monday, int day,
                                  int number);
    // The planned sessions of the week up to a date (ISO, inclusive)
    // without an actual one: [{day, number}]. "offen" in the month view
    // counts the days before today only; here today belongs to them, so
    // the evening's session can be taken over too.
    Q_INVOKABLE QVariantList openSessions(const QString &athleteId, const QString &monday,
                                          const QString &until) const;
    // Takes them all over as actual ones, as one step to undo. Returns
    // how many.
    Q_INVOKABLE int openToActual(const QString &athleteId, const QString &monday,
                                 const QString &until);

    // Undo and redo the changes to sessions (save, delete, paste, Ist = Plan).
    // Return the week that changed {athleteId, monday, variant, label}, or an
    // empty map when there was nothing to do.
    Q_INVOKABLE QVariantMap undo();
    Q_INVOKABLE QVariantMap redo();

    // One exercise across the week ("Erfassung TÜ")
    Q_INVOKABLE QVariantMap exerciseWeek(const QString &athleteId, const QString &monday,
                                         const QString &variant, int exercise) const;
    Q_INVOKABLE bool saveExerciseWeek(const QString &athleteId, const QString &monday,
                                      const QString &variant, int exercise,
                                      const QVariantList &rows);

    // Competitions, newest first: [{date, dateText, time, type, typeName, name, place,
    // bodyWeight, snatch: [3], cleanJerk: [3], bestSnatch, bestCleanJerk, total, note}]
    Q_INVOKABLE QVariantList competitions(const QString &athleteId) const;
    // Returns an error message, empty on success; oldDate/oldTime identify an edited entry
    Q_INVOKABLE QString saveCompetition(const QVariantMap &c, const QString &oldDate, const QString &oldTime);
    Q_INVOKABLE bool removeCompetition(const QString &athleteId, const QString &date, const QString &time);
    // Totals over years: period 0 each, 1 half year, 2 year; types: indexes to include.
    // {labels, total, snatch, cleanJerk, norms}; norms: [{key ("nk1", "pk",
    // "winwota"), name, value (kg, 0 none), tip}] for the latest competition
    // The best results per competition, half year or year. With curve and
    // yearly results also the development curve after Sandau (2018), a
    // Gompertz fit, for the total and the body weight: two years ahead
    // (labels go on), with a band of ± its standard error, and the weight
    // classes around the body weight:
    //   curve, curveLower, curveUpper, curveText; bodyWeight, bodyCurve,
    //   bodyLower, bodyUpper, bodyText, classLimits [kg]
    Q_INVOKABLE QVariantMap competitionTrend(const QString &athleteId, int fromYear, int toYear,
                                             int period, const QVariantList &types, bool curve = false) const;

    // Earlier uses of an exercise up to the given week (newest first):
    // [{week, day, monday, bw, mhg, wh, repsSets, steps ("13/4/3  15/3/2")}]
    // Earlier texts of an AMKT exercise (kind 1) or free texts (kind 2,
    // exercise ignored), each once, the athlete's newest first:
    // [{text, totalReps}]
    Q_INVOKABLE QVariantList recentTexts(const QString &athleteId, int kind, int exercise) const;
    // The athlete's earlier weight steps of the exercise, each sequence
    // once, newest first: [{text: "50/5/2  55/3/2", steps: [{kg, reps, sets}]}]
    Q_INVOKABLE QVariantList recentSteps(const QString &athleteId, int exercise) const;
    // What a week is seen against:
    //   previous: last week, its Ist where it has one, else its Plan:
    //     {has, label, variant, perExercise {ex: stats}, k17, k15, groups [stats x7]}
    //   target: the ITP's targets for the week:
    //     {has, perExercise {ex: {wh, mhg, bw, repsSets}}, k17 {wh, mhg, bw}, groups [wh x7, 0 = none]}
    //   maz: the athlete's MAZ around the week: {has, name, shortName, week, weeks, phase,
    //     countdown (Tr.-Wo., the weeks to the main competition, 0 after it)}
    //   load, position: the ITP's "Bel." and "WK" of the week (0 / "" when not set)
    //   loadText: the load as h / m / g (Planning::loadText)
    //   next: the next competition from the week's Monday on: {has, name, date, days}
    Q_INVOKABLE QVariantMap weekContext(const QString &athleteId, const QString &monday) const;
    // The athletes given as a list to print or copy (IDA's Sportlerliste):
    // name, born, this year's AK, Kader, Verein, the weight class of the
    // last body weight, the best snatch, clean & jerk and total with the
    // year of the total. A report as Analysis builds them.
    Q_INVOKABLE QVariantMap athleteListReport(const QVariantList &ids) const;
    // "Letzter Eintrag": the Monday ("yyyy-MM-dd") of the latest week with
    // a session of the variant ("P" or "I"), "" without any
    Q_INVOKABLE QString lastEntryWeek(const QString &athleteId, const QString &variant) const;
    // A month as weeks for the month view, for one athlete or (allAthletes)
    // the competitions of all athletes chosen in the settings' filter:
    //   {title, weeks: [{monday, label, load, position, countdown, whPlan, whActual, phase,
    //     days: [{date, day, inMonth, sessions: [{number, state, wh}],
    //             competitions: [{athleteId, athlete, date, time, type,
    //                             typeName, name, place, hasResult}]}]}],
    //    upcoming: the next competitions from today, report: for printing}
    // A session's state: "done" (Ist after a Plan), "free" (Ist without a
    // Plan), "planned", "open" (planned, in the past, no Ist)
    Q_INVOKABLE QVariantMap month(const QString &athleteId, const QString &firstOfMonth, bool allAthletes) const;
    // An athlete as a youth athlete on a date: {ageClass, youth (up to AK
    // 17), weightClass, dm: {applies (AK 16-17), norm, best, bestDate,
    // reached, text}}; the weight class from the MAZ, else the last body
    // weight at a competition
    Q_INVOKABLE QVariantMap youthStatus(const QString &athleteId, const QString &date) const;
    // Why a competition on a date breaks the one-per-week rule for youth
    // athletes ("" when it does not); oldDate: the competition moved
    Q_INVOKABLE QString weekConflict(const QString &athleteId, const QString &date, const QString &oldDate,
                                     const QString &oldTime = QString()) const;
    // A competition's date, type, name and place, keeping its results;
    // old date and time "" for a new one
    // A calendar entry: {id ("" new), athleteId, kind (1 Lehrgang, 2
    // Diagnostik/Test), from, to ("dd.MM.yyyy", to "" one day), title,
    // place, note}. Returns "" or what is wrong.
    Q_INVOKABLE QString saveEvent(const QVariantMap &e);
    Q_INVOKABLE bool removeEvent(const QString &id);
    // One entry as for saveEvent, with from/to as "dd.MM.yyyy"
    Q_INVOKABLE QVariantMap event(const QString &id) const;
    Q_INVOKABLE QString saveCompetitionDate(const QString &athleteId, const QString &date, int type,
                                            const QString &name, const QString &place,
                                            const QString &oldDate, const QString &oldTime);
    Q_INVOKABLE QVariantList exerciseHistory(const QString &athleteId, const QString &monday,
                                             const QString &variant, int exercise, int weeks) const;
    // Per week up to the given one (oldest first): {labels, wh, mhg, bw}
    Q_INVOKABLE QVariantMap exerciseTrend(const QString &athleteId, const QString &monday,
                                          const QString &variant, int exercise, int weeks) const;

    // Live figures for the session editor
    Q_INVOKABLE QVariantMap stats(const QVariantList &steps) const;
    // Per exercise figures of the week, with the given session replaced by `entries`.
    Q_INVOKABLE QVariantMap weekStats(const QString &athleteId, const QString &monday,
                                      const QString &variant, int day, int number,
                                      const QVariantList &entries) const;

    // Athletes
    Q_INVOKABLE QString saveAthlete(const QVariantMap &athlete);
    Q_INVOKABLE bool removeAthlete(const QString &athleteId);
    Q_INVOKABLE int sessionCount(const QString &athleteId) const;
    Q_INVOKABLE QStringList attributeValues(const QString &art) const;

    // Extra info per day (Zusatzinfo)
    // [{date ("yyyy-MM-dd"), dateText, time ("HH:mm"), code, name, unit, value (number), valueText}]
    Q_INVOKABLE QVariantList dayInfo(const QString &athleteId, const QString &monday) const;
    // Saves all entries of the week [{date ("yyyy-MM-dd"), time ("HH:mm" or
    // empty), code, value (text, "74,5")}] after checking every row (rows
    // without a value are left out); the error names the row, nothing is
    // saved then
    Q_INVOKABLE QString saveWeekInfo(const QString &athleteId, const QString &monday,
                                     const QVariantList &rows);
    // "Körpergewicht 74,5 kg · Creatin 15 g" for the week (aggregated per category)
    Q_INVOKABLE QString weekInfoSummary(const QString &athleteId, const QString &monday) const;
    // Sets the given attributes from today on, keeping the history
    Q_INVOKABLE bool setAthleteAttributes(const QString &athleteId, const QVariantMap &values);
    // [{from, to, text}] with dates as "dd.MM.yyyy"
    Q_INVOKABLE QVariantList attributeHistory(const QString &athleteId, const QString &art) const;
    // Saves the whole history [{from, to, text}] (dates "d.M.yyyy"; rows
    // with nothing filled in are left out) after checking every row; the
    // error names the row, nothing is saved then
    Q_INVOKABLE QString saveAttributeHistory(const QString &athleteId, const QString &art,
                                             const QVariantList &rows);

    // Dates
    Q_INVOKABLE QString today() const;
    Q_INVOKABLE QString mondayOf(const QString &date) const;
    Q_INVOKABLE QString addWeeks(const QString &monday, int weeks) const;
    Q_INVOKABLE QString weekLabel(const QString &monday) const;
    Q_INVOKABLE QString weekFromLabel(const QString &label) const;
    Q_INVOKABLE QString weekRange(const QString &monday) const;
    Q_INVOKABLE QString dayName(int day) const;
    Q_INVOKABLE QString dayDate(const QString &monday, int day) const;
    Q_INVOKABLE QString formatDate(const QString &isoDate) const;
    // "24.03.2001" -> "2001-03-24"; "" when invalid
    Q_INVOKABLE QString parseDate(const QString &text) const;
    Q_INVOKABLE QString exerciseName(int id) const;
    // One exercise as in catalog ({ id, name, group, text }), null for
    // none: reading catalog makes the whole list each time
    Q_INVOKABLE QVariant exerciseInfo(int id) const;

    // Import, print, export
    Q_INVOKABLE QString importBak(const QUrl &file, bool ignoreTimestamps = false);
    // mode: "all", "since" (since = "dd.MM.yyyy" and "HH:mm"), "athlete"
    // (athleteId, week labels from/to). Returns a summary.
    Q_INVOKABLE QString exportBak(const QUrl &file, const QString &mode, const QString &sinceDate,
                                  const QString &sinceTime, const QString &athleteId,
                                  const QString &fromWeek, const QString &toWeek);
    Q_INVOKABLE QUrl suggestedExportUrl() const;
    // When the last export was written, "dd.MM.yyyy HH:mm", or empty
    // The last export of this project that took everything up to then: one
    // athlete's weeks do not count, nor do changes from later on
    Q_INVOKABLE QString lastExport() const;
    // Prints an image (a chart), fitted to the page
    Q_INVOKABLE bool printImage(const QImage &image, const QString &title);
    Q_INVOKABLE bool printWeek(const QString &athleteId, const QString &monday,
                               const QString &variant);
    Q_INVOKABLE QUrl suggestedPdfUrl(const QString &athleteId, const QString &monday) const;
    // Returns an empty string on success, otherwise an error message.
    Q_INVOKABLE QString exportPdf(const QString &athleteId, const QString &monday,
                                  const QString &variant, const QUrl &file, bool open);

signals:
    // A step could not be taken back or forward again, and why; the week
    // and the steps are as before
    void undoFailed(const QString &reason);
    // A competition has another date: forms that hold it follow
    void competitionMoved(const QString &athleteId, const QString &oldDate, const QString &time, const QString &date);
    void athletesChanged();
    void settingsChanged();
    void clipboardChanged();
    void undoChanged();
    void dataChanged();
    void projectChanged();
    // Much changed at once (another project, an import, example data):
    // what keeps its own copy reads again
    void dataReplaced();

private:
    void bump();
    // Opens path in place of the open file, the open one again when it fails
    QString switchProject(const QString &path, bool existingOnly);
    // Runs op, which changes one week, and records the change for undo
    bool changeWeek(const QString &label, const QString &athleteId, const QString &monday,
                    const QString &variant, const std::function<bool()> &op);
    void clearUndo(const QString &athleteId = QString());
    Week loadWeek(const QString &athleteId, const QString &monday, const QString &variant) const;

    int m_dataVersion = 0;
    // Proposals asked for by every line of the open session, kept until
    // the data changes: usualJump by "athlete|monday|exercise",
    // recentSteps by "athlete|exercise"
    mutable QHash<QString, double> m_jumpCache;
    mutable QHash<QString, QVariantList> m_stepsCache;
    struct Clip
    {
        QString athleteId;
        QDate monday;
        Variant variant = Variant::Plan;
    };
    std::optional<Clip> m_clip;
    std::optional<Session> m_sessionClip;
    QString m_sessionClipLabel;

    struct WeekChange
    {
        QString label;
        QString athleteId;
        QDate monday;
        Variant variant = Variant::Plan;
        QList<Session> before;
        QList<Session> after;
    };
    QList<WeekChange> m_undo;
    QList<WeekChange> m_redo;
    QVariantMap restore(bool back);
};
