#include "analysisapi.h"

#include "analysis.h"
#include "catalog.h"
#include "competition.h"
#include "database.h"
#include "planning.h"
#include "report.h"
#include "tmk.h"
#include "youth.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QLocale>
#include <QPageLayout>
#include <QPdfWriter>
#include "printpreview.h"

#include <QPrintDialog>
#include <QPrinter>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace {

using namespace Analysis;
using Report::Cell;
using Report::Cells;

const QLocale de(QLocale::German);

QString fmt(double v, int decimals = 0, bool sign = false)
{
    if (!has(v))
        return QString();
    // What rounds to nothing has no sign: 0,0 rather than +0,0 or -0,0
    const double unit = std::pow(10.0, -decimals);
    if (std::abs(v) < unit / 2)
        v = 0;
    QString s = de.toString(v, 'f', decimals);
    if (sign && v > 0)
        s.prepend(QLatin1Char('+'));
    return s;
}

// A weight in kg, "" for none
QString kgOrEmpty(double kg)
{
    return has(kg) && kg > 0 ? Steps::kgText(kg) : QString();
}

// A top weight in kg shows its half kilo, one in percent one decimal
QString fmtBw(double v, bool percent)
{
    return has(v) && !percent ? Steps::kgText(v) : fmt(v, 1);
}

Basis basisFrom(const QString &b)
{
    if (b == QLatin1String("P"))
        return Basis::Plan;
    if (b == QLatin1String("T"))
        return Basis::Itp;
    return Basis::Actual;
}

QString basisName(const QString &b)
{
    if (b == QLatin1String("P"))
        return QStringLiteral("Plan");
    if (b == QLatin1String("T"))
        return QStringLiteral("ITP");
    if (b == QLatin1String("R"))
        return QStringLiteral("RO");
    return QStringLiteral("Ist");
}

Reference referenceFrom(const QString &r)
{
    if (r == QLatin1String("ziel"))
        return Reference::MazTarget;
    if (r == QLatin1String("wk"))
        return Reference::MazCompetition;
    return Reference::Absolute;
}

// Without a target in the MAZ the weights stay kg: empty rather than kg
// among percents. False when no row has percent.
bool onlyPercent(Section &s, Reference reference)
{
    if (reference == Reference::Absolute)
        return true;
    bool any = false;
    for (Row &r : s.rows) {
        any |= r.percent;
        if (r.percent)
            continue;
        r.mhg.fill(none);
        r.bw.fill(none);
        r.mhgMax = r.mhgPeriod = r.mhgTrend = r.bwMax = r.mhgTop30 = r.bwTrend = none;
    }
    return any;
}

// The period of a request: a MAZ, or a start week and number of weeks
bool period(const QVariantMap &p, const QString &mazKey, QDate *from, int *weeks, Maz *maz = nullptr)
{
    const QString mazId = p.value(mazKey).toString();
    if (!mazId.isEmpty()) {
        const Maz m = Planning::maz(mazId);
        if (maz)
            *maz = m;
        *from = m.from;
        *weeks = m.weeks();
    } else {
        *from = Weeks::fromLabel(p.value(QStringLiteral("from")).toString());
        *weeks = qBound(0, p.value(QStringLiteral("weeks")).toInt(), 156);
    }
    return from->isValid() && *weeks > 0;
}

QList<Cells> sectionTable(const Section &s, bool summary, bool itp)
{
    const int pr = 1; // decimals for percent values
    QList<Cells> rows;
    Cells head = Report::cells({QStringLiteral("TÜ"), QString()});
    if (!summary) {
        for (int i = 0; i < s.weeks.size(); ++i)
            head.append(Cell{QStringLiteral("%1.").arg(s.weeks[i].weekNumber()), false, bool(s.excluded[i])});
    }
    head += Report::cells({QStringLiteral("1)"), QStringLiteral("2)"), QStringLiteral("3)")});
    rows.append(head);

    for (const Row &r : s.rows) {
        const int d = r.percent ? pr : 0;
        auto line = [&](const QString &label, const QList<double> &weekly, int wd, double a, double b, double c,
                        int ad, int bd, int cd, bool first, bool trend = true, bool top = false) {
            Cells v{Cell{first ? r.name : QString(), true}, Cell{label}};
            if (!summary) {
                for (double x : weekly)
                    v.append(Cell{top ? fmtBw(x, r.percent) : fmt(x, wd)});
            }
            v += Report::cells({top ? fmtBw(a, r.percent) : fmt(a, ad), fmt(b, bd), fmt(c, cd, trend)});
            rows.append(v);
        };
        line(QStringLiteral("Wh"), r.wh, 0, r.whTotal, r.whPerWeek, r.whTrend, 0, 1, 1, true);
        line(QStringLiteral("Mhg"), r.mhg, d, r.mhgMax, r.mhgPeriod, r.mhgTrend, d, d, 1, false);
        line(QStringLiteral("BW"), r.bw, d, r.bwMax, r.mhgTop30, r.bwTrend, d, d, 1, false, true, true);
        if (!itp)
            line(QStringLiteral("SG"), r.sg, 1, r.sgMean, r.sgTop30, r.failed, 1, 1, 0, false, false);
        // In how many sessions it is: IDA's "Anw"
        if (!itp && !r.anw.isEmpty())
            line(QStringLiteral("Anw"), r.anw, 0, r.anwTotal, r.anwPerWeek, r.anwShare, 0, 1, 0, false, false);
        // The complexes' tonnage and shares, as the old program's lines
        if (r.key < 0) {
            if (has(r.tTotal))
                line(QStringLiteral("t"), r.t, 1, r.tTotal, r.tPerWeek, r.tTrend, 1, 1, 2, false);
            if (r.key != K17 && r.key != K15 && has(r.share15Period))
                line(QStringLiteral("% K1-5"), r.share15, 0, none, r.share15Period, r.share15Trend, 0, 0, 1, false);
            if (r.key != K17 && has(r.share17Period))
                line(QStringLiteral("% K1-7"), r.share17, 0, none, r.share17Period, r.share17Trend, 0, 0, 1, false);
        }
    }
    return rows;
}

// The complexes summed up, a line each, as the old program's summary
QList<Cells> complexTable(const Section &s)
{
    QList<Cells> rows{Report::cells({QStringLiteral("Komplex"), QStringLiteral("TÜ"), QStringLiteral("Anw"),
                                     QStringLiteral("Anw/Wo"), QStringLiteral("Wh"), QStringLiteral("Wh/Wo"),
                                     QStringLiteral("Reg"), QStringLiteral("% K1-5"), QStringLiteral("Reg"),
                                     QStringLiteral("% K1-7"), QStringLiteral("Reg"), QStringLiteral("t"),
                                     QStringLiteral("t/Wo"), QStringLiteral("Reg"), QStringLiteral("Mhg"),
                                     QStringLiteral("Reg")})};
    for (const Row &r : s.rows) {
        Cells v = Report::cells({r.name, r.exercises > 0 ? QString::number(r.exercises) : QString(), fmt(r.anwTotal),
                                 fmt(r.anwPerWeek, 1), fmt(r.whTotal), fmt(r.whPerWeek, 1), fmt(r.whTrend, 1, true),
                                 fmt(r.share15Period), fmt(r.share15Trend, 1, true), fmt(r.share17Period),
                                 fmt(r.share17Trend, 1, true), fmt(r.tTotal, 1), fmt(r.tPerWeek, 1),
                                 fmt(r.tTrend, 2, true), fmt(r.mhgPeriod, r.percent ? 1 : 0),
                                 fmt(r.mhgTrend, 1, true)});
        v[0].bold = true;
        rows.append(v);
    }
    return rows;
}

const QString complexLegend = QStringLiteral(
    "t: 1) Tonnen zusammen; 2) pro Woche; 3) Zuwachs von Woche zu Woche\n"
    "% K1-5, % K1-7: Anteil an den Wiederholungen von K1-5 und K1-7 (in K1-5 zählen nur dessen Übungen): "
    "2) des Abschnitts; 3) Zuwachs von Woche zu Woche");

// The best results of the competitions in each week, under the weeks of
// the table: the old program's line "WK"
void addCompetitionLines(QList<Cells> &rows, const QString &athleteId, const Section &s)
{
    if (s.weeks.isEmpty())
        return;
    QList<double> snatch(s.weeks.size(), 0), cleanJerk(s.weeks.size(), 0), total(s.weeks.size(), 0);
    bool any = false;
    for (const Competition &c : Competitions::between(athleteId, s.weeks.first(), s.weeks.last().addDays(6))) {
        const int i = int(s.weeks.first().daysTo(c.date) / 7);
        snatch[i] = qMax(snatch[i], c.bestSnatch());
        cleanJerk[i] = qMax(cleanJerk[i], c.bestCleanJerk());
        total[i] = qMax(total[i], c.total());
        any = any || snatch[i] > 0 || cleanJerk[i] > 0;
    }
    if (!any)
        return;
    bool first = true;
    for (const auto &[name, values] : {std::pair{QStringLiteral("R"), snatch}, std::pair{QStringLiteral("S"), cleanJerk},
                                       std::pair{QStringLiteral("ZK"), total}}) {
        Cells v{Cell{first ? QStringLiteral("WK") : QString(), true}, Cell{name}};
        double best = 0;
        for (double kg : values) {
            v.append(Cell{kgOrEmpty(kg)});
            best = qMax(best, kg);
        }
        v += Report::cells({kgOrEmpty(best), QString(), QString()});
        rows.append(v);
        first = false;
    }
}

QString legend(bool itp)
{
    QString l = QStringLiteral(
        "Wh: 1) Gesamtumfang; 2) Wh pro Woche; 3) durchschnittlicher Zuwachs von Woche zu Woche (Regression)\n"
        "Mhg: 1) höchstes Wochen-Mhg; 2) Mhg des Abschnitts; 3) durchschnittlicher Zuwachs von Woche zu Woche\n"
        "BW: 1) höchstes BW; 2) Mhg der 30 schwersten Versuche; 3) durchschnittlicher Zuwachs von Woche zu Woche");
    if (!itp)
        l += QStringLiteral("\nSG: 1) mittlere Satzgröße; 2) mittlere Satzgröße der 30 schwersten Versuche; 3) ungültige Versuche"
                            "\nAnw: in wie vielen Einheiten die Übung vorkommt: 1) zusammen; 2) pro Woche; "
                            "3) Anteil an allen Einheiten in %");
    return l;
}

QString sectionTitle(const QString &athlete, const QString &what, int weeks, const Section &s,
                     const QString &basis)
{
    return QStringLiteral("%1 – %2 (%3, %4/%5 Wochen, %6 TE)")
        .arg(athlete, what, basis)
        .arg(s.countedWeeks)
        .arg(weeks)
        .arg(fmt(s.sessions));
}
// Framework plan in kg-free form: its own percent values as a section
Section roSection(const QString &mazId, bool groups, bool sums = false)
{
    const Maz m = Planning::maz(mazId);
    Params p;
    p.athleteId = Planning::roOwner(mazId);
    p.from = m.from;
    p.weeks = m.weeks();
    p.basis = Basis::Itp;
    p.groups = groups;
    p.sums = sums;
    p.includeCompetitionWeeks = true;
    Section s = section(p);
    for (Row &r : s.rows)
        r.percent = true;
    return s;
}

const Row *rowOf(const Section &s, int key)
{
    for (const Row &r : s.rows) {
        if (r.key == key)
            return &r;
    }
    return nullptr;
}

// Means of a table's columns, the old program's last row "Ø"
class Means
{
public:
    void add(int column, double v)
    {
        while (m_sum.size() <= column) {
            m_sum.append(0);
            m_n.append(0);
        }
        if (has(v)) {
            m_sum[column] += v;
            ++m_n[column];
        }
    }
    double at(int column) const
    {
        return column < m_sum.size() && m_n[column] > 0 ? m_sum[column] / m_n[column] : none;
    }

private:
    QList<double> m_sum;
    QList<int> m_n;
};

// A table of one line per athlete, built cell by cell; its last line is
// the mean of each column
class AthleteTable
{
public:
    explicit AthleteTable(const QStringList &head) : m_rows{Report::cells(head)} {}

    void athlete(const QString &name)
    {
        m_rows.append(Cells{Cell{name}});
        m_column = 0;
    }
    void add(double v, int decimals = 0, bool weight = false)
    {
        m_means.add(m_column, v);
        if (m_column >= m_decimals.size())
            m_decimals.append(decimals);
        m_decimals[m_column] = qMax(m_decimals[m_column], decimals);
        m_rows.last().append(Cell{weight ? kgOrEmpty(v) : fmt(v, decimals)});
        ++m_column;
    }
    void text(const QString &t)
    {
        if (m_column >= m_decimals.size())
            m_decimals.append(0);
        m_rows.last().append(Cell{t});
        ++m_column;
    }
    QList<Cells> rows() const
    {
        QList<Cells> all = m_rows;
        if (all.size() > 2) { // the mean of one athlete says nothing
            Cells mean{Cell{QStringLiteral("Ø"), true}};
            for (int c = 0; c < m_decimals.size(); ++c)
                mean.append(Cell{fmt(m_means.at(c), m_decimals[c]), true});
            all.append(mean);
        }
        return all;
    }

private:
    QList<Cells> m_rows;
    Means m_means;
    QList<int> m_decimals;
    int m_column = 0;
};

// The weights of one exercise week by week, and under them the week's
// figures. base: the kg that are 100 %, 0 none.
void addLoadTable(Report::Document &doc, const LoadTable &t, int exercise, const Section &s, const QMap<QDate, WeekMeta> &meta,
                  double base, const QString &baseName)
{
    doc.heading(QStringLiteral("Laststufenanalyse TÜ %1 %2 (%3 Wochen%4)")
                    .arg(exercise)
                    .arg(Catalog::name(exercise))
                    .arg(s.countedWeeks)
                    .arg(base > 0 ? QStringLiteral(", %1 kg = 100 %").arg(Steps::kgText(base)) : QString()));
    const Row *r = rowOf(s, exercise);
    if (t.kg.isEmpty() || !r) {
        doc.note(QStringLiteral("Keine Daten."));
        return;
    }
    QList<Cells> rows;
    Cells head = Report::cells({QStringLiteral("kg"), QStringLiteral("%")});
    for (int i = 0; i < t.weeks.size(); ++i)
        head.append(Cell{QStringLiteral("%1.").arg(t.weeks[i].weekNumber()), false, bool(s.excluded.value(i))});
    head += Report::cells({QStringLiteral("1)"), QStringLiteral("2)"), QStringLiteral("3)")});
    rows.append(head);
    Cells position = Report::cells({QStringLiteral("LG/WK"), QString()});
    bool anyPosition = false;
    for (const QDate &w : t.weeks) {
        position.append(Cell{meta.value(w).position});
        anyPosition = anyPosition || !meta.value(w).position.isEmpty();
    }
    position += Report::cells({QString(), QString(), QString()});
    if (anyPosition)
        rows.append(position);
    for (int i = 0; i < t.kg.size(); ++i) {
        Cells v{Cell{Steps::kgText(t.kg[i]), true}, Cell{base > 0 ? fmt(t.kg[i] * 100 / base) : QString()}};
        for (int w = 0; w < t.weeks.size(); ++w) {
            if (t.reps[i][w] == 0) {
                v.append(Cell{});
                continue;
            }
            QString text = QStringLiteral("%1/%2").arg(t.reps[i][w]).arg(t.setSize[i][w]);
            if (t.failed[i][w] > 0)
                text += QStringLiteral("/-%1").arg(t.failed[i][w]);
            v.append(Cell{text});
        }
        v += Cells{Cell{QString::number(t.totals[i]), true}, Cell{}, Cell{}};
        rows.append(v);
    }
    auto line = [&](const QString &name, const QList<double> &weekly, int decimals, const QStringList &summary,
                    bool weight = false) {
        Cells v{Cell{name, true}, Cell{}};
        for (double x : weekly)
            v.append(Cell{weight ? kgOrEmpty(x) : fmt(x, decimals)});
        rows.append(v + Report::cells(summary));
    };
    auto percent = [base](double kg) { return has(kg) && base > 0 ? kg * 100 / base : none; };
    line(QStringLiteral("Wh"), r->wh, 0, {fmt(r->whTotal), fmt(r->whPerWeek, 1), fmt(r->whTrend, 1, true)});
    line(QStringLiteral("SG"), r->sg, 1, {QString(), fmt(r->sgMean, 1), fmt(slope(r->sg), 1, true)});
    line(QStringLiteral("Mhg"), r->mhg, 0, {fmt(r->mhgMax), fmt(r->mhgPeriod), fmt(r->mhgTrend, 1, true)});
    if (base > 0) {
        QList<double> share;
        for (double kg : r->mhg)
            share.append(percent(kg));
        line(QStringLiteral("Mhg %"), share, 0, {fmt(percent(r->mhgMax)), fmt(percent(r->mhgPeriod)), fmt(slope(share), 1, true)});
    }
    line(QStringLiteral("BW"), r->bw, 0, {fmtBw(r->bwMax, false), fmt(r->mhgTop30), fmt(r->bwTrend, 1, true)}, true);
    doc.table(rows);
    doc.note(QStringLiteral("Je Gewicht und Woche: Wh/größter Satz, mit Fehlversuchen Wh/Satz/-Fehlversuche; 1) alle Wh\n"
                            "SG: 2) mittlere Satzgröße; 3) Zuwachs von Woche zu Woche")
             + (base > 0 ? QStringLiteral("\n100 % = ") + baseName : QString()));
}

} // namespace

AnalysisApi::AnalysisApi(QObject *parent) : QObject(parent) {}

QVariantMap AnalysisApi::individual(const QVariantMap &p) const
{
    Report::Document doc;
    doc.title = QStringLiteral("Abschnittsanalyse");
    const QString athleteId = p.value(QStringLiteral("athleteId")).toString();
    const Athlete a = Database::athlete(athleteId);
    QDate from;
    int weeks = 0;
    Maz maz;
    if (athleteId.isEmpty() || !period(p, QStringLiteral("mazId"), &from, &weeks, &maz)) {
        doc.note(QStringLiteral("Bitte Sportler und Zeitraum wählen."));
        return Report::toVariant(doc);
    }

    const QString basis = p.value(QStringLiteral("basis")).toString();
    Params params;
    params.athleteId = athleteId;
    params.from = from;
    params.weeks = weeks;
    params.basis = basisFrom(basis);
    params.groups = p.value(QStringLiteral("groups")).toBool();
    params.includeCompetitionWeeks = p.value(QStringLiteral("competitionWeeks")).toBool();
    params.reference = referenceFrom(p.value(QStringLiteral("reference")).toString());
    params.mazId = p.value(QStringLiteral("mazId")).toString();
    if (params.mazId.isEmpty())
        params.reference = Reference::Absolute; // percent of what
    params.minWeekBest = qBound(0, p.value(QStringLiteral("minWeekBest")).toInt(), 100);
    const bool summary = p.value(QStringLiteral("summary")).toBool();
    const bool itp = params.basis == Basis::Itp;

    const QString what = maz.id.isEmpty() ? QStringLiteral("Woche %1 bis %2").arg(Weeks::label(from), Weeks::label(from.addDays(7 * (weeks - 1))))
                                          : maz.name;
    params.sums = params.groups;
    Section s = section(params);
    const bool percents = onlyPercent(s, params.reference);
    doc.heading(sectionTitle(a.fullName(), what, weeks, s, basisName(basis)));
    if (params.minWeekBest > 0 && !itp)
        doc.note(QStringLiteral("Nur Laststufen ab %1 % des Wochenbestwerts (WoBW) der Übung (Min zum WoBW).")
                     .arg(params.minWeekBest));
    if (params.reference != Reference::Absolute)
        doc.note(QStringLiteral("Mhg und BW in % der %1 im MAZ.")
                     .arg(params.reference == Reference::MazTarget ? QStringLiteral("Zielleistung")
                                                                   : QStringLiteral("Wettkampfleistung"))
                 + (percents || s.rows.isEmpty() ? QString() : QStringLiteral(" Für den Sportler ist dort keine eingetragen.")));
    if (s.rows.isEmpty())
        doc.note(QStringLiteral("Keine Daten im Zeitraum."));
    else if (summary && params.groups)
        doc.table(complexTable(s));
    else {
        QList<Cells> rows = sectionTable(s, summary, itp);
        if (!summary)
            addCompetitionLines(rows, athleteId, s);
        doc.table(rows);
    }

    // Comparison with another MAZ
    const QString compareMaz = p.value(QStringLiteral("compareMazId")).toString();
    if (!compareMaz.isEmpty()) {
        const Maz cm = Planning::maz(compareMaz);
        const QString cb = p.value(QStringLiteral("compareBasis")).toString();
        Section cs;
        if (cb == QLatin1String("R")) {
            cs = roSection(compareMaz, params.groups, params.sums);
        } else {
            Params c = params;
            c.from = cm.from;
            c.weeks = cm.weeks();
            c.basis = basisFrom(cb);
            c.mazId = compareMaz;
            cs = section(c);
            onlyPercent(cs, c.reference);
        }
        doc.heading(QStringLiteral("Vergleich: %1 (%2)").arg(cm.name, basisName(cb)));
        if (cs.rows.isEmpty())
            doc.note(QStringLiteral("Keine Daten."));
        else if (summary && params.groups)
            doc.table(complexTable(cs));
        else
            doc.table(sectionTable(cs, summary, cb == QLatin1String("T") || cb == QLatin1String("R")));
    }

    // Overview of all MAZ of the athlete
    if (p.value(QStringLiteral("allMaz")).toBool()) {
        const QList<Maz> list = Planning::mazForAthlete(athleteId);
        // What was lifted in each, then each exercise or complex through
        // the MAZ, one below the other
        QList<Cells> results{Report::cells({QStringLiteral("MAZ"), QStringLiteral("Zeitraum"), QStringLiteral("Wochen"),
                                            QStringLiteral("Reißen"), QStringLiteral("Stoßen"), QStringLiteral("Zweikampf")})};
        QMap<int, QList<Cells>> byKey;
        QMap<int, QString> names;
        for (const Maz &m : list) {
            const QString mazName = m.shortName.isEmpty() ? m.name : m.shortName;
            double snatch = 0, cleanJerk = 0, total = 0;
            for (const Competition &c : Competitions::between(athleteId, m.from, m.to.addDays(6))) {
                snatch = qMax(snatch, c.bestSnatch());
                cleanJerk = qMax(cleanJerk, c.bestCleanJerk());
                total = qMax(total, c.total());
            }
            results.append(Report::cells({mazName, QStringLiteral("%1–%2").arg(Weeks::label(m.from), Weeks::label(m.to)),
                                          QString::number(m.weeks()), kgOrEmpty(snatch), kgOrEmpty(cleanJerk),
                                          kgOrEmpty(total)}));
            Params c = params;
            c.from = m.from;
            c.weeks = m.weeks();
            c.mazId = m.id;
            Section own = section(c);
            onlyPercent(own, c.reference);
            for (const Row &r : std::as_const(own.rows)) {
                const int d = r.percent ? 1 : 0;
                QStringList v{QString(), mazName, fmt(r.whTotal), fmt(r.whPerWeek, 1)};
                if (params.groups)
                    v << fmt(r.mhgPeriod, d) << fmt(r.tTotal, 1);
                else
                    v << fmt(r.mhgMax, d) << fmt(r.mhgPeriod, d) << fmtBw(r.bwMax, r.percent) << fmt(r.mhgTop30, d);
                byKey[r.key].append(Report::cells(v));
                names[r.key] = r.name;
            }
        }
        QStringList head{params.groups ? QStringLiteral("Komplex") : QStringLiteral("TÜ"), QStringLiteral("MAZ"),
                         QStringLiteral("Wh"), QStringLiteral("Wh/Wo")};
        if (params.groups)
            head << QStringLiteral("Mhg") << QStringLiteral("t");
        else
            head << QStringLiteral("Mhg max") << QStringLiteral("Mhg") << QStringLiteral("BW") << QStringLiteral("BW 30");
        QList<Cells> rows{Report::cells(head)};
        auto append = [&](int key) {
            QList<Cells> lines = byKey.value(key);
            if (lines.isEmpty())
                return;
            lines[0][0] = Cell{names.value(key), true};
            rows += lines;
        };
        // K1 to K7 and the sums run downwards: -1, -2 …
        const QList<int> keys = byKey.keys();
        for (auto it = keys.crbegin(); it != keys.crend(); ++it) {
            if (*it < 0)
                append(*it);
        }
        for (int key : keys) {
            if (key > 0)
                append(key);
        }
        doc.heading(QStringLiteral("Gesamtübersicht aller MAZ (%1)").arg(basisName(basis)));
        if (list.isEmpty()) {
            doc.note(QStringLiteral("Der Sportler ist in keinem MAZ."));
        } else {
            doc.table(results);
            if (rows.size() > 1)
                doc.table(rows);
            if (!params.groups)
                doc.note(QStringLiteral("Mhg max: höchstes Wochen-Mhg; BW 30: Mhg der 30 schwersten Versuche"));
        }
    }

    // The heaviest weight per set size, as IDA's BW/SG; the ITP has no sets
    if (p.value(QStringLiteral("setSizes")).toBool() && !itp) {
        QList<QDate> skip;
        for (int i = 0; i < s.weeks.size() && i < s.excluded.size(); ++i) {
            if (s.excluded[i])
                skip.append(s.weeks[i]);
        }
        const QList<SetSizeBests> bests =
            bestBySetSize(athleteId, params.basis == Basis::Plan ? Variant::Plan : Variant::Actual, from, weeks, skip,
                          params.minWeekBest);
        doc.heading(QStringLiteral("BW je Satzgröße (kg, %1)").arg(basisName(basis)));
        if (bests.isEmpty()) {
            doc.note(QStringLiteral("Keine Sätze im Zeitraum."));
        } else {
            QList<Cells> rows;
            Cells head{Cell{QStringLiteral("TÜ")}};
            for (int r = 1; r <= 10; ++r)
                head.append(Cell{QString::number(r)});
            rows.append(head);
            for (const SetSizeBests &b : bests) {
                Cells row{Cell{QStringLiteral("%1 %2").arg(b.exercise).arg(Catalog::name(b.exercise)), true}};
                for (double kg : b.kg)
                    row.append(Cell{kg > 0 ? Steps::kgText(kg) : QString()});
                rows.append(row);
            }
            doc.table(rows);
            doc.note(QStringLiteral("Je Übung das höchste Gewicht in Sätzen zu 1 bis 10 Wiederholungen; "
                                    "Laststufen nur mit Fehlversuchen zählen nicht."));
        }
    }

    const int loadEx = p.value(QStringLiteral("loadExercise")).toInt();
    if (loadEx > 0 && !itp) {
        Params c = params;
        c.groups = c.sums = false;
        c.reference = Reference::Absolute;
        c.minWeekBest = 0;
        const Section own = section(c);
        QList<QDate> skip;
        for (int i = 0; i < own.weeks.size(); ++i) {
            if (own.excluded[i])
                skip.append(own.weeks[i]);
        }
        // 100 %: the athlete's target or result in the MAZ, as chosen
        // above; without one the heaviest weight of the weeks
        double base = 0;
        QString baseName;
        for (const MazAthlete &ma : Planning::mazAthletes(params.mazId)) {
            if (ma.athleteId != athleteId)
                continue;
            const Exercise *e = Catalog::find(loadEx);
            const bool result = params.reference == Reference::MazCompetition;
            base = !result ? Planning::targetFor(ma, loadEx)
                   : e && e->lift == Exercise::Snatch ? ma.compSnatch : ma.compCleanJerk;
            baseName = result ? QStringLiteral("die Wettkampfleistung im MAZ") : QStringLiteral("die Zielleistung im MAZ");
        }
        const Row *r = rowOf(own, loadEx);
        if (base <= 0 && r && has(r->bwMax)) {
            base = r->bwMax;
            baseName = QStringLiteral("das höchste Gewicht im Zeitraum");
        }
        QMap<QDate, WeekMeta> meta;
        for (const WeekMeta &m : Planning::meta(athleteId, from, from.addDays(7 * (weeks - 1))))
            meta.insert(m.monday, m);
        addLoadTable(doc, loadTable(athleteId, params.basis == Basis::Plan ? Variant::Plan : Variant::Actual, loadEx, from,
                                    weeks, skip),
                     loadEx, own, meta, base, baseName);
    }
    if (params.groups && summary)
        doc.note(QStringLiteral("TÜ: wie viele verschiedene Übungen; Anw: Einheiten mit dem Komplex; Reg: Zuwachs von Woche zu "
                                "Woche (Regression)\n% K1-5, % K1-7: Anteil an den Wiederholungen von K1-5 und K1-7 "
                                "(in K1-5 zählen nur dessen Übungen)"));
    else if (params.groups)
        doc.note(legend(itp) + QLatin1Char('\n') + complexLegend);
    else
        doc.note(legend(itp));
    return Report::toVariant(doc);
}

namespace {

// One athlete of the group with their figures in the MAZ
struct Member
{
    MazAthlete maz;
    QString name;
    Section exercises; // a row per exercise
    Section complexes; // K1..K7, K1-5, K1-7, Reißen, Stoßen
    bool trained() const { return !exercises.rows.isEmpty() || !complexes.rows.isEmpty(); }
};

// The group's overview: the old program's tables of the volume in the main
// exercises, in the complexes and in the abilities, and of the intensity
void addGroupOverview(Report::Document &doc, const QList<Member> &members, const Maz &maz, bool itp, Reference ref)
{
    // First who did how much at all
    AthleteTable all({QStringLiteral("Sportler"), QStringLiteral("Wochen"), QStringLiteral("TE"), QStringLiteral("Wh K1-7"),
                      QStringLiteral("Wh/Wo"), QStringLiteral("Mhg K1-7"), QStringLiteral("t"), QStringLiteral("bester ZK")});
    for (const Member &m : members) {
        all.athlete(m.name);
        const Row *k17 = rowOf(m.complexes, K17);
        double best = 0;
        for (const Competition &c : Competitions::between(m.maz.athleteId, maz.from, maz.to.addDays(6)))
            best = qMax(best, c.total());
        all.add(m.complexes.countedWeeks);
        all.add(itp ? none : m.complexes.sessions);
        all.add(k17 ? k17->whTotal : none);
        all.add(k17 ? k17->whPerWeek : none, 1);
        all.add(k17 ? k17->mhgPeriod : none);
        all.add(k17 ? k17->tTotal : none, 1);
        all.add(best > 0 ? best : none, 0, true);
    }
    doc.table(all.rows());

    static const QList<int> mains{1, 3, 5, 26, 13, 14, 19, 20};
    // What an athlete did not do is 0 in the means of the volume, who has
    // no data at all is not in them
    auto perWeek = [](const Member &m, const Section &s, int key) {
        const Row *r = rowOf(s, key);
        return r ? r->whPerWeek : m.trained() ? 0.0 : none;
    };
    auto share = [&perWeek](const Member &m, double wh) {
        const double whole = perWeek(m, m.complexes, K17);
        return has(wh) && has(whole) && whole > 0 ? wh * 100 / whole : none;
    };
    const QString percentNote = QStringLiteral("Wh je Woche; %: Anteil an K1-7");

    doc.heading(QStringLiteral("Umfangskennziffern in den Haupttrainingsübungen (Wh/Wo)"));
    doc.note(percentNote + QStringLiteral("; TE: Einheiten je Woche; TÜ: wie viele verschiedene Übungen"));
    QStringList head{QStringLiteral("Sportler"), QStringLiteral("TE"), QStringLiteral("TÜ")};
    for (int e : mains)
        head << QStringLiteral("TÜ %1").arg(e) << QStringLiteral("%");
    head << QStringLiteral("K1-7");
    AthleteTable main(head);
    for (const Member &m : members) {
        main.athlete(m.name);
        const Row *k17 = rowOf(m.complexes, K17);
        main.add(!itp && m.trained() && m.complexes.countedWeeks > 0 ? m.complexes.sessions / m.complexes.countedWeeks : none, 1);
        main.add(itp ? (m.exercises.rows.isEmpty() ? none : double(m.exercises.rows.size()))
                     : k17 ? double(k17->exercises) : none);
        for (int e : mains) {
            const double wh = perWeek(m, m.exercises, e);
            main.add(wh);
            main.add(share(m, wh));
        }
        main.add(perWeek(m, m.complexes, K17));
    }
    doc.table(main.rows());

    doc.heading(QStringLiteral("Umfangskennziffern in den Übungskomplexen (Wh/Wo)"));
    doc.note(percentNote + QStringLiteral("; t: Tonnen je Woche"));
    head = QStringList{QStringLiteral("Sportler")};
    for (int k = 1; k <= 7; ++k)
        head << QStringLiteral("K%1").arg(k) << QStringLiteral("%");
    head << QStringLiteral("K1-5") << QStringLiteral("%") << QStringLiteral("t") << QStringLiteral("K1-7") << QStringLiteral("t");
    AthleteTable complexes(head);
    for (const Member &m : members) {
        complexes.athlete(m.name);
        for (int key : {-1, -2, -3, -4, -5, -6, -7, int(K15)}) {
            const double wh = perWeek(m, m.complexes, key);
            complexes.add(wh);
            complexes.add(share(m, wh));
        }
        const Row *k15 = rowOf(m.complexes, K15);
        const Row *k17 = rowOf(m.complexes, K17);
        complexes.add(k15 ? k15->tPerWeek : none, 1);
        complexes.add(perWeek(m, m.complexes, K17));
        complexes.add(k17 ? k17->tPerWeek : none, 1);
    }
    doc.table(complexes.rows());

    doc.heading(QStringLiteral("Umfangskennziffern in den Fähigkeitskomplexen (Wh/Wo)"));
    doc.note(QStringLiteral("Bewegungsfertigkeit K1, K2, K7; Schnellkraftfähigkeit K1, K2, K3, K7; "
                            "Maximalkraftfähigkeit K4, K5, K6\n") + percentNote);
    struct Ability { QString name; QList<int> keys; };
    const QList<Ability> abilities{{QStringLiteral("Bewegung"), {-1, -2, -7}},
                                   {QStringLiteral("Schnellkraft"), {-1, -2, -3, -7}},
                                   {QStringLiteral("Maximalkraft"), {-4, -5, -6}},
                                   {QStringLiteral("Reißen"), {SnatchLift}},
                                   {QStringLiteral("Stoßen"), {CleanJerkLift}}};
    head = QStringList{QStringLiteral("Sportler")};
    for (const Ability &ability : abilities)
        head << ability.name << QStringLiteral("%");
    AthleteTable abilityTable(head);
    for (const Member &m : members) {
        abilityTable.athlete(m.name);
        for (const Ability &ability : abilities) {
            double wh = none;
            for (int key : ability.keys) {
                const double v = perWeek(m, m.complexes, key);
                if (has(v))
                    wh = (has(wh) ? wh : 0) + v;
            }
            abilityTable.add(wh);
            abilityTable.add(share(m, wh));
        }
    }
    doc.table(abilityTable.rows());

    doc.heading(QStringLiteral("Intensitätskennziffern in den Haupttrainingsübungen"));
    doc.note((ref == Reference::Absolute    ? QStringLiteral("In kg")
              : ref == Reference::MazTarget ? QStringLiteral("In % der MAZ-Zielstellung")
                                            : QStringLiteral("In % der MAZ-Wettkampfleistung"))
             + QStringLiteral("\nMhg: mittleres Gewicht, höchstes Wochen-Mhg (max) und mittlere Satzgröße (SG)\n"
                              "BW: höchstes Gewicht; 30: Mhg der 30 schwersten Versuche mit ihrer Satzgröße (SG)"));
    for (const QList<int> &set : QList<QList<int>>{{1, 7, 13, 22}, {3, 5, 10, 14}, {19, 20, 25, 26}}) {
        head = QStringList{QStringLiteral("Sportler")};
        QStringList names;
        if (ref != Reference::Absolute)
            head << QStringLiteral("R/S kg");
        for (int e : set) {
            head << QStringLiteral("TÜ %1 Mhg").arg(e) << QStringLiteral("max") << QStringLiteral("SG") << QStringLiteral("BW")
                 << QStringLiteral("30") << QStringLiteral("SG");
            names.append(QStringLiteral("%1 %2").arg(e).arg(Catalog::name(e)));
        }
        AthleteTable intensity(head);
        bool any = false;
        for (const Member &m : members) {
            intensity.athlete(m.name);
            if (ref != Reference::Absolute)
                intensity.text(QStringLiteral("%1/%2").arg(
                    Steps::kgText(ref == Reference::MazTarget ? m.maz.targetSnatch : m.maz.compSnatch),
                    Steps::kgText(ref == Reference::MazTarget ? m.maz.targetCleanJerk : m.maz.compCleanJerk)));
            for (int e : set) {
                const Row *found = rowOf(m.exercises, e);
                any = any || found;
                const Row r = found ? *found : Row();
                // Without a target the weights would be kg among percents
                const bool show = ref == Reference::Absolute || r.percent;
                const int d = r.percent ? 1 : 0;
                intensity.add(show ? r.mhgPeriod : none, d);
                intensity.add(show ? r.mhgMax : none, d);
                intensity.add(r.sgMean, 1);
                if (r.percent)
                    intensity.add(r.bwMax, 1);
                else
                    intensity.add(show ? r.bwMax : none, 0, true);
                intensity.add(show ? r.mhgTop30 : none, d);
                intensity.add(r.sgTop30, 1);
            }
        }
        if (!any)
            continue;
        doc.note(names.join(QStringLiteral(", ")));
        doc.table(intensity.rows());
    }
}

// The group week by week in one exercise or complex: the RO first, then
// the athletes, then their mean
void addGroupWeeks(Report::Document &doc, const QList<Member> &members, const Maz &maz, int key, bool volume, Reference ref)
{
    const bool complex = key < 0;
    const QList<QDate> weeks = members.isEmpty() ? QList<QDate>() : members.first().exercises.weeks;
    QMap<QDate, QString> positions;
    for (const WeekMeta &m : Planning::meta(Planning::roOwner(maz.id), maz.from, maz.to))
        positions.insert(m.monday, m.position);

    QList<Cells> rows;
    Cells head = Report::cells({QStringLiteral("Sportler"), QString()});
    for (const QDate &w : weeks)
        head.append(Cell{QStringLiteral("%1.").arg(w.weekNumber())});
    head += Report::cells({QStringLiteral("1)"), QStringLiteral("2)"), QStringLiteral("3)")});
    rows.append(head);
    Cells position = Report::cells({QStringLiteral("LG/WK"), QString()});
    bool anyPosition = false;
    for (const QDate &w : weeks) {
        position.append(Cell{positions.value(w)});
        anyPosition = anyPosition || !positions.value(w).isEmpty();
    }
    position += Report::cells({QString(), QString(), QString()});
    if (anyPosition)
        rows.append(position);

    struct Line
    {
        QString label;
        QList<double> weeks;
        QList<int> reps, sets; // at the BW
        double a, b, c;
        int decimals, decimalsA, decimalsB;
        bool top;
    };
    auto linesOf = [volume](const Row &r) {
        const int d = r.percent ? 1 : 0;
        if (volume)
            return QList<Line>{{QStringLiteral("Wh"), r.wh, {}, {}, r.whTotal, r.whPerWeek, r.whTrend, 0, 0, 1, false}};
        return QList<Line>{{QStringLiteral("Mhg"), r.mhg, {}, {}, r.mhgMax, r.mhgPeriod, r.mhgTrend, d, d, d, false},
                           {QStringLiteral("BW"), r.bw, r.bwReps, r.bwSets, r.bwMax, r.mhgTop30, r.bwTrend, d, d, d, true}};
    };
    auto add = [&](const QString &name, const Row &r, bool bold) {
        bool first = true;
        for (const Line &l : linesOf(r)) {
            Cells v{Cell{first ? name : QString(), true}, Cell{l.label, bold}};
            for (int i = 0; i < weeks.size(); ++i) {
                const double x = i < l.weeks.size() ? l.weeks[i] : none;
                QString t = l.top ? fmtBw(x, r.percent) : fmt(x, l.decimals);
                // The BW with its reps and sets: 100/2/3. Of a complex they
                // would be those of one of its exercises.
                if (!complex && has(x) && i < l.reps.size() && l.reps[i] > 0)
                    t += QStringLiteral("/%1").arg(l.reps[i]) + (l.sets[i] > 1 ? QStringLiteral("/%1").arg(l.sets[i]) : QString());
                v.append(Cell{t, bold});
            }
            v.append(Cell{l.top ? fmtBw(l.a, r.percent) : fmt(l.a, l.decimalsA), bold});
            v.append(Cell{fmt(l.b, l.decimalsB), bold});
            v.append(Cell{fmt(l.c, 1, true), bold});
            rows.append(v);
            first = false;
        }
    };

    const Section ro = roSection(maz.id, complex, complex);
    const Row *r = rowOf(ro, key);
    if (r && (volume ? has(r->whTotal) && r->whTotal > 0 : has(r->mhgMax) || has(r->bwMax)))
        add(volume ? QStringLiteral("RO") : QStringLiteral("RO (%)"), *r, false);
    QList<Row> found;
    for (const Member &m : members) {
        r = rowOf(complex ? m.complexes : m.exercises, key);
        if (r && !volume && ref != Reference::Absolute && !r->percent)
            r = nullptr; // no target: kg among percents
        // Who trained, but not this, did none of it: 0 in the means of the
        // volume, as in the overview
        Row nothing;
        if (!r && volume && m.trained()) {
            nothing.wh = nothing.mhg = nothing.bw = QList<double>(weeks.size(), none);
            nothing.whTotal = nothing.whPerWeek = 0;
            r = &nothing;
        }
        add(m.name, r ? *r : Row(), false);
        if (r)
            found.append(*r);
    }
    if (found.size() > 1) {
        Row mean;
        mean.percent = found.first().percent;
        auto meanOf = [&found](auto value) {
            Means m;
            for (const Row &r : std::as_const(found))
                m.add(0, value(r));
            return m.at(0);
        };
        for (int i = 0; i < weeks.size(); ++i) {
            mean.wh.append(meanOf([i](const Row &r) { return r.wh[i]; }));
            mean.mhg.append(meanOf([i](const Row &r) { return r.mhg[i]; }));
            const double bw = meanOf([i](const Row &r) { return r.bw[i]; });
            mean.bw.append(has(bw) && !mean.percent ? std::round(bw) : bw);
        }
        mean.whTotal = meanOf([](const Row &r) { return r.whTotal; });
        mean.whPerWeek = meanOf([](const Row &r) { return r.whPerWeek; });
        mean.whTrend = meanOf([](const Row &r) { return r.whTrend; });
        mean.mhgMax = meanOf([](const Row &r) { return r.mhgMax; });
        mean.mhgPeriod = meanOf([](const Row &r) { return r.mhgPeriod; });
        mean.mhgTrend = meanOf([](const Row &r) { return r.mhgTrend; });
        const double bwMax = meanOf([](const Row &r) { return r.bwMax; });
        mean.bwMax = has(bwMax) && !mean.percent ? std::round(bwMax) : bwMax;
        mean.mhgTop30 = meanOf([](const Row &r) { return r.mhgTop30; });
        mean.bwTrend = meanOf([](const Row &r) { return r.bwTrend; });
        add(QStringLiteral("Ø"), mean, true);
    }
    const QString what = key == K17   ? QStringLiteral("K1-7")
                         : key == K15 ? QStringLiteral("K1-5")
                         : complex    ? QStringLiteral("K%1").arg(-key)
                                      : QStringLiteral("TÜ %1 %2").arg(key).arg(Catalog::name(key));
    doc.heading(what + (volume                        ? QStringLiteral(", Wiederholungen je Woche")
                        : ref == Reference::Absolute  ? QStringLiteral(", kg")
                        : ref == Reference::MazTarget ? QStringLiteral(", % der Zielleistung")
                                                      : QStringLiteral(", % der Wettkampfleistung")));
    doc.table(rows);
    doc.note(volume ? QStringLiteral("Wh: 1) Gesamtumfang; 2) Wh pro Woche; 3) durchschnittlicher Zuwachs von Woche zu Woche (Regression)")
                    : QStringLiteral("Mhg: 1) höchstes Wochen-Mhg; 2) Mhg des MAZ; 3) durchschnittlicher Zuwachs von Woche zu Woche\n"
                                     "BW/Wdh/Sätze: 1) höchstes BW; 2) Mhg der 30 schwersten Versuche; 3) durchschnittlicher Zuwachs"));
}

} // namespace

QVariantMap AnalysisApi::group(const QVariantMap &p) const
{
    Report::Document doc;
    doc.title = QStringLiteral("Gruppenanalyse");
    const QString mazId = p.value(QStringLiteral("mazId")).toString();
    const Maz maz = Planning::maz(mazId);
    if (mazId.isEmpty() || !maz.from.isValid()) {
        doc.note(QStringLiteral("Bitte einen MAZ wählen."));
        return Report::toVariant(doc);
    }
    const int mode = qBound(0, p.value(QStringLiteral("mode")).toInt(), 2);
    const Reference ref = referenceFrom(p.value(QStringLiteral("reference")).toString());
    const bool itp = p.value(QStringLiteral("itp")).toBool();
    // An exercise, or a complex: 1..7, 15 for K1-5, 17 for K1-7
    const int complex = p.value(QStringLiteral("complex")).toInt();
    const int key = complex > 0 ? -complex : qMax(1, p.value(QStringLiteral("exercise")).toInt());

    // Only who is ticked "Auswahl" in the MAZ, by weight class, as in the
    // old program; without one at the end
    QList<MazAthlete> selected;
    for (const MazAthlete &a : Planning::mazAthletes(mazId)) {
        if (a.selected)
            selected.append(a);
    }
    std::stable_sort(selected.begin(), selected.end(), [](const MazAthlete &a, const MazAthlete &b) {
        return (a.weightClass > 0 ? a.weightClass : 9999) < (b.weightClass > 0 ? b.weightClass : 9999);
    });
    QList<Member> members;
    for (const MazAthlete &a : std::as_const(selected)) {
        Params params;
        params.athleteId = a.athleteId;
        params.from = maz.from;
        params.weeks = maz.weeks();
        params.basis = itp ? Basis::Itp : Basis::Actual;
        params.includeCompetitionWeeks = p.value(QStringLiteral("competitionWeeks")).toBool();
        params.mazId = mazId;
        Member m;
        m.maz = a;
        m.name = Database::athlete(a.athleteId).displayName();
        // The weekly tables need one of the two, the overview both; the
        // reference is for the intensity, the first table's Mhg stays in kg
        params.reference = mode == 1 ? Reference::Absolute : ref;
        if (mode == 0 || key > 0)
            m.exercises = section(params);
        if (mode == 0)
            params.reference = Reference::Absolute;
        if (mode == 0 || key < 0) {
            params.groups = params.sums = true;
            m.complexes = section(params);
            if (mode != 0)
                m.exercises.weeks = m.complexes.weeks;
        }
        members.append(m);
    }

    static const char *modes[] = {"Gesamtübersicht", "Umfangskennziffern", "Intensitätskennziffern"};
    doc.heading(QStringLiteral("%1 – %2, %3 bis %4 (%5)")
                    .arg(QString::fromUtf8(modes[mode]), maz.name, Weeks::label(maz.from), Weeks::label(maz.to),
                         itp ? QStringLiteral("ITP") : QStringLiteral("Ist")));
    if (members.isEmpty()) {
        doc.note(QStringLiteral("Kein Sportler des MAZ ist für die Auswertung ausgewählt."));
        return Report::toVariant(doc);
    }
    if (mode == 0)
        addGroupOverview(doc, members, maz, itp, ref);
    else
        addGroupWeeks(doc, members, maz, key, mode == 1, ref);
    return Report::toVariant(doc);
}

QVariantMap AnalysisApi::dataCheck(const QVariantMap &p) const
{
    Report::Document doc;
    const QDate from = Weeks::fromLabel(p.value(QStringLiteral("from")).toString());
    const int weeks = qBound(1, p.value(QStringLiteral("weeks")).toInt(), 104);
    const bool competitions = p.value(QStringLiteral("mode")).toInt() == 1;
    doc.title = competitions ? QStringLiteral("Wettkämpfe") : QStringLiteral("Trainingsdaten");
    if (!from.isValid()) {
        doc.note(QStringLiteral("Bitte die erste Woche angeben."));
        return Report::toVariant(doc);
    }
    const QVariantList athletes = p.value(QStringLiteral("athletes")).toList();
    const QString range = QStringLiteral("Woche %1 bis %2.").arg(Weeks::label(from), Weeks::label(from.addDays(7 * (weeks - 1))));
    QList<Cells> rows;
    if (!competitions) {
        QStringList head{QStringLiteral("Sportler"), QStringLiteral("Etappe")};
        for (int i = 0; i < weeks; ++i)
            head.append(QStringLiteral("%1.").arg(from.addDays(7 * i).weekNumber()));
        rows.append(Report::cells(head));
        for (const QVariant &v : athletes) {
            const QVariantMap a = v.toMap();
            const QString id = a.value(QStringLiteral("id")).toString();
            const QList<int> plan = sessionCounts(id, from, weeks, Variant::Plan);
            const QList<int> actual = sessionCounts(id, from, weeks, Variant::Actual);
            // The training stage by the age class of each week: its
            // sessions a week, against the Ist, or the Plan without one
            const QDate born = Database::athlete(id).born;
            // (by the Thursday: the year a week belongs to)
            const Tmk::Etappe first = Tmk::etappe(Youth::ageClass(born, from.addDays(3)));
            Cells r{Cell{a.value(QStringLiteral("displayName")).toString()},
                    Cell{first.code.isEmpty() ? QString()
                                              : QStringLiteral("%1 %2–%3").arg(first.code).arg(first.minSessions).arg(first.maxSessions)}};
            for (int i = 0; i < weeks; ++i) {
                Cell c{plan[i] || actual[i] ? QStringLiteral("%1/%2").arg(plan[i]).arg(actual[i]) : QString()};
                const Tmk::Etappe e = Tmk::etappe(Youth::ageClass(born, from.addDays(7 * i + 3)));
                const int n = actual[i] > 0 ? actual[i] : plan[i];
                c.warn = n > 0 && !e.code.isEmpty() && (n < e.minSessions || n > e.maxSessions);
                r.append(c);
            }
            rows.append(r);
        }
        doc.note(QStringLiteral("Trainingseinheiten je Woche: Plan/Ist, ") + range);
        doc.note(QStringLiteral("Rot: mehr oder weniger Einheiten, als die Trainingsetappe vorsieht (AGA 2–3, GLT 3–5, "
                                "ABT 5–7, AST und HLT 7–9 je Woche), gezählt das Ist, ohne Ist der Plan."));
        doc.table(rows);
        return Report::toVariant(doc);
    }
    rows.append(Report::cells({QStringLiteral("Sportler"), QStringLiteral("Datum"), QStringLiteral("Art"),
                               QStringLiteral("Wettkampf"), QStringLiteral("KG"), QStringLiteral("Reißen"),
                               QStringLiteral("Stoßen"), QStringLiteral("ZK")}));
    for (const QVariant &v : athletes) {
        const QVariantMap a = v.toMap();
        for (const Competition &c : Competitions::between(a.value(QStringLiteral("id")).toString(), from,
                                                          from.addDays(7 * weeks - 1))) {
            Cells r = Report::cells({a.value(QStringLiteral("displayName")).toString(), Dates::text(c.date),
                                     Competitions::typeShortNames().value(c.type), c.name, fmt(c.bodyWeight, 1),
                                     Steps::kgText(c.bestSnatch()), Steps::kgText(c.bestCleanJerk())});
            r.append(Cell{Steps::kgText(c.total()), true});
            rows.append(r);
        }
    }
    doc.note(range);
    doc.table(rows);
    return Report::toVariant(doc);
}

namespace {

// One athlete's weekly MHG and BW of an exercise and the WH the chart's
// "Umfang" asks for (1 the exercise's, 2..8 a complex's, 9 K1-5, 10
// K1-7); percent: MHG and BW are percent of a target in the MAZ
struct Weekly
{
    QList<double> mhg, bw, wh;
    bool percent = false;
};

Weekly weeklyOf(const Params &params, int exercise, int volume)
{
    Weekly w;
    for (const Row &r : section(params).rows) {
        if (r.key == exercise) {
            w.mhg = r.mhg;
            w.bw = r.bw;
            w.percent = r.percent;
            if (volume == 1)
                w.wh = r.wh;
        }
    }
    if (volume >= 2) {
        Params g = params;
        g.groups = true;
        QList<double> sum(params.weeks, 0.0);
        for (const Row &r : section(g).rows) {
            const int k = -r.key;
            const bool take = volume <= 8 ? k == volume - 1 : (volume == 9 ? k <= 5 : k <= 7);
            if (!take)
                continue;
            for (int i = 0; i < params.weeks; ++i)
                sum[i] += has(r.wh[i]) ? r.wh[i] : 0;
        }
        w.wh = sum;
    }
    return w;
}

// The athlete has what the percent refer to, lifted or not
bool hasReference(const Params &p, int exercise)
{
    for (MazAthlete a : Planning::mazAthletes(p.mazId)) {
        if (a.athleteId != p.athleteId)
            continue;
        if (p.reference == Reference::MazCompetition) {
            a.targetSnatch = a.compSnatch;
            a.targetCleanJerk = a.compCleanJerk;
        }
        return Planning::targetFor(a, exercise) > 0;
    }
    return false;
}

QVariantList toList(const QList<double> &v)
{
    QVariantList l;
    for (double x : v)
        l.append(has(x) ? QVariant(qRound(x * 10) / 10.0) : QVariant());
    return l;
}

Params seriesParams(const QVariantMap &p, const QString &athleteId, const QDate &from, int weeks)
{
    Params params;
    params.athleteId = athleteId;
    params.from = from;
    params.weeks = weeks;
    params.basis = basisFrom(p.value(QStringLiteral("basis")).toString());
    params.includeCompetitionWeeks = true;
    params.reference = referenceFrom(p.value(QStringLiteral("reference")).toString());
    params.mazId = p.value(QStringLiteral("mazId")).toString();
    return params;
}

} // namespace

QVariantMap AnalysisApi::series(const QVariantMap &p) const
{
    QDate from;
    int weeks = 0;
    const QString athleteId = p.value(QStringLiteral("athleteId")).toString();
    if (athleteId.isEmpty() || !period(p, QStringLiteral("mazId"), &from, &weeks))
        return {};
    QVariantList labels;
    for (int i = 0; i < weeks; ++i)
        labels.append(Weeks::label(from.addDays(7 * i)));
    const Params params = seriesParams(p, athleteId, from, weeks);
    Weekly w = weeklyOf(params, p.value(QStringLiteral("exercise")).toInt(), p.value(QStringLiteral("volume")).toInt());
    // No target: no line, not kg on an axis of percent
    if (params.reference != Reference::Absolute && !w.percent) {
        w.mhg.fill(none);
        w.bw.fill(none);
    }
    return {{QStringLiteral("labels"), labels}, {QStringLiteral("mhg"), toList(w.mhg)},
            {QStringLiteral("bw"), toList(w.bw)}, {QStringLiteral("wh"), toList(w.wh)}};
}

QVariantMap AnalysisApi::groupSeries(const QVariantMap &p) const
{
    QDate from;
    int weeks = 0;
    if (!period(p, QStringLiteral("mazId"), &from, &weeks))
        return {};
    const QString exclude = p.value(QStringLiteral("exclude")).toString();
    const int exercise = p.value(QStringLiteral("exercise")).toInt();
    const int volume = p.value(QStringLiteral("volume")).toInt();
    const bool percent = referenceFrom(p.value(QStringLiteral("reference")).toString()) != Reference::Absolute;

    QList<double> mhgSum(weeks, 0), bwSum(weeks, 0), whSum(weeks, 0);
    QList<int> mhgN(weeks, 0), bwN(weeks, 0), whN(weeks, 0);
    int members = 0;
    QStringList seen;
    for (const QVariant &v : p.value(QStringLiteral("athleteIds")).toList()) {
        const QString id = v.toString();
        if (id.isEmpty() || id == exclude || seen.contains(id))
            continue;
        seen.append(id);
        const Params params = seriesParams(p, id, from, weeks);
        // In percent only who has a target in the MAZ: kg would mix in.
        // Who has one but did not do the exercise still counts with the WH
        if (percent && !hasReference(params, exercise))
            continue;
        const Weekly w = weeklyOf(params, exercise, volume);
        bool any = false;
        auto add = [&](const QList<double> &values, QList<double> &sum, QList<int> &n, bool positive) {
            for (int i = 0; i < weeks && i < values.size(); ++i) {
                if (has(values[i]) && (!positive || values[i] > 0)) {
                    sum[i] += values[i];
                    ++n[i];
                    any = true;
                }
            }
        };
        add(w.mhg, mhgSum, mhgN, false);
        add(w.bw, bwSum, bwN, false);
        // A week without training is no value, not a zero
        add(w.wh, whSum, whN, true);
        if (any)
            ++members;
    }
    auto mean = [weeks](const QList<double> &sum, const QList<int> &n) {
        QList<double> m(weeks, none);
        for (int i = 0; i < weeks; ++i)
            m[i] = n[i] > 0 ? sum[i] / n[i] : none;
        return m;
    };
    QVariantList labels;
    for (int i = 0; i < weeks; ++i)
        labels.append(Weeks::label(from.addDays(7 * i)));
    return {{QStringLiteral("labels"), labels}, {QStringLiteral("mhg"), toList(mean(mhgSum, mhgN))},
            {QStringLiteral("bw"), toList(mean(bwSum, bwN))},
            {QStringLiteral("wh"), volume > 0 ? toList(mean(whSum, whN)) : QVariantList()},
            {QStringLiteral("members"), members}};
}

namespace {

QPageLayout reportLayout()
{
    return QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Landscape, QMarginsF(10, 10, 10, 10),
                       QPageLayout::Millimeter);
}

} // namespace

bool AnalysisApi::printReport(const QVariantMap &report) const
{
    const Report::Document doc = Report::fromVariant(report);
    QPrinter printer(QPrinter::HighResolution);
    printer.setPageLayout(reportLayout());
    printer.setDocName(doc.title);
    return PrintPreview::show(&printer, doc.title, [&doc](QPrinter *device) { Report::paint(device, doc); });
}

QString AnalysisApi::saveReport(const QVariantMap &report, const QUrl &file) const
{
    const QString path = file.toLocalFile();
    if (path.isEmpty())
        return QStringLiteral("Kein Dateiname angegeben.");
    const Report::Document doc = Report::fromVariant(report);
    if (path.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive)) {
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(Report::toCsv(doc)) < 0 || !out.commit())
            return QStringLiteral("Die Datei kann nicht geschrieben werden: ") + out.errorString();
    } else {
        QString error;
        if (!Report::savePdf(path, [&doc](QPdfWriter &writer) {
                writer.setTitle(doc.title);
                writer.setPageLayout(reportLayout());
                Report::paint(&writer, doc);
            }, &error))
            return QStringLiteral("Die Datei kann nicht geschrieben werden: ") + error;
    }
    QDesktopServices::openUrl(file);
    return QString();
}

void AnalysisApi::copyReport(const QVariantMap &report) const
{
    QGuiApplication::clipboard()->setText(Report::toText(Report::fromVariant(report)));
}
