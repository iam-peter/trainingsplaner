import QtQuick
import TrainingsplanerStyle as Styles
import QtQuick.Controls
import QtQuick.Layouts
import Trainingsplaner

// Analyses: section analysis of an athlete, group analysis of a MAZ, data
// check, and charts.
Page {
    id: page

    property string athleteId

    // Picks the first athlete while none is chosen; off in the window,
    // which chooses for all pages
    property bool choosesAthlete: true

    function selectDefaultAthlete() {
        if (choosesAthlete && athleteId === "" && Store.selectableAthletes.length > 0)
            athleteId = Store.selectableAthletes[0].id
    }
    Component.onCompleted: selectDefaultAthlete()

    // For start options: "individual", "group", "check", "chart"
    function show(name) {
        tabs.currentIndex = ["individual", "group", "check", "chart"].indexOf(name) >= 0
                            ? ["individual", "group", "check", "chart"].indexOf(name) : 0
        if (tabs.currentIndex === 3) chartTab.reload()
    }

    // Plan.mazList is notified on every change of the plans, so the list
    // follows them (Plan.changed, a signal, made no dependency)
    readonly property var athleteMaz: athleteId !== "" ? (Plan.mazList, Plan.mazForAthlete(athleteId)) : []
    readonly property string defaultFrom: Store.weekLabel(Store.addWeeks(Store.mondayOf(Store.today()), -11))

    function individualParams() {
        return {
            athleteId: athleteId,
            mazId: iMaz.currentValue || "",
            from: iFrom.text, weeks: iWeeks.value,
            basis: iPlan.checked ? "P" : iItp.checked ? "T" : "I",
            reference: iZiel.checked ? "ziel" : iWk.checked ? "wk" : "kg",
            groups: iGroups.checked,
            competitionWeeks: iCompWeeks.checked,
            summary: iSummary.checked,
            compareMazId: iCompare.currentValue || "",
            compareBasis: ["I", "P", "T", "R"][iCompareBasis.currentIndex],
            allMaz: iAllMaz.checked,
            setSizes: iSetSizes.checked,
            minWeekBest: [0, 60, 70, 80, 90, 100][iWeekBest.currentIndex],
            loadExercise: iLoad.checked ? (parseInt(iLoadEx.text) || 0) : 0
        }
    }

    // In small windows the buttons at the right show their icons only,
    // their names as tips, as in the week
    readonly property bool compactBar: width < 1120

    header: AppToolBar {
        RowLayout {
            spacing: 8
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            AppTabBar {
                id: tabs
                objectName: "analysisTabs"
                Layout.preferredWidth: 560
                AppTabButton { text: "Individualanalyse" }
                AppTabButton { text: "Gruppenanalyse" }
                AppTabButton { text: "Datenprüfung" }
                AppTabButton { text: "Grafik" }
            }
            // The load over the cycle, against the ITP
            IconButton {
                objectName: "loadChartButton"
                iconName: "chart-line"
                text: "Belastungsverlauf"
                enabled: page.athleteId !== ""
                toolTip: "Gewicht und Wiederholungen über die Wochen des MAZ, gegen das ITP"
                onClicked: loadChart.show(page.athleteId, "", "", 1)
            }
            Item { Layout.fillWidth: true }
            // For what the tab shows: its report, or the chart
            IconButton {
                objectName: "copyButton"
                visible: page.report !== null
                enabled: page.report?.hasReport ?? false
                iconName: "copy"
                text: page.compactBar ? "" : "Kopieren"
                toolTip: "Die Tabellen für eine Tabellenkalkulation kopieren"
                onClicked: page.report.copyTables()
            }
            IconButton {
                iconName: "printer"
                text: page.compactBar ? "" : "Drucken"
                toolTip: page.compactBar ? "Drucken" : ""
                enabled: page.report === null || page.report.hasReport
                onClicked: page.report ? page.report.printReport() : analysisChart.printChart()
            }
            IconButton {
                objectName: "saveAsButton"
                iconName: "file-down"
                text: page.compactBar ? "" : "Speichern unter"
                toolTip: (page.compactBar ? "Speichern unter. " : "") + (page.report ? "Als PDF oder als CSV für eine Tabellenkalkulation" : "Die Grafik als PNG-Bild")
                enabled: page.report === null || page.report.hasReport
                onClicked: page.report ? page.report.saveAs() : analysisChart.saveImage()
            }
        }
    }

    LoadChartDialog {
        id: loadChart
        objectName: "loadChartDialog"
    }

    // The report of the tab shown, null on the chart
    readonly property ReportView report: [individualReport, groupReport, checkReport][tabs.currentIndex] ?? null

    StackLayout {
        anchors.fill: parent
        // Lined up with the toolbar above (8 px from the window edge)
        anchors.margins: 8
        currentIndex: tabs.currentIndex

        // Section analysis of one athlete
        RowLayout {
            spacing: 8
            ScrollView {
                // No overshoot at the ends
                Component.onCompleted: contentItem.boundsBehavior = Flickable.StopAtBounds
                Layout.preferredWidth: 330
                Layout.fillHeight: true
                contentWidth: availableWidth
                ColumnLayout {
                    width: parent.width
                    spacing: 8
                    Label { text: "Sportler"; font.bold: true }
                    ValueComboBox {
                        Layout.fillWidth: true
                        model: Store.selectableAthletes
                        value: page.athleteId
                        onChosen: (v) => page.athleteId = v
                    }
                    Label { text: "Zeitraum"; font.bold: true }
                    ComboBox {
                        id: iMaz
                        objectName: "individualMaz"
                        // Percent need a MAZ
                        onCurrentIndexChanged: if (currentIndex <= 0) iKg.checked = true
                        Layout.fillWidth: true
                        model: [{ id: "", displayName: "Wochen" }].concat(page.athleteMaz)
                        textRole: "displayName"
                        valueRole: "id"
                    }
                    RowLayout {
                        spacing: 8
                        visible: iMaz.currentIndex <= 0
                        Label { text: "ab" }
                        WeekField { id: iFrom; text: page.defaultFrom }
                        SpinBox { id: iWeeks; from: 1; to: 104; value: 12; editable: true }
                        Label { text: "Wochen" }
                    }
                    QuickRanges {
                        objectName: "individualRanges"
                        visible: iMaz.currentIndex <= 0
                        fromLabel: iFrom.text
                        weeks: iWeeks.value
                        onPicked: (from, weeks) => { iFrom.text = from; iWeeks.value = weeks }
                    }
                    CheckBox { id: iCompWeeks; text: "WK-Woche einschließen" }
                    Label { text: "Bezug"; font.bold: true }
                    RowLayout {
                        spacing: 8
                        RadioButton { id: iIst; text: "Ist"; checked: true }
                        RadioButton { id: iPlan; text: "Plan" }
                        RadioButton { id: iItp; text: "ITP" }
                    }
                    RowLayout {
                        spacing: 8
                        RadioButton { id: iKg; objectName: "individualKg"; text: "kg"; checked: true }
                        RadioButton { id: iZiel; objectName: "individualZiel"; text: "% MAZ-Ziel"; enabled: iMaz.currentIndex > 0 }
                        RadioButton { id: iWk; text: "% MAZ-WK"; enabled: iMaz.currentIndex > 0 }
                    }
                    CheckBox { id: iGroups; text: "Komplexe K1–K7 statt Übungen" }
                    CheckBox { id: iSummary; text: "Zusammenfassung (ohne Wochenwerte)" }
                    // IDA's "Min zum WoBW": only the steps at or above a
                    // share of the exercise's best weight of the week
                    RowLayout {
                        spacing: 8
                        enabled: !iItp.checked
                        Label { text: "Min zum WoBW" }
                        ComboBox {
                            id: iWeekBest
                            objectName: "weekBestBox"
                            Layout.fillWidth: true
                            model: ["alles", "60 %", "70 %", "80 %", "90 %", "100 %"]
                            ToolTip.visible: hovered
                            ToolTip.text: "Nur Laststufen ab diesem Anteil des Wochenbestwerts der Übung zählen"
                        }
                    }
                    Label { text: "Vergleich"; font.bold: true }
                    ComboBox {
                        id: iCompare
                        Layout.fillWidth: true
                        model: [{ id: "", displayName: "kein Vergleich" }].concat(Plan.mazList)
                        textRole: "displayName"
                        valueRole: "id"
                    }
                    ComboBox {
                        id: iCompareBasis
                        Layout.fillWidth: true
                        enabled: iCompare.currentIndex > 0
                        model: ["Ist", "Plan", "ITP", "Rahmenorientierung (RO)"]
                    }
                    CheckBox { id: iAllMaz; text: "Gesamtübersicht (alle MAZ)" }
                    // The heaviest weight in sets of 1 to 10 reps (Ist or Plan)
                    CheckBox {
                        id: iSetSizes
                        objectName: "setSizesBox"
                        text: "BW je Satzgröße (1–10 Wdh.)"
                        enabled: !iItp.checked
                    }
                    RowLayout {
                        spacing: 8
                        CheckBox { id: iLoad; text: "Laststufenanalyse TÜ" }
                        TextField { id: iLoadEx; implicitWidth: 44; text: "1"; enabled: iLoad.checked; validator: IntValidator { bottom: 1; top: 45 } }
                    }
                }
            }
            ReportView {
                id: individualReport
                objectName: "individualReport"
                Layout.fillWidth: true
                Layout.fillHeight: true
                request: page.athleteId !== "" ? page.individualParams() : null
                build: (p) => Analysis.individual(p)
                ready: iMaz.currentIndex > 0 || iFrom.monday !== ""
                emptyText: "Bitte einen Sportler wählen."
            }
        }

        // Group analysis of a MAZ
        RowLayout {
            spacing: 8
            ColumnLayout {
                // As wide as the settings of the other tabs: a layout would
                // otherwise share the width with the report
                Layout.fillWidth: false
                Layout.preferredWidth: 330
                Layout.alignment: Qt.AlignTop
                spacing: 8
                Label { text: "MAZ"; font.bold: true }
                ComboBox {
                    id: gMaz
                    Layout.fillWidth: true
                    model: Plan.mazList
                    textRole: "displayName"
                    valueRole: "id"
                }
                Label { text: "Auswertung"; font.bold: true }
                RadioButton { id: gOverview; text: "Gesamtübersicht"; checked: true }
                RadioButton { id: gVolume; text: "Umfangskennziffern" }
                RadioButton { id: gIntensity; text: "Intensitätskennziffern" }
                // The two weekly tables are of one exercise or one complex
                RowLayout {
                    spacing: 8
                    enabled: !gOverview.checked
                    CheckBox { id: gComplexes; objectName: "groupComplexes"; text: "Komplexe" }
                    ComboBox {
                        id: gComplex
                        objectName: "groupComplex"
                        visible: gComplexes.checked
                        model: ["K1", "K2", "K3", "K4", "K5", "K6", "K7", "K1-5", "K1-7"]
                        readonly property int complex: [1, 2, 3, 4, 5, 6, 7, 15, 17][currentIndex]
                        currentIndex: 8
                    }
                    Label { visible: !gComplexes.checked; text: "TÜ" }
                    TextField { id: gExercise; visible: !gComplexes.checked; implicitWidth: 44; text: "1"; validator: IntValidator { bottom: 1; top: 45 } }
                    Label {
                        Layout.fillWidth: true
                        visible: !gComplexes.checked
                        elide: Text.ElideRight
                        text: Store.exerciseName(parseInt(gExercise.text) || 0)
                        color: Styles.TokenInterface.semantics.text_muted
                    }
                }
                Label { text: "Bezug"; font.bold: true }
                RowLayout {
                    spacing: 8
                    RadioButton { id: gIst; text: "Ist"; checked: true }
                    RadioButton { id: gItp; objectName: "groupItp"; text: "ITP" }
                }
                RowLayout {
                    spacing: 8
                    // For the weights: not in the weekly volume
                    enabled: !gVolume.checked
                    RadioButton { id: gKg; text: "kg"; checked: true }
                    RadioButton { id: gZiel; text: "% MAZ-Ziel" }
                    RadioButton { id: gWk; text: "% MAZ-WK" }
                }
                CheckBox { id: gCompWeeks; text: "WK-Woche einschließen" }
            }
            ReportView {
                id: groupReport
                objectName: "groupReport"
                Layout.fillWidth: true
                Layout.fillHeight: true
                request: gMaz.currentIndex >= 0 ? {
                    mazId: gMaz.currentValue, mode: gVolume.checked ? 1 : gIntensity.checked ? 2 : 0,
                    exercise: parseInt(gExercise.text) || 1,
                    complex: gComplexes.checked ? gComplex.complex : 0,
                    itp: gItp.checked,
                    reference: gZiel.checked ? "ziel" : gWk.checked ? "wk" : "kg",
                    competitionWeeks: gCompWeeks.checked
                } : null
                build: (p) => Analysis.group(p)
                emptyText: "Bitte zuerst einen MAZ anlegen."
            }
        }

        // Which athletes have data
        RowLayout {
            spacing: 8
            ColumnLayout {
                // As wide as the settings of the other tabs: a layout would
                // otherwise share the width with the report
                Layout.fillWidth: false
                Layout.preferredWidth: 330
                Layout.alignment: Qt.AlignTop
                spacing: 8
                Label { text: "Zeitraum"; font.bold: true }
                RowLayout {
                    spacing: 8
                    Label { text: "ab" }
                    WeekField { id: cFrom; text: page.defaultFrom }
                    SpinBox { id: cWeeks; from: 1; to: 104; value: 12; editable: true }
                    Label { text: "Wochen" }
                }
                QuickRanges {
                    objectName: "checkRanges"
                    fromLabel: cFrom.text
                    weeks: cWeeks.value
                    onPicked: (from, weeks) => { cFrom.text = from; cWeeks.value = weeks }
                }
                RadioButton { id: cTraining; text: "Trainingsdaten"; checked: true }
                RadioButton { text: "Wettkämpfe" }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Styles.TokenInterface.semantics.text_muted
                    text: "Alle Sportler der Auswahl aus den Einstellungen (Kader, Männer/Frauen)."
                }
            }
            ReportView {
                id: checkReport
                objectName: "checkReport"
                Layout.fillWidth: true
                Layout.fillHeight: true
                request: ({
                    from: cFrom.text, weeks: cWeeks.value, mode: cTraining.checked ? 0 : 1,
                    athletes: Store.selectableAthletes
                })
                build: (p) => Analysis.dataCheck(p)
                ready: cFrom.monday !== ""
            }
        }

        // Charts
        ColumnLayout {
            id: chartTab
            objectName: "chartTab"
            spacing: 8
            property var first: ({})
            property var second: ({})
            // "Ist + Plan": the plan of the same athlete beside the Ist
            property var planned: ({})
            // The average of a group beside the athlete, as IDA's "Kader (Ø)"
            property var groupAverage: ({})
            // Groups to compare with: the athletes of a Kader or a Verein
            // (as they are today), or of a MAZ
            readonly property var groups: {
                const list = []
                const athletes = Store.athletes
                for (const art of ["Kader", "Verein"]) {
                    const values = [...new Set(athletes.map(a => a.attributes[art]).filter(v => v))].sort()
                    for (const v of values)
                        list.push({ name: art + " " + v, ids: athletes.filter(a => a.attributes[art] === v).map(a => a.id) })
                }
                for (const m of Plan.mazList)
                    list.push({ name: "MAZ " + m.displayName, ids: Plan.mazAthletes(m.id).map(a => a.athleteId) })
                return list
            }
            // Built when it shows, and again when the data or the athlete
            // change while it does; it was empty until a setting changed
            onVisibleChanged: if (visible) reload()
            Connections {
                target: Store
                function onDataVersionChanged() { if (chartTab.visible) chartTab.reload() }
            }
            Connections {
                target: page
                function onAthleteIdChanged() { if (chartTab.visible) chartTab.reload() }
            }
            function reload() {
                const ex = parseInt(chEx.text) || 1
                const common = {
                    exercise: ex, volume: chVolume.currentIndex,
                    basis: chPlan.checked ? "P" : chItp.checked ? "T" : "I",
                    reference: chZiel.checked ? "ziel" : chWk.checked ? "wk" : "kg",
                    from: chFrom.text, weeks: chWeeks.value
                }
                first = Analysis.series(Object.assign({ athleteId: page.athleteId, mazId: chMaz.currentValue || "" }, common))
                const group = groups[chGroupBox.currentIndex]
                groupAverage = chGroup.checked && group
                               ? Analysis.groupSeries(Object.assign({ athleteIds: group.ids, exclude: page.athleteId,
                                                                      mazId: chMaz.currentValue || "" }, common))
                               : ({})
                planned = chBoth.checked
                          ? Analysis.series(Object.assign({ athleteId: page.athleteId, mazId: chMaz.currentValue || "" },
                                                          common, { basis: "P" }))
                          : ({})
                second = chCompare.checked && chAthlete2.currentIndex >= 0
                         // "gleiche Wochen" are those of the first one's MAZ
                         ? Analysis.series(Object.assign({ athleteId: chAthlete2.currentValue,
                                                           mazId: chMaz2.currentValue || chMaz.currentValue || "" }, common))
                         : ({})
            }
            RowLayout {
                spacing: 8
                ValueComboBox {
                    implicitWidth: 180
                    model: Store.selectableAthletes
                    value: page.athleteId
                    // The chart follows the athlete (Connections above)
                    onChosen: (v) => page.athleteId = v
                }
                ComboBox {
                    id: chMaz
                    objectName: "chartMaz"
                    // Percent need a MAZ
                    onCurrentIndexChanged: if (currentIndex <= 0) chKg.checked = true
                    implicitWidth: 200
                    model: [{ id: "", displayName: "Wochen" }].concat(page.athleteMaz)
                    textRole: "displayName"
                    valueRole: "id"
                    onActivated: chartTab.reload()
                }
                WeekField { id: chFrom; objectName: "chartFrom"; visible: chMaz.currentIndex <= 0; text: page.defaultFrom; onEditingFinished: chartTab.reload(); onWeekPicked: chartTab.reload() }
                SpinBox { id: chWeeks; objectName: "chartWeeks"; visible: chMaz.currentIndex <= 0; from: 2; to: 104; value: 12; editable: true; onValueModified: chartTab.reload() }
                QuickRanges {
                    objectName: "chartRanges"
                    visible: chMaz.currentIndex <= 0
                    minimumWeeks: 2
                    fromLabel: chFrom.text
                    weeks: chWeeks.value
                    onPicked: (from, weeks) => { chFrom.text = from; chWeeks.value = weeks; chartTab.reload() }
                }
                Label { text: "TÜ" }
                TextField {
                    id: chEx
                    implicitWidth: 44
                    text: "1"
                    validator: IntValidator { bottom: 1; top: 45 }
                    onEditingFinished: chartTab.reload()
                }
                Label { text: Store.exerciseName(parseInt(chEx.text) || 0); color: Styles.TokenInterface.semantics.text_muted }
            }
            RowLayout {
                spacing: 8
                CheckBox { id: chMhg; text: "MHG"; checked: true }
                CheckBox { id: chBw; text: "BW"; checked: true }
                CheckBox { id: chTrend; text: "Trend"; checked: true }
                CheckBox { id: chValues; text: "Werte" }
                Label { text: "Umfang:" }
                ComboBox {
                    id: chVolume
                    implicitWidth: 150
                    model: ["–", "Wh pro TÜ", "Komplex 1", "Komplex 2", "Komplex 3", "Komplex 4", "Komplex 5",
                            "Komplex 6", "Komplex 7", "Komplex 1-5", "Komplex 1-7"]
                    currentIndex: 1
                    onActivated: chartTab.reload()
                }
                // Two choices in one row: without groups, the buttons of a row
                // exclude each other, and "% Ziel" took back "Plan"
                ButtonGroup { id: chartBasis }
                ButtonGroup { id: chartUnit }
                RadioButton { objectName: "chartIst"; text: "Ist"; ButtonGroup.group: chartBasis; checked: true; onToggled: chartTab.reload() }
                RadioButton { id: chPlan; objectName: "chartPlan"; text: "Plan"; ButtonGroup.group: chartBasis; onToggled: chartTab.reload() }
                // Both in one chart: the plan dashed
                RadioButton { id: chBoth; objectName: "chartBoth"; text: "Ist + Plan"; ButtonGroup.group: chartBasis; onToggled: chartTab.reload() }
                RadioButton { id: chItp; text: "ITP"; ButtonGroup.group: chartBasis; onToggled: chartTab.reload() }
                Item { Layout.preferredWidth: 8 }
                RadioButton { id: chKg; objectName: "chartKg"; text: "kg"; ButtonGroup.group: chartUnit; checked: true; onToggled: chartTab.reload() }
                RadioButton { id: chZiel; objectName: "chartZiel"; text: "% Ziel"; ButtonGroup.group: chartUnit; enabled: chMaz.currentIndex > 0; onToggled: chartTab.reload() }
                RadioButton { id: chWk; text: "% WK"; ButtonGroup.group: chartUnit; enabled: chMaz.currentIndex > 0; onToggled: chartTab.reload() }
            }
            RowLayout {
                spacing: 8
                CheckBox { id: chCompare; objectName: "chartCompare"; text: "Vergleich mit"; onToggled: chartTab.reload() }
                ComboBox {
                    id: chAthlete2
                    objectName: "chartAthlete2"
                    enabled: chCompare.checked
                    implicitWidth: 180
                    model: Store.selectableAthletes
                    textRole: "displayName"
                    valueRole: "id"
                    onActivated: chartTab.reload()
                }
                ComboBox {
                    id: chMaz2
                    enabled: chCompare.checked
                    implicitWidth: 200
                    model: [{ id: "", displayName: "gleiche Wochen" }].concat(chAthlete2.currentIndex >= 0 ? (Plan.mazList, Plan.mazForAthlete(chAthlete2.currentValue)) : [])
                    textRole: "displayName"
                    valueRole: "id"
                    onActivated: chartTab.reload()
                }
                Item { implicitWidth: 12 }
                // The average of a group, without the athlete compared
                CheckBox { id: chGroup; objectName: "chartGroup"; text: "Ø Gruppe"; onToggled: chartTab.reload() }
                ComboBox {
                    id: chGroupBox
                    objectName: "chartGroupBox"
                    enabled: chGroup.checked
                    implicitWidth: 240
                    model: chartTab.groups.map(g => g.name)
                    onActivated: chartTab.reload()
                }
                Label {
                    visible: chGroup.checked && chartTab.groupAverage.members !== undefined
                    text: chartTab.groupAverage.members === 1 ? "1 Sportler"
                          : (chartTab.groupAverage.members || 0) + " Sportler"
                    color: Styles.TokenInterface.semantics.text_muted
                }
            }
            TrendChart {
                id: analysisChart
                objectName: "analysisChart"
                documentTitle: "Grafik TÜ " + chEx.text
                Layout.fillWidth: true
                Layout.fillHeight: true
                labels: chartTab.first.labels || []
                showValues: chValues.checked
                leftTitle: chZiel.checked || chWk.checked ? "Intensität [%]" : "Intensität [kg]"
                rightTitle: "Umfang [Wh]"
                lines: {
                    const l = []
                    const two = chCompare.checked && chartTab.second.labels
                    const n1 = two ? " 1" : "", n2 = " 2"
                    const ist = chBoth.checked ? " Ist" : ""
                    if (chMhg.checked) l.push({ name: "MHG" + ist + n1, color: Styles.TokenInterface.semantics.chart_series[1], values: chartTab.first.mhg || [], trend: chTrend.checked })
                    if (chBw.checked) l.push({ name: "BW" + ist + n1, color: Styles.TokenInterface.semantics.primary_default, values: chartTab.first.bw || [], trend: chTrend.checked })
                    if (chBoth.checked && chMhg.checked) l.push({ name: "MHG Plan", color: Styles.TokenInterface.semantics.chart_series[1], values: chartTab.planned.mhg || [], trend: false, dashed: true })
                    if (chBoth.checked && chBw.checked) l.push({ name: "BW Plan", color: Styles.TokenInterface.semantics.primary_default, values: chartTab.planned.bw || [], trend: false, dashed: true })
                    if (two && chMhg.checked) l.push({ name: "MHG" + n2, color: Styles.TokenInterface.semantics.chart_series[2], values: chartTab.second.mhg || [], trend: chTrend.checked })
                    if (two && chBw.checked) l.push({ name: "BW" + n2, color: Styles.TokenInterface.semantics.chart_series[3], values: chartTab.second.bw || [], trend: chTrend.checked })
                    const avg = chGroup.checked && chartTab.groupAverage.labels
                    if (avg && chMhg.checked) l.push({ name: "MHG Ø", color: Styles.TokenInterface.semantics.chart_series[4], values: chartTab.groupAverage.mhg || [], trend: false })
                    if (avg && chBw.checked) l.push({ name: "BW Ø", color: Styles.TokenInterface.semantics.chart_series[0], values: chartTab.groupAverage.bw || [], trend: false })
                    return l
                }
                // The RTK's intensity band, while the weights are in % of the target
                bands: {
                    const band = chZiel.checked ? Plan.intensityBand(parseInt(chEx.text) || 0) : null
                    const n = (chartTab.first.labels || []).length
                    return band && band.has && n > 0
                           ? [{ name: band.name + " " + band.low + "–" + band.high + " %", color: "#16a34a",
                                lower: Array(n).fill(band.low), upper: Array(n).fill(band.high) }]
                           : []
                }
                bars: {
                    const b = []
                    if (chVolume.currentIndex > 0) {
                        b.push({ name: chVolume.currentText + (chBoth.checked ? " Ist" : ""), color: Styles.TokenInterface.semantics.chart_muted, values: chartTab.first.wh || [] })
                        if (chGroup.checked && chartTab.groupAverage.wh && chartTab.groupAverage.wh.length > 0)
                            b.push({ name: chVolume.currentText + " Ø", color: "#fcd34d", values: chartTab.groupAverage.wh })
                        if (chBoth.checked && chartTab.planned.wh)
                            b.push({ name: chVolume.currentText + " Plan", color: "#c4b5fd", values: chartTab.planned.wh })
                        if (chCompare.checked && chartTab.second.wh)
                            b.push({ name: chVolume.currentText + " 2", color: "#93c5fd", values: chartTab.second.wh })
                    }
                    return b
                }
            }
        }
    }
}
