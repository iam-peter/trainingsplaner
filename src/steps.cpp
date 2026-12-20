#include "steps.h"

#include <QLocale>
#include <QMap>
#include <QStringList>
#include <QtMath>

#include <cmath>

QString Stats::bwRepsSets() const
{
    if (bw == 0)
        return QString();
    return QStringLiteral("%1/%2").arg(bwReps).arg(bwSets);
}

QString Stats::summary() const
{
    const QLocale de(QLocale::German);
    return QStringLiteral("%1Wh / %2kg / %3t")
        .arg(wh)
        .arg(mhg)
        .arg(de.toString(tonnage / 1000.0, 'f', 1));
}

namespace Steps {

double roundKg(double kg)
{
    return qRound(kg * 10) / 10.0;
}

QString kgText(double kg)
{
    const double v = roundKg(kg);
    return QString::number(v, 'f', v == std::floor(v) ? 0 : 1).replace(QLatin1Char('.'), QLatin1Char(','));
}

double kgValue(const QString &text, bool *ok)
{
    bool good = false;
    const double v = roundKg(QString(text).trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&good));
    good = good && v >= 0 && v < 1000;
    if (ok)
        *ok = good;
    return good ? v : 0;
}

QList<Step> parse(const QString &text)
{
    QList<Step> steps;
    const QStringList parts = text.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &raw : parts) {
        const QString p = raw.trimmed();
        if (p.size() != 9)
            continue;
        bool ok[4] = {};
        Step s;
        s.kg = p.mid(0, 4).toInt(&ok[0]) / 10.0;
        s.reps = p.mid(4, 2).toInt(&ok[1]);
        s.sets = p.mid(6, 2).toInt(&ok[2]);
        s.failed = p.mid(8, 1).toInt(&ok[3]);
        if (ok[0] && ok[1] && ok[2] && ok[3] && !s.isEmpty())
            steps.append(s);
    }
    return steps;
}

QString format(const QList<Step> &steps)
{
    QStringList parts;
    for (const Step &s : steps) {
        if (s.isEmpty())
            continue;
        int reps = qMax(0, s.reps);
        int failed = qBound(0, s.failed, 9);
        do {
            const int part = qMin(reps, 99);
            parts.append(QStringLiteral("%1%2%3%4")
                             .arg(qBound(0, qRound(s.kg * 10), 9999), 4, 10, QLatin1Char('0'))
                             .arg(part, 2, 10, QLatin1Char('0'))
                             .arg(qBound(0, s.sets, 99), 2, 10, QLatin1Char('0'))
                             .arg(failed));
            reps -= part;
            failed = 0;
        } while (reps > 0);
    }
    return parts.join(QLatin1Char(';'));
}

QString fromWholeKilos(const QString &text)
{
    QList<Step> steps;
    bool differs = false;
    for (const QString &raw : text.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString p = raw.trimmed();
        if (p.size() != 9)
            continue;
        differs = differs || p.at(3) != QLatin1Char('0');
        steps.append({double(p.mid(0, 3).toInt()), p.mid(3, 3).toInt(), p.mid(6, 2).toInt(), p.mid(8, 1).toInt()});
    }
    return differs ? format(steps) : text;
}

int validReps(const Step &s)
{
    return qMax(0, s.reps * s.sets - s.failed);
}

Stats compute(const QList<Step> &steps)
{
    Stats st;
    for (const Step &s : steps) {
        const int reps = validReps(s);
        if (reps == 0)
            continue;
        st.wh += reps;
        st.tonnage += s.kg * reps;
        if (s.kg > st.bw) {
            st.bw = s.kg;
            st.bwReps = s.reps;
            st.bwSets = s.sets;
        } else if (s.kg == st.bw && s.kg > 0) {
            if (s.reps == st.bwReps) {
                st.bwSets += s.sets;
            } else if (s.reps > st.bwReps) {
                st.bwReps = s.reps;
                st.bwSets = s.sets;
            }
        }
    }
    if (st.wh > 0)
        st.mhg = qRound(st.tonnage / st.wh);
    return st;
}

double nextWeight(double kg, double step, int direction)
{
    if (step <= 0)
        step = 1;
    const double m = direction > 0 ? std::floor(kg / step + 1e-9) + 1 : std::ceil(kg / step - 1e-9) - 1;
    return qBound(0.0, roundKg(m * step), 999.0);
}

double usualJump(const QList<QList<Step>> &lines)
{
    // In half kg
    QMap<int, int> count;
    for (const QList<Step> &line : lines) {
        for (qsizetype i = 1; i < line.size(); ++i) {
            const int jump = qRound(2 * (line[i].kg - line[i - 1].kg));
            if (jump > 0 && line[i - 1].kg > 0)
                ++count[jump];
        }
    }
    // 2 and 3, 7 and 8, ...: the halves of a 2.5 kg grid
    for (int low = 2; low < 999; low += 5) {
        const int a = count.value(2 * low);
        const int b = count.value(2 * (low + 1));
        if (a > 0 && b > 0) {
            count.remove(2 * low);
            count.remove(2 * (low + 1));
            count[2 * low + 1] = a + b;
        }
    }
    int best = 0;
    int bestCount = 0;
    // QMap runs from the smallest jump up, so a tie keeps the smaller
    for (auto it = count.cbegin(); it != count.cend(); ++it) {
        if (it.value() > bestCount) {
            best = it.key();
            bestCount = it.value();
        }
    }
    return best / 2.0;
}

double proposedWeight(double kg, double jump)
{
    if (kg <= 0)
        return 0;
    // 72 and 77 stand for 72.5 and 77.5
    if (jump != std::floor(jump) && kg == std::floor(kg) && int(kg) % 5 == 2)
        kg += 0.5;
    return qMin(999.0, roundKg(kg + jump));
}

} // namespace Steps
