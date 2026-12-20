#include "weekreport.h"

#include "planning.h"
#include "report.h"

#include <QFontMetricsF>
#include <QLocale>
#include <QImage>
#include <QPageLayout>
#include <QPainter>
#include <QPdfWriter>

namespace {

using Options = WeekReport::Options;

class Page
{
public:
    Page(QPagedPaintDevice *device, QPainter *painter, std::function<void()> background)
        : m_device(device), m_p(painter), m_background(std::move(background))
    {
        m_mm = device->logicalDpiY() / 25.4;
        m_width = device->width();
        m_height = device->height();
        m_background();
    }

    double mm(double v) const { return v * m_mm; }
    double width() const { return m_width; }
    double height() const { return m_height; }
    double y = 0;

    // Starts a new page when `needed` does not fit any more.
    void ensure(double needed)
    {
        if (y + needed > m_height && y > 0) {
            m_device->newPage();
            y = 0;
            m_background();
        }
    }

    QPainter *painter() const { return m_p; }

private:
    QPagedPaintDevice *m_device;
    QPainter *m_p;
    std::function<void()> m_background;
    double m_mm = 1;
    double m_width = 0;
    double m_height = 0;
};

QFont font(double pt, bool bold = false, bool italic = false)
{
    // Inter comes with the program (see main.cpp); Arial etc. if it is missing.
    QFont f;
    f.setFamilies({QStringLiteral("Inter"), QStringLiteral("Arial")});
    f.setStyleHint(QFont::SansSerif);
    f.setPointSizeF(pt);
    f.setBold(bold);
    f.setItalic(italic);
    return f;
}

QString num(int v)
{
    return v > 0 ? QString::number(v) : QString();
}

QString sessionTitle(const Session &s)
{
    QString t = Weeks::dayName(s.day);
    if (s.from.isValid()) {
        t += QLatin1Char(' ') + Times::text(s.from);
        if (s.to.isValid())
            t += QStringLiteral("–") + Times::text(s.to);
        t += QStringLiteral(" Uhr");
    }
    if (s.number > 1 || !s.from.isValid())
        t += QStringLiteral(" (%1. TE)").arg(s.number);
    return t;
}

// Draws one step, either as  kg        or as  kg/reps/sets
//                            ── sets
//                            reps
// Returns its width; with draw false only that.
double drawStep(QPainter *p, const Page &pg, const Options &o, double x, const QRectF &row,
                const Step &s, bool draw = true)
{
    const QFont big = font(o.fontNormal);
    const QFont small = font(o.fontSmall);
    double w = 0;
    if (o.notation == Options::Slash) {
        QString text = QStringLiteral("%1/%2/%3").arg(Steps::kgText(s.kg)).arg(s.reps).arg(qMax(1, s.sets));
        if (s.failed > 0)
            text += QStringLiteral(" (%1 ug)").arg(s.failed);
        p->setFont(big);
        w = QFontMetricsF(big, p->device()).horizontalAdvance(text);
        if (draw)
            p->drawText(QRectF(x, row.top(), w + pg.mm(1), row.height()), Qt::AlignLeft | Qt::AlignVCenter, text);
        return w;
    }

    const QString kg = Steps::kgText(s.kg);
    const QString reps = QString::number(s.reps);
    const QString sets = s.sets > 1 ? QString::number(s.sets) : QString();
    const QFontMetricsF fm(big, p->device());
    const double fracW = qMax(fm.horizontalAdvance(kg), fm.horizontalAdvance(reps)) + pg.mm(1);
    const double mid = row.center().y();

    if (draw) {
        p->setFont(big);
        p->drawText(QRectF(x, row.top(), fracW, mid - row.top()), Qt::AlignHCenter | Qt::AlignBottom, kg);
        p->drawLine(QPointF(x, mid), QPointF(x + fracW, mid));
        p->drawText(QRectF(x, mid, fracW, row.bottom() - mid), Qt::AlignHCenter | Qt::AlignTop, reps);
    }
    w = fracW;
    const QFontMetricsF sm(small, p->device());
    p->setFont(small);
    if (!sets.isEmpty()) {
        const double sw = sm.horizontalAdvance(sets) + pg.mm(0.8);
        if (draw)
            p->drawText(QRectF(x + fracW + pg.mm(0.3), row.top(), sw, row.height()),
                        Qt::AlignLeft | Qt::AlignVCenter, sets);
        w += sw;
    }
    if (s.failed > 0) {
        const QString f = QStringLiteral("(%1 ug)").arg(s.failed);
        if (draw)
            p->drawText(QRectF(x + w + pg.mm(0.5), row.top(), sm.horizontalAdvance(f) + pg.mm(1), row.height()),
                        Qt::AlignLeft | Qt::AlignVCenter, f);
        w += sm.horizontalAdvance(f) + pg.mm(1);
    }
    return w;
}

void drawSession(Page &pg, const Options &o, const Session &s)
{
    QPainter *p = pg.painter();
    const double W = pg.width();
    const double cTu = pg.mm(9), cWh = pg.mm(10), cMhg = pg.mm(11), cBw = pg.mm(10);
    const double cT = o.tonnage ? pg.mm(11) : 0;
    const double cContent = W - cTu - cWh - cMhg - cBw - cT;
    const double xContent = cTu, xWh = cTu + cContent, xMhg = xWh + cWh, xBw = xMhg + cMhg, xT = xBw + cBw;
    const double scale = o.fontNormal / 10.0;
    const double headH = pg.mm(6 * scale);
    const double weightH = pg.mm((o.notation == Options::Slash ? 6.5 : 10) * scale);
    const double textH = pg.mm(6.5 * scale);

    // The steps in as many lines as they need: each step's place from the
    // left and its line. Further right they would run over the figures.
    struct Place { double x; int line; };
    const double contentW = cContent - pg.mm(3), gap = pg.mm(5);
    const auto places = [&](const QList<Step> &steps, double *end) {
        QList<Place> list;
        double x = 0;
        int line = 0;
        for (const Step &st : steps) {
            const double w = drawStep(p, pg, o, 0, QRectF(0, 0, contentW, weightH), st, false);
            if (x > 0 && x + w > contentW) {
                x = 0;
                ++line;
            }
            list.append({x, line});
            x += w + gap;
        }
        if (end)
            *end = x;
        return list;
    };
    auto rowHeight = [&](const Entry &e) {
        if (e.kind != Entry::Weights)
            return textH;
        const QList<Place> list = places(e.steps, nullptr);
        return weightH * (list.isEmpty() ? 1 : list.last().line + 1);
    };
    double total = headH + o.blankPerSession * textH;
    for (const Entry &e : s.entries)
        total += rowHeight(e);
    // The session's note in as many lines as it needs
    const QString note = s.note.simplified();
    const QFont noteFont = font(o.fontNormal - 0.5, false, true);
    const int noteAlign = Qt::TextWordWrap | Qt::AlignVCenter | (o.sessionNoteCentered ? Qt::AlignHCenter : Qt::AlignLeft);
    double noteH = 0;
    if (!note.isEmpty()) {
        p->setFont(noteFont);
        const QRectF needed = p->boundingRect(QRectF(0, 0, W - pg.mm(3), pg.mm(1000)), Qt::TextWordWrap, note);
        noteH = qMax(textH, needed.height() + pg.mm(2));
        total += noteH;
    }
    // Keep a small session together; a long one may break between rows.
    pg.ensure(qMin(total, headH + weightH * 3) + pg.mm(4));

    auto drawRowGrid = [&](double top, double h) {
        p->setPen(QPen(Qt::black, pg.mm(0.25)));
        p->drawRect(QRectF(0, top, W, h));
        for (double x : {xContent, xWh, xMhg, xBw})
            p->drawLine(QPointF(x, top), QPointF(x, top + h));
        if (o.tonnage)
            p->drawLine(QPointF(xT, top), QPointF(xT, top + h));
    };

    auto drawHeader = [&]() {
        const double top = pg.y;
        if (o.sessionColor.isValid() && o.sessionColor != Qt::white)
            p->fillRect(QRectF(0, top, W, headH), o.sessionColor);
        drawRowGrid(top, headH);
        p->setFont(font(o.fontNormal - 0.5, true));
        p->drawText(QRectF(0, top, cTu, headH), Qt::AlignCenter, QStringLiteral("TÜ"));
        p->drawText(QRectF(xContent, top, cContent, headH), Qt::AlignCenter, sessionTitle(s));
        p->drawText(QRectF(xWh, top, cWh, headH), Qt::AlignCenter, QStringLiteral("WH"));
        p->drawText(QRectF(xMhg, top, cMhg, headH), Qt::AlignCenter, QStringLiteral("MHG"));
        p->drawText(QRectF(xBw, top, cBw, headH), Qt::AlignCenter, QStringLiteral("BW"));
        if (o.tonnage)
            p->drawText(QRectF(xT, top, cT, headH), Qt::AlignCenter, QStringLiteral("t"));
        pg.y += headH;
    };

    auto nextRow = [&](double h) {
        const double before = pg.y;
        pg.ensure(h);
        if (pg.y < before) // continued on a new page: repeat the header
            drawHeader();
    };

    drawHeader();
    for (const Entry &e : s.entries) {
        const double h = rowHeight(e);
        nextRow(h);
        const double top = pg.y;
        drawRowGrid(top, h);
        p->setFont(font(o.fontNormal, true));
        if (e.kind != Entry::FreeText)
            p->drawText(QRectF(0, top, cTu, h), Qt::AlignCenter, QString::number(e.exercise));

        const QRectF content(xContent + pg.mm(1.5), top + pg.mm(0.6), cContent - pg.mm(3),
                             h - pg.mm(1.2));
        if (e.kind == Entry::Weights) {
            double x = 0;
            const QList<Place> list = places(e.steps, &x);
            x += content.left();
            const auto line = [&](int i) {
                return QRectF(content.left(), content.top() + i * weightH, content.width(), weightH - pg.mm(1.2));
            };
            for (int i = 0; i < list.size(); ++i)
                drawStep(p, pg, o, content.left() + list[i].x, line(list[i].line), e.steps[i]);
            // The line's note after its steps, as far as there is room
            if (!e.note.isEmpty() && x < content.right() - pg.mm(8)) {
                p->setFont(font(o.fontSmall, false, true));
                const QRectF last = line(list.isEmpty() ? 0 : list.last().line);
                const QRectF room(x, last.top(), last.right() - x, last.height());
                p->drawText(room, Qt::AlignLeft | Qt::AlignVCenter,
                            QFontMetricsF(p->font(), p->device()).elidedText(e.note, Qt::ElideRight, room.width()));
            }
            const Stats stats = e.stats();
            p->setFont(font(o.fontNormal));
            p->drawText(QRectF(xWh, top, cWh, h), Qt::AlignCenter, num(stats.wh));
            p->drawText(QRectF(xMhg, top, cMhg, h), Qt::AlignCenter, num(stats.mhg));
            p->drawText(QRectF(xBw, top, cBw, h), Qt::AlignCenter, stats.bw > 0 ? Steps::kgText(stats.bw) : QString());
            if (o.tonnage)
                p->drawText(QRectF(xT, top, cT, h), Qt::AlignCenter, WeekReport::tonnageText(stats));
        } else {
            p->setFont(font(o.fontNormal));
            QString text = e.text;
            if (e.kind == Entry::ExerciseText) {
                const QString name = Catalog::name(e.exercise);
                text = text.isEmpty() ? name : name + QStringLiteral(": ") + text;
                if (!e.note.isEmpty())
                    text += QStringLiteral(" – ") + e.note;
                p->drawText(QRectF(xWh, top, cWh, h), Qt::AlignCenter, num(e.totalReps));
            }
            p->drawText(content, Qt::AlignLeft | Qt::AlignVCenter,
                        QFontMetricsF(p->font(), p->device())
                            .elidedText(text, Qt::ElideRight, content.width()));
        }
        pg.y += h;
    }
    // Empty rows for notes by hand
    for (int i = 0; i < o.blankPerSession; ++i) {
        nextRow(textH);
        drawRowGrid(pg.y, textH);
        pg.y += textH;
    }
    if (!note.isEmpty()) {
        pg.ensure(noteH);
        const double top = pg.y;
        p->setPen(QPen(Qt::black, pg.mm(0.25)));
        p->drawRect(QRectF(0, top, W, noteH));
        p->setFont(noteFont);
        p->drawText(QRectF(pg.mm(1.5), top, W - pg.mm(3), noteH), noteAlign, note);
        pg.y += noteH;
    }
    pg.y += pg.mm(4);
}

// f, smaller when the widest of the texts needs it to fit the width
QFont fitted(QFont f, const QStringList &texts, double width, QPaintDevice *device)
{
    double widest = 0;
    for (const QString &t : texts)
        widest = qMax(widest, QFontMetricsF(f, device).horizontalAdvance(t));
    if (widest > width)
        f.setPointSizeF(f.pointSizeF() * width / widest * 0.99);
    return f;
}

void drawSummary(Page &pg, const Options &o, const Week &week)
{
    const WeekSummary sum = week.summary();
    const int amkt = WeekReport::amktReps(week);
    const bool complexes = !sum.groups1to7.isEmpty();
    if (!complexes && amkt == 0)
        return;
    QPainter *p = pg.painter();
    const double W = pg.width();
    const double scale = o.fontNormal / 10.0;
    const double lineH = pg.mm(4.5 * scale);
    // An exercise's figures; where they would need a font too small to
    // read, its BW goes on a second line
    const double colW = W / Catalog::summaryGroups;
    const double textW = colW - pg.mm(1);
    const QFont body = font(o.fontSmall - 0.5);
    const auto figures = [&sum](bool twoLines) {
        QList<QStringList> columns;
        for (const GroupSummary &g : sum.groups) {
            QStringList lines;
            for (const ExerciseSummary &ex : g.exercises) {
                const QString first = QStringLiteral("%1  %2  %3").arg(ex.exercise).arg(ex.stats.wh).arg(ex.stats.mhg);
                const QString bw = QStringLiteral("%1  %2").arg(Steps::kgText(ex.stats.bw), ex.stats.bwRepsSets());
                if (twoLines)
                    lines << first << bw;
                else
                    lines << first + QStringLiteral("  ") + bw;
            }
            columns.append(lines);
        }
        return columns;
    };
    const auto all = [](const QList<QStringList> &columns) {
        QStringList texts;
        for (const QStringList &c : columns)
            texts += c;
        return texts;
    };
    QList<QStringList> columns = figures(false);
    QFont small = fitted(body, all(columns), textW, p->device());
    if (small.pointSizeF() < body.pointSizeF() * 0.8) {
        columns = figures(true);
        small = fitted(body, all(columns), textW, p->device());
    }
    int maxLines = 0;
    for (const QStringList &c : std::as_const(columns))
        maxLines = qMax(maxLines, int(c.size()));
    const double topH = pg.mm(6.5 * scale);
    const double headH = pg.mm(5.5 * scale);
    const double bodyH = qMax(1, maxLines) * lineH + pg.mm(1.5);
    pg.ensure(topH + (complexes ? headH + bodyH : 0) + pg.mm(2));

    p->setPen(QPen(Qt::black, pg.mm(0.25)));
    double top = pg.y;
    // K1-7 and K1-5, and the general strength exercises' reps when there
    // are any (AMKT, groups 8 and 9)
    QStringList cells;
    if (complexes)
        cells = {QStringLiteral("K1-7: ") + sum.groups1to7.summary(), QStringLiteral("K1-5: ") + sum.groups1to5.summary()};
    if (amkt > 0)
        cells.append(QStringLiteral("AMKT: %1Wh").arg(amkt));
    const double cellW = W / cells.size();
    p->drawRect(QRectF(0, top, W, topH));
    p->setFont(fitted(font(o.fontNormal, true), cells, cellW - pg.mm(4), p->device()));
    for (int i = 0; i < cells.size(); ++i) {
        if (i > 0)
            p->drawLine(QPointF(cellW * i, top), QPointF(cellW * i, top + topH));
        p->drawText(QRectF(cellW * i + pg.mm(2), top, cellW - pg.mm(4), topH), Qt::AlignLeft | Qt::AlignVCenter,
                    cells[i]);
    }
    top += topH;
    if (!complexes) {
        pg.y = top + pg.mm(4);
        return;
    }

    p->drawRect(QRectF(0, top, W, headH));
    p->drawRect(QRectF(0, top + headH, W, bodyH));
    for (int i = 1; i < Catalog::summaryGroups; ++i)
        p->drawLine(QPointF(colW * i, top), QPointF(colW * i, top + headH + bodyH));
    for (int i = 0; i < Catalog::summaryGroups; ++i) {
        const GroupSummary &g = sum.groups[i];
        const QRectF head(colW * i, top, colW, headH);
        p->setFont(font(o.fontSmall, true));
        QString title = QStringLiteral("K%1:").arg(g.group);
        if (g.stats.wh > 0)
            title += QStringLiteral(" %1").arg(g.stats.wh);
        p->drawText(head, Qt::AlignCenter, title);
        p->setFont(small);
        double y = top + headH + pg.mm(0.8);
        for (const QString &line : std::as_const(columns[i])) {
            p->drawText(QRectF(colW * i, y, colW, lineH), Qt::AlignCenter, line);
            y += lineH;
        }
    }
    pg.y = top + headH + bodyH + pg.mm(4);
}

} // namespace

namespace WeekReport {

QString tonnageText(const Stats &stats)
{
    return stats.tonnage > 0 ? QLocale(QLocale::German).toString(stats.tonnage / 1000.0, 'f', 2) : QString();
}

int amktReps(const Week &week)
{
    int reps = 0;
    for (const Session &s : week.sessions) {
        for (const Entry &e : s.entries) {
            const Exercise *ex = Catalog::find(e.exercise);
            if (!ex || (ex->group != 8 && ex->group != 9))
                continue;
            reps += e.kind == Entry::Weights ? e.stats().wh : e.kind == Entry::ExerciseText ? e.totalReps : 0;
        }
    }
    return reps;
}

QString loadLine(int load)
{
    const QString letter = Planning::loadText(load);
    if (letter.isEmpty())
        return {};
    const QString word = letter == QLatin1String("h")   ? QStringLiteral("hoch")
                         : letter == QLatin1String("m") ? QStringLiteral("mittel")
                         : letter == QLatin1String("g") ? QStringLiteral("gesenkt")
                                                        : letter;
    return QStringLiteral("Belastung: ") + word;
}

QString createdText(const QDate &day)
{
    return QStringLiteral("erstellt am ") + day.toString(QStringLiteral("dd.MM.yyyy"));
}

QPageLayout Options::pageLayout() const
{
    return QPageLayout(QPageSize(paper),
                       landscape ? QPageLayout::Landscape : QPageLayout::Portrait,
                       QMarginsF(marginLeft, marginTop, marginRight, marginBottom),
                       QPageLayout::Millimeter);
}

void render(QPagedPaintDevice *device, const Week &week, const Header &header, const Options &o)
{
    QPainter painter(device);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    QPainter *p = &painter;

    const QImage logo = o.logoPath.isEmpty() ? QImage() : QImage(o.logoPath);
    Page pg(device, &painter, [&]() {
        if (logo.isNull())
            return;
        // Faintly in the middle of the page, at most half its width
        const double w = qMin(double(device->width()) * 0.5, double(logo.width()) * 4);
        const double h = w * logo.height() / qMax(1, logo.width());
        p->save();
        p->setOpacity(0.08);
        p->drawImage(QRectF((device->width() - w) / 2, (device->height() - h) / 2, w, h), logo);
        p->restore();
    });
    const double W = pg.width();

    const double lineH = pg.mm(5.5 * o.fontNormal / 10.0);
    // When it was printed: which version of the plan hangs on the wall.
    // Between the trainer and the Verein, or below them when one is long
    const QString created = WeekReport::createdText(QDate::currentDate());
    const QString trainer = header.trainer.isEmpty() ? QString() : QStringLiteral("Trainer: ") + header.trainer;
    const double half = W / 2 - pg.mm(2);
    const double createdW = QFontMetricsF(font(o.fontSmall), p->device()).horizontalAdvance(created);
    const QFontMetricsF names(font(o.fontNormal), p->device());
    const bool beside = qMax(names.horizontalAdvance(trainer), names.horizontalAdvance(header.organisation))
                        < (W - createdW) / 2 - pg.mm(2);
    p->setFont(font(o.fontNormal));
    p->drawText(QRectF(0, 0, half, lineH), Qt::AlignLeft | Qt::AlignVCenter,
                names.elidedText(trainer, Qt::ElideRight, half));
    p->drawText(QRectF(W - half, 0, half, lineH), Qt::AlignRight | Qt::AlignVCenter,
                names.elidedText(header.organisation, Qt::ElideRight, half));
    if (!beside)
        pg.y += lineH;
    p->setFont(font(o.fontSmall));
    p->drawText(QRectF(0, pg.y, W, lineH), Qt::AlignCenter, created);
    pg.y += lineH;

    const double titleH = pg.mm(7 * o.fontLarge / 12.0);
    p->setFont(font(o.fontLarge, true));
    p->drawText(QRectF(0, pg.y, W, titleH), Qt::AlignCenter,
                week.variant == Variant::Plan ? QStringLiteral("WOCHENPLAN")
                                              : QStringLiteral("TRAININGSWOCHE (IST)"));
    pg.y += titleH;

    // Which kind of week it is, as the coach asked: under the title
    const QString load = WeekReport::loadLine(header.load);
    if (!load.isEmpty()) {
        p->setFont(font(o.fontNormal + 1, true));
        p->drawText(QRectF(0, pg.y, W, lineH), Qt::AlignCenter, load);
        pg.y += lineH;
    }

    p->setFont(font(o.fontNormal + 1, true));
    p->drawText(QRectF(0, pg.y, W / 2, lineH), Qt::AlignLeft | Qt::AlignVCenter, header.athleteName);
    p->drawText(QRectF(W / 2, pg.y, W / 2, lineH), Qt::AlignRight | Qt::AlignVCenter,
                QStringLiteral("Woche: ") + Weeks::label(week.monday));
    pg.y += lineH;
    p->setFont(font(o.fontSmall));
    p->drawText(QRectF(W / 2, pg.y, W / 2, pg.mm(4.5)), Qt::AlignRight | Qt::AlignVCenter,
                week.monday.toString(QStringLiteral("dd.MM.")) + QStringLiteral(" – ")
                    + week.monday.addDays(6).toString(QStringLiteral("dd.MM.yyyy")));
    pg.y += pg.mm(6) + o.blankHeader * lineH;

    bool any = false;
    for (const Session &s : week.sessions) {
        if (s.entries.isEmpty() && s.note.isEmpty())
            continue;
        drawSession(pg, o, s);
        any = true;
    }
    if (!any) {
        p->setFont(font(o.fontNormal, false, true));
        p->drawText(QRectF(0, pg.y, W, lineH), Qt::AlignLeft | Qt::AlignVCenter,
                    QStringLiteral("Keine Trainingseinheiten in dieser Woche."));
        pg.y += lineH * 2;
    }

    if (o.figures)
        drawSummary(pg, o, week);

    if (o.weekNote && (!week.note.isEmpty() || week.injured)) {
        QString note = week.note.trimmed();
        if (week.injured)
            note = QStringLiteral("verletzt/krank") + (note.isEmpty() ? QString() : QStringLiteral(" – ") + note);
        note = QStringLiteral("Bemerkung: ") + note;
        p->setFont(font(o.fontNormal));
        const int align = Qt::TextWordWrap | (o.weekNoteCentered ? Qt::AlignHCenter : Qt::AlignLeft);
        const QRectF needed = p->boundingRect(QRectF(0, pg.y, W, pg.mm(60)), align, note);
        pg.ensure(needed.height() + pg.mm(2));
        p->drawText(QRectF(0, pg.y, W, needed.height()), align, note);
        pg.y += needed.height() + pg.mm(2);
    }
    // Empty lines with rules, for notes by hand
    p->setPen(QPen(Qt::gray, pg.mm(0.2)));
    for (int i = 0; i < o.blankAfterNote; ++i) {
        pg.ensure(lineH * 1.4);
        pg.y += lineH * 1.4;
        p->drawLine(QPointF(0, pg.y), QPointF(W, pg.y));
    }
}

bool writePdf(const QString &path, const Week &week, const Header &header, const Options &options)
{
    return Report::savePdf(path, [&](QPdfWriter &writer) {
        writer.setTitle(QStringLiteral("Wochenplan %1 %2").arg(header.athleteName, Weeks::label(week.monday)));
        writer.setPageLayout(options.pageLayout());
        render(&writer, week, header, options);
    });
}

} // namespace WeekReport
