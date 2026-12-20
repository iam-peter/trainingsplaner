#include "bakexport.h"
#include "bakimport.h"
#include "calendarevents.h"
#include "competition.h"
#include "planning.h"
#include "analysis.h"
#include "database.h"
#include "development.h"
#include "exerciseweek.h"
#include "ket.h"
#include "model.h"
#include "steps.h"
#include "tmk.h"
#include "update.h"
#include "weekreport.h"
#include "report.h"
#include "youth.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPageLayout>
#include <QPaintEngine>
#include <QPdfWriter>
#include <QTimeZone>

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

class TestCore : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void parseSteps();
    void formatSteps();
    void loadLetters();
    void jumpOnHalfGrid();
    void youthRules();
    void tmkCaps();
    void tmkVolumes();
    void etappen();
    void statsMatchOldProgram();
    void entryEncoding();
    void weekLabels();
    void bakParser();
    void importAndMerge();
    void oldFormatColumns();
    void oldFormatConversion();
    void ownOlderFile();
    void migrateLayout2();
    void halfKilos();
    void failedReps();
    void otherLayoutRefused();
    void projectFilesOnly();
    void saveAndLoadSession();
    void copyWeek();
    void weekSummary();
    void exerciseWeekRows();
    void nextWeight();
    void printWithAllOptions();
    void exportRoundTrip();
    void printLongSteps();
    void printOnlyAmkt();
    void printHeaderApart();
    void printLongSessionNote();
    void printSummaryFits();
    void importLargeFile();
    void infoDecimals();
    void exportRestored();
    void importNothingOfDeleted();
    void importKeepsDeletions();
    void exportOtherScripts();
    void lineNotes();
    void calendarEvents();
    void reportRoundTripAndPdf();
    void bvdgSampleWeeks();
    void attributesWithHistory();
    void competitions();
    void planningBasics();
    void itpFromRo();
    void scalePlan();
    void countdown();
    void developmentCurve();
    void sectionAnalysis();
    void exerciseWeekApply();
    void compareVersions();
    void times();
    void stamps();
    void parseRelease();

private:
    QTemporaryDir m_dir;
};

void TestCore::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QString error;
    QVERIFY2(Database::open(m_dir.filePath(QStringLiteral("test.sqlite")), &error),
             qPrintable(error));
}

void TestCore::cleanupTestCase()
{
    Database::close();
}

// The load of a week as h / m / g; the numbers are an assumption until
// checked against WinWoTA, so the mapping is tested in both directions
// The DGJ's rules: age class by year, the IWF's youth weight classes from
// August 2026, the DM Nachwuchs norms by weight class (AK 16-17) and by
// body weight (AK 14-15)
// The Trainingsmittelkatalog 2018 as caps: its cells read, the complexes
// of an age, and the RTK's framework plans within it but for the
// competition
void TestCore::tmkCaps()
{
    QCOMPARE(Tmk::stage(9), Tmk::Kinder);
    QCOMPARE(Tmk::stage(13), Tmk::Kinder);
    QCOMPARE(Tmk::stage(14), Tmk::Schueler);
    QCOMPARE(Tmk::stage(17), Tmk::Jugend);
    QCOMPARE(Tmk::stage(18), Tmk::Junioren);
    QCOMPARE(Tmk::stage(23), Tmk::U23);
    QCOMPARE(Tmk::stage(24), Tmk::Senioren);
    QCOMPARE(Tmk::stageName(Tmk::Schueler), QStringLiteral("Schüler (AK 14–15)"));

    // "95/2": BW and set size; a range up to its end; ">100" no cap
    Tmk::Entry e = Tmk::entry(1, Tmk::Schueler);
    QVERIFY(e.allowed);
    QCOMPARE(e.bw, 95);
    QCOMPARE(e.text, QStringLiteral("95/2"));
    QCOMPARE(Tmk::entry(1, Tmk::Junioren).bw, 101);
    QCOMPARE(Tmk::entry(3, Tmk::Senioren).bw, 100);
    QCOMPARE(Tmk::entry(29, Tmk::U23).bw, 0);
    QVERIFY(Tmk::entry(29, Tmk::U23).allowed);
    QCOMPARE(Tmk::entry(17, Tmk::Senioren).bw, 140);
    // Hatched: Lastheben before the Junioren, Halbkniebeuge never; the
    // AMKT has no percent
    QVERIFY(!Tmk::entry(15, Tmk::Jugend).allowed);
    QVERIFY(Tmk::entry(15, Tmk::Junioren).allowed);
    for (int s = Tmk::Kinder; s <= Tmk::Senioren; ++s)
        QVERIFY(!Tmk::entry(21, Tmk::Stage(s)).allowed);
    QVERIFY(!Tmk::entry(30, Tmk::Kinder).allowed);
    QCOMPARE(Tmk::entry(30, Tmk::Schueler).bw, 0);
    QVERIFY(Tmk::entry(30, Tmk::Schueler).allowed);
    QVERIFY(Tmk::entry(99, Tmk::Kinder).allowed);

    // Complexes: K3 from the Schüler, K6 from the Jugend, K4 from the
    // Junioren; K5 and K7 for children too
    QVERIFY(!Tmk::entry(-3, Tmk::Kinder).allowed);
    QVERIFY(Tmk::entry(-3, Tmk::Schueler).allowed);
    QVERIFY(!Tmk::entry(-6, Tmk::Schueler).allowed);
    QVERIFY(Tmk::entry(-6, Tmk::Jugend).allowed);
    QVERIFY(!Tmk::entry(-4, Tmk::Jugend).allowed);
    QVERIFY(Tmk::entry(-4, Tmk::Junioren).allowed);
    QVERIFY(Tmk::entry(-5, Tmk::Kinder).allowed);
    QVERIFY(Tmk::entry(-7, Tmk::Kinder).allowed);
    QCOMPARE(Tmk::notForStage(-4, Tmk::Jugend),
             QStringLiteral("K4 ist im TMK 2018 nicht für Jugend (AK 16–17) vorgesehen."));
    QCOMPARE(Tmk::notForStage(-4, Tmk::Junioren), QString());

    QVERIFY(Tmk::exemptInCompetition(1, QStringLiteral("HWK")));
    QVERIFY(Tmk::exemptInCompetition(3, QStringLiteral(" wk")));
    QVERIFY(!Tmk::exemptInCompetition(4, QStringLiteral("HWK")));
    QVERIFY(!Tmk::exemptInCompetition(1, QStringLiteral("LG")));

    // The RTK's plans: U13 for Kinder, U15 Schüler, U17 Jugend, U20
    // Junioren. Nothing of another age, no BW above the cap but in the
    // competition.
    QFile f(QStringLiteral(":/rtk-ro.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonArray templates = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("templates")).toArray();
    QCOMPARE(templates.size(), 4);
    const Tmk::Stage stages[] = {Tmk::Kinder, Tmk::Schueler, Tmk::Jugend, Tmk::Junioren};
    int checked = 0;
    for (int i = 0; i < 4; ++i) {
        for (const QJsonValue &r : templates[i].toObject().value(QStringLiteral("rows")).toArray()) {
            const QJsonObject row = r.toObject();
            const QString position = row.value(QStringLiteral("position")).toString();
            const QJsonObject complexes = row.value(QStringLiteral("complexes")).toObject();
            for (auto it = complexes.begin(); it != complexes.end(); ++it)
                QVERIFY(Tmk::entry(-it.key().toInt(), stages[i]).allowed);
            const QJsonObject exercises = row.value(QStringLiteral("exercises")).toObject();
            for (auto it = exercises.begin(); it != exercises.end(); ++it) {
                const int exercise = it.key().toInt();
                const Tmk::Entry tmk = Tmk::entry(exercise, stages[i]);
                QVERIFY2(tmk.allowed, qPrintable(it.key()));
                const int bw = it.value().toArray().at(1).toInt();
                if (tmk.bw > 0 && !Tmk::exemptInCompetition(exercise, position)) {
                    QVERIFY2(bw <= tmk.bw, qPrintable(QStringLiteral("%1 Woche %2: %3 > %4")
                                                          .arg(it.key()).arg(row.value(QStringLiteral("week")).toInt())
                                                          .arg(bw).arg(tmk.bw)));
                    ++checked;
                }
            }
        }
    }
    QVERIFY(checked > 500);
}

// The training stages and their sessions a week (IAT factsheet 2024)
void TestCore::etappen()
{
    QCOMPARE(Tmk::etappe(0).code, QString());
    QCOMPARE(Tmk::etappe(11).code, QStringLiteral("AGA"));
    QCOMPARE(Tmk::etappe(13).maxSessions, 3);
    QCOMPARE(Tmk::etappe(14).code, QStringLiteral("GLT"));
    QCOMPARE(Tmk::etappe(15).minSessions, 3);
    QCOMPARE(Tmk::etappe(16).code, QStringLiteral("ABT"));
    QCOMPARE(Tmk::etappe(17).maxSessions, 7);
    QCOMPARE(Tmk::etappe(18).code, QStringLiteral("AST"));
    QCOMPARE(Tmk::etappe(23).code, QStringLiteral("AST"));
    QCOMPARE(Tmk::etappe(24).code, QStringLiteral("HLT"));
    QCOMPARE(Tmk::etappe(30).minSessions, 7);
    QCOMPARE(Tmk::etappeText(16), QStringLiteral("ABT (Aufbautraining), 5–7 Trainingseinheiten je Woche"));
    QCOMPARE(Tmk::etappeText(0), QString());
}

// The TMK's WH a week per stage, and the RTK's framework plans around it
// on average: the norm is a mean over the cycle, not a cap
void TestCore::tmkVolumes()
{
    QList<int> k17;
    for (int s = Tmk::Kinder; s <= Tmk::Senioren; ++s)
        k17.append(Tmk::weeklyWh(0, Tmk::Stage(s)));
    QCOMPARE(k17, QList<int>({200, 280, 350, 300, 320, 300}));
    QCOMPARE(Tmk::weeklyWh(-1, Tmk::Kinder), 85);
    QCOMPARE(Tmk::weeklyWh(-3, Tmk::Kinder), 0);
    QCOMPARE(Tmk::weeklyWh(-4, Tmk::Junioren), 30);
    QCOMPARE(Tmk::weeklyWh(-6, Tmk::Senioren), 70);
    QCOMPARE(Tmk::weeklyWh(-7, Tmk::Jugend), 0);
    QCOMPARE(Tmk::weeklyWh(-8, Tmk::Jugend), 0);

    QFile f(QStringLiteral(":/rtk-ro.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonArray templates = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("templates")).toArray();
    const Tmk::Stage stages[] = {Tmk::Kinder, Tmk::Schueler, Tmk::Jugend, Tmk::Junioren};
    for (int i = 0; i < 4; ++i) {
        const QJsonArray rows = templates[i].toObject().value(QStringLiteral("rows")).toArray();
        int sum = 0, max = 0;
        for (const QJsonValue &r : rows) {
            int week = 0;
            const QJsonObject complexes = r.toObject().value(QStringLiteral("complexes")).toObject();
            for (auto it = complexes.begin(); it != complexes.end(); ++it)
                week += it.value().toInt();
            sum += week;
            max = qMax(max, week);
        }
        const double mean = double(sum) / rows.size();
        const int norm = Tmk::weeklyWh(0, stages[i]);
        // U13 201 for 200, U15 289 for 280, U17 358 for 350, U20 299 for 300
        QVERIFY2(qAbs(mean - norm) <= 10, qPrintable(QString::number(mean)));
        QVERIFY(max > norm);
    }
}

void TestCore::youthRules()
{
    QCOMPARE(Youth::ageClass(QDate(2010, 12, 31), QDate(2026, 1, 2)), 16);
    QVERIFY(Youth::limitedToOnePerWeek(17));
    QVERIFY(!Youth::limitedToOnePerWeek(18));
    QVERIFY(Youth::dmAge(14) && Youth::dmAge(17));
    QVERIFY(!Youth::dmAge(13) && !Youth::dmAge(18));
    QCOMPARE(Youth::weightClassFor(0, 84.4), QStringLiteral("-85"));
    QCOMPARE(Youth::weightClassFor(0, 85.0), QStringLiteral("-85"));
    QCOMPARE(Youth::weightClassFor(0, 110), QStringLiteral("+95"));
    QCOMPARE(Youth::weightClassFor(1, 63.4), QStringLiteral("-69"));
    QCOMPARE(Youth::weightClassFromLimit(1, 87), QStringLiteral("+77"));

    // AK 14-15: up to the next whole kg, within the table
    QCOMPARE(Youth::normRow(0, 15, 45.3), QStringLiteral("46"));
    QCOMPARE(Youth::normRow(0, 15, 46.0), QStringLiteral("46"));
    QCOMPARE(Youth::normRow(0, 14, 30.0), QStringLiteral("35"));
    QCOMPARE(Youth::normRow(0, 14, 102.0), QStringLiteral("102"));
    QCOMPARE(Youth::normRow(0, 14, 102.1), QStringLiteral("+102"));
    QCOMPARE(Youth::normRow(1, 15, 90.0), QStringLiteral("+81"));
    // AK 16-17: the weight class
    QCOMPARE(Youth::normRow(1, 17, 58.0), QStringLiteral("-61"));
    QCOMPARE(Youth::normRow(0, 16, 0), QString());

    // The DGJ's table of August 2026: 69 rows of body weight for boys,
    // 53 for girls, in AK 14 and 15, and 8 classes each
    const QList<Youth::Norm> norms = Youth::defaultDmNorms();
    QCOMPARE(norms.size(), 2 * 69 + 2 * 53 + 2 * 8);
    auto total = [&](int sex, int ak, const QString &row) {
        for (const Youth::Norm &n : norms)
            if (n.sex == sex && n.ageClass == ak && n.weightClass == row)
                return n.total;
        return 0;
    };
    QCOMPARE(total(0, 14, QStringLiteral("35")), 70);
    QCOMPARE(total(0, 15, QStringLiteral("46")), 99);
    QCOMPARE(total(0, 15, QStringLiteral("+102")), 177);
    QCOMPARE(total(1, 14, QStringLiteral("30")), 55);
    QCOMPARE(total(1, 15, QStringLiteral("+81")), 125);
    QCOMPARE(total(0, 16, QStringLiteral("-65")), 151);
    QCOMPARE(total(0, 16, QStringLiteral("+95")), 206);
    QCOMPARE(total(1, 16, QStringLiteral("-45")), 93);
    QCOMPARE(total(1, 16, QStringLiteral("+77")), 139);
}

// Lines from before half kilos have 2.5 kg steps as 70, 72, 75, 77: rises
// of 2 and 3 are one jump of 2.5, and the proposals return to the grid
void TestCore::jumpOnHalfGrid()
{
    auto line = [](std::initializer_list<double> kgs) {
        QList<Step> l;
        for (double kg : kgs)
            l.append(Step{kg, 3, 1, 0});
        return l;
    };
    QCOMPARE(Steps::usualJump({line({70, 72, 75, 77, 80})}), 2.5);
    QCOMPARE(Steps::usualJump({line({40, 43, 46, 50})}), 3.0);
    QCOMPARE(Steps::usualJump({line({60, 65, 70}), line({70, 75})}), 5.0);
    QCOMPARE(Steps::usualJump({line({60, 67, 75, 82, 90})}), 7.5);
    QCOMPARE(Steps::usualJump({}), 0.0);
    QCOMPARE(Steps::proposedWeight(80, 2.5), 82.5);
    QCOMPARE(Steps::proposedWeight(82, 2.5), 85);
    QCOMPARE(Steps::proposedWeight(82.5, 2.5), 85);
    QCOMPARE(Steps::usualJump({line({70, 72.5, 75, 77.5})}), 2.5);
    QCOMPARE(Steps::proposedWeight(72, 5), 77);
    QCOMPARE(Steps::proposedWeight(100, 5), 105);
    QCOMPARE(Steps::proposedWeight(42, 3), 45);
    QCOMPARE(Steps::proposedWeight(998, 5), 999);
    QCOMPARE(Steps::proposedWeight(0, 5), 0);
}

void TestCore::loadLetters()
{
    QCOMPARE(Planning::loadText(0), QString());
    QCOMPARE(Planning::loadText(1), QStringLiteral("g"));
    QCOMPARE(Planning::loadText(2), QStringLiteral("m"));
    QCOMPARE(Planning::loadText(3), QStringLiteral("h"));
    QCOMPARE(Planning::loadText(7), QStringLiteral("7"));
    for (int n = 0; n <= 3; ++n)
        QCOMPARE(Planning::loadFromText(Planning::loadText(n)), n);
    QCOMPARE(Planning::loadFromText(QStringLiteral(" H ")), 3);
    QCOMPARE(Planning::loadFromText(QStringLiteral("7")), 7);
    QCOMPARE(Planning::loadFromText(QStringLiteral("x")), -1);
}

void TestCore::parseSteps()
{
    const QList<Step> s = Steps::parse(QStringLiteral("012003030;015003020"));
    QCOMPARE(s.size(), 2);
    QCOMPARE(s[0], (Step{12, 3, 3, 0}));
    QCOMPARE(s[1], (Step{15, 3, 2, 0}));
    QCOMPARE(Steps::parse(QStringLiteral("100003012")).value(0), (Step{100, 3, 1, 2}));
    QVERIFY(Steps::parse(QStringLiteral("4x12;")).isEmpty());
    QVERIFY(Steps::parse(QString()).isEmpty());
}

void TestCore::formatSteps()
{
    const QString text = QStringLiteral("060004010;065003010;080002020;083002020");
    QCOMPARE(Steps::format(Steps::parse(text)), text);
    QCOMPARE(Steps::format({{13, 4, 3, 0}, {}, {15, 3, 2, 0}}), QStringLiteral("013004030;015003020"));
}

void TestCore::statsMatchOldProgram()
{
    // Example checked against the old program: 12 kg 3x3, 15 kg 3x2 -> 15 Wh, MHG 13, BW 15, 3/2
    Stats a = Steps::compute({{12, 3, 3, 0}, {15, 3, 2, 0}});
    QCOMPARE(a.wh, 15);
    QCOMPARE(a.mhg, 13);
    QCOMPARE(a.bw, 15);
    QCOMPARE(a.bwRepsSets(), QStringLiteral("3/2"));
    QCOMPARE(a.summary(), QStringLiteral("15Wh / 13kg / 0,2t"));

    // After the edit: 13 kg 4x3, 15 kg 3x2 -> 18 Wh, MHG 14 (13.67 rounded)
    Stats b = Steps::compute({{13, 4, 3, 0}, {15, 3, 2, 0}});
    QCOMPARE(b.wh, 18);
    QCOMPARE(b.mhg, 14);
    QCOMPARE(b.summary(), QStringLiteral("18Wh / 14kg / 0,2t"));
}

void TestCore::entryEncoding()
{
    Entry t = Entry::decode(1, 37, QStringLiteral("4x12;48"), 0);
    QCOMPARE(t.kind, Entry::ExerciseText);
    QCOMPARE(t.text, QStringLiteral("4x12"));
    QCOMPARE(t.totalReps, 48);
    QCOMPARE(t.encode(), QStringLiteral("4x12;48"));

    Entry t2 = Entry::decode(1, 32, QStringLiteral("4x8;"), 0);
    QCOMPARE(t2.totalReps, 0);
    QCOMPARE(t2.encode(), QStringLiteral("4x8;"));

    Entry f = Entry::decode(2, 0, QStringLiteral("Planke 4x 2 Minuten"), 0);
    QCOMPARE(f.kind, Entry::FreeText);
    QCOMPARE(f.encode(), QStringLiteral("Planke 4x 2 Minuten"));
}

void TestCore::weekLabels()
{
    const QDate monday(2026, 11, 9);
    QCOMPARE(Weeks::label(monday), QStringLiteral("46/2026"));
    QCOMPARE(Weeks::fromLabel(QStringLiteral("46/2026")), monday);
    QCOMPARE(Weeks::mondayOf(QDate(2026, 11, 15)), monday);
    QCOMPARE(Weeks::fromLabel(QStringLiteral("1/2026")), QDate(2025, 12, 29));
    QVERIFY(!Weeks::fromLabel(QStringLiteral("54/2026")).isValid());
    QVERIFY(!Weeks::fromLabel(QStringLiteral("abc")).isValid());
}

void TestCore::bakParser()
{
    const QString text = QStringLiteral(
        "DELETE FROM sp WHERE spid=\"x\" AND korrektur<\"2020-01-01 00:00:00\"\r\n"
        "INSERT IGNORE INTO sp VALUES (\"x\",\"N\",\"2020-01-01 00:00:00\",NOW(),\"u\","
        "\"Mei\\\"er\",\"Ann, a\",\"1\",NULL,\"Zeile1\\r\\nZeile2\",NULL)\r\n"
        "SELECT 1\r\n");
    int ignored = 0;
    QStringList errors;
    const QList<BakImport::Row> rows = BakImport::parse(text, &ignored, &errors);
    QVERIFY2(errors.isEmpty(), qPrintable(errors.join(QLatin1Char('\n'))));
    QCOMPARE(ignored, 1);
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows[0].table, QStringLiteral("sp"));
    QCOMPARE(rows[0].values.size(), 11);
    QCOMPARE(rows[0].values[5].toString(), QStringLiteral("Mei\"er"));
    QCOMPARE(rows[0].values[6].toString(), QStringLiteral("Ann, a"));
    QVERIFY(!rows[0].values[8].isValid());
    QCOMPARE(rows[0].values[9].toString(), QStringLiteral("Zeile1\r\nZeile2"));

    QCOMPARE(BakImport::decode(QByteArray("Gr\xfc\xdf" "e \x80")), QStringLiteral("Grüße €"));
}

void TestCore::importAndMerge()
{
    const QString v1 = QStringLiteral(
        "INSERT IGNORE INTO sp VALUES (\"müßig_jörg\",\"N\",\"2024-03-01 10:00:00\",NOW(),"
        "\"trainer\",\"Müßig\",\"Jörg\",\"0\",\"2001-03-24\",NULL,NULL)\n"
        "INSERT IGNORE INTO te VALUES (\"müßig_jörg\",\"2024-03-04\",\"1\",\"2\",\"P\",\"N\","
        "\"2024-03-02 10:00:00\",NOW(),\"trainer\",\"0\",\"15:30:00\",\"17:30:00\",NULL)\n"
        "INSERT IGNORE INTO te_ueb VALUES (\"müßig_jörg\",\"2024-03-04\",\"1\",\"2\",\"1\","
        "\"P\",\"N\",\"2024-03-02 10:05:00\",NOW(),\"trainer\",\"6\",\"060004010;065003010\",\"0\",\"0\")\n"
        "INSERT IGNORE INTO te_ueb VALUES (\"müßig_jörg\",\"2024-03-04\",\"1\",\"2\",\"2\","
        "\"P\",\"N\",\"2024-03-02 10:05:00\",NOW(),\"trainer\",\"13\",\"070003020\",\"0\",\"0\")\n");
    BakImport::Result r = BakImport::importText(v1);
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    QCOMPARE(r.tables.value(QStringLiteral("session_entries")).added, 2);

    // Importing the same file again changes nothing.
    r = BakImport::importText(v1);
    QCOMPARE(r.tables.value(QStringLiteral("session_entries")).skipped, 2);

    // A newer export deletes position 2 and changes position 1.
    const QString v2 = QStringLiteral(
        "INSERT IGNORE INTO te_ueb VALUES (\"müßig_jörg\",\"2024-03-04\",\"1\",\"2\",\"1\","
        "\"P\",\"N\",\"2024-03-03 10:00:00\",NOW(),\"trainer\",\"6\",\"062004010\",\"0\",\"0\")\n"
        "INSERT IGNORE INTO te_ueb VALUES (\"müßig_jörg\",\"2024-03-04\",\"1\",\"2\",\"2\","
        "\"P\",\"Y\",\"2024-03-03 10:00:00\",NOW(),\"trainer\",\"13\",\"070003020\",NULL,NULL)\n");
    r = BakImport::importText(v2);
    QCOMPARE(r.tables.value(QStringLiteral("session_entries")).updated, 1);
    QCOMPARE(r.tables.value(QStringLiteral("session_entries")).removed, 1);

    const Week w = Database::loadWeek(QStringLiteral("müßig_jörg"), QDate(2024, 3, 4),
                                      Variant::Plan);
    QCOMPARE(w.sessions.size(), 1);
    QCOMPARE(w.sessions[0].from, QTime(15, 30));
    QCOMPARE(w.sessions[0].entries.size(), 1);
    QCOMPARE(w.sessions[0].entries[0].steps.value(0), (Step{62, 4, 1, 0}));
}

// Columns stored differently from the old program's files: they read in
// as the stored type and go out again as the old program wrote them
void TestCore::oldFormatColumns()
{
    const QString file = QStringLiteral(
        "INSERT IGNORE INTO sp VALUES (\"alt_otto\",\"N\",\"2024-05-01 10:00:00\",NOW(),"
        "\"trainer\",\"Alt\",\"Otto\",\"0\",NULL,NULL,NULL)\n"
        "INSERT IGNORE INTO te VALUES (\"alt_otto\",\"2024-05-06\",\"2\",\"1\",\"P\",\"N\","
        "\"2024-05-02 10:00:00\",NOW(),\"trainer\",\"0\",\"00:00:00\",\"00:00:00\",\"ohne Zeit\")\n"
        "INSERT IGNORE INTO maz VALUES (\"m_alt\",\"N\",\"2024-05-01 10:00:00\",NOW(),\"trainer\","
        "\"0\",\"Alt-MAZ\",\"AM\",\"2024-05-06\",\"2024-06-24\",NULL,NULL,NULL)\n"
        "INSERT IGNORE INTO maz_sp VALUES (\"m_alt\",\"alt_otto\",\"N\",\"2024-05-01 10:00:00\",NOW(),"
        "\"trainer\",\"73\",\"800\",\"1000\",NULL,NULL,\"N\",NULL)\n");
    BakImport::Result r = BakImport::importText(file);
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));

    // Stored: no time as NULL, the choice as 0
    QSqlQuery q;
    QVERIFY(q.exec(QStringLiteral("SELECT start_time, end_time FROM sessions WHERE athlete_id = 'alt_otto'")) && q.next());
    QVERIFY(q.value(0).isNull() && q.value(1).isNull());
    QVERIFY(q.exec(QStringLiteral("SELECT selected FROM macrocycle_athletes WHERE athlete_id = 'alt_otto'")) && q.next());
    QCOMPARE(q.value(0).toInt(), 0);
    const Week w = Database::loadWeek(QStringLiteral("alt_otto"), QDate(2024, 5, 6), Variant::Plan);
    QVERIFY(!w.sessions.value(0).from.isValid());

    // Saving the athlete's MAZ data keeps the imported choice
    MazAthlete ma = Planning::mazAthletes(QStringLiteral("m_alt")).value(0);
    QVERIFY(!ma.selected);
    QCOMPARE(ma.targetSnatch, 80.0);
    ma.targetSnatch = 82.5;
    QVERIFY(Planning::saveMazAthlete(ma));
    QVERIFY(!Planning::mazAthletes(QStringLiteral("m_alt")).value(0).selected);

    // Out again in the old program's form
    BakExport::Filter f;
    f.mode = BakExport::Filter::Maz;
    f.mazId = QStringLiteral("m_alt");
    const QString maz = BakExport::exportText(f);
    QVERIFY2(maz.contains(QStringLiteral("\"825\",\"1000\",NULL,NULL,\"N\"")), qPrintable(maz));
    f = {};
    f.mode = BakExport::Filter::AthleteWeeks;
    f.athleteId = QStringLiteral("alt_otto");
    f.fromMonday = f.toMonday = QDate(2024, 5, 6);
    const QString week = BakExport::exportText(f);
    QVERIFY2(week.contains(QStringLiteral("\"00:00:00\",\"00:00:00\",\"ohne Zeit\"")), qPrintable(week));

    // Change stamps compare as times, not as text: "T" sorts after " ",
    // yet this row is older than the stored one and must not replace it
    r = BakImport::importText(QStringLiteral(
        "INSERT IGNORE INTO te VALUES (\"alt_otto\",\"2024-05-06\",\"2\",\"1\",\"P\",\"N\","
        "\"2024-05-02T09:00:00\",NOW(),\"trainer\",\"0\",\"16:00:00\",\"18:00:00\",\"älter\")\n"));
    QCOMPARE(r.tables.value(QStringLiteral("sessions")).skipped, 1);
    // A newer one does, and its stamp is stored in the usual form
    r = BakImport::importText(QStringLiteral(
        "INSERT IGNORE INTO te VALUES (\"alt_otto\",\"2024-05-06\",\"2\",\"1\",\"P\",\"N\","
        "\"2024-05-02T11:00:00\",NOW(),\"trainer\",\"0\",\"16:00:00\",\"18:00:00\",\"neuer\")\n"));
    QCOMPARE(r.tables.value(QStringLiteral("sessions")).updated, 1);
    QVERIFY(q.exec(QStringLiteral("SELECT changed_at, start_time FROM sessions WHERE athlete_id = 'alt_otto'")) && q.next());
    QCOMPARE(q.value(0).toString(), QStringLiteral("2024-05-02 11:00:00"));
    QCOMPARE(q.value(1).toString(), QStringLiteral("16:00:00"));

    QVERIFY(Planning::removeMaz(QStringLiteral("m_alt")));
    QVERIFY(Database::removeAthlete(QStringLiteral("alt_otto")));
}

namespace {

// What the old program writes for a framework plan, an ITP, competitions
// and day info: weights in tenths (the body weight in hundredths), the
// RO under the plain MAZ id, K1-K7 as 101-107 with their totals 115 and
// 117, planned steps as te_ueb rows with spi "S", one per weight
QString oldPlanFile()
{
    const QString tail = QStringLiteral("\"N\",\"2024-05-01 10:00:00\",NOW(),\"trainer\",");
    auto row = [&](const QString &table, const QString &key, const QString &rest) {
        return QStringLiteral("INSERT IGNORE INTO %1 VALUES (%2,%3%4)\r\n").arg(table, key, tail, rest);
    };
    const QString w = QStringLiteral("\"2024-05-06\"");
    return row(QStringLiteral("sp"), QStringLiteral("\"alt_olga\""), QStringLiteral("\"Alt\",\"Olga\",\"1\",NULL,NULL,NULL"))
        + row(QStringLiteral("te_ueb"), QStringLiteral("\"alt_olga\",%1,\"4\",\"5\",\"1\",\"S\"").arg(w),
              QStringLiteral("\"1\",\"062503020\",\"0\",\"0\""))
        + row(QStringLiteral("te_ueb"), QStringLiteral("\"alt_olga\",%1,\"4\",\"4\",\"1\",\"S\"").arg(w),
              QStringLiteral("\"1\",\"060003020;060002010\",\"0\",\"0\""))
        + row(QStringLiteral("te_ueb"), QStringLiteral("\"alt_olga\",%1,\"4\",\"6\",\"1\",\"S\"").arg(w),
              QStringLiteral("\"1\",\"065000000\",\"0\",\"0\""))
        + row(QStringLiteral("te_ueb"), QStringLiteral("\"alt_olga\",%1,\"1\",\"1\",\"1\",\"I\"").arg(w),
              QStringLiteral("\"1\",\"062503020;072501021\",\"0\",\"0\""))
        + row(QStringLiteral("wo"), QStringLiteral("\"m_olga\",%1").arg(w), QStringLiteral("\"2\",\"HWK\",NULL,NULL,NULL,NULL"))
        + row(QStringLiteral("ueb"), QStringLiteral("\"m_olga\",%1,\"1\",\"S\"").arg(w),
              QStringLiteral("NULL,\"725\",\"800\",\"2\",\"3\""))
        + row(QStringLiteral("ueb"), QStringLiteral("\"alt_olga\",%1,\"101\",\"S\"").arg(w), QStringLiteral("\"70\",NULL,NULL,NULL,NULL"))
        + row(QStringLiteral("ueb"), QStringLiteral("\"alt_olga\",%1,\"106\",\"S\"").arg(w), QStringLiteral("\"30\",NULL,NULL,NULL,NULL"))
        + row(QStringLiteral("ueb"), QStringLiteral("\"alt_olga\",%1,\"115\",\"S\"").arg(w), QStringLiteral("\"70\",NULL,NULL,NULL,NULL"))
        + row(QStringLiteral("ueb"), QStringLiteral("\"alt_olga\",%1,\"117\",\"S\"").arg(w), QStringLiteral("\"100\",NULL,NULL,NULL,NULL"))
        + row(QStringLiteral("spinfo"), QStringLiteral("\"alt_olga\",\"KG\",%1,\"08:00:00\"").arg(w), QStringLiteral("NULL,NULL,\"6345\""))
        + row(QStringLiteral("spinfo"), QStringLiteral("\"alt_olga\",\"KF\",%1,\"08:00:00\"").arg(w), QStringLiteral("NULL,NULL,\"185\""))
        + row(QStringLiteral("spinfo"), QStringLiteral("\"alt_olga\",\"KH\",%1,\"08:00:00\"").arg(w), QStringLiteral("NULL,NULL,\"168\""))
        + row(QStringLiteral("wk"), QStringLiteral("\"alt_olga\",\"2024-05-11\",\"00:00:00\""),
              QStringLiteral("\"0\",\"Turnier\",\"Ort\",\"6350\",\"600\",\"-625\",\"625\",\"800\",NULL,NULL,\"1425\",NULL"))
        + row(QStringLiteral("maz"), QStringLiteral("\"m_olga\""),
              QStringLiteral("\"1\",\"Olga-MAZ\",\"OM\",\"2024-05-06\",\"2024-06-24\",NULL,NULL,NULL"))
        + row(QStringLiteral("maz_sp"), QStringLiteral("\"m_olga\",\"alt_olga\""),
              QStringLiteral("\"64\",\"725\",\"900\",\"700\",\"875\",\"Y\",NULL"));
}

// What oldPlanFile() means, as this program has it
void checkOldPlan()
{
    const QString id = QStringLiteral("alt_olga"), maz = QStringLiteral("m_olga");
    const QDate w(2024, 5, 6);
    // The steps by weight, without the weight that has no reps
    QCOMPARE(Planning::plannedSteps(id, 1, w, w).value(w),
             (QList<Step>{{60, 3, 2, 0}, {60, 2, 1, 0}, {62.5, 3, 2, 0}}));
    QSqlQuery q;
    QVERIFY(q.exec(QStringLiteral("SELECT COUNT(*) FROM session_entries WHERE variant = 'S'")) && q.next());
    QCOMPARE(q.value(0).toInt(), 0);
    const Week week = Database::loadWeek(id, w, Variant::Actual);
    QCOMPARE(week.sessions.value(0).entries.value(0).steps, (QList<Step>{{62.5, 3, 2, 0}, {72.5, 1, 2, 1}}));

    const QList<WeekTarget> ro = Planning::targets(Planning::roOwner(maz), w, w);
    QCOMPARE(ro.size(), 1);
    QCOMPARE(ro[0].mhg, 72.5);
    QCOMPARE(ro[0].bw, 80.0);
    QCOMPARE(ro[0].bwReps, 2);
    QCOMPARE(Planning::meta(Planning::roOwner(maz), w, w).value(0).position, QStringLiteral("HWK"));
    QVERIFY(Planning::targets(maz, w, w).isEmpty());

    QMap<int, int> complexes;
    for (const WeekTarget &t : Planning::targets(id, w, w))
        complexes.insert(t.exercise, t.wh);
    QCOMPARE(complexes, (QMap<int, int>{{-1, 70}, {-6, 30}}));

    auto number = [&](const char *kind) {
        const QList<Database::InfoRecord> r = Database::infoRecords(id, QString::fromLatin1(kind));
        return r.isEmpty() ? 0.0 : r[0].number;
    };
    QCOMPARE(number("KG"), 63.45);
    QCOMPARE(number("KF"), 18.5);
    QCOMPARE(number("KH"), 168.0);

    const Competition c = Competitions::forAthlete(id).value(0);
    QCOMPARE(c.bodyWeight, 63.5);
    QCOMPARE(c.snatch[1], -62.5);
    QCOMPARE(c.bestSnatch(), 62.5);
    QCOMPARE(c.total(), 142.5);
    const MazAthlete a = Planning::mazAthletes(maz).value(0);
    QCOMPARE(a.weightClass, 64);
    QCOMPARE(a.targetSnatch, 72.5);
    QCOMPARE(a.compCleanJerk, 87.5);
}

} // namespace

void TestCore::oldFormatConversion()
{
    const QString id = QStringLiteral("alt_olga");
    const QString first = Database::path();
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("convert.sqlite"))));
    BakImport::Result r = BakImport::importText(oldPlanFile());
    QVERIFY2(r.ok && r.errors.isEmpty() && r.notes.isEmpty(), qPrintable(r.summary()));
    checkOldPlan();
    if (QTest::currentTestFailed())
        return;

    // Out again as the old program has it
    const QString full = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}});
    for (const char *part : {
             "INTO te_ueb VALUES (\"alt_olga\",\"2024-05-06\",\"1\",\"1\",\"1\",\"S\",\"N\",",
             "\"060003020;060002010;062503020\"", "\"6350\",\"600\",\"-625\",\"625\",\"800\",NULL,NULL,\"1425\"",
             "INTO wo VALUES (\"m_olga\",", "INTO ueb VALUES (\"m_olga\",\"2024-05-06\",\"1\",\"S\"", "\"725\",\"800\",\"2\",\"3\"",
             "INTO ueb VALUES (\"alt_olga\",\"2024-05-06\",\"101\",\"S\"", "\"2024-05-06\",\"106\",\"S\"",
             "\"6345\"", "\"185\"", "\"168\"", "\"64\",\"725\",\"900\",\"700\",\"875\",\"Y\"",
             // All its rows of the week and exercise make way
             "DELETE FROM te_ueb WHERE spid=\"alt_olga\" AND wodate=\"2024-05-06\" AND pos=\"1\" AND spi=\"S\" AND"})
        QVERIFY2(full.contains(QLatin1String(part)), part);
    QVERIFY(!full.contains(QLatin1String("itp_ls")));
    // The totals follow the complexes
    for (const char *total : {"\\(\"alt_olga\",\"2024-05-06\",\"115\",\"S\",\"N\",[^\r]*\"local\",\"70\",NULL",
                              "\\(\"alt_olga\",\"2024-05-06\",\"117\",\"S\",\"N\",[^\r]*\"local\",\"100\",NULL"})
        QVERIFY2(QRegularExpression(QLatin1String(total)).match(full).hasMatch(), total);

    // Deletions: the steps, a complex and the RO's week
    QTest::qWait(1100);
    const QDateTime since = QDateTime::currentDateTime();
    const QDate w(2024, 5, 6);
    QVERIFY(Planning::setPlannedSteps(id, 1, w, {}));
    WeekTarget k6;
    k6.monday = w;
    k6.exercise = -6;
    QVERIFY(Planning::setTarget(id, k6));
    QVERIFY(Planning::removeMaz(QStringLiteral("m_olga")));
    const QString delta = BakExport::exportText({BakExport::Filter::ChangedSince, since, {}, {}, {}});
    QVERIFY(delta.contains(QLatin1String("(\"alt_olga\",\"2024-05-06\",\"1\",\"1\",\"1\",\"S\",\"Y\",")));
    QVERIFY(delta.contains(QLatin1String("(\"alt_olga\",\"2024-05-06\",\"106\",\"S\",\"Y\",")));
    QVERIFY(delta.contains(QLatin1String("(\"m_olga\",\"2024-05-06\",\"1\",\"S\",\"Y\",")));
    QVERIFY(QRegularExpression(QStringLiteral("\"117\",\"S\",\"N\",[^\r]*\"local\",\"70\",")).match(delta).hasMatch());

    // Both into another database: the same data, then the deletions
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("convert2.sqlite"))));
    r = BakImport::importText(BakImport::decode(BakExport::encode(full)));
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    checkOldPlan();
    if (QTest::currentTestFailed())
        return;
    r = BakImport::importText(delta);
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    QVERIFY(Planning::plannedSteps(id, 1, w, w).isEmpty());
    QCOMPARE(Planning::targets(id, w, w).size(), 1);
    QVERIFY(Planning::targets(Planning::roOwner(QStringLiteral("m_olga")), w, w).isEmpty());
    QVERIFY(Planning::meta(Planning::roOwner(QStringLiteral("m_olga")), w, w).isEmpty());
    QVERIFY(Planning::mazList().isEmpty());

    // Totals without any complex cannot be kept, and the import says so
    r = BakImport::importText(QStringLiteral(
        "INSERT IGNORE INTO ueb VALUES (\"alt_olga\",\"2024-05-13\",\"117\",\"S\",\"N\","
        "\"2024-05-01 10:00:00\",NOW(),\"trainer\",\"100\",NULL,NULL,NULL,NULL)\n"));
    QCOMPARE(r.notes.size(), 1);

    Database::close();
    QVERIFY(Database::open(first));
}

// A file this program wrote before layout 3 has its own rows as stored,
// and those once imported as the old program had them
void TestCore::ownOlderFile()
{
    const QString first = Database::path();
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("older.sqlite"))));
    const BakImport::Result r = BakImport::importText(QStringLiteral(
        "INSERT IGNORE INTO wk VALUES (\"a\",\"2026-05-11\",\"00:00:00\",\"N\",\"2026-05-01 10:00:00\",NOW(),\"local\","
        "\"0\",\"T\",\"O\",\"63.5\",\"60\",NULL,NULL,\"80\",NULL,NULL,\"140\",NULL)\n"
        "INSERT IGNORE INTO wk VALUES (\"a\",\"2024-05-11\",\"00:00:00\",\"N\",\"2024-05-01 10:00:00\",NOW(),\"trainer\","
        "\"0\",\"T\",\"O\",\"6350\",\"600\",NULL,NULL,\"800\",NULL,NULL,\"1400\",NULL)\n"
        "INSERT IGNORE INTO ueb VALUES (\"#m\",\"2026-05-11\",\"-1\",\"S\",\"N\",\"2026-05-01 10:00:00\",NOW(),\"local\","
        "\"70\",NULL,NULL,NULL,NULL)\n"
        "INSERT IGNORE INTO itp_ls VALUES (\"a\",\"2026-05-11\",\"30\",\"N\",\"2026-05-01 10:00:00\",NOW(),\"local\","
        "\"020120010;080003020\")\n"));
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    for (const Competition &c : Competitions::forAthlete(QStringLiteral("a"))) {
        QCOMPARE(c.bodyWeight, 63.5);
        QCOMPARE(c.total(), 140.0);
    }
    const QDate w(2026, 5, 11);
    QCOMPARE(Planning::targets(QStringLiteral("#m"), w, w).value(0).exercise, -1);
    QCOMPARE(Steps::compute(Planning::plannedSteps(QStringLiteral("a"), 30, w, w).value(w)).wh, 126);
    Database::close();
    QVERIFY(Database::open(first));
}

// A database of layout 2 opens as this one; the file as it was stays
// beside it
void TestCore::migrateLayout2()
{
    const QString first = Database::path();
    const QString path = m_dir.filePath(QStringLiteral("two.sqlite"));
    Database::close();
    QVERIFY(Database::open(path));
    const QString id = QStringLiteral("alt_olga");
    {
        // As layout 2 had imported oldPlanFile(), and rows made there
        QSqlQuery q;
        const QString by = QStringLiteral("'trainer', '2024-05-01 10:00:00')");
        const QStringList sql = {
            QStringLiteral("INSERT INTO athletes (id, last_name, changed_by, changed_at) VALUES ('alt_olga', 'Alt', ") + by,
            QStringLiteral("INSERT INTO macrocycles (id, name, changed_by, changed_at) VALUES ('m_olga', 'M', ") + by,
            QStringLiteral("INSERT INTO session_entries (athlete_id, monday, day, number, position, variant, exercise, content,"
                           " changed_by, changed_at) VALUES ('alt_olga', '2024-05-06', 4, 5, 1, 'S', 1, '062503020', ") + by,
            QStringLiteral("INSERT INTO session_entries (athlete_id, monday, day, number, position, variant, exercise, content,"
                           " changed_by, changed_at) VALUES ('alt_olga', '2024-05-06', 4, 4, 1, 'S', 1, '060003020;060002010', ") + by,
            QStringLiteral("INSERT INTO session_entries (athlete_id, monday, day, number, position, variant, exercise, content,"
                           " changed_by, changed_at) VALUES ('alt_olga', '2024-05-06', 1, 1, 1, 'I', 1, '062503020;072501021', ") + by,
            QStringLiteral("INSERT INTO session_entries (athlete_id, monday, day, number, position, variant, exercise, content,"
                           " changed_by, changed_at) VALUES ('alt_olga', '2026-05-04', 1, 1, 1, 'P', 30, '020120010',"
                           " 'local', '2026-05-01 10:00:00')"),
            QStringLiteral("INSERT INTO weeks (owner, monday, load, competition_position, changed_by, changed_at)"
                           " VALUES ('m_olga', '2024-05-06', 2, 'HWK', ") + by,
            QStringLiteral("INSERT INTO week_targets (owner, monday, exercise, mean_weight, top_weight, top_weight_reps,"
                           " top_weight_sets, changed_by, changed_at) VALUES ('m_olga', '2024-05-06', 1, 725, 800, 2, 3, ") + by,
            QStringLiteral("INSERT INTO week_targets (owner, monday, exercise, reps, changed_by, changed_at)"
                           " VALUES ('alt_olga', '2024-05-06', 101, 70, ") + by,
            QStringLiteral("INSERT INTO week_targets (owner, monday, exercise, reps, changed_by, changed_at)"
                           " VALUES ('alt_olga', '2024-05-06', 106, 30, ") + by,
            QStringLiteral("INSERT INTO week_targets (owner, monday, exercise, reps, changed_by, changed_at)"
                           " VALUES ('alt_olga', '2024-05-06', 117, 100, ") + by,
            QStringLiteral("INSERT INTO week_targets (owner, monday, exercise, reps, mean_weight, changed_by, changed_at)"
                           " VALUES ('alt_olga', '2026-05-04', 1, 20, 72, 'local', '2026-05-01 10:00:00')"),
            QStringLiteral("INSERT INTO athlete_info (athlete_id, kind, from_date, number, changed_by, changed_at)"
                           " VALUES ('alt_olga', 'KG', '2024-05-06', 6345, ") + by,
            QStringLiteral("INSERT INTO athlete_info (athlete_id, kind, from_date, number, changed_by, changed_at)"
                           " VALUES ('alt_olga', 'KF', '2024-05-06', 185, ") + by,
            QStringLiteral("INSERT INTO athlete_info (athlete_id, kind, from_date, number, changed_by, changed_at)"
                           " VALUES ('alt_olga', 'KH', '2024-05-06', 168, ") + by,
            QStringLiteral("INSERT INTO competitions (athlete_id, date, body_weight, snatch1, snatch2, snatch3, clean_jerk1,"
                           " total, changed_by, changed_at) VALUES ('alt_olga', '2024-05-11', 6350, 600, -625, 625, 800, 1425, ") + by,
            QStringLiteral("INSERT INTO macrocycle_athletes (macrocycle_id, athlete_id, weight_class, target_snatch,"
                           " target_clean_jerk, competition_snatch, competition_clean_jerk, changed_by, changed_at)"
                           " VALUES ('m_olga', 'alt_olga', 64, 725, 900, 700, 875, ") + by,
            QStringLiteral("UPDATE meta SET value = '2' WHERE key = 'schema'"),
        };
        for (const QString &s : sql)
            QVERIFY2(q.exec(s), qPrintable(s));
    }
    Database::close();

    for (int opened = 0; opened < 2; ++opened) { // the second time there is nothing to do
        QString error;
        QVERIFY2(Database::open(path, &error), qPrintable(error));
        QCOMPARE(Database::schemaVersion(), Database::latestSchemaVersion());
        checkOldPlan();
        if (QTest::currentTestFailed())
            return;
        // Rows made here keep their kilos, and a set of 120 its reps
        const QDate w(2026, 5, 4);
        QCOMPARE(Planning::targets(id, w, w).value(0).mhg, 72.0);
        const Stats st = Database::loadWeek(id, w, Variant::Plan).sessions.value(0).entries.value(0).stats();
        QCOMPARE(st.wh, 120);
        QCOMPARE(st.tonnage, 2400.0);
        Database::close();
    }
    const QString copy = m_dir.filePath(QStringLiteral("two.schema2.sqlite"));
    QVERIFY(QFileInfo::exists(copy));
    QVERIFY(!QFileInfo::exists(m_dir.filePath(QStringLiteral("two.schema3.sqlite"))));
    {
        QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("copy"));
        d.setDatabaseName(copy);
        QVERIFY(d.open());
        QSqlQuery q(d);
        QVERIFY(q.exec(QStringLiteral("SELECT (SELECT value FROM meta), (SELECT total FROM competitions)")) && q.next());
        QCOMPARE(q.value(0).toString(), QStringLiteral("2"));
        QCOMPARE(q.value(1).toInt(), 1425);
        d.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("copy"));
    QVERIFY(Database::open(first));
}

void TestCore::halfKilos()
{
    const QList<Step> steps{{62.5, 3, 2, 0}, {102.5, 1, 1, 1}, {120, 10, 12, 0}};
    QCOMPARE(Steps::format(steps), QStringLiteral("062503020;102501011;120010120"));
    QCOMPARE(Steps::parse(Steps::format(steps)), steps);
    QCOMPARE(Steps::kgText(62.5), QStringLiteral("62,5"));
    QCOMPARE(Steps::kgText(70), QStringLiteral("70"));
    QCOMPARE(Steps::kgValue(QStringLiteral("62,5")), 62.5);
    QCOMPARE(Steps::kgValue(QStringLiteral("62.5")), 62.5);
    bool ok = true;
    QCOMPARE(Steps::kgValue(QStringLiteral("x"), &ok), 0.0);
    QVERIFY(!ok);
    // More reps than the format's two digits: as several steps
    const Step many{20, 250, 2, 1};
    QCOMPARE(Steps::compute(Steps::parse(Steps::format({many}))).wh, Steps::compute({many}).wh);

    // The comma as decimal and between steps
    QCOMPARE(Planning::parseStepsText(QStringLiteral("62,5/3/2 70,5"), &ok), (QList<Step>{{62.5, 3, 2, 0}, {70.5, 1, 1, 0}}));
    QVERIFY(ok);
    QCOMPARE(Planning::parseStepsText(QStringLiteral("70/3/2,82,5/1/2,90"), &ok),
             (QList<Step>{{70, 3, 2, 0}, {82.5, 1, 2, 0}, {90, 1, 1, 0}}));
    QVERIFY(ok);
    QCOMPARE(Planning::stepsText({{62.5, 3, 2, 0}}), QStringLiteral("62,5/3/2"));

    // Through the database
    Competition c;
    c.athleteId = QStringLiteral("halb");
    c.date = QDate(2026, 5, 9);
    c.snatch[0] = 62.5;
    c.cleanJerk[0] = 80;
    QVERIFY(Competitions::save(c));
    QCOMPARE(Competitions::forAthlete(c.athleteId).value(0).total(), 142.5);
    QVERIFY(Competitions::remove(c.athleteId, c.date, c.time));
}

// Failed attempts are no WH, no tonnage and no BW, as in the old
// program's editors and analyses
void TestCore::failedReps()
{
    Stats st = Steps::compute({{60, 3, 2, 1}, {70, 2, 1, 0}, {80, 1, 2, 2}});
    QCOMPARE(st.wh, 7);
    QCOMPARE(st.tonnage, 5 * 60.0 + 2 * 70);
    QCOMPARE(st.mhg, 63); // 62.9
    QCOMPARE(st.bw, 70.0); // both attempts at 80 failed
    QCOMPARE(st.bwRepsSets(), QStringLiteral("2/1"));
    // One of two is enough
    QCOMPARE(Steps::compute({{70, 2, 1, 0}, {80, 1, 2, 1}}).bw, 80.0);
    QVERIFY(Steps::compute({{80, 1, 1, 1}}).isEmpty());

    // The analysis counts the failed attempts of a week with nothing valid,
    // and its load table and best weights leave them out
    Session s;
    s.day = 1;
    Entry e;
    e.exercise = 1;
    e.steps = {{60, 2, 1, 0}, {80, 1, 2, 2}};
    s.entries = {e};
    const QString id = QStringLiteral("ungueltig");
    const QDate w(2026, 6, 1);
    QVERIFY(Database::saveSession(id, w, Variant::Actual, s));
    s.entries[0].steps = {{85, 1, 1, 1}};
    QVERIFY(Database::saveSession(id, w.addDays(7), Variant::Actual, s));
    Analysis::Params p;
    p.athleteId = id;
    p.from = w;
    p.weeks = 2;
    const Analysis::Section section = Analysis::section(p);
    QCOMPARE(section.rows.size(), 1);
    QCOMPARE(section.rows[0].whTotal, 2.0);
    QCOMPARE(section.rows[0].bwMax, 60.0);
    QCOMPARE(section.rows[0].failed, 3.0);
    QCOMPARE(Analysis::loadTable(id, Variant::Actual, 1, w, 2).kg, QList<double>{60});
    QCOMPARE(Analysis::bestBySetSize(id, Variant::Actual, w, 2).value(0).kg[0], 0.0);
    QVERIFY(Database::replaceSessions(id, w, Variant::Actual, {}));
    QVERIFY(Database::replaceSessions(id, w.addDays(7), Variant::Actual, {}));
}

// A file of another table layout, e.g. version 0.3.0's, is not opened
// and not changed
void TestCore::otherLayoutRefused()
{
    QCOMPARE(Database::schemaVersion(), Database::latestSchemaVersion());

    const QString old = m_dir.filePath(QStringLiteral("old.sqlite"));
    {
        QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("old"));
        d.setDatabaseName(old);
        QVERIFY(d.open());
        QSqlQuery q(d);
        QVERIFY(q.exec(QStringLiteral("CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT)")));
        QVERIFY(q.exec(QStringLiteral("INSERT INTO meta VALUES ('schema', '1')")));
        QVERIFY(q.exec(QStringLiteral("CREATE TABLE sp (spid TEXT PRIMARY KEY, name TEXT)")));
        d.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("old"));

    Database::close();
    QString error;
    QVERIFY(!Database::open(old, &error));
    QVERIFY(error.contains(QStringLiteral("anderen Version")));
    {
        QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("old"));
        d.setDatabaseName(old);
        QVERIFY(d.open());
        QSqlQuery q(d);
        QVERIFY(q.exec(QStringLiteral("SELECT group_concat(name) FROM sqlite_master WHERE type = 'table'")) && q.next());
        QCOMPARE(q.value(0).toString(), QStringLiteral("meta,sp"));
        d.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("old"));

    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("test.sqlite"))));
}

// A project opened from the menu must already be one of this program's
// files: another SQLite file, any other file or a missing one stays as it
// is. A copy of the open project opens as one.
void TestCore::projectFilesOnly()
{
    const QString foreign = m_dir.filePath(QStringLiteral("foreign.sqlite"));
    {
        QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("foreign"));
        d.setDatabaseName(foreign);
        QVERIFY(d.open());
        QSqlQuery q(d);
        QVERIFY(q.exec(QStringLiteral("CREATE TABLE x (a TEXT)")));
        d.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("foreign"));
    const QString text = m_dir.filePath(QStringLiteral("notes.txt"));
    {
        QFile f(text);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("Kein Projekt\n");
    }
    const QString missing = m_dir.filePath(QStringLiteral("missing.trainingsplaner"));

    Database::close();
    QString error;
    QVERIFY(!Database::open(foreign, &error, true));
    QVERIFY(error.contains(QStringLiteral("kein Projekt")));
    QVERIFY(!Database::open(text, &error, true));
    QVERIFY(!Database::open(missing, &error, true));
    QVERIFY(!QFile::exists(missing));
    {
        QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("foreign"));
        d.setDatabaseName(foreign);
        QVERIFY(d.open());
        QSqlQuery q(d);
        QVERIFY(q.exec(QStringLiteral("SELECT group_concat(name) FROM sqlite_master WHERE type = 'table'")) && q.next());
        QCOMPARE(q.value(0).toString(), QStringLiteral("x"));
        d.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("foreign"));
    {
        QFile f(text);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("Kein Projekt\n"));
    }

    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("test.sqlite"))));
    const int athletes = Database::athletes().size();
    const QString copy = m_dir.filePath(QStringLiteral("copy.trainingsplaner"));
    QVERIFY(Database::copyTo(copy, &error));
    Database::close();
    QVERIFY2(Database::open(copy, &error, true), qPrintable(error));
    QCOMPARE(Database::athletes().size(), athletes);
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("test.sqlite"))));
}

void TestCore::saveAndLoadSession()
{
    Athlete a;
    a.lastName = QStringLiteral("Muster");
    a.firstName = QStringLiteral("Erika");
    a.sex = Sex::Female;
    const QString id = Database::saveAthlete(a);
    QCOMPARE(id, QStringLiteral("muster_erika"));
    QCOMPARE(Database::saveAthlete(a), QStringLiteral("muster_erika_2"));
    QVERIFY(Database::removeAthlete(QStringLiteral("muster_erika_2")));

    const QDate monday(2026, 11, 9);
    Session s;
    s.day = 1;
    s.number = 2;
    s.from = QTime(15, 30);
    s.to = QTime(17, 30);
    Entry e1;
    e1.exercise = 8;
    e1.steps = {{13, 4, 3, 0}, {15, 3, 2, 0}};
    Entry e2;
    e2.kind = Entry::ExerciseText;
    e2.exercise = 32;
    e2.text = QStringLiteral("4x8");
    Entry e3;
    e3.kind = Entry::FreeText;
    e3.text = QStringLiteral("Dehnen");
    s.entries = {e1, e2, e3};
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));

    Week w = Database::loadWeek(id, monday, Variant::Plan);
    QCOMPARE(w.sessions.size(), 1);
    const Session &l = w.sessions[0];
    QCOMPARE(l.entries.size(), 3);
    QCOMPARE(l.entries[0].steps, e1.steps);
    QCOMPARE(l.entries[1].text, QStringLiteral("4x8"));
    QCOMPARE(l.entries[2].kind, Entry::FreeText);
    QCOMPARE(l.to, QTime(17, 30));

    // Shorter list replaces the old one.
    s.entries = {e1};
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    QCOMPARE(Database::loadWeek(id, monday, Variant::Plan).sessions[0].entries.size(), 1);

    QVERIFY(Database::saveWeekNote(id, monday, Variant::Plan, QStringLiteral("leicht"), true));
    w = Database::loadWeek(id, monday, Variant::Plan);
    QCOMPARE(w.note, QStringLiteral("leicht"));
    QVERIFY(w.injured);
    QVERIFY(Database::loadWeek(id, monday, Variant::Actual).note.isEmpty());
}

void TestCore::copyWeek()
{
    const QString id = QStringLiteral("muster_erika");
    const QDate from(2026, 11, 9), to(2026, 11, 16);
    QCOMPARE(Database::copyWeek(id, from, Variant::Plan, id, to, Variant::Plan), 1);
    const Week w = Database::loadWeek(id, to, Variant::Plan);
    QCOMPARE(w.sessions.size(), 1);
    QCOMPARE(w.sessions[0].entries[0].exercise, 8);

    QVERIFY(Database::removeSession(id, to, Variant::Plan, 1, 2));
    QVERIFY(Database::loadWeek(id, to, Variant::Plan).sessions.isEmpty());
}

void TestCore::weekSummary()
{
    Week w;
    Session s1;
    s1.day = 1;
    Entry a;
    a.exercise = 8; // group 2
    a.steps = {{13, 4, 3, 0}, {15, 3, 2, 0}};
    Entry b;
    b.exercise = 19; // group 5
    b.steps = {{20, 3, 2, 0}};
    Entry c;
    c.exercise = 31; // general, not part of K1-7
    c.steps = {{30, 10, 3, 0}};
    s1.entries = {a, b, c};
    Session s2;
    s2.day = 3;
    s2.entries = {a};
    w.sessions = {s1, s2};

    const WeekSummary sum = w.summary();
    QCOMPARE(sum.groups.size(), 7);
    QCOMPARE(sum.perExercise.value(8).wh, 36);
    QCOMPARE(sum.perExercise.value(8).bwRepsSets(), QStringLiteral("3/4"));
    QCOMPARE(sum.groups[1].stats.wh, 36);
    QCOMPARE(sum.groups[4].stats.wh, 6);
    QCOMPARE(sum.groups1to7.wh, 42);
    QCOMPARE(sum.groups1to5.wh, 42);
    QVERIFY(sum.perExercise.contains(31));
}

static Week exerciseTestWeek()
{
    Week w;
    Session mo;
    mo.day = 1;
    mo.number = 2;
    mo.from = QTime(15, 30);
    mo.to = QTime(17, 30);
    Entry a;
    a.exercise = 8;
    a.steps = {{13, 4, 3, 0}};
    Entry b;
    b.exercise = 19;
    b.steps = {{40, 3, 3, 0}};
    Entry t;
    t.kind = Entry::ExerciseText;
    t.exercise = 8; // a text line with the same number is not a weight row
    mo.entries = {a, b, t, a};
    Session mi;
    mi.day = 3;
    mi.number = 2;
    mi.entries = {b, a};
    w.sessions = {mi, mo}; // not sorted on purpose
    return w;
}

void TestCore::exerciseWeekRows()
{
    const QList<ExerciseRow> rows = ExerciseWeek::rows(exerciseTestWeek(), 8);
    QCOMPARE(rows.size(), 3);
    QCOMPARE(rows[0].day, 1);
    QCOMPARE(rows[0].origIndex, 0);
    QCOMPARE(rows[1].origIndex, 3);
    QCOMPARE(rows[2].day, 3);
    QCOMPARE(rows[2].origIndex, 1);
}

void TestCore::exerciseWeekApply()
{
    Week w = exerciseTestWeek();
    QList<ExerciseRow> rows = ExerciseWeek::rows(w, 8);
    rows[0].steps = {{15, 3, 2, 0}};  // changed in place
    rows.removeAt(1);                 // Monday's second line removed
    rows[1].day = 5;                  // Wednesday's line moved to Friday 1st session
    rows[1].number = 1;
    ExerciseRow added;
    added.day = 6;
    added.number = 2;
    added.steps = {{20, 2, 2, 0}};
    rows.append(added);               // new on Saturday 2nd session

    const QList<QPair<int, int>> touched = ExerciseWeek::apply(w, 8, rows);
    QCOMPARE(touched.size(), 4);

    const Session *mo = w.session(1, 2);
    QCOMPARE(mo->entries.size(), 3); // the text line with number 8 stays
    QCOMPARE(mo->entries[0].steps, (QList<Step>{{15, 3, 2, 0}}));
    QCOMPARE(mo->entries[1].exercise, 19);
    QCOMPARE(mo->entries[2].kind, Entry::ExerciseText);

    QCOMPARE(w.session(3, 2)->entries.size(), 1);
    QCOMPARE(w.session(3, 2)->entries[0].exercise, 19);

    const Session *fr = w.session(5, 1);
    QVERIFY(fr);
    QCOMPARE(fr->entries.size(), 1);
    QCOMPARE(fr->entries[0].steps, (QList<Step>{{13, 4, 3, 0}}));

    const Session *sa = w.session(6, 2);
    QVERIFY(sa);
    QCOMPARE(sa->from, QTime(15, 30)); // times of another 2nd session
    QCOMPARE(sa->entries[0].exercise, 8);

    // Nothing changed: nothing touched
    Week same = exerciseTestWeek();
    QVERIFY(ExerciseWeek::apply(same, 8, ExerciseWeek::rows(same, 8)).isEmpty());
}

void TestCore::nextWeight()
{
    QCOMPARE(Steps::nextWeight(100, 2.5, 1), 102.5);
    QCOMPARE(Steps::nextWeight(102.5, 2.5, 1), 105);
    QCOMPARE(Steps::nextWeight(102, 2.5, 1), 102.5);
    QCOMPARE(Steps::nextWeight(105, 2.5, -1), 102.5);
    QCOMPARE(Steps::nextWeight(102.5, 2.5, -1), 100);
    QCOMPARE(Steps::nextWeight(102.5, 1.0, 1), 103);
    QCOMPARE(Steps::nextWeight(100, 1.0, 1), 101);
    QCOMPARE(Steps::nextWeight(0, 2.5, -1), 0);
}

void TestCore::printWithAllOptions()
{
    Week w;
    w.monday = QDate(2026, 11, 9);
    w.note = QStringLiteral("Bemerkung");
    Session s;
    s.day = 1;
    s.number = 2;
    s.note = QStringLiteral("TE-Bemerkung");
    Entry e;
    e.exercise = 8;
    e.steps = {{13, 4, 3, 1}, {15, 3, 2, 0}};
    // General strength: a weight line and a text line with its reps
    Entry bench;
    bench.exercise = 31;
    bench.steps = {{40, 10, 3, 0}};
    Entry pullUps;
    pullUps.kind = Entry::ExerciseText;
    pullUps.exercise = 33;
    pullUps.text = QStringLiteral("3x8");
    pullUps.totalReps = 24;
    s.entries = {e, bench, pullUps};
    w.sessions = {s};
    // A line's tonnage in t; the AMKT reps of the week; the date printed
    QCOMPARE(WeekReport::tonnageText(e.stats()), QStringLiteral("0,23"));  // 13*11 + 15*6 = 233 kg, one failed
    QCOMPARE(WeekReport::tonnageText(Stats()), QString());
    QCOMPARE(WeekReport::amktReps(w), 30 + 24);
    QCOMPARE(WeekReport::createdText(QDate(2026, 11, 14)), QStringLiteral("erstellt am 14.11.2026"));
    // The week's load under the title, as the coach asked
    QCOMPARE(WeekReport::loadLine(3), QStringLiteral("Belastung: hoch"));
    QCOMPARE(WeekReport::loadLine(2), QStringLiteral("Belastung: mittel"));
    QCOMPARE(WeekReport::loadLine(1), QStringLiteral("Belastung: gesenkt"));
    QCOMPARE(WeekReport::loadLine(0), QString());
    WeekReport::Options o;
    o.weekNote = o.weekNoteCentered = o.figures = o.tonnage = o.sessionNoteCentered = o.landscape = true;
    o.notation = WeekReport::Options::Slash;
    o.blankHeader = 2;
    o.blankPerSession = 3;
    o.blankAfterNote = 4;
    o.fontNormal = 12;
    o.sessionColor = QColor(QStringLiteral("#ffeeaa"));
    o.paper = QPageSize::A5;
    QCOMPARE(o.pageLayout().pageSize().id(), QPageSize::A5);
    QCOMPARE(o.pageLayout().orientation(), QPageLayout::Landscape);
    QCOMPARE(WeekReport::Options().pageLayout().pageSize().id(), QPageSize::A4);
    const QString path = m_dir.filePath(QStringLiteral("all.pdf"));
    QVERIFY(WeekReport::writePdf(path, w, {QStringLiteral("T"), QStringLiteral("V"), QStringLiteral("A B"), 3}, o));
    // One that cannot be written says so, and leaves the older file alone
    QVERIFY(!WeekReport::writePdf(m_dir.filePath(QStringLiteral("fehlt/w.pdf")), w, {}, o));
    const auto content = [&path] {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const QByteArray older = content();
    QVERIFY(older.startsWith("%PDF") && older.trimmed().endsWith("%%EOF"));
    QVERIFY(QFile::setPermissions(path, QFileDevice::ReadOwner));
    QVERIFY(!WeekReport::writePdf(path, w, {}, o));
    QVERIFY(QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
    QCOMPARE(content(), older);
    QVERIFY(QFileInfo(path).size() > 1000);
}

// WinWoTA's own printouts: the 75 sample week plans of the BVDG's
// Rahmentrainingskonzeption 2019, Anhang IV (tests/fixtures/
// bvdg-rtk-2019-weeks.json). WH, MHG and BW of every exercise line, each
// exercise's figures for the week, the complexes K1 to K7, and K1-7 and
// K1-5 with the tonnage must come out as WinWoTA printed them.
void TestCore::bvdgSampleWeeks()
{
    QFile file(QStringLiteral(TEST_FIXTURES_DIR "/bvdg-rtk-2019-weeks.json"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QJsonArray weeks = QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("weeks")).toArray();
    QCOMPARE(weeks.size(), 75);

    // Where the printout contradicts itself, these figures are left out.
    // U20 14/2018: exercise 12 on Tuesday (in combination with 5) has a
    // last step of 98 kg that its line counts in WH and MHG but not in BW,
    // and the week's figures leave out entirely. U20 11/2018: the week's
    // figures for exercise 1 have one rep fewer than its two lines. U17
    // 05/2017: the only tonnage ending exactly on 50 kg, 27,85 t, is shown
    // as 27,8 (half to even?), where every MHG half is rounded up.
    const QString u20a = QStringLiteral("Junioren u20 Musterplan 14/2018");
    const QString u20b = QStringLiteral("Junioren u20 Musterplan 11/2018");
    const QSet<QString> printErrors{
        u20a + QStringLiteral(" line 2/1 ex 12 BW"), u20a + QStringLiteral(" week ex 12 WH"),
        u20a + QStringLiteral(" week ex 12 MHG"), u20a + QStringLiteral(" week ex 12 BW"),
        u20a + QStringLiteral(" K2"), u20a + QStringLiteral(" K1-7 WH"), u20a + QStringLiteral(" K1-7 t"),
        u20a + QStringLiteral(" K1-5 WH"), u20a + QStringLiteral(" K1-5 t"),
        u20b + QStringLiteral(" week ex 1 WH"), u20b + QStringLiteral(" week ex 1 MHG"), u20b + QStringLiteral(" K1"),
        u20b + QStringLiteral(" K1-7 WH"), u20b + QStringLiteral(" K1-7 t"), u20b + QStringLiteral(" K1-5 WH"),
        u20b + QStringLiteral(" K1-5 t"),
        QStringLiteral("Jugend Sportsch u17 Musterplan 05/2017 K1-7 t"),
    };
    QStringList differences;
    QSet<QString> printErrorsSeen;
    int checks = 0;
    auto check = [&](const QString &key, const QVariant &ours, const QVariant &printed) {
        ++checks;
        if (ours == printed)
            return;
        if (printErrors.contains(key))
            printErrorsSeen.insert(key);
        else
            differences.append(QStringLiteral("%1: ours %2, printed %3").arg(key, ours.toString(), printed.toString()));
    };
    const QLocale de(QLocale::German);
    auto tons = [&](double kg) { return de.toString(kg / 1000.0, 'f', 1); };

    for (const QJsonValue &wv : weeks) {
        const QJsonObject w = wv.toObject();
        const QString tag = w.value(QLatin1String("plan")).toString() + QLatin1Char(' ')
                            + w.value(QLatin1String("week")).toString();
        Week week;
        for (const QJsonValue &sv : w.value(QLatin1String("sessions")).toArray()) {
            const QJsonObject so = sv.toObject();
            Session s;
            s.day = so.value(QLatin1String("day")).toInt();
            s.number = so.value(QLatin1String("number")).toInt();
            for (const QJsonValue &ev : so.value(QLatin1String("entries")).toArray()) {
                // [exercise, [[kg, reps, sets] ...], WH, MHG, BW]
                const QJsonArray e = ev.toArray();
                Entry entry;
                entry.exercise = e.at(0).toInt();
                for (const QJsonValue &stv : e.at(1).toArray()) {
                    const QJsonArray st = stv.toArray();
                    entry.steps.append(Step{st.at(0).toDouble(), st.at(1).toInt(), st.at(2).toInt()});
                }
                const Stats stats = entry.stats();
                const QString key = QStringLiteral("%1 line %2/%3 ex %4").arg(tag).arg(s.day).arg(s.number).arg(entry.exercise);
                check(key + QStringLiteral(" WH"), stats.wh, e.at(2).toInt());
                check(key + QStringLiteral(" MHG"), stats.mhg, e.at(3).toInt());
                check(key + QStringLiteral(" BW"), stats.bw, e.at(4).toInt());
                s.entries.append(entry);
            }
            week.sessions.append(s);
        }
        const WeekSummary sum = week.summary();
        for (const QJsonValue &v : w.value(QLatin1String("weekly")).toArray()) {
            // [exercise, WH, MHG, BW, reps at BW]
            const QJsonArray x = v.toArray();
            const Stats st = sum.perExercise.value(x.at(0).toInt());
            const QString key = QStringLiteral("%1 week ex %2").arg(tag).arg(x.at(0).toInt());
            check(key + QStringLiteral(" WH"), st.wh, x.at(1).toInt());
            check(key + QStringLiteral(" MHG"), st.mhg, x.at(2).toInt());
            check(key + QStringLiteral(" BW"), st.bw, x.at(3).toInt());
            check(key + QStringLiteral(" SG"), st.bwReps, x.at(4).toInt());
        }
        const QJsonArray groups = w.value(QLatin1String("groups")).toArray();
        for (int g = 1; g <= 7; ++g)
            check(QStringLiteral("%1 K%2").arg(tag).arg(g), sum.groups[g - 1].stats.wh, groups.at(g - 1).toInt());
        for (const auto &[name, stats] : {std::pair{QStringLiteral("K1-7"), sum.groups1to7},
                                          std::pair{QStringLiteral("K1-5"), sum.groups1to5}}) {
            // [WH, MHG, tonnage in t as printed]
            const QJsonArray x = w.value(name == QLatin1String("K1-7") ? QLatin1String("k17") : QLatin1String("k15")).toArray();
            const QString key = tag + QLatin1Char(' ') + name;
            check(key + QStringLiteral(" WH"), stats.wh, x.at(0).toInt());
            check(key + QStringLiteral(" MHG"), stats.mhg, x.at(1).toInt());
            check(key + QStringLiteral(" t"), tons(stats.tonnage), x.at(2).toString());
        }
    }
    QVERIFY2(differences.isEmpty(), qPrintable(differences.join(QLatin1Char('\n'))));
    // Every exception still differs: none hides a figure that agrees now
    QCOMPARE(printErrorsSeen, printErrors);
    QVERIFY2(checks > 7000, qPrintable(QString::number(checks)));
}

// A report survives the way to QML and back, and a long table goes on
// over the next page
void TestCore::reportRoundTripAndPdf()
{
    Report::Document d;
    d.title = QStringLiteral("Abschnittsanalyse");
    d.heading(QStringLiteral("Mira – Woche 1/2029 bis 2/2029"));
    d.note(QStringLiteral("erste Zeile\nzweite Zeile"));
    QList<Report::Cells> rows{Report::cells({QStringLiteral("TÜ"), QStringLiteral("1."), QStringLiteral("2.")})};
    rows[0][2].muted = true;
    for (int i = 0; i < 120; ++i)
        rows.append(Report::Cells{Report::Cell{QStringLiteral("Übung %1").arg(i), true},
                                  Report::Cell{QString::number(i)}, Report::Cell{}});
    d.table(rows);

    const Report::Document back = Report::fromVariant(Report::toVariant(d));
    QCOMPARE(back.title, d.title);
    QCOMPARE(back.blocks.size(), 3);
    QCOMPARE(back.blocks[0].kind, Report::Block::Heading);
    QCOMPARE(back.blocks[1].text, d.blocks[1].text);
    QCOMPARE(back.blocks[2].rows.size(), 121);
    QVERIFY(back.blocks[2].rows[0][2].muted);
    QVERIFY(back.blocks[2].rows[5][0].bold);
    QVERIFY(!back.blocks[2].rows[5][1].bold);

    // As text for a spreadsheet: a line per heading, note line and table
    // row, the cells separated by tabs, a tab in a cell made a space
    Report::Document small;
    small.title = QStringLiteral("Gruppenanalyse");
    small.heading(QStringLiteral("Gesamtübersicht"));
    small.table({Report::cells({QStringLiteral("Sportler"), QStringLiteral("Wh/Wo")}),
                 Report::cells({QStringLiteral("Test,\tTina"), QStringLiteral("5,5")})});
    small.note(QStringLiteral("eins\nzwei"));
    QCOMPARE(Report::toText(small),
             QStringLiteral("Gruppenanalyse\nGesamtübersicht\nSportler\tWh/Wo\nTest, Tina\t5,5\n\neins\nzwei\n"));

    // As CSV for a German spreadsheet: semicolons, a cell holding one in
    // quotes, CR LF, UTF-8 with a byte order mark
    Report::Document csv;
    csv.title = QStringLiteral("Wettkämpfe");
    csv.table({Report::cells({QStringLiteral("Sportler"), QStringLiteral("KG")}),
               Report::cells({QStringLiteral("Test; \"Tina\""), QStringLiteral("64,5")})});
    QCOMPARE(Report::toCsv(csv),
             QByteArray("\xEF\xBB\xBF") + QStringLiteral("Wettkämpfe\r\nSportler;KG\r\n\"Test; \"\"Tina\"\"\";64,5\r\n\r\n").toUtf8());

    // What a spreadsheet would take for a date stays the text it is; a
    // date, a number and a range with a dash stay as they are
    Report::Document dates;
    dates.table({Report::cells({QStringLiteral("3/2"), QStringLiteral("1/2026"), QStringLiteral("12-10"),
                                QStringLiteral("07.03.2026"), QStringLiteral("-5,5"), QStringLiteral("5–7"),
                                QStringLiteral("80 3/2")})});
    QCOMPARE(Report::toCsv(dates),
             QByteArray("\xEF\xBB\xBF") + QStringLiteral("\"=\"\"3/2\"\"\";\"=\"\"1/2026\"\"\";\"=\"\"12-10\"\"\";"
                                                         "07.03.2026;-5,5;5–7;80 3/2\r\n\r\n").toUtf8());

    const QString path = m_dir.filePath(QStringLiteral("report.pdf"));
    {
        QPdfWriter writer(path);
        writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Landscape,
                                         QMarginsF(10, 10, 10, 10), QPageLayout::Millimeter));
        Report::paint(&writer, back);
    }
    QFile pdf(path);
    QVERIFY(pdf.open(QIODevice::ReadOnly));
    const QByteArray bytes = pdf.readAll();
    // 120 rows do not fit on one landscape page
    QVERIFY(bytes.count("/Type /Page\n") >= 2);
}

void TestCore::exportRoundTrip()
{
    // A week with two sessions for an athlete
    Athlete a;
    a.lastName = QStringLiteral("Export");
    a.firstName = QStringLiteral("Emil");
    const QString id = Database::saveAthlete(a);
    const QDate monday(2026, 3, 2);
    Session s;
    s.day = 1;
    s.number = 2;
    s.from = QTime(15, 30);
    s.note = QStringLiteral("mit \"Anführungszeichen\"\nund Zeilenumbruch");
    Entry e;
    e.exercise = 3;
    e.steps = {{50, 3, 2, 0}};
    Entry t;
    t.kind = Entry::FreeText;
    t.text = QStringLiteral("Dehnen €");
    s.entries = {e, t};
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    s.day = 3;
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));

    BakExport::Result all;
    const QString full = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}}, &all);
    QVERIFY(all.ok);
    QVERIFY(all.rows.value(QStringLiteral("session_entries")) >= 4);

    BakExport::Filter weeks;
    weeks.mode = BakExport::Filter::AthleteWeeks;
    weeks.athleteId = id;
    weeks.fromMonday = monday;
    weeks.toMonday = monday;
    BakExport::Result one;
    BakExport::exportText(weeks, &one);
    QCOMPARE(one.rows.value(QStringLiteral("sessions")), 2);
    QCOMPARE(one.rows.value(QStringLiteral("athletes")), 1);

    // Remove Wednesday, then export the changes since just before
    QTest::qWait(1100); // timestamps have whole seconds; keep earlier changes out
    const QDateTime since = QDateTime::currentDateTime();
    QVERIFY(Database::removeSession(id, monday, Variant::Plan, 3, 2));
    BakExport::Result changed;
    const QString delta = BakExport::exportText({BakExport::Filter::ChangedSince, since, {}, {}, {}}, &changed);
    QCOMPARE(changed.deleted.value(QStringLiteral("sessions")), 1);
    QCOMPARE(changed.deleted.value(QStringLiteral("session_entries")), 2);

    // Into a second database: the full export, then the changes
    const QString first = Database::path();
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("other.sqlite"))));
    BakImport::Result r = BakImport::importText(BakImport::decode(BakExport::encode(full)));
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    Week w = Database::loadWeek(id, monday, Variant::Plan);
    QCOMPARE(w.sessions.size(), 2);
    QCOMPARE(w.sessions[0].note, s.note);
    QCOMPARE(w.sessions[0].entries[1].text, QStringLiteral("Dehnen €"));

    r = BakImport::importText(BakImport::decode(BakExport::encode(delta)));
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    w = Database::loadWeek(id, monday, Variant::Plan);
    QCOMPARE(w.sessions.size(), 1);
    QCOMPARE(w.sessions[0].day, 1);

    Database::close();
    QVERIFY(Database::open(first));
}

namespace {

// A page that notes the texts drawn on it and where
struct DrawnText
{
    QString text;
    QRectF rect;
};
class TextEngine : public QPaintEngine
{
public:
    TextEngine() : QPaintEngine(AllFeatures) {}
    bool begin(QPaintDevice *) override { return true; }
    bool end() override { return true; }
    void updateState(const QPaintEngineState &) override {}
    void drawPixmap(const QRectF &, const QPixmap &, const QRectF &) override {}
    void drawPolygon(const QPointF *, int, PolygonDrawMode) override {}
    Type type() const override { return User; }
    void drawTextItem(const QPointF &p, const QTextItem &item) override
    {
        texts.append({item.text(), QRectF(p.x(), p.y() - item.ascent(), item.width(), item.ascent() + item.descent())});
    }
    QList<DrawnText> texts;
};
class TextPage : public QPdfWriter
{
public:
    explicit TextPage(QIODevice *unused) : QPdfWriter(unused)
    {
        setResolution(300);
        setPageLayout(WeekReport::Options().pageLayout());
    }
    QPaintEngine *paintEngine() const override { return &engine; }
    mutable TextEngine engine;
};

} // namespace

// More steps than a line has room for go on below, not over WH, MHG, BW
void TestCore::printLongSteps()
{
    Week w;
    w.monday = QDate(2026, 11, 9);
    Session s;
    s.day = 1;
    s.number = 1;
    Entry e;
    e.exercise = 1;
    for (int i = 0; i < 14; ++i)
        e.steps.append({100.0 + i, 3, 2, 1});
    Entry next;
    next.kind = Entry::FreeText;
    next.text = QStringLiteral("danach");
    s.entries = {e, next};
    w.sessions = {s};
    for (const WeekReport::Options::Notation notation : {WeekReport::Options::Slash, WeekReport::Options::Fraction}) {
        WeekReport::Options o;
        o.notation = notation;
        o.figures = false;
        QBuffer buffer;
        TextPage page(&buffer);
        WeekReport::render(&page, w, {}, o);
        double wh = 0, after = 0, lowest = 0;
        for (const DrawnText &t : std::as_const(page.engine.texts)) {
            if (t.text == QLatin1String("WH"))
                wh = t.rect.center().x() - 5 * 300 / 25.4; // its column is 10 mm wide
            if (t.text == QLatin1String("danach"))
                after = t.rect.top();
        }
        QVERIFY(wh > 0);
        QSet<int> found, lines;
        for (const DrawnText &t : std::as_const(page.engine.texts)) {
            const int kg = t.text.left(3).toInt();
            if (kg < 100 || kg > 113 || t.rect.left() > wh)
                continue;
            found.insert(kg);
            lines.insert(qRound(t.rect.top()));
            lowest = qMax(lowest, t.rect.bottom());
            QVERIFY2(t.rect.right() <= wh, qPrintable(t.text));
        }
        QCOMPARE(found.size(), 14);
        QVERIFY(lines.size() >= 2);
        QVERIFY(after > lowest); // the next line starts below them
    }
}

// The figures of K1 to K7 stay inside their columns, also with halves and
// the larger fonts
void TestCore::printSummaryFits()
{
    Week w;
    w.monday = QDate(2026, 11, 9);
    Session s;
    s.day = 1;
    s.number = 1;
    Entry e;
    e.exercise = 14;
    e.steps = {{102.5, 10, 8, 0}, {112.5, 10, 10, 0}};
    s.entries = {e};
    w.sessions = {s};
    for (const double size : {8.0, 9.0, 12.0}) {
        WeekReport::Options o;
        o.figures = true;
        o.fontSmall = size;
        QBuffer buffer;
        TextPage page(&buffer);
        WeekReport::render(&page, w, {}, o);
        const double column = page.width() / 7.0;
        bool found = false;
        const QList<DrawnText> &texts = page.engine.texts;
        for (qsizetype i = 0; i < texts.size(); ++i) {
            if (!texts[i].text.contains(QLatin1String("10/10")))
                continue;
            found = true;
            QVERIFY2(texts[i].rect.width() <= column, qPrintable(texts[i].text));
            const int at = int(texts[i].rect.center().x() / column);
            QVERIFY(texts[i].rect.left() >= at * column && texts[i].rect.right() <= (at + 1) * column);
        }
        QVERIFY(found);
    }
}

// A session's note longer than a line is printed whole
void TestCore::printLongSessionNote()
{
    Week w;
    w.monday = QDate(2026, 11, 9);
    Session s;
    s.day = 1;
    s.number = 1;
    QStringList words;
    for (int i = 10; i < 70; ++i)
        words.append(QStringLiteral("Wort%1").arg(i));
    s.note = words.join(QLatin1Char(' '));
    w.sessions = {s};
    QBuffer buffer;
    TextPage page(&buffer);
    WeekReport::render(&page, w, {}, {});
    QString printed;
    for (const DrawnText &t : std::as_const(page.engine.texts)) {
        if (!t.text.contains(QLatin1String("Wort")))
            continue;
        printed += t.text + QLatin1Char(' ');
        QVERIFY2(t.rect.left() >= 0 && t.rect.right() <= page.width(), qPrintable(t.text));
    }
    for (const QString &word : std::as_const(words))
        QVERIFY2(printed.contains(word), qPrintable(word));
}

// The date stands clear of a long trainer or Verein
void TestCore::printHeaderApart()
{
    Week w;
    w.monday = QDate(2026, 11, 9);
    for (const QString &name : {QStringLiteral("Kurz"), QStringLiteral("Athletenverein 1898 Musterstadt-Nordwest e. V., Abt. Heben"),
                                QStringLiteral("Verein ").repeated(30)}) {
        WeekReport::Header header;
        header.trainer = name;
        header.organisation = name;
        QBuffer buffer;
        TextPage page(&buffer);
        WeekReport::render(&page, w, header, {});
        QList<DrawnText> top;
        bool date = false;
        for (const DrawnText &t : std::as_const(page.engine.texts)) {
            if (t.text.startsWith(QLatin1String("WOCHENPLAN")) || t.text.startsWith(QLatin1String("TRAININGSWOCHE")))
                break;
            date |= t.text.startsWith(QLatin1String("erstellt am"));
            top.append(t);
        }
        QVERIFY(date);
        for (qsizetype i = 0; i < top.size(); ++i) {
            for (qsizetype j = i + 1; j < top.size(); ++j)
                QVERIFY2(!top[i].rect.intersects(top[j].rect), qPrintable(top[i].text + QLatin1Char('|') + top[j].text));
        }
    }
}

// A week with general strength only has its sum printed too
void TestCore::printOnlyAmkt()
{
    Week w;
    w.monday = QDate(2026, 11, 9);
    Session s;
    s.day = 1;
    s.number = 1;
    Entry e;
    for (const Exercise &x : Catalog::all()) {
        if (x.group == 8)
            e.exercise = x.id;
    }
    QVERIFY(e.exercise > 0);
    e.steps = {{20, 10, 3, 0}};
    s.entries = {e};
    w.sessions = {s};
    WeekReport::Options o;
    o.figures = true;
    QBuffer buffer;
    TextPage page(&buffer);
    WeekReport::render(&page, w, {}, o);
    QStringList texts;
    for (const DrawnText &t : std::as_const(page.engine.texts))
        texts.append(t.text);
    QVERIFY2(texts.join(QLatin1Char(' ')).contains(QLatin1String("AMKT: 30Wh")), qPrintable(texts.join(QLatin1Char('|'))));
    QVERIFY(texts.filter(QStringLiteral("K1-7")).isEmpty());
}

// The time to read a file grows with its size, not with its square, and
// an error still names its line
void TestCore::importLargeFile()
{
    const auto text = [](int rows) {
        QString t;
        for (int i = 0; i < rows; ++i)
            t += QStringLiteral("DELETE FROM sp WHERE spid=\"a%1\" AND korrektur<\"2020-01-01 00:00:00\"\r\n"
                                "INSERT IGNORE INTO sp VALUES (\"a%1\",\"N\",\"2020-01-01 00:00:00\",NOW(),\"u\",\"Name\","
                                "\"Vor\\nname\",\"1\",NULL,\"\",NULL)\r\n").arg(i);
        return t + QStringLiteral("INSERT IGNORE INTO sp VALUES (\"offen\r\n");
    };
    const auto time = [&](int rows) {
        const QString t = text(rows);
        QStringList errors;
        QElapsedTimer timer;
        timer.start();
        const qsizetype n = BakImport::parse(t, nullptr, &errors).size();
        const qint64 ns = timer.nsecsElapsed();
        return std::tuple(n, errors, ns);
    };
    const auto [few, fewErrors, fewTime] = time(1500);
    const auto [many, manyErrors, manyTime] = time(12000);
    QCOMPARE(few, 1500);
    QCOMPARE(many, 12000);
    QCOMPARE(manyErrors.size(), 1);
    QVERIFY2(manyErrors[0].startsWith(QStringLiteral("Zeile 24001:")), qPrintable(manyErrors[0]));
    // Eight times the rows: eight times as long, not 64
    QVERIFY2(manyTime < 30 * fewTime, qPrintable(QStringLiteral("%1 ms, %2 ms").arg(fewTime / 1000000).arg(manyTime / 1000000)));
}

// Zusatzinfo keeps its values on the way to a computer with other
// decimals in its settings, or without the category
void TestCore::infoDecimals()
{
    const QString first = Database::path();
    const QVariant settings = QSettings().value(QStringLiteral("info/categories"));
    QSettings().setValue(QStringLiteral("info/categories"),
                         QVariantList{QVariantMap{{QStringLiteral("code"), QStringLiteral("LAK")}, {QStringLiteral("decimals"), 1}}});
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("info1.sqlite"))));
    Athlete a;
    a.lastName = QStringLiteral("Info");
    a.firstName = QStringLiteral("Ina");
    const QString id = Database::saveAthlete(a);
    const QMap<QString, double> values{{QStringLiteral("KG"), 72.55}, {QStringLiteral("KH"), 172.5},
                                       {QStringLiteral("KF"), 12.25}, {QStringLiteral("LAK"), 4.5}};
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        Database::InfoRecord r;
        r.athleteId = id;
        r.art = it.key();
        r.from = QDate(2026, 3, 2);
        r.hasNumber = true;
        r.number = it.value();
        QVERIFY(Database::saveInfoRecord(r));
    }
    const QString text = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}});
    QVERIFY(text.contains(QStringLiteral("\"7255\""))); // as the old program has it

    QSettings().remove(QStringLiteral("info/categories"));
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("info2.sqlite"))));
    const BakImport::Result r = BakImport::importText(BakImport::decode(BakExport::encode(text)));
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        QCOMPARE(Database::infoRecords(id, it.key()).value(0).number, it.value());
    QSettings().setValue(QStringLiteral("info/categories"), settings);
    Database::close();
    QVERIFY(Database::open(first));
}

// A session deleted and then brought back from an older file is there: the
// export of changes must not delete it elsewhere
void TestCore::exportRestored()
{
    const QString first = Database::path();
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("restored.sqlite"))));
    Athlete a;
    a.lastName = QStringLiteral("Wieder");
    a.firstName = QStringLiteral("Da");
    const QString id = Database::saveAthlete(a);
    const QDate monday(2026, 3, 2);
    Session s;
    s.day = 1;
    s.number = 1;
    Entry e;
    e.exercise = 3;
    e.steps = {{50, 3, 2, 0}};
    s.entries = {e};
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    s.day = 2;
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    const QString older = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}});
    QTest::qWait(1100); // timestamps have whole seconds
    const QDateTime since = QDateTime::currentDateTime();
    QVERIFY(Database::removeSession(id, monday, Variant::Plan, 1, 1));
    QVERIFY(Database::removeSession(id, monday, Variant::Plan, 2, 1));
    QVERIFY(BakImport::importText(older, true).ok);
    QVERIFY(Database::removeSession(id, monday, Variant::Plan, 2, 1));
    BakExport::Result r;
    BakExport::exportText({BakExport::Filter::ChangedSince, since, {}, {}, {}}, &r);
    QCOMPARE(r.deleted.value(QStringLiteral("sessions")), 1); // Tuesday's only
    QCOMPARE(r.deleted.value(QStringLiteral("session_entries")), 1);

    // One athlete's weeks take along what was deleted in them
    BakExport::Filter weeks;
    weeks.mode = BakExport::Filter::AthleteWeeks;
    weeks.athleteId = id;
    weeks.fromMonday = weeks.toMonday = monday;
    BakExport::exportText(weeks, &(r = {}));
    QCOMPARE(r.rows.value(QStringLiteral("sessions")), 2);
    QCOMPARE(r.deleted.value(QStringLiteral("sessions")), 1);
    weeks.fromMonday = weeks.toMonday = monday.addDays(7);
    BakExport::exportText(weeks, &(r = {}));
    QCOMPARE(r.deleted.value(QStringLiteral("sessions")), 0);
    weeks.fromMonday = weeks.toMonday = monday;
    weeks.athleteId = QStringLiteral("andere");
    BakExport::exportText(weeks, &(r = {}));
    QCOMPARE(r.deleted.value(QStringLiteral("sessions")), 0);
    Database::close();
    QVERIFY(Database::open(first));
}

// Newer rows of an athlete or a MAZ deleted here stay out as well: they
// would belong to nobody. Overwriting brings both back.
void TestCore::importNothingOfDeleted()
{
    const QString first = Database::path();
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("orphans.sqlite"))));
    Athlete a;
    a.lastName = QStringLiteral("Weg");
    a.firstName = QStringLiteral("Wanda");
    const QString id = Database::saveAthlete(a);
    Maz m;
    m.name = QStringLiteral("Fort");
    m.from = QDate(2026, 3, 2);
    m.to = QDate(2026, 3, 9);
    const QString mazId = Planning::saveMaz(m);
    const QString before = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}});
    // Elsewhere, later: a session and a target of the framework plan
    const QString later = Database::stampText(Database::now().addSecs(3600));
    const QString newer = before
                          + QStringLiteral("INSERT IGNORE INTO te VALUES (\"%1\",\"2026-03-02\",\"1\",\"1\",\"P\",\"N\",\"%2\",NOW(),"
                                           "\"u\",\"0\",NULL,NULL,\"\")\r\n").arg(id, later)
                          + QStringLiteral("INSERT IGNORE INTO wo VALUES (\"%1\",\"2026-03-02\",\"N\",\"%2\",NOW(),\"u\","
                                           "\"3\",\"\",NULL,NULL,NULL,NULL)\r\n").arg(mazId, later);
    QVERIFY(Database::removeAthlete(id));
    QVERIFY(Planning::removeMaz(mazId));
    const auto rows = [](const QString &table) {
        QSqlQuery q(QStringLiteral("SELECT COUNT(*) FROM ") + table);
        return q.next() ? q.value(0).toInt() : -1;
    };
    BakImport::Result r = BakImport::importText(newer);
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    QCOMPARE(rows(QStringLiteral("athletes")), 0);
    QCOMPARE(rows(QStringLiteral("sessions")), 0);
    QCOMPARE(rows(QStringLiteral("weeks")), 0);
    QVERIFY2(r.notes.join(QLatin1Char(' ')).contains(QStringLiteral("4 Einträge")), qPrintable(r.summary()));

    // A file of changes has the plan's row, but not the MAZ itself
    QStringList changes;
    for (const QString &line : newer.split(QStringLiteral("\r\n"))) {
        if (!line.contains(QStringLiteral(" maz ")))
            changes.append(line);
    }
    r = BakImport::importText(changes.join(QStringLiteral("\r\n")));
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    QCOMPARE(rows(QStringLiteral("weeks")), 0);

    r = BakImport::importText(newer, true);
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    QCOMPARE(rows(QStringLiteral("athletes")), 1);
    QCOMPARE(rows(QStringLiteral("sessions")), 1);
    QCOMPARE(rows(QStringLiteral("weeks")), 1);
    Database::close();
    QVERIFY(Database::open(first));
}

// What was deleted here stays deleted when an older export comes in; a
// change made after the deletion, or the import without timestamps,
// brings it back
void TestCore::importKeepsDeletions()
{
    const QString first = Database::path();
    Database::close();
    QVERIFY(Database::open(m_dir.filePath(QStringLiteral("deletions.sqlite"))));
    Athlete a;
    a.lastName = QStringLiteral("Weg");
    a.firstName = QStringLiteral("Willi");
    const QString id = Database::saveAthlete(a);
    const QDate monday(2026, 3, 2);
    Session s;
    s.day = 1;
    s.number = 1;
    Entry e;
    e.exercise = 3;
    e.steps = {{50, 3, 2, 0}};
    s.entries = {e};
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    s.day = 2;
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    const QString older = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}});

    QVERIFY(Database::removeSession(id, monday, Variant::Plan, 1, 1));
    BakImport::Result r = BakImport::importText(older);
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    QCOMPARE(Database::loadWeek(id, monday, Variant::Plan).sessions.size(), 1);
    QCOMPARE(r.tables.value(QStringLiteral("sessions")).added, 0);
    QCOMPARE(r.tables.value(QStringLiteral("session_entries")).added, 0);
    // The result says so: the session and its line
    QVERIFY2(r.notes.join(QLatin1Char(' ')).contains(QStringLiteral("2 Einträge")), qPrintable(r.summary()));

    // Changed elsewhere after the deletion: the newer state counts
    const auto session = [&](const QString &stamp) {
        return QStringLiteral("INSERT IGNORE INTO te VALUES (\"%1\",\"2026-03-02\",\"1\",\"1\",\"P\",\"N\",\"%2\",NOW(),"
                              "\"u\",\"0\",NULL,NULL,\"\")\r\n").arg(id, stamp);
    };
    r = BakImport::importText(session(Database::stampText(Database::now().addSecs(3600))));
    QCOMPARE(r.tables.value(QStringLiteral("sessions")).added, 1);
    QVERIFY(r.notes.isEmpty());

    // Deleted again; everything comes back when the file is to overwrite
    QVERIFY(Database::removeSession(id, monday, Variant::Plan, 1, 1));
    r = BakImport::importText(session(QString()));
    QCOMPARE(r.tables.value(QStringLiteral("sessions")).added, 0); // no stamp: older than any
    r = BakImport::importText(older, true);
    QVERIFY(r.notes.isEmpty());
    const Week w = Database::loadWeek(id, monday, Variant::Plan);
    QCOMPARE(w.sessions.size(), 2);
    QCOMPARE(w.sessions[0].entries.size(), 1);

    Database::close();
    QVERIFY(Database::open(first));
}

// Characters Windows-1252 lacks survive this program's own export, in
// names, ids and deletions; a file of the old program is read as before
void TestCore::exportOtherScripts()
{
    const QString first = Database::path();
    const auto open = [this](const char *name) {
        Database::close();
        return Database::open(m_dir.filePath(QLatin1String(name)));
    };
    const auto file = [](const QString &text) { return BakImport::decode(BakExport::encode(text)); };
    QVERIFY(open("scripts1.sqlite"));
    Athlete a;
    a.lastName = QStringLiteral("Yıldız");
    a.firstName = QStringLiteral("Şahin");
    // A literal escape of the user's own, a character beyond 16 bits
    a.address = QStringLiteral("C:\\u0131 Łódź 😀 Grüße €");
    const QString id = Database::saveAthlete(a);
    Session s;
    s.day = 1;
    s.number = 1;
    s.note = QStringLiteral("Σ 3×3");
    const QDate monday(2026, 3, 2);
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    const QString full = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}});
    QVERIFY(!BakExport::encode(full).contains('?'));

    // Its own file again: the same athlete, not a second one
    BakImport::Result r = BakImport::importText(file(full));
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    QCOMPARE(Database::athletes().size(), 1);
    QTest::qWait(1100); // timestamps have whole seconds: delete after the change
    QVERIFY(Database::removeSession(id, monday, Variant::Plan, 1, 1));
    const QString later = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}});

    // On another computer, where the deletion finds its row too
    QVERIFY(open("scripts2.sqlite"));
    r = BakImport::importText(file(full));
    QVERIFY2(r.ok && r.errors.isEmpty(), qPrintable(r.summary()));
    QCOMPARE(Database::athletes().size(), 1);
    const Athlete b = Database::athletes().first();
    QCOMPARE(b.id, id);
    QCOMPARE(b.lastName, a.lastName);
    QCOMPARE(b.firstName, a.firstName);
    QCOMPARE(b.address, a.address);
    QCOMPARE(Database::loadWeek(id, monday, Variant::Plan).sessions.value(0).note, s.note);
    r = BakImport::importText(file(later));
    QVERIFY(Database::loadWeek(id, monday, Variant::Plan).sessions.isEmpty());

    // Without this program's mark "\u" is a plain u, as MySQL reads it
    const QString old = QStringLiteral("INSERT IGNORE INTO sp VALUES (\"\\u0131\")\r\n");
    QCOMPARE(BakImport::parse(old).value(0).values.value(0).toString(), QStringLiteral("u0131"));

    Database::close();
    QVERIFY(Database::open(first));
}

// A note per line of a session (table entry_notes): kept with its line
// through saving, removing a line before it, copying, moving with
// Erfassung TÜ, the export and its deletions
void TestCore::lineNotes()
{
    Athlete a;
    a.lastName = QStringLiteral("Notiz");
    a.firstName = QStringLiteral("Nora");
    const QString id = Database::saveAthlete(a);
    const QDate monday(2026, 4, 6);
    Session s;
    s.day = 2;
    s.number = 1;
    Entry snatch;
    snatch.exercise = 1;
    snatch.steps = {{50, 3, 2, 0}};
    snatch.note = QStringLiteral("Technik: Zugphase");
    Entry squat;
    squat.exercise = 19;
    squat.steps = {{80, 3, 3, 0}};
    Entry pullUps;
    pullUps.kind = Entry::ExerciseText;
    pullUps.exercise = 33;
    pullUps.text = QStringLiteral("3x8");
    pullUps.note = QStringLiteral("mit Band");
    s.entries = {snatch, squat, pullUps};
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    Week w = Database::loadWeek(id, monday, Variant::Plan);
    QCOMPARE(w.sessions[0].entries[0].note, QStringLiteral("Technik: Zugphase"));
    QCOMPARE(w.sessions[0].entries[1].note, QString());
    QCOMPARE(w.sessions[0].entries[2].note, QStringLiteral("mit Band"));

    // The first line goes: the notes move up with their lines
    s.entries.removeFirst();
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, s));
    w = Database::loadWeek(id, monday, Variant::Plan);
    QCOMPARE(w.sessions[0].entries.size(), 2);
    QCOMPARE(w.sessions[0].entries[0].note, QString());
    QCOMPARE(w.sessions[0].entries[1].note, QStringLiteral("mit Band"));

    // A week copied takes them along
    QCOMPARE(Database::copyWeek(id, monday, Variant::Plan, id, monday, Variant::Actual), 1);
    QCOMPARE(Database::loadWeek(id, monday, Variant::Actual).sessions[0].entries[1].note, QStringLiteral("mit Band"));

    // Erfassung TÜ moves the squat to Thursday: its note goes with it
    w.sessions[0].entries[0].note = QStringLiteral("tief");
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, w.sessions[0]));
    w = Database::loadWeek(id, monday, Variant::Plan);
    QList<ExerciseRow> rows = ExerciseWeek::rows(w, 19);
    QCOMPARE(rows.size(), 1);
    rows[0].day = 4;
    ExerciseWeek::apply(w, 19, rows);
    QVERIFY(Database::replaceSessions(id, monday, Variant::Plan, w.sessions));
    w = Database::loadWeek(id, monday, Variant::Plan);
    const Session *thursday = nullptr;
    for (const Session &x : std::as_const(w.sessions))
        if (x.day == 4)
            thursday = &x;
    QVERIFY(thursday);
    QCOMPARE(thursday->entries[0].note, QStringLiteral("tief"));

    // A note cleared is a deletion an export of changes passes on
    QTest::qWait(1100);
    const QDateTime since = QDateTime::currentDateTime();
    Session tue = w.sessions[0];
    QCOMPARE(tue.day, 2);
    tue.entries[0].note.clear();
    QVERIFY(Database::saveSession(id, monday, Variant::Plan, tue));
    BakExport::Result changed;
    BakExport::exportText({BakExport::Filter::ChangedSince, since, {}, {}, {}}, &changed);
    QCOMPARE(changed.deleted.value(QStringLiteral("entry_notes")), 1);
    // A full export has the others, as table te_ueb_bem
    BakExport::Result all;
    const QString full = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}}, &all);
    QVERIFY(all.rows.value(QStringLiteral("entry_notes")) >= 2);
    QVERIFY(full.contains(QStringLiteral("te_ueb_bem")));

    // The athlete removed: the notes too
    QVERIFY(Database::removeAthlete(id));
    QSqlQuery q;
    QVERIFY(q.exec(QStringLiteral("SELECT COUNT(*) FROM entry_notes WHERE athlete_id = '%1'").arg(id)) && q.next());
    QCOMPARE(q.value(0).toInt(), 0);
}

// Lehrgang and Diagnostik entries: found by the days they touch, written
// as their days, exported (table termin) and gone with their athlete
void TestCore::calendarEvents()
{
    Athlete a;
    a.lastName = QStringLiteral("Kalender");
    a.firstName = QStringLiteral("Karl");
    const QString id = Database::saveAthlete(a);
    CalendarEvents::Event camp;
    camp.athleteId = id;
    camp.kind = CalendarEvents::Lehrgang;
    camp.first = QDate(2027, 12, 28);
    camp.last = QDate(2028, 1, 3);
    camp.title = QStringLiteral("Wintercamp");
    camp.id = CalendarEvents::save(camp);
    QVERIFY(!camp.id.isEmpty());
    CalendarEvents::Event test;
    test.athleteId = id;
    test.kind = CalendarEvents::Diagnostik;
    test.first = QDate(2028, 1, 10);
    test.last = QDate(2028, 1, 1); // before the first: one day
    const QString testId = CalendarEvents::save(test);
    QVERIFY(!testId.isEmpty());
    // Saved right after one another: two entries, not one replacing the other
    QVERIFY(testId != camp.id);

    // Touching the days asked for, over the turn of the year
    QCOMPARE(CalendarEvents::between(id, QDate(2028, 1, 1), QDate(2028, 1, 7)).size(), 1);
    QCOMPARE(CalendarEvents::between(id, QDate(2028, 1, 1), QDate(2028, 1, 31)).size(), 2);
    QCOMPARE(CalendarEvents::between(id, QDate(2028, 1, 4), QDate(2028, 1, 9)).size(), 0);
    QCOMPARE(CalendarEvents::daysText(CalendarEvents::find(camp.id)), QStringLiteral("28.12.2027–03.01.2028"));
    const CalendarEvents::Event one = CalendarEvents::between(id, QDate(2028, 1, 10), QDate(2028, 1, 10)).first();
    QCOMPARE(one.last, one.first);
    QCOMPARE(CalendarEvents::daysText(one), QStringLiteral("10.01.2028"));

    BakExport::Result all;
    const QString full = BakExport::exportText({BakExport::Filter::All, {}, {}, {}, {}}, &all);
    QVERIFY(all.rows.value(QStringLiteral("calendar_events")) >= 2);
    QVERIFY(full.contains(QStringLiteral("termin")));

    QVERIFY(Database::removeAthlete(id));
    QCOMPARE(CalendarEvents::between(id, QDate(2027, 1, 1), QDate(2029, 1, 1)).size(), 0);
}

void TestCore::attributesWithHistory()
{
    const QString id = QStringLiteral("muster_erika");
    const QDate jan(2026, 1, 1), jun(2026, 6, 1);
    QVERIFY(Database::setAttribute(id, QStringLiteral("Kader"), QStringLiteral("NK2"), jan));
    QVERIFY(Database::setAttribute(id, QStringLiteral("Kader"), QStringLiteral("NK1"), jun));
    QList<Database::InfoRecord> r = Database::infoRecords(id, QStringLiteral("Kader"));
    QCOMPARE(r.size(), 2);
    QCOMPARE(r[0].to, jun.addDays(-1));
    QVERIFY(!r[1].to.isValid());
    QCOMPARE(Database::infoAt(r, QDate(2026, 3, 1))->text, QStringLiteral("NK2"));
    QCOMPARE(Database::infoAt(r, QDate(2026, 7, 1))->text, QStringLiteral("NK1"));

    // Same value again: nothing changes; a change on the start day replaces it
    QVERIFY(Database::setAttribute(id, QStringLiteral("Kader"), QStringLiteral("NK1"), jun));
    QVERIFY(Database::setAttribute(id, QStringLiteral("Kader"), QStringLiteral("OK"), jun));
    r = Database::infoRecords(id, QStringLiteral("Kader"));
    QCOMPARE(r.size(), 2);
    QCOMPARE(r[1].text, QStringLiteral("OK"));

    // Empty ends the current record
    QVERIFY(Database::setAttribute(id, QStringLiteral("Kader"), QString(), QDate(2026, 9, 1)));
    r = Database::infoRecords(id, QStringLiteral("Kader"));
    QCOMPARE(r[1].to, QDate(2026, 8, 31));
    QVERIFY(!Database::infoAt(r, QDate(2026, 10, 1)));
    QCOMPARE(Database::infoValues(QStringLiteral("Kader")),
             (QStringList{QStringLiteral("NK2"), QStringLiteral("OK")}));

    // The whole history at once (Erfassung): a kept record keeps its time
    // of day, as imported records have one; a left-out one goes
    Database::InfoRecord imported;
    imported.athleteId = id;
    imported.art = QStringLiteral("Verein");
    imported.from = jan;
    imported.time = QTime(8, 30);
    imported.text = QStringLiteral("SV Alt");
    QVERIFY(Database::saveInfoRecord(imported));
    Database::InfoRecord changed;
    changed.from = jan;
    changed.text = QStringLiteral("SV Neu");
    Database::InfoRecord added;
    added.from = jun;
    added.text = QStringLiteral("TSV");
    QVERIFY(Database::replaceInfoRecords(id, QStringLiteral("Verein"), {changed, added}));
    r = Database::infoRecords(id, QStringLiteral("Verein"));
    QCOMPARE(r.size(), 2);
    QCOMPARE(r[0].time, QTime(8, 30));
    QCOMPARE(r[0].text, QStringLiteral("SV Neu"));
    QVERIFY(Database::replaceInfoRecords(id, QStringLiteral("Verein"), {added}));
    r = Database::infoRecords(id, QStringLiteral("Verein"));
    QCOMPARE(r.size(), 1);
    QCOMPARE(r[0].text, QStringLiteral("TSV"));
}

void TestCore::competitions()
{
    Competition c;
    c.athleteId = QStringLiteral("muster_erika");
    c.date = QDate(2026, 5, 9);
    c.type = 1;
    c.bodyWeight = 58.4;
    c.snatch[0] = 70; c.snatch[1] = -73; c.snatch[2] = 73;
    c.cleanJerk[0] = 88; c.cleanJerk[1] = -92; c.cleanJerk[2] = -92;
    QCOMPARE(c.bestSnatch(), 73);
    QCOMPARE(c.bestCleanJerk(), 88);
    QCOMPARE(c.total(), 161);
    Competition bombOut = c;
    bombOut.cleanJerk[0] = -88;
    QCOMPARE(bombOut.total(), 0);

    QVERIFY(Competitions::save(c));
    Competition d = c;
    d.date = QDate(2026, 3, 1);
    d.snatch[2] = 75;
    QVERIFY(Competitions::save(d));
    Competition e = c;
    e.date = QDate(2026, 10, 3);
    e.cleanJerk[1] = 95;
    QVERIFY(Competitions::save(e));

    const QList<Competition> all = Competitions::forAthlete(c.athleteId);
    QCOMPARE(all.size(), 3);
    QCOMPARE(all.first().date, e.date); // newest first
    QVERIFY(Competitions::inWeek(c.athleteId, QDate(2026, 5, 4)));
    QVERIFY(!Competitions::inWeek(c.athleteId, QDate(2026, 5, 11)));

    // Per half year: March and May together (best 75 + 88), October alone
    const QList<Competitions::Point> half = Competitions::bestResults(all, 1);
    QCOMPARE(half.size(), 2);
    QCOMPARE(half[0].label, QStringLiteral("1/2026"));
    QCOMPARE(half[0].total, 163);
    QCOMPARE(half[1].total, 168);
    QCOMPARE(Competitions::bestResults(all, 0).size(), 3);
    QCOMPARE(Competitions::bestResults(all, 2).size(), 1);

    // Reference totals by age and weight class
    QSqlQuery q;
    QVERIFY(q.exec(QStringLiteral("INSERT INTO reference_totals (sex, age_class, weight_class, weight_class_name, total) VALUES"
                                  " (1, 16, 55, '-55', 120), (1, 16, 59, '-59', 130), (1, 16, 60, '+59', 140),"
                                  " (1, 18, 59, '-59', 150)")));
    QCOMPARE(Competitions::norm(Sex::Female, 16, 58.4), 130);
    QCOMPARE(Competitions::norm(Sex::Female, 17, 54.0), 120);   // age class 16 up to 17
    QCOMPARE(Competitions::norm(Sex::Female, 16, 70.0), 140);   // above the last limit: "+" class
    QCOMPARE(Competitions::norm(Sex::Female, 25, 58.0), 150);   // oldest class
    QCOMPARE(Competitions::norm(Sex::Male, 16, 58.0), 0);     // no table for men here

    // KET 2026: the youth's classes up to 17, the adults' from 18
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Male, 17, 88.4), 277);     // -95
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Male, 18, 88.4), 291);     // -95, adults
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Male, 15, 50.0), 166);     // below the lightest: -55
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Male, 18, 55.0), 219);     // -60 from 18, no -55
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Male, 17, 100.0), 291);    // +95
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Male, 24, 120.0), 358);    // +110: the first of three (Ü1)
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Female, 15, 45.0), 120);   // the limit belongs to the class
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Female, 20, 90.0), 207);   // +86
    QCOMPARE(Ket::norm(Ket::PK, Sex::Male, 20, 85.0), 328);
    QCOMPARE(Ket::norm(Ket::PK, Sex::Female, 28, 49.0), 189);
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Male, 14, 70.0), 0);       // outside the ages
    QCOMPARE(Ket::norm(Ket::NK1, Sex::Male, 25, 70.0), 0);
    QCOMPARE(Ket::norm(Ket::PK, Sex::Male, 18, 70.0), 0);
    QCOMPARE(Ket::norm(Ket::PK, Sex::Male, 29, 70.0), 0);
    QCOMPARE(Ket::norm(Ket::PK, Sex::Male, 20, 0.0), 0);         // no body weight

    QVERIFY(Competitions::remove(c.athleteId, c.date, c.time));
    QCOMPARE(Competitions::forAthlete(c.athleteId).size(), 2);
}

void TestCore::planningBasics()
{
    QCOMPARE(Planning::roundToStep(101.2, 2.5), 100);
    QCOMPARE(Planning::roundToStep(101.3, 2.5), 102.5);
    QCOMPARE(Planning::roundToStep(101.4, 1.0), 101);

    bool ok = false;
    QList<Step> s = Planning::parseStepsText(QStringLiteral("80/3/2  85/3 90"), &ok);
    QVERIFY(ok);
    QCOMPARE(s, (QList<Step>{{80, 3, 2, 0}, {85, 3, 1, 0}, {90, 1, 1, 0}}));
    QCOMPARE(Planning::stepsText(s), QStringLiteral("80/3/2 85/3/1 90/1/1"));
    Planning::parseStepsText(QStringLiteral("80/x"), &ok);
    QVERIFY(!ok);

    Maz m;
    m.name = QStringLiteral("Vorbereitung DM");
    m.shortName = QStringLiteral("DM27");
    m.sex = Sex::Female;
    m.from = QDate(2027, 3, 1);
    m.to = QDate(2027, 4, 26);
    m.buildUp = m.from;
    m.peakPhase = QDate(2027, 4, 5);
    const QString id = Planning::saveMaz(m);
    QVERIFY(!id.isEmpty());
    QCOMPARE(Planning::maz(id).weeks(), 9);
    QVERIFY(Planning::saveMazAthlete({id, QStringLiteral("muster_erika"), 59, 80, 100, 78, 98, {}}));
    QCOMPARE(Planning::mazAthletes(id).size(), 1);
    QCOMPARE(Planning::mazForAthlete(QStringLiteral("muster_erika")).size(), 1);

    // Targets and meta, copied to other weeks
    const QString owner = QStringLiteral("muster_erika");
    QVERIFY(Planning::setTarget(owner, {QDate(2027, 3, 1), 1, 40, 60, 70, 2, 2}));
    QVERIFY(Planning::setTarget(owner, {QDate(2027, 3, 8), -2, 80, 0, 0, 0, 0}));
    QVERIFY(Planning::setMeta(owner, {QDate(2027, 3, 1), 3, QStringLiteral("WK"), QStringLiteral("leicht")}));
    QVERIFY(Planning::setPlannedSteps(owner, 1, QDate(2027, 3, 1), {{60, 3, 2, 0}}));
    QVERIFY(Planning::copyPlan(owner, QDate(2027, 3, 1), owner, QDate(2027, 6, 7), 2));
    const QList<WeekTarget> copied = Planning::targets(owner, QDate(2027, 6, 7), QDate(2027, 6, 14));
    QCOMPARE(copied.size(), 2);
    QCOMPARE(copied[0].monday, QDate(2027, 6, 7));
    QCOMPARE(copied[0].bw, 70);
    QCOMPARE(copied[1].exercise, -2);
    QCOMPARE(Planning::meta(owner, QDate(2027, 6, 7), QDate(2027, 6, 7)).value(0).position, QStringLiteral("WK"));
    QCOMPARE(Planning::plannedSteps(owner, 1, QDate(2027, 6, 7), QDate(2027, 6, 7)).value(QDate(2027, 6, 7)),
             (QList<Step>{{60, 3, 2, 0}}));
    // An empty target removes it
    QVERIFY(Planning::setTarget(owner, {QDate(2027, 6, 14), -2, 0, 0, 0, 0, 0}));
    QCOMPARE(Planning::targets(owner, QDate(2027, 6, 7), QDate(2027, 6, 14)).size(), 1);
}

void TestCore::itpFromRo()
{
    const QString id = Planning::mazList().first().id; // from planningBasics
    const QString ro = Planning::roOwner(id);
    // RO: snatch WKÜ at 75/85 %, Kniebeuge vorn (clean & jerk side) at 90 %
    QVERIFY(Planning::setTarget(ro, {QDate(2027, 3, 1), 1, 30, 75, 85, 2, 2}));
    QVERIFY(Planning::setTarget(ro, {QDate(2027, 3, 1), 19, 20, 90, 0, 0, 0}));
    QVERIFY(Planning::setPlannedSteps(ro, 1, QDate(2027, 3, 1), {{70, 3, 2, 0}, {80, 2, 2, 0}}));
    QVERIFY(Planning::setMeta(ro, {QDate(2027, 3, 8), 4, QStringLiteral("WK"), {}}));

    // All or nothing: when the conversion fails, the athlete keeps the plan
    // from before, not the RO's percentages as kg
    const QString erika = QStringLiteral("muster_erika");
    QVERIFY(Planning::setTarget(erika, {QDate(2027, 3, 1), 1, 12, 55, 60, 0, 0}));
    const auto erikasSteps = [&] { return Planning::plannedSteps(erika, 1, QDate(2027, 3, 1), QDate(2027, 3, 1)); };
    const auto stepsBefore = erikasSteps();
    QSqlQuery sql;
    QVERIFY(sql.exec(QStringLiteral("CREATE TEMP TRIGGER fail_steps BEFORE INSERT ON planned_steps"
                                    " WHEN NEW.owner = 'muster_erika' AND NEW.steps LIKE '0550%'"
                                    " BEGIN SELECT RAISE(ABORT, 'test'); END")));
    QVERIFY(!Planning::itpFromRo(id, erika, 2.5));
    QVERIFY(sql.exec(QStringLiteral("DROP TRIGGER fail_steps")));
    const QList<WeekTarget> before = Planning::targets(erika, QDate(2027, 3, 1), QDate(2027, 3, 1));
    QCOMPARE(before.size(), 1);
    QCOMPARE(before[0].wh, 12);
    QCOMPARE(before[0].mhg, 55);
    QCOMPARE(erikasSteps(), stepsBefore);

    // Bel. and WK of the old plan go as well, its note stays
    QVERIFY(Planning::setMeta(erika, {QDate(2027, 3, 1), 3, QStringLiteral("HWK"), QStringLiteral("Urlaub")}));
    QVERIFY(Planning::itpFromRo(id, erika, 2.5));
    const WeekMeta cleared = Planning::meta(erika, QDate(2027, 3, 1), QDate(2027, 3, 1)).value(0);
    QCOMPARE(cleared.load, 0);
    QCOMPARE(cleared.position, QString());
    QCOMPARE(cleared.note, QStringLiteral("Urlaub"));
    const QList<WeekTarget> t = Planning::targets(QStringLiteral("muster_erika"), QDate(2027, 3, 1), QDate(2027, 3, 1));
    QCOMPARE(t.size(), 2);
    // Targets: snatch 80, clean & jerk 100
    QCOMPARE(t[0].exercise, 1);
    QCOMPARE(t[0].wh, 30);
    QCOMPARE(t[0].mhg, 60);   // 75 % of 80
    QCOMPARE(t[0].bw, 67.5);  // 85 % of 80 = 68 -> 67.5
    QCOMPARE(t[1].mhg, 90);   // 90 % of 100
    const QList<Step> steps = Planning::plannedSteps(QStringLiteral("muster_erika"), 1, QDate(2027, 3, 1),
                                                     QDate(2027, 3, 1)).value(QDate(2027, 3, 1));
    QCOMPARE(steps, (QList<Step>{{55, 3, 2, 0}, {65, 2, 2, 0}})); // 56 -> 55, 64 -> 65
    QCOMPARE(Planning::meta(QStringLiteral("muster_erika"), QDate(2027, 3, 8), QDate(2027, 3, 8)).value(0).load, 4);

    // Actual figures of a group from the week plan
    Session s;
    s.day = 2;
    Entry a;
    a.exercise = 1; // K1
    a.steps = {{50, 3, 2, 0}};
    Entry b;
    b.exercise = 3; // K1 as well
    b.steps = {{60, 2, 2, 0}};
    s.entries = {a, b};
    QVERIFY(Database::saveSession(QStringLiteral("muster_erika"), QDate(2027, 3, 1), Variant::Plan, s));
    const QMap<QDate, Stats> k1 = Planning::actualWeekly(QStringLiteral("muster_erika"), Variant::Plan, -1,
                                                         QDate(2027, 3, 1), QDate(2027, 3, 8));
    QCOMPARE(k1.value(QDate(2027, 3, 1)).wh, 10);
    QVERIFY(!k1.contains(QDate(2027, 3, 8)));

    QVERIFY(Planning::removeMaz(id));
    QVERIFY(Planning::targets(ro, QDate(2027, 1, 1), QDate(2027, 12, 31)).isEmpty());
}

// A plan scaled by a factor: the chosen weeks, values and exercises;
// WH whole (one at least), weights to the step, a complex's WH only
void TestCore::scalePlan()
{
    const QString owner = QStringLiteral("scale_owner");
    const QDate w1(2028, 1, 3), w2(2028, 1, 10), w3(2028, 1, 17);
    QVERIFY(Planning::setTarget(owner, {w1, 1, 20, 70, 80, 2, 3}));
    QVERIFY(Planning::setTarget(owner, {w1, 19, 1, 90, 100, 0, 0}));
    QVERIFY(Planning::setTarget(owner, {w1, -1, 70, 0, 0, 0, 0}));
    QVERIFY(Planning::setTarget(owner, {w2, 1, 16, 72, 84, 0, 0}));
    QVERIFY(Planning::setTarget(owner, {w3, 1, 10, 75, 90, 0, 0}));

    // Weeks 1 and 2, snatch and K1, all values by 90 % on 2.5 kg
    QCOMPARE(Planning::scaleTargets(owner, w1, w2, {1, -1},
                                    Planning::ScaleWh | Planning::ScaleMhg | Planning::ScaleBw, 0.9, 2.5),
             3);
    auto get = [&](const QDate &m, int e) {
        for (const WeekTarget &t : Planning::targets(owner, m, m))
            if (t.exercise == e)
                return t;
        return WeekTarget();
    };
    WeekTarget t = get(w1, 1);
    QCOMPARE(t.wh, 18);
    QCOMPARE(t.mhg, 62.5);  // 63 -> 62.5
    QCOMPARE(t.bw, 72.5);   // 72 -> 72.5
    QCOMPARE(t.bwReps, 2);
    QCOMPARE(t.bwSets, 3);
    QCOMPARE(get(w1, -1).wh, 63);
    QCOMPARE(get(w2, 1).bw, 75);  // 75.6 -> 75
    // Not chosen: Kniebeuge vorn, week 3
    QCOMPARE(get(w1, 19).bw, 100);
    QCOMPARE(get(w3, 1).bw, 90);

    // BW only, in whole percent; one WH stays one
    QCOMPARE(Planning::scaleTargets(owner, w1, w1, {19}, Planning::ScaleWh | Planning::ScaleBw, 0.55, 1), 1);
    t = get(w1, 19);
    QCOMPARE(t.wh, 1);
    QCOMPARE(t.mhg, 90);
    QCOMPARE(t.bw, 55);
    // Nothing to change, and what makes no sense
    QCOMPARE(Planning::scaleTargets(owner, w1, w3, {19}, Planning::ScaleMhg, 1.0, 1), 0);
    QCOMPARE(Planning::scaleTargets(owner, w2, w1, {1}, Planning::ScaleBw, 0.9, 1), -1);
    QCOMPARE(Planning::scaleTargets(owner, w1, w2, {1}, 0, 0.9, 1), -1);
    QCOMPARE(Planning::scaleTargets(QString(), w1, w2, {1}, Planning::ScaleBw, 0.9, 1), -1);
}

// The RTK's Tr.-Wo.: weeks to the main competition, the last HWK of the
// plan, else of the RO, else the MAZ's last week
void TestCore::countdown()
{
    Maz z;
    z.name = QStringLiteral("Countdown");
    z.from = QDate(2029, 1, 1);
    z.to = QDate(2029, 3, 26); // 13 weeks
    z.id = Planning::saveMaz(z);
    QVERIFY(!z.id.isEmpty());
    const QString athlete = QStringLiteral("countdown_athlete");

    // No HWK: the MAZ's last week is the main competition
    QDate main = Planning::mainCompetitionWeek(z, athlete);
    QCOMPARE(main, z.to);
    QCOMPARE(Planning::trainingWeek(z, main, z.from), 13);
    QCOMPARE(Planning::trainingWeek(z, main, z.to), 1);
    QCOMPARE(Planning::trainingWeek(z, main, z.from.addDays(-7)), 0);
    QCOMPARE(Planning::trainingWeek(z, main, z.to.addDays(7)), 0);

    // An HWK in the RO, week 11: the weeks after it count 0
    QVERIFY(Planning::setMeta(Planning::roOwner(z.id), {QDate(2029, 3, 12), 0, QStringLiteral("HWK"), {}}));
    main = Planning::mainCompetitionWeek(z, athlete);
    QCOMPARE(main, QDate(2029, 3, 12));
    QCOMPARE(Planning::trainingWeek(z, main, z.from), 11);
    QCOMPARE(Planning::trainingWeek(z, main, z.to), 0);
    // The athlete's own HWK (any case) goes first, the last of two
    QVERIFY(Planning::setMeta(athlete, {QDate(2029, 2, 5), 0, QStringLiteral("hwk"), {}}));
    QVERIFY(Planning::setMeta(athlete, {QDate(2029, 2, 19), 0, QStringLiteral(" HWK"), {}}));
    QVERIFY(Planning::setMeta(athlete, {QDate(2029, 2, 26), 0, QStringLiteral("WK"), {}}));
    QCOMPARE(Planning::mainCompetitionWeek(z, athlete), QDate(2029, 2, 19));
    // Without a MAZ, nothing
    QCOMPARE(Planning::mainCompetitionWeek(Maz(), athlete), QDate());
    QCOMPARE(Planning::trainingWeek(Maz(), QDate(), z.from), 0);
    QVERIFY(Planning::removeMaz(z.id));

    // Two made one right after the other get ids of their own
    Maz a, b;
    a.name = QStringLiteral("Erster");
    b.name = QStringLiteral("Zweiter");
    a.from = b.from = QDate(2029, 1, 1);
    a.to = b.to = QDate(2029, 2, 26);
    a.id = Planning::saveMaz(a);
    b.id = Planning::saveMaz(b);
    QVERIFY(a.id != b.id);
    QCOMPARE(Planning::maz(a.id).name, QStringLiteral("Erster"));
    QVERIFY(Planning::removeMaz(a.id) && Planning::removeMaz(b.id));
}

// Sandau's Gompertz model: a known curve back from its points, a noisy
// one close, and what cannot be fitted refused
void TestCore::developmentCurve()
{
    const double a = std::log(250.0), b = 1.2, c = 0.35;
    QList<double> t, y;
    for (int year = 2015; year <= 2023; ++year) {
        t.append(year);
        y.append(std::exp(a - b * std::exp(-c * (year - 2015))));
    }
    Development::Fit f = Development::gompertz(t, y);
    QVERIFY(f.ok);
    QCOMPARE(f.points, 9);
    QVERIFY(std::abs(f.a - a) < 1e-4);
    QVERIFY(std::abs(f.b - b) < 1e-4);
    QVERIFY(std::abs(f.c - c) < 1e-4);
    QVERIFY(f.se < 1e-3);
    // Ahead: towards 250, never past it
    QVERIFY(std::abs(Development::value(f, 2025) - std::exp(a - b * std::exp(-c * 10))) < 1e-2);
    QVERIFY(Development::value(f, 2060) < 250.0);

    // Yearly best totals of a youth athlete, with a dent
    const QList<double> years{2016, 2017, 2018, 2019, 2020, 2021};
    const QList<double> totals{95, 128, 150, 158, 178, 184};
    f = Development::gompertz(years, totals);
    QVERIFY(f.ok);
    QVERIFY(f.se > 1 && f.se < 8);
    QVERIFY(Development::value(f, 2022) > 184 && Development::value(f, 2022) < 205);
    QVERIFY(Development::value(f, 2023) > Development::value(f, 2022));

    // Too few years, a non-positive value, years out of order
    QVERIFY(!Development::gompertz({2016, 2017, 2018}, {100, 120, 130}).ok);
    QVERIFY(!Development::gompertz({2016, 2017, 2018, 2019}, {100, 0, 130, 140}).ok);
    QVERIFY(!Development::gompertz({2016, 2018, 2017, 2019}, {100, 120, 130, 140}).ok);
    // Growing faster and faster: no level, no curve
    QVERIFY(!Development::gompertz({2016, 2017, 2018, 2019, 2020}, {100, 102, 108, 125, 170}).ok);
}

void TestCore::sectionAnalysis()
{
    QCOMPARE(Analysis::slope({1, 2, 3}), 1.0);
    QCOMPARE(Analysis::slope({10, Analysis::none, 30}), 10.0);
    QVERIFY(std::isnan(Analysis::slope({5})));

    Athlete a;
    a.lastName = QStringLiteral("Analyse");
    a.firstName = QStringLiteral("Mira");
    const QString id = Database::saveAthlete(a);
    const QDate w1(2028, 1, 3), w2 = w1.addDays(7), w3 = w1.addDays(14);
    auto session = [&](const QDate &monday, int day, QList<Entry> entries) {
        Session s;
        s.day = day;
        s.entries = entries;
        QVERIFY(Database::saveSession(id, monday, Variant::Actual, s));
    };
    Entry snatch;
    snatch.exercise = 1;
    snatch.steps = {{60, 3, 2, 0}, {70, 2, 2, 1}};   // 9 valid Wh, 570 kg, 4 sets of 10
    Entry squat;
    squat.exercise = 19;
    squat.steps = {{100, 5, 1, 0}};                    // group K5
    session(w1, 1, {snatch, squat});
    session(w1, 3, {snatch});
    Entry heavier = snatch;
    heavier.steps = {{80, 1, 2, 0}};                   // 2 Wh
    session(w2, 2, {heavier});
    session(w3, 2, {snatch});

    Analysis::Params p;
    p.athleteId = id;
    p.from = w1;
    p.weeks = 3;
    p.includeCompetitionWeeks = true;
    Analysis::Section s = Analysis::section(p);
    QCOMPARE(s.countedWeeks, 3);
    QCOMPARE(s.sessions, 4.0);
    QCOMPARE(s.rows.size(), 2);
    const Analysis::Row &r = s.rows[0];
    QCOMPARE(r.key, 1);
    QCOMPARE(r.wh, (QList<double>{18, 2, 9}));
    QCOMPARE(r.whTotal, 29.0);
    QCOMPARE(r.whPerWeek, 29.0 / 3);
    QCOMPARE(r.bw, (QList<double>{70, 80, 70}));
    QCOMPARE(r.bwMax, 80.0);
    QCOMPARE(r.mhgPeriod, (1140 + 160 + 570) / 29.0);
    QCOMPARE(r.failed, 3.0);                            // UG counts per weight step, three steps
    // Only 29 valid reps: all of them
    QCOMPARE(r.mhgTop30, (2 * 80 + 9 * 70 + 18 * 60) / 29.0);
    QCOMPARE(r.sgMean, 32.0 / 14);                      // 8 + 2 + 4 sets, with the failed reps

    // A competition in week 2 leaves that week out
    Competition c;
    c.athleteId = id;
    c.date = w2.addDays(5);
    c.snatch[0] = 70;
    QVERIFY(Competitions::save(c));
    p.includeCompetitionWeeks = false;
    s = Analysis::section(p);
    QCOMPARE(s.countedWeeks, 2);
    QVERIFY(s.excluded[1]);
    QCOMPARE(s.rows[0].whTotal, 27.0);
    QCOMPARE(s.rows[0].bwMax, 70.0);

    // Groups and percent of the MAZ targets
    Maz m;
    m.name = QStringLiteral("Analyse");
    m.from = w1;
    m.to = w3;
    const QString mazId = Planning::saveMaz(m);
    QVERIFY(Planning::saveMazAthlete({mazId, id, 0, 100, 140, 0, 0, {}}));
    p.groups = true;
    p.reference = Analysis::Reference::MazTarget;
    p.mazId = mazId;
    s = Analysis::section(p);
    QCOMPARE(s.rows.size(), 2);
    QCOMPARE(s.rows[0].key, -1);
    QCOMPARE(s.rows[1].key, -5);
    QVERIFY(s.rows[0].percent);
    QCOMPARE(s.rows[0].bwMax, 70.0 * 100 / 120);       // groups: mean of both targets

    // Reps per weight
    const Analysis::LoadTable t = Analysis::loadTable(id, Variant::Actual, 1, w1, 3);
    QCOMPARE(t.kg, (QList<double>{80, 70, 60}));
    QCOMPARE(t.reps[1], (QList<int>{6, 0, 3}));
    QCOMPARE(t.totals[2], 18);
    QCOMPARE(Analysis::sessionCounts(id, w1, 3, Variant::Actual), (QList<int>{2, 1, 1}));
}

QTEST_MAIN(TestCore)
void TestCore::compareVersions()
{
    using Update::compareVersions;
    QCOMPARE(compareVersions(QStringLiteral("0.2.0"), QStringLiteral("0.2.0")), 0);
    QCOMPARE(compareVersions(QStringLiteral("v0.2.0"), QStringLiteral("0.2.0")), 0);
    QCOMPARE(compareVersions(QStringLiteral("0.10.0"), QStringLiteral("0.9.3")), 1);
    QCOMPARE(compareVersions(QStringLiteral("0.2"), QStringLiteral("0.2.1")), -1);
    QCOMPARE(compareVersions(QStringLiteral("0.2"), QStringLiteral("0.2.0")), 0);
    QCOMPARE(compareVersions(QStringLiteral("1.0.0-rc.1"), QStringLiteral("1.0.0")), -1);
    QCOMPARE(compareVersions(QStringLiteral("1.0.0"), QStringLiteral("1.0.0-rc.2")), 1);
    QCOMPARE(compareVersions(QStringLiteral("1.0.0-rc.1"), QStringLiteral("1.0.0-rc.2")), -1);
    QCOMPARE(compareVersions(QStringLiteral("1.0.0-rc.1"), QStringLiteral("0.9.0")), 1);
}

void TestCore::times()
{
    QCOMPARE(Times::parse(QStringLiteral("15:30")), QTime(15, 30));
    QCOMPARE(Times::parse(QStringLiteral(" 9:05 ")), QTime(9, 5));
    QCOMPARE(Times::parse(QStringLiteral("15:30:00")), QTime(15, 30));
    QVERIFY(!Times::parse(QString()).isValid());
    QVERIFY(!Times::parse(QStringLiteral("25:00")).isValid());
    QCOMPARE(Times::text(QTime(9, 5)), QStringLiteral("09:05"));
    QCOMPARE(Times::text(QTime()), QString());
    QCOMPARE(Times::stored(QTime(8, 30)), QStringLiteral("08:30:00"));
    QCOMPARE(Times::optional(QTime(0, 0)), QString());
    QCOMPARE(Times::optional(QTime(8, 30)), QStringLiteral("08:30"));
}

// Change stamps are local time in whole seconds; a stamp with a time zone
// is the same moment in local time
void TestCore::stamps()
{
    const QDateTime t(QDate(2024, 5, 2), QTime(9, 0));
    QCOMPARE(Database::stampTime(QStringLiteral("2024-05-02 09:00:00")), t);
    QCOMPARE(Database::stampTime(QStringLiteral("2024-05-02T09:00:00")), t);
    QCOMPARE(Database::stampText(t), QStringLiteral("2024-05-02 09:00:00"));
    const QDateTime utc(QDate(2024, 5, 2), QTime(9, 0), QTimeZone::UTC);
    QCOMPARE(Database::stampText(Database::stampTime(QStringLiteral("2024-05-02T09:00:00Z"))),
             Database::stampText(utc.toLocalTime()));
    const QDateTime plus2(QDate(2024, 5, 2), QTime(9, 0), QTimeZone::fromSecondsAheadOfUtc(7200));
    QCOMPARE(Database::stampText(Database::stampTime(QStringLiteral("2024-05-02T09:00:00+02:00"))),
             Database::stampText(plus2.toLocalTime()));
    QVERIFY(!Database::stampTime(QStringLiteral("gestern")).isValid());
    QCOMPARE(Database::now().time().msec(), 0);
}

void TestCore::parseRelease()
{
    const QByteArray json = R"({
        "tag_name": "v0.3.0", "draft": false, "prerelease": false,
        "html_url": "https://github.com/x/y/releases/tag/v0.3.0", "body": "## Neu",
        "assets": [
            {"name": "trainingsplaner-windows-x64.zip", "size": 1,
             "browser_download_url": "https://example.org/zip"},
            {"name": "trainingsplaner-windows-x64-setup.exe", "size": 1234,
             "digest": "sha256:00ff10",
             "browser_download_url": "https://example.org/setup.exe"},
            {"name": "trainingsplaner-macos.dmg", "size": 5,
             "browser_download_url": "https://example.org/dmg"}
        ]})";
    const Update::Release w = Update::parseRelease(json, Update::Platform::Windows);
    QVERIFY(w.isValid());
    QCOMPARE(w.version, QStringLiteral("0.3.0"));
    QCOMPARE(w.notes, QStringLiteral("## Neu"));
    QCOMPARE(w.asset, QUrl(QStringLiteral("https://example.org/setup.exe")));
    QCOMPARE(w.size, 1234);
    QCOMPARE(w.sha256, QByteArray::fromHex("00ff10"));

    const Update::Release m = Update::parseRelease(json, Update::Platform::MacOS);
    QCOMPARE(m.asset, QUrl(QStringLiteral("https://example.org/dmg")));
    QVERIFY(m.sha256.isEmpty());
    // No AppImage in this release: the release page is the way
    const Update::Release l = Update::parseRelease(json, Update::Platform::Linux);
    QVERIFY(l.isValid());
    QVERIFY(l.asset.isEmpty());

    QVERIFY(!Update::parseRelease(R"({"tag_name": "nightly", "prerelease": true})", Update::Platform::Windows).isValid());
    QVERIFY(!Update::parseRelease(R"({"tag_name": "nightly"})", Update::Platform::Windows).isValid());
    QVERIFY(!Update::parseRelease("not json", Update::Platform::Windows).isValid());
}

#include "tst_core.moc"
