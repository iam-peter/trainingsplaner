#pragma once

#include "model.h"

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>

// Storage in a single SQLite file.
//
// The layout is sql/schema.sql. Its tables hold the old program's data one
// to one, under English names (src/tables.cpp maps them to the old ones).
// Every row carries its last change in changed_at; the importer uses it to
// decide whether an incoming row is newer than the local one.
namespace Database {

// A new file gets the tables; with existingOnly the file must already be
// one of this program's (a project opened from the menu), so no other
// SQLite file is changed by opening it
bool open(const QString &path, QString *error = nullptr, bool existingOnly = false);
void close();
QString path();
// A consistent copy of the open file at path (which must not exist yet)
bool copyTo(const QString &path, QString *error = nullptr);
// The open file's table layout (meta.schema), and the one this program
// writes (sql/schema.sql)
int schemaVersion();
int latestSchemaVersion();

// Every row's last change (changed_at), in whole seconds. Stored and
// exported as "yyyy-MM-dd HH:mm:ss".
QDateTime now();
QString stampText(const QDateTime &time);
QDateTime stampTime(const QString &text); // invalid for unreadable text

// Athletes
QList<Athlete> athletes();
Athlete athlete(const QString &id);
// Inserts when `a.id` is empty (a new id is generated) and returns the id.
QString saveAthlete(const Athlete &a);
// Removes the athlete together with all training data.
bool removeAthlete(const QString &id);
int sessionCount(const QString &athleteId);

// Weeks and sessions
Week loadWeek(const QString &athleteId, const QDate &monday, Variant variant);
// The Monday of the latest week with a session of the variant; invalid
// without any
QDate lastSessionWeek(const QString &athleteId, Variant variant);
bool saveSession(const QString &athleteId, const QDate &monday, Variant variant,
                 const Session &session);
bool removeSession(const QString &athleteId, const QDate &monday, Variant variant, int day,
                   int number);
// Several sessions of a week at once, by day and number the ones to
// remove: all of it is stored, or nothing
bool changeSessions(const QString &athleteId, const QDate &monday, Variant variant,
                    const QList<Session> &save, const QList<QPair<int, int>> &remove);
bool saveWeekNote(const QString &athleteId, const QDate &monday, Variant variant,
                  const QString &note, bool injured);
// Replaces all sessions of a week with the given ones.
bool replaceSessions(const QString &athleteId, const QDate &monday, Variant variant,
                     const QList<Session> &sessions);
// Replaces the sessions of the target week with copies of the source week.
// Returns the number of sessions copied, or -1 on error.
int copyWeek(const QString &fromAthlete, const QDate &fromMonday, Variant fromVariant,
             const QString &toAthlete, const QDate &toMonday, Variant toVariant);

// Records of an athlete with a time range or a date (table athlete_info):
// attributes such as Kader or Verein (art = attribute name, text = value),
// and extra info per day (art = category code, number = value).
struct InfoRecord
{
    QString athleteId;
    QString art;
    QDate from;
    QTime time = QTime(0, 0); // part of the key; midnight: no time given
    QDate to;          // invalid: open end
    QString text;
    double number = 0;
    bool hasNumber = false;
};
QList<InfoRecord> infoRecords(const QString &athleteId, const QString &art);
// All records of these kinds for all athletes (to show current values)
QList<InfoRecord> infoRecords(const QStringList &arts);
bool saveInfoRecord(const InfoRecord &r);
bool removeInfoRecord(const QString &athleteId, const QString &art, const QDate &from,
                      const QTime &time = QTime(0, 0));
// Makes `records` the whole history of one attribute in one step:
// records starting on a day no longer in it are removed
bool replaceInfoRecords(const QString &athleteId, const QString &art,
                        const QList<InfoRecord> &records);
QStringList infoValues(const QString &art); // distinct texts, sorted
// Records of the given kinds dated from..to (inclusive)
QList<InfoRecord> infoRecordsBetween(const QString &athleteId, const QStringList &arts,
                                     const QDate &from, const QDate &to);
// Makes `records` all records of these kinds dated from..to in one step:
// the others in that range are removed, unchanged ones not written again
bool replaceInfoRecordsBetween(const QString &athleteId, const QStringList &arts,
                               const QDate &from, const QDate &to,
                               const QList<InfoRecord> &records);
// The record valid on `date` (from <= date <= to), or nullptr
const InfoRecord *infoAt(const QList<InfoRecord> &records, const QDate &date);
// Sets an attribute from `date` on: the record valid until then ends the day
// before, a new record starts (or the one starting on `date` changes). An
// empty value only ends the current record.
bool setAttribute(const QString &athleteId, const QString &art, const QString &value,
                  const QDate &date);

// Every use of a weight exercise by an athlete between two Mondays
struct ExerciseUse
{
    QDate monday;
    int day = 1;
    int number = 1;
    QList<Step> steps;
};
QList<ExerciseUse> exerciseUses(const QString &athleteId, Variant variant, int exercise,
                                const QDate &fromMonday, const QDate &toMonday);
// The contents of earlier lines of one kind, each once, newest first: for
// weights the athlete's own lines of the exercise; for texts every
// athlete's, the given one's first, of the exercise (exercise < 0: any)
QStringList recentContents(const QString &athleteId, int kind, int exercise, int limit);
// All weight lines of an athlete between two Mondays: (monday, exercise, steps)
struct WeightLine
{
    QDate monday;
    int day = 1;
    int number = 1; // the session of the day
    int exercise = 0;
    QList<Step> steps;
};
QList<WeightLine> weightLines(const QString &athleteId, Variant variant, const QDate &fromMonday,
                              const QDate &toMonday);

// Generic access for the other modules
bool deleteRows(const QString &table, const QString &where, const QVariantList &binds,
                const QDateTime &stamp);
bool recordDeletion(const QString &table, const QVariantList &key, const QDateTime &stamp);
struct Deletion
{
    QStringList key;
    QDateTime stamp;
};
// Deletions logged from `since` on; all of them for an invalid time
QList<Deletion> deletions(const QString &table, const QDateTime &since = {});

// Ends the open transaction. One that cannot be committed (the file is
// locked, the disk full) is rolled back: left open it would take in, and
// lose, everything saved after it.
bool commit();

// Why the last write failed
QString lastError();

} // namespace Database
