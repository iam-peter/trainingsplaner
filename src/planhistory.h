#pragma once

#include "planning.h"

#include <QObject>

#include <functional>

// Undo for the plans (ITP and RO): every change to week targets, week
// values (Bel., WK) and planned weight steps is kept with the rows it
// changed. Each owner has its own steps, so undoing in one athlete's ITP
// never touches a plan that is not shown. Undo writes only the rows the
// change touched: what an import brought since then stays.
class PlanHistory : public QObject
{
    Q_OBJECT

public:
    // What a change was about, so the page can show it
    struct Place
    {
        QDate monday;
        int exercise = 0; // 0: more than one
        bool steps = false;
    };

    static PlanHistory &instance();

    // Runs op, which changes the owner's weeks from..to, and records what
    // it changed. A change within a change belongs to the outer one.
    // Returns what op returned; nothing is recorded when it failed.
    bool change(const QString &owner, const QDate &from, const QDate &to, const QString &label, const Place &place,
                const std::function<bool()> &op);

    // The label of the owner's next step, "" without one
    QString undoLabel(const QString &owner) const { return labelOf(m_undo, owner); }
    QString redoLabel(const QString &owner) const { return labelOf(m_redo, owner); }
    bool undo(const QString &owner, Place *place = nullptr);
    bool redo(const QString &owner, Place *place = nullptr);
    // Forgets an owner's steps, or all of them
    void clear(const QString &owner = QString());

signals:
    void stepsChanged();

private:
    using Key = QPair<QDate, int>;
    struct State
    {
        QMap<Key, WeekTarget> targets;
        QMap<QDate, WeekMeta> meta;
        QMap<Key, QList<Step>> steps;
    };
    struct Change
    {
        QString owner;
        QString label;
        Place place;
        State before; // only the rows that differ; an empty one was not there
        State after;
    };

    static State read(const QString &owner, const QDate &from, const QDate &to);
    static bool write(const QString &owner, const State &state);
    static QString labelOf(const QList<Change> &list, const QString &owner);
    bool move(QList<Change> &from, QList<Change> &to, const QString &owner, bool back, Place *place);

    QList<Change> m_undo;
    QList<Change> m_redo;
    bool m_running = false;
};
