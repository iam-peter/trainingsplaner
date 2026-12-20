#include "itpmodel.h"

#include "catalog.h"
#include "database.h"
#include "planhistory.h"
#include "rtk.h"
#include "tmk.h"
#include "youth.h"

#include <QSqlDatabase>

ItpModel::ItpModel(QObject *parent) : QAbstractTableModel(parent)
{
    layColumns();
}

void ItpModel::layColumns()
{
    m_columns.clear();
    for (int e : std::as_const(m_exercises)) {
        m_columns.append({Wh, e});
        if (e > 0) {
            m_columns.append({Mhg, e});
            m_columns.append({Bw, e});
        }
    }
    m_columns.append({Sum17, 0});
    m_columns.append({Sum15, 0});
    m_columns.append({Load, 0});
    m_columns.append({Position, 0});
    m_columns.append({Countdown, 0});
}

void ItpModel::setOwner(const QString &v)
{
    if (v == m_owner)
        return;
    m_owner = v;
    reload();
}

void ItpModel::setFromMonday(const QString &v)
{
    const QDate d = QDate::fromString(v, Qt::ISODate);
    if (d == m_from)
        return;
    m_from = d;
    reload();
}

void ItpModel::setWeeks(int v)
{
    v = qBound(0, v, 260);
    if (v == m_weeks)
        return;
    beginResetModel();
    m_weeks = v;
    load();
    endResetModel();
    emit configChanged();
}

QVariantList ItpModel::exercises() const
{
    QVariantList list;
    for (int e : m_exercises)
        list.append(e);
    return list;
}

void ItpModel::setExercises(const QVariantList &v)
{
    QList<int> list;
    for (const QVariant &e : v)
        list.append(e.toInt());
    if (list == m_exercises)
        return;
    beginResetModel();
    m_exercises = list;
    layColumns();
    load();
    endResetModel();
    emit configChanged();
}

void ItpModel::setMazId(const QString &v)
{
    if (v == m_mazId)
        return;
    m_mazId = v;
    reload();
}

void ItpModel::setAverageAllWeeks(bool v)
{
    if (v == m_averageAll)
        return;
    m_averageAll = v;
    reload();
}

// New numbers in the same grid (only the weeks and the exercises change
// its shape): the cells stay and read them anew instead of being built
// again
void ItpModel::reload()
{
    load();
    if (rowCount() > 0 && columnCount() > 0)
        emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
    emit configChanged();
}

void ItpModel::load()
{
    m_targets.clear();
    m_meta.clear();
    m_maz = m_mazId.isEmpty() ? Maz() : Planning::maz(m_mazId);
    m_mainWeek = Planning::mainCompetitionWeek(m_maz, m_owner);
    if (!m_owner.isEmpty() && m_from.isValid() && m_weeks > 0) {
        const QDate to = m_from.addDays(7 * (m_weeks - 1));
        for (const WeekTarget &t : Planning::targets(m_owner, m_from, to))
            m_targets.insert({t.monday, t.exercise}, t);
        for (const WeekMeta &m : Planning::meta(m_owner, m_from, to))
            m_meta.insert(m.monday, m);
    }
    m_complexReps = Planning::complexReps(m_targets.values());
    m_born = QDate();
    m_athlete = MazAthlete();
    if (percent()) {
        // A RO is for all athletes of its MAZ: the youngest set the caps
        for (const MazAthlete &a : Planning::mazAthletes(m_owner.mid(1))) {
            const QDate born = Database::athlete(a.athleteId).born;
            if (born.isValid() && (!m_born.isValid() || born.year() > m_born.year()))
                m_born = born;
        }
    } else if (!m_owner.isEmpty()) {
        m_born = Database::athlete(m_owner).born;
        if (!m_mazId.isEmpty()) {
            for (const MazAthlete &a : Planning::mazAthletes(m_mazId)) {
                if (a.athleteId == m_owner)
                    m_athlete = a;
            }
        }
    }
    m_hasRo = false;
    m_ro.clear();
    m_roMeta.clear();
    if (!percent() && !m_owner.isEmpty() && m_athlete.athleteId == m_owner && m_from.isValid() && m_weeks > 0) {
        const QString ro = Planning::roOwner(m_mazId);
        const QDate to = m_from.addDays(7 * (m_weeks - 1));
        const double step = Planning::weightStep();
        for (const WeekTarget &t : Planning::targets(ro, m_from, to))
            m_ro.insert({t.monday, t.exercise}, Planning::fromRo(t, m_athlete, step));
        for (const WeekMeta &m : Planning::meta(ro, m_from, to))
            m_roMeta.insert(m.monday, m);
        m_hasRo = true;
    }
}

int ItpModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || m_weeks == 0 ? 0 : m_weeks + 1;
}

int ItpModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_columns.size());
}

ItpModel::Kind ItpModel::kindOf(int column) const
{
    return column >= 0 && column < m_columns.size() ? m_columns.at(column).kind : Position;
}

int ItpModel::exerciseOf(int column) const
{
    return column >= 0 && column < m_columns.size() ? m_columns.at(column).exercise : 0;
}

// WH of the complexes K1 up to K<last> in a week, as every view counts them
int ItpModel::complexSum(const QDate &monday, int last) const
{
    const QMap<int, int> reps = m_complexReps.value(monday);
    int sum = 0;
    for (int k = 1; k <= last; ++k)
        sum += reps.value(k);
    return sum;
}

QString ItpModel::warning(int row, int column) const
{
    const Kind k = kindOf(column);
    const int e = exerciseOf(column);
    if (row >= m_weeks || !m_born.isValid() || e == 0 || (k != Wh && k != Mhg && k != Bw)
        || value(row, column) <= 0)
        return {};
    const QDate monday = m_from.addDays(7 * row);
    // By the Thursday: the year a week belongs to
    const Tmk::Stage stage = Tmk::stage(Youth::ageClass(m_born, monday.addDays(3)));
    const QString who = percent() ? QStringLiteral(" Die Jüngsten der MAZ sind %1.").arg(Tmk::stageName(stage))
                                  : QString();
    const QString notForStage = Tmk::notForStage(e, stage);
    if (!notForStage.isEmpty())
        return notForStage + who;
    const Tmk::Entry tmk = Tmk::entry(e, stage);
    if (k != Bw || tmk.bw == 0 || Tmk::exemptInCompetition(e, m_meta.value(monday).position))
        return {};
    QString text = QStringLiteral("Über dem TMK 2018 für %1: BW bis %2 % des Wettkampfziels")
                       .arg(Tmk::stageName(stage))
                       .arg(tmk.bw);
    if (tmk.text.contains(QLatin1Char('/')))
        text += QStringLiteral(" (%1: BW/SG)").arg(tmk.text);
    if (percent())
        return value(row, column) > tmk.bw ? text + QLatin1Char('.') + who : QString();
    // An ITP in kg: the cap as the ITP of a RO would round it
    const double target = Planning::targetFor(m_athlete, e);
    if (target <= 0)
        return {};
    const double cap = Planning::roundToStep(tmk.bw * target / 100.0, Planning::weightStep());
    if (value(row, column) <= cap)
        return {};
    return text + QStringLiteral(", %1 kg bei %2 kg Ziel.").arg(Steps::kgText(cap), Steps::kgText(target));
}

QString ItpModel::bandTip(int exercise, int kind) const
{
    const Rtk::IntensityBand b = Rtk::intensityBand(exercise);
    if (b.name.isEmpty() || (kind != Mhg && kind != Bw))
        return {};
    return QStringLiteral("\nIntensität nach RTK (Aufbautraining): %1 %2–%3 % des Wettkampfziels")
        .arg(b.name).arg(b.low).arg(b.high);
}

QString ItpModel::normTip(int complex) const
{
    if (!m_born.isValid() || !m_from.isValid())
        return {};
    const Tmk::Stage stage = Tmk::stage(Youth::ageClass(m_born, m_from.addDays(3)));
    const int wh = Tmk::weeklyWh(complex, stage);
    if (wh <= 0)
        return {};
    return QStringLiteral("\nRichtwert TMK 2018 für %1: %2 WH je Woche im Mittel").arg(Tmk::stageName(stage)).arg(wh);
}

QString ItpModel::proposal(int row, int column) const
{
    if (!m_hasRo || row < 0 || row >= m_weeks)
        return {};
    const QDate monday = m_from.addDays(7 * row);
    const Kind k = kindOf(column);
    if (k == Load)
        return Planning::loadText(m_roMeta.value(monday).load);
    if (k == Position)
        return m_roMeta.value(monday).position;
    if (k != Wh && k != Mhg && k != Bw)
        return {};
    const WeekTarget t = m_ro.value({monday, exerciseOf(column)});
    const double v = k == Wh ? t.wh : k == Mhg ? t.mhg : t.bw;
    return v > 0 ? Steps::kgText(v) : QString();
}

bool ItpModel::takeProposal(int row, int column)
{
    const QString p = proposal(row, column);
    if (p.isEmpty())
        return false;
    const QDate monday = m_from.addDays(7 * row);
    const int exercise = exerciseOf(column);
    return PlanHistory::instance().change(m_owner, monday, monday,
                                          QStringLiteral("Vorschlag der RO, ") + cellLabel(row, column),
                                          {monday, exercise}, [&] { return writeProposal(row, column, p); });
}

// Whether the BW's reps and sets differ from the RO's. One without any has
// nothing to say about those of a BW that is the same already.
bool ItpModel::otherCounts(int row, int column) const
{
    const QDate monday = m_from.addDays(7 * row);
    const int exercise = exerciseOf(column);
    const WeekTarget ro = m_ro.value({monday, exercise}), own = m_targets.value({monday, exercise});
    if (ro.bwReps <= 0 && Steps::kgText(ro.bw) == Steps::kgText(own.bw))
        return false;
    return ro.bwReps != own.bwReps || ro.bwSets != own.bwSets;
}

bool ItpModel::writeProposal(int row, int column, const QString &p)
{
    // (asked before the new BW is written)
    const bool counts = kindOf(column) == Bw && otherCounts(row, column);
    if (!setCell(index(row, column), p))
        return false;
    if (!counts)
        return true;
    const QDate monday = m_from.addDays(7 * row);
    const int exercise = exerciseOf(column);
    const WeekTarget ro = m_ro.value({monday, exercise});
    WeekTarget t = m_targets.value({monday, exercise});
    t.bwReps = ro.bwReps;
    t.bwSets = ro.bwSets;
    if (!Planning::setTarget(m_owner, t))
        return false;
    m_targets.insert({monday, exercise}, t);
    return true;
}

int ItpModel::takeWeek(int row)
{
    if (!m_hasRo || row < 0 || row >= m_weeks)
        return 0;
    const QDate monday = m_from.addDays(7 * row);
    int changed = 0;
    PlanHistory::instance().change(m_owner, monday, monday,
                                   QStringLiteral("Woche %1 aus der RO").arg(Weeks::label(monday)), {monday},
                                   [&] { return writeWeek(row, &changed); });
    return changed;
}

bool ItpModel::writeWeek(int row, int *changed)
{
    QSqlDatabase db = QSqlDatabase::database();
    db.transaction();
    for (int c = 0; c < m_columns.size(); ++c) {
        const QString p = proposal(row, c);
        if (p.isEmpty())
            continue;
        // The BW comes with its reps and sets, which the cell does not show
        const bool counts = kindOf(c) == Bw && otherCounts(row, c);
        if (!counts && p == data(index(row, c), Qt::DisplayRole).toString())
            continue;
        if (!writeProposal(row, c, p)) {
            db.rollback();
            reload();
            *changed = 0;
            return false;
        }
        ++*changed;
    }
    return Database::commit();
}

double ItpModel::value(int row, int column) const
{
    const QDate monday = m_from.addDays(7 * row);
    const Kind k = kindOf(column);
    if (k == Load)
        return m_meta.value(monday).load;
    if (k == Countdown)
        return Planning::trainingWeek(m_maz, m_mainWeek, monday);
    if (k == Sum17 || k == Sum15)
        return complexSum(monday, k == Sum17 ? 7 : 5);
    const WeekTarget t = m_targets.value({monday, exerciseOf(column)});
    return k == Wh ? t.wh : k == Mhg ? t.mhg : t.bw;
}

QVariant ItpModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};
    const int row = index.row(), col = index.column();
    const bool average = row == m_weeks;
    const Kind k = kindOf(col);
    switch (role) {
    case AverageRole:
        return average;
    case KindRole:
        return int(k);
    case ExerciseRole:
        return exerciseOf(col);
    case WarningRole:
        return average ? QString() : warning(row, col);
    case ProposalRole:
        return average ? QString() : proposal(row, col);
    case Qt::DisplayRole:
    case EditRole: {
        if (average) {
            if (k == Position || k == Load || k == Countdown)
                return QString();
            // Averages: of the weeks with a value, or of all weeks
            double sum = 0;
            int n = 0;
            for (int r = 0; r < m_weeks; ++r) {
                const double v = value(r, col);
                if (v > 0) {
                    sum += v;
                    ++n;
                }
            }
            const int divisor = m_averageAll ? m_weeks : n;
            return divisor > 0 && sum > 0 ? QString::number(qRound(sum / divisor)) : QString();
        }
        if (k == Position)
            return m_meta.value(m_from.addDays(7 * row)).position;
        if (k == Load)
            return Planning::loadText(int(value(row, col)));
        const double v = value(row, col);
        return v > 0 ? Steps::kgText(v) : QString();
    }
    }
    return {};
}

QString ItpModel::cellLabel(int row, int column) const
{
    const QVariantMap info = columnInfo(column);
    const int e = exerciseOf(column);
    const QString title = info.value(QStringLiteral("title")).toString();
    const QString sub = info.value(QStringLiteral("sub")).toString().remove(QStringLiteral(" %"));
    return (e > 0 ? QStringLiteral("TÜ ") : QString()) + title + (sub.isEmpty() ? QString() : QLatin1Char(' ') + sub)
           + QStringLiteral(", Woche ") + Weeks::label(m_from.addDays(7 * row));
}

bool ItpModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || role != EditRole || index.row() >= m_weeks || m_owner.isEmpty())
        return false;
    const QDate monday = m_from.addDays(7 * index.row());
    return PlanHistory::instance().change(m_owner, monday, monday, cellLabel(index.row(), index.column()),
                                          {monday, exerciseOf(index.column())},
                                          [&] { return setCell(index, value.toString().trimmed()); });
}

bool ItpModel::setCell(const QModelIndex &index, const QString &text)
{
    const QDate monday = m_from.addDays(7 * index.row());
    const Kind k = kindOf(index.column());
    // The sums follow their complexes, Tr.-Wo. the main competition
    if (k == Sum17 || k == Sum15 || k == Countdown)
        return false;
    bool ok = true;
    if (k == Load || k == Position) {
        WeekMeta m = m_meta.value(monday);
        m.monday = monday;
        if (k == Load) {
            m.load = Planning::loadFromText(text);
            if (m.load < 0)
                return false;
        } else
            m.position = text.left(5);
        ok = Planning::setMeta(m_owner, m);
        if (ok)
            m_meta.insert(monday, m);
    } else {
        const int exercise = exerciseOf(index.column());
        WeekTarget t = m_targets.value({monday, exercise});
        t.monday = monday;
        t.exercise = exercise;
        if (k == Wh)
            t.wh = qBound(0, text.toInt(), 9999);
        else
            (k == Mhg ? t.mhg : t.bw) = Steps::kgValue(text);
        ok = Planning::setTarget(m_owner, t);
        if (ok) {
            m_targets.insert({monday, exercise}, t);
            if (k == Wh)
                m_complexReps = Planning::complexReps(m_targets.values());
        }
    }
    if (ok) {
        emit dataChanged(index, index);
        // A competition in the week lifts the cap of Reißen and Stoßen;
        // an HWK moves the main competition, and Tr.-Wo. with it
        if (k == Position) {
            emit dataChanged(this->index(index.row(), 0), this->index(index.row(), columnCount() - 1));
            const QDate main = Planning::mainCompetitionWeek(m_maz, m_owner);
            if (main != m_mainWeek) {
                m_mainWeek = main;
                const int c = int(m_columns.size()) - 1;
                emit dataChanged(this->index(0, c), this->index(m_weeks - 1, c));
            }
        }
        const QModelIndex avg = this->index(m_weeks, index.column());
        emit dataChanged(avg, avg);
        // WH: the week's sums of the complexes and their averages too
        if (k == Wh) {
            for (int c = 0; c < m_columns.size(); ++c) {
                if (m_columns[c].kind == Sum17 || m_columns[c].kind == Sum15) {
                    emit dataChanged(this->index(index.row(), c), this->index(index.row(), c));
                    emit dataChanged(this->index(m_weeks, c), this->index(m_weeks, c));
                }
            }
        }
    }
    return ok;
}

QVariantMap ItpModel::columnInfo(int column) const
{
    const Kind k = kindOf(column);
    if (k == Sum17 || k == Sum15)
        return {{QStringLiteral("title"), k == Sum17 ? QStringLiteral("K1-7") : QStringLiteral("K1-5")},
                {QStringLiteral("sub"), QStringLiteral("WH")}, {QStringLiteral("first"), true},
                {QStringLiteral("exercise"), 0}, {QStringLiteral("readOnly"), true},
                {QStringLiteral("tip"), k == Sum17 ? QStringLiteral("Summe der Komplexe K1 bis K7, aus deren WH; ein Komplex ohne eigene WH zählt mit seinen Übungen") + normTip(0)
                                                   : QStringLiteral("Summe der Komplexe K1 bis K5, aus deren WH; ein Komplex ohne eigene WH zählt mit seinen Übungen")}};
    if (k == Load)
        return {{QStringLiteral("title"), QStringLiteral("Bel.")}, {QStringLiteral("sub"), QString()},
                {QStringLiteral("first"), true}, {QStringLiteral("exercise"), 0}, {QStringLiteral("readOnly"), false},
                {QStringLiteral("tip"), QStringLiteral("Belastung der Woche: h (hoch), m (mittel), g (gesenkt)")}};
    if (k == Position)
        return {{QStringLiteral("title"), QStringLiteral("WK")}, {QStringLiteral("sub"), QString()},
                {QStringLiteral("first"), true}, {QStringLiteral("exercise"), 0}, {QStringLiteral("readOnly"), false},
                {QStringLiteral("tip"), QStringLiteral("Wettkampflage: LG, WK oder HWK (Hauptwettkampf)")}};
    if (k == Countdown)
        return {{QStringLiteral("title"), QStringLiteral("Tr.-Wo.")}, {QStringLiteral("sub"), QString()},
                {QStringLiteral("first"), true}, {QStringLiteral("exercise"), 0}, {QStringLiteral("readOnly"), true},
                {QStringLiteral("tip"), QStringLiteral("Trainingswochen bis zum Hauptwettkampf: 1 in der Woche mit WK „HWK“,"
                                                       " ohne HWK in der letzten Woche des MAZ")}};
    const int e = exerciseOf(column);
    const QString title = e < 0 ? QStringLiteral("K%1").arg(-e) : QString::number(e);
    const QString unit = percent() && k != Wh ? QStringLiteral(" %") : QString();
    static const char *subs[] = {"WH", "MHG", "BW"};
    return {{QStringLiteral("title"), title},
            {QStringLiteral("sub"), QString::fromLatin1(subs[k]) + unit},
            {QStringLiteral("first"), k == Wh},
            {QStringLiteral("exercise"), e},
            {QStringLiteral("readOnly"), false},
            {QStringLiteral("tip"), e < 0 ? QStringLiteral("Komplex K%1").arg(-e) + normTip(e)
                                          : Catalog::name(e) + bandTip(e, k)}};
}

QString ItpModel::rowLabel(int row) const
{
    if (row >= m_weeks)
        return QStringLiteral("Ø");
    const QDate monday = m_from.addDays(7 * row);
    QString phase;
    if (m_maz.peakPhase.isValid() && monday >= m_maz.peakPhase)
        phase = QStringLiteral(" L");
    else if (m_maz.buildUp.isValid() && monday >= m_maz.buildUp)
        phase = QStringLiteral(" A");
    return Weeks::label(monday) + phase;
}

QString ItpModel::rowMonday(int row) const
{
    return row < m_weeks ? m_from.addDays(7 * row).toString(Qt::ISODate) : QString();
}

QVariant ItpModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return {};
    if (orientation == Qt::Vertical)
        return rowLabel(section);
    const QVariantMap info = columnInfo(section);
    return info.value(QStringLiteral("title")).toString() + QLatin1Char(' ')
           + info.value(QStringLiteral("sub")).toString();
}

QHash<int, QByteArray> ItpModel::roleNames() const
{
    return {{Qt::DisplayRole, "display"},
            {EditRole, "edit"},
            {AverageRole, "average"},
            {KindRole, "kind"},
            {ExerciseRole, "exercise"},
            {WarningRole, "warning"},
            {ProposalRole, "proposal"}};
}
