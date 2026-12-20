#include "planhistory.h"

#include "database.h"

#include <QSqlDatabase>

namespace {

constexpr qsizetype kLimit = 200;

bool same(const WeekTarget &a, const WeekTarget &b)
{
    return a.wh == b.wh && a.mhg == b.mhg && a.bw == b.bw && a.bwReps == b.bwReps && a.bwSets == b.bwSets;
}

bool same(const WeekMeta &a, const WeekMeta &b)
{
    return a.load == b.load && a.position == b.position && a.note == b.note;
}

bool same(const QList<Step> &a, const QList<Step> &b)
{
    return Steps::format(a) == Steps::format(b);
}

// Leaves in both maps the rows that differ; a row only one of them has
// gets its empty counterpart
template <typename K, typename V, typename Empty>
void keepDifferences(QMap<K, V> &before, QMap<K, V> &after, Empty empty)
{
    QMap<K, V> b, a;
    QSet<K> keys;
    for (auto it = before.cbegin(); it != before.cend(); ++it)
        keys.insert(it.key());
    for (auto it = after.cbegin(); it != after.cend(); ++it)
        keys.insert(it.key());
    for (const K &k : std::as_const(keys)) {
        const V x = before.contains(k) ? before.value(k) : empty(k);
        const V y = after.contains(k) ? after.value(k) : empty(k);
        if (!same(x, y)) {
            b.insert(k, x);
            a.insert(k, y);
        }
    }
    before = b;
    after = a;
}

} // namespace

PlanHistory &PlanHistory::instance()
{
    static PlanHistory history;
    return history;
}

PlanHistory::State PlanHistory::read(const QString &owner, const QDate &from, const QDate &to)
{
    State s;
    for (const WeekTarget &t : Planning::targets(owner, from, to))
        s.targets.insert({t.monday, t.exercise}, t);
    for (const WeekMeta &m : Planning::meta(owner, from, to))
        s.meta.insert(m.monday, m);
    s.steps = Planning::allPlannedSteps(owner, from, to);
    return s;
}

bool PlanHistory::write(const QString &owner, const State &state)
{
    QSqlDatabase d = QSqlDatabase::database();
    d.transaction();
    bool ok = true;
    for (const WeekTarget &t : state.targets)
        ok = ok && Planning::setTarget(owner, t);
    for (const WeekMeta &m : state.meta)
        ok = ok && Planning::setMeta(owner, m);
    for (auto it = state.steps.cbegin(); it != state.steps.cend(); ++it)
        ok = ok && Planning::setPlannedSteps(owner, it.key().second, it.key().first, it.value());
    if (!ok) {
        d.rollback();
        return false;
    }
    return Database::commit();
}

bool PlanHistory::change(const QString &owner, const QDate &from, const QDate &to, const QString &label,
                         const Place &place, const std::function<bool()> &op)
{
    if (m_running)
        return op();
    Change c{owner, label, place, read(owner, from, to), {}};
    m_running = true;
    const bool ok = op();
    m_running = false;
    if (!ok)
        return false;
    c.after = read(owner, from, to);
    keepDifferences(c.before.targets, c.after.targets, [](const Key &k) {
        WeekTarget t;
        t.monday = k.first;
        t.exercise = k.second;
        return t;
    });
    keepDifferences(c.before.meta, c.after.meta, [](const QDate &d) {
        WeekMeta m;
        m.monday = d;
        return m;
    });
    keepDifferences(c.before.steps, c.after.steps, [](const Key &) { return QList<Step>(); });
    if (c.after.targets.isEmpty() && c.after.meta.isEmpty() && c.after.steps.isEmpty())
        return true;
    m_undo.append(c);
    if (m_undo.size() > kLimit)
        m_undo.removeFirst();
    m_redo.removeIf([&owner](const Change &r) { return r.owner == owner; });
    emit stepsChanged();
    return true;
}

QString PlanHistory::labelOf(const QList<Change> &list, const QString &owner)
{
    for (auto it = list.crbegin(); it != list.crend(); ++it) {
        if (it->owner == owner)
            return it->label;
    }
    return {};
}

bool PlanHistory::move(QList<Change> &from, QList<Change> &to, const QString &owner, bool back, Place *place)
{
    for (qsizetype i = from.size() - 1; i >= 0; --i) {
        if (from[i].owner != owner)
            continue;
        if (!write(owner, back ? from[i].before : from[i].after))
            return false;
        const Change c = from.takeAt(i);
        to.append(c);
        if (place)
            *place = c.place;
        emit stepsChanged();
        return true;
    }
    return false;
}

bool PlanHistory::undo(const QString &owner, Place *place)
{
    return move(m_undo, m_redo, owner, true, place);
}

bool PlanHistory::redo(const QString &owner, Place *place)
{
    return move(m_redo, m_undo, owner, false, place);
}

void PlanHistory::clear(const QString &owner)
{
    auto match = [&owner](const Change &c) { return owner.isEmpty() || c.owner == owner; };
    if (m_undo.removeIf(match) + m_redo.removeIf(match) > 0)
        emit stepsChanged();
}
