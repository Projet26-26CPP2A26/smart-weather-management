#include "releveswidget.h"
#include "attestationdialog.h"
#include "connection.h"
#include "santestation.h"
#include "uicommun.h"

#include <QBarCategoryAxis>
#include <QBarSeries>
#include <QBarSet>
#include <QChart>
#include <QChartView>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QPdfWriter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSqlQueryModel>
#include <QTextDocument>
#include <QTextStream>
#include <QValueAxis>
#include <QVBoxLayout>

static const char *const COLONNES[] = {"TEMPERATURE", "HUMIDITE", "PRESSION", "VITESSE_VENT"};
static const char *const NOMS[] = {"Température (°C)", "Humidité (%)", "Pression (hPa)", "Vent (km/h)", "Pluie (mm)"};

RelevesWidget::RelevesWidget(QWidget *parent) : QWidget(parent)
{
    auto *racine = new QVBoxLayout(this);
    racine->setContentsMargins(0, 0, 8, 8);
    auto *carte = nouvelleCarte();
    racine->addWidget(carte);
    auto *l = new QVBoxLayout(carte);
    l->setContentsMargins(18, 16, 18, 16);
    l->setSpacing(12);

    m_station = new QComboBox;
    m_station->setMinimumWidth(220);
    m_periode = new QCheckBox("Du");
    m_du = new QDateEdit(QDate::currentDate().addMonths(-1));
    m_au = new QDateEdit(QDate::currentDate());
    m_tri = new QComboBox;
    m_tri->addItem("Plus récents", "r.HORODATAGE DESC, r.ID_RELEVE DESC");
    m_tri->addItem("Plus anciens", "r.HORODATAGE, r.ID_RELEVE");
    m_tri->addItem("Température décroissante", "r.TEMPERATURE DESC NULLS LAST");
    m_tri->addItem("Température croissante", "r.TEMPERATURE NULLS LAST");
    auto *f = new QHBoxLayout;
    f->addWidget(m_station);
    f->addSpacing(10);
    f->addWidget(m_periode);
    for (auto *d : {m_du, m_au}) {
        d->setDisplayFormat("dd/MM/yyyy");
        reglerCalendrier(d);
        d->setEnabled(false);
        connect(m_periode, &QCheckBox::toggled, d, &QWidget::setEnabled);
        connect(d, &QDateEdit::dateChanged, this, &RelevesWidget::rafraichir);
    }
    f->addWidget(m_du);
    f->addWidget(new QLabel("au"));
    f->addWidget(m_au);
    f->addStretch();
    f->addWidget(m_tri);
    l->addLayout(f);

    auto *b = new QHBoxLayout;
    auto bouton = [&](const QString &texte, const char *style, auto action) {
        auto *p = new QPushButton(texte);
        p->setObjectName(style);
        p->setCursor(Qt::PointingHandCursor);
        connect(p, &QPushButton::clicked, this, action);
        b->addWidget(p);
    };
    bouton("Ajouter", "", [this] { editer(false); });
    bouton("Modifier", "secondary", [this] { editer(true); });
    bouton("Supprimer", "danger", [this] { supprimer(); });
    b->addStretch();
    bouton("Exporter PDF / CSV", "secondary", [this] { exporter(); });
    bouton("Histogramme", "secondary", [this] { histogramme(); });
    bouton("Anomalies capteurs", "innovant", [this] {
        QDialog d(this);
        d.setWindowTitle("Détection d'anomalies de capteurs");
        d.resize(820, 460);
        auto *t = new QPlainTextEdit(anomalies());
        t->setReadOnly(true);
        (new QVBoxLayout(&d))->addWidget(t);
        d.exec();
    });
    bouton("Attestation météo", "innovant", [this] { AttestationDialog(this).exec(); });
    l->addLayout(b);

    m_modele = new QSqlQueryModel(this);
    m_table = nouvelleTable(m_modele, 2, {}, {0, 9});
    l->addWidget(m_table, 1);

    connect(m_table, &QTableView::doubleClicked, this, [this] { editer(true); });
    connect(m_station, &QComboBox::currentIndexChanged, this, &RelevesWidget::rafraichir);
    connect(m_tri, &QComboBox::currentIndexChanged, this, &RelevesWidget::rafraichir);
    connect(m_periode, &QCheckBox::toggled, this, &RelevesWidget::rafraichir);
}

// ----------------------------------------------------------------- Lecture
void RelevesWidget::chargerStations()
{
    const QVariant choisie = m_station->currentData();
    const QSignalBlocker silence(m_station);
    m_station->clear();
    m_station->addItem("Toutes les stations", 0);
    QSqlQuery q("SELECT ID_STATION, NOM_STATION FROM STATION ORDER BY NOM_STATION");
    while (q.next()) m_station->addItem(q.value(1).toString(), q.value(0).toInt());
    m_station->setCurrentIndex(qMax(0, m_station->findData(choisie)));
}

QSqlQuery RelevesWidget::executer(const QString &sql, const QVariantList &valeurs)
{
    QSqlQuery q;
    q.prepare(sql);
    for (const auto &v : valeurs) q.addBindValue(v);
    if (!q.exec()) QMessageBox::warning(this, "Relevés météo", texteErreur(q.lastError()));
    return q;
}

QString RelevesWidget::filtre(QVariantList &v) const
{
    QStringList c{"1 = 1"};
    if (m_station->currentData().toInt()) { c << "r.ID_STATION = ?"; v << m_station->currentData(); }
    if (m_periode->isChecked()) {
        c << "r.HORODATAGE >= ? AND r.HORODATAGE < ?";
        v << QDateTime(m_du->date(), QTime(0, 0)) << QDateTime(m_au->date().addDays(1), QTime(0, 0));
    }
    return " WHERE " + c.join(" AND ");
}

void RelevesWidget::rafraichir()
{
    chargerStations();
    QVariantList v;
    const QString ou = filtre(v);
    m_modele->setQuery(executer("SELECT r.ID_RELEVE, r.HORODATAGE, s.NOM_STATION, r.TEMPERATURE, r.HUMIDITE, r.PRESSION, "
                                "r.VITESSE_VENT, " + QString(PLUIE_MM) + ", r.MODE_COLLECTE, r.ID_STATION "
                                "FROM RELEVE_METEO r JOIN STATION s ON s.ID_STATION = r.ID_STATION" + ou +
                                " ORDER BY " + m_tri->currentData().toString(), v));
    const QStringList titres = {"N°", "Date et heure", "Station", NOMS[0], NOMS[1], NOMS[2], NOMS[3], NOMS[4], "Collecte", "N° station"};
    for (int c = 0; c < titres.size(); ++c) m_modele->setHeaderData(c, Qt::Horizontal, titres[c]);
}

int RelevesWidget::ligne() const
{
    const auto s = m_table->selectionModel()->selectedRows();
    return s.isEmpty() ? -1 : s.first().row();
}

// ----------------------------------------------------------------- Saisie
void RelevesWidget::editer(bool modification)
{
    const int r = modification ? ligne() : -1;
    if (modification && r < 0) { QMessageBox::information(this, "Modifier", "Sélectionnez un relevé."); return; }
    auto val = [&](int c) { return m_modele->index(r, c).data(); };

    QDialog d(this);
    d.setWindowTitle(modification ? "Modifier le relevé" : "Nouveau relevé");
    d.setMinimumWidth(420);
    auto *form = new QFormLayout(&d);
    auto *station = new QComboBox;
    for (int i = 1; i < m_station->count(); ++i) station->addItem(m_station->itemText(i), m_station->itemData(i));
    auto *heure = new QDateTimeEdit(QDateTime::currentDateTime());
    heure->setDisplayFormat("dd/MM/yyyy HH:mm");
    reglerCalendrier(heure);
    form->addRow("Station", station);
    form->addRow("Date et heure", heure);
    // La valeur la plus basse de chaque champ signifie « non mesuré » (NULL dans la base)
    const double mini[] = {-60, -1, 799, -1, -1}, maxi[] = {70, 100, 1100, 400, 2000};
    QDoubleSpinBox *champs[5];
    for (int i = 0; i < 5; ++i) {
        champs[i] = new QDoubleSpinBox;
        champs[i]->setRange(mini[i], maxi[i]);
        champs[i]->setDecimals(1);
        champs[i]->setSpecialValueText("non mesuré");
        champs[i]->setValue(mini[i]);
        if (modification && !val(3 + i).isNull()) champs[i]->setValue(val(3 + i).toDouble());
        form->addRow(NOMS[i], champs[i]);
    }
    if (modification) {
        station->setCurrentIndex(station->findData(val(9).toInt()));
        heure->setDateTime(val(1).toDateTime());
    } else if (m_station->currentIndex() > 0) {
        station->setCurrentIndex(m_station->currentIndex() - 1);
    }
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Save)->setText("Enregistrer");
    bb->button(QDialogButtonBox::Cancel)->setText("Annuler");
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted) return;

    if (heure->dateTime() > QDateTime::currentDateTime().addSecs(60)) {
        QMessageBox::warning(this, "Relevé", "La date du relevé ne peut pas être dans le futur.");
        return;
    }
    QVariantList v{station->currentData(), heure->dateTime()};
    QStringList poses;                                  // NULL ecrit en clair : ODBC refuse de le lier sans type
    int mesures = 0;
    for (int i = 0; i < 5; ++i) {
        const bool vide = champs[i]->value() <= mini[i];
        poses << (vide ? "NULL" : "?");
        if (!vide) { v << champs[i]->value(); ++mesures; }
    }
    if (!mesures) { QMessageBox::warning(this, "Relevé", "Renseignez au moins une mesure."); return; }

    // Nouvelle mesure comparee a l'historique de la station
    QStringList suspects;
    for (int i = 0; !modification && i < 4; ++i) {
        if (poses[i] == "NULL") continue;
        QSqlQuery h = executer(QString("SELECT AVG(%1), STDDEV(%1), COUNT(%1) FROM RELEVE_METEO WHERE ID_STATION = ?").arg(COLONNES[i]),
                               {station->currentData()});
        if (h.next() && h.value(2).toInt() >= 10 && h.value(1).toDouble() > 0
            && qAbs(champs[i]->value() - h.value(0).toDouble()) > 3 * h.value(1).toDouble())
            suspects << QString("%1 = %2 (moyenne %3)").arg(NOMS[i]).arg(champs[i]->value()).arg(h.value(0).toDouble(), 0, 'f', 1);
    }

    QSqlQuery q;
    if (modification) {
        // Pluie laissee vide : on garde la base telle quelle (valeur brute de la carte meteo)
        q = executer(QString("UPDATE RELEVE_METEO SET ID_STATION = ?, HORODATAGE = ?, TEMPERATURE = %1, HUMIDITE = %2, PRESSION = %3, "
                             "VITESSE_VENT = %4, PRECIPITATION = %5 WHERE ID_RELEVE = ?")
                         .arg(poses[0], poses[1], poses[2], poses[3], poses[4] == "NULL" && val(7).isNull() ? "PRECIPITATION" : poses[4]),
                     v << val(0));
    } else {
        q = executer("INSERT INTO RELEVE_METEO (ID_RELEVE, ID_STATION, HORODATAGE, TEMPERATURE, HUMIDITE, PRESSION, VITESSE_VENT, "
                     "PRECIPITATION, MODE_COLLECTE) VALUES ((SELECT NVL(MAX(ID_RELEVE), 0) + 1 FROM RELEVE_METEO), ?, ?, "
                     + poses.join(", ") + ", 'Manuel')", v);
    }
    rafraichir();
    if (q.isActive() && !suspects.isEmpty())
        QMessageBox::warning(this, "Valeur inhabituelle", "Capteur ou saisie à vérifier (" + station->currentText() + ") :\n\n" + suspects.join("\n"));
}

void RelevesWidget::supprimer()
{
    const int r = ligne();
    if (r < 0) { QMessageBox::information(this, "Supprimer", "Sélectionnez un relevé."); return; }
    if (QMessageBox::question(this, "Supprimer", QString("Supprimer définitivement le relevé du %1 (%2) ?")
                                  .arg(texteCellule(m_modele->index(r, 1).data()), m_modele->index(r, 2).data().toString())) != QMessageBox::Yes)
        return;
    executer("DELETE FROM RELEVE_METEO WHERE ID_RELEVE = ?", {m_modele->index(r, 0).data()});
    rafraichir();
}

// ----------------------------------------------------------------- Exports
void RelevesWidget::exporter()
{
    const QString chemin = QFileDialog::getSaveFileName(this, "Exporter le bilan climatique", "bilan_climatique.pdf", "PDF (*.pdf);;CSV (*.csv)");
    if (chemin.isEmpty()) return;
    const bool ok = chemin.endsWith(".csv", Qt::CaseInsensitive) ? ecrireCsv(chemin) : ecrirePdf(chemin);
    if (ok) QMessageBox::information(this, "Export", "Fichier généré :\n" + chemin);
    else QMessageBox::warning(this, "Export", "Impossible d'écrire le fichier (est-il déjà ouvert ?) :\n" + chemin);
}

bool RelevesWidget::ecrireCsv(const QString &chemin)
{
    QFile f(chemin);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    while (m_modele->canFetchMore()) m_modele->fetchMore();
    QTextStream out(&f);
    out.setGenerateByteOrderMark(true);                 // accents corrects dans Excel
    for (int r = -1; r < m_modele->rowCount(); ++r) {
        QStringList l;
        for (int c = 0; c < 9; ++c) {
            const QVariant v = r < 0 ? m_modele->headerData(c, Qt::Horizontal) : m_modele->index(r, c).data();
            const bool nombre = r >= 0 && c >= 3 && c <= 7;
            l << (nombre ? v.toString().replace('.', ',') : '"' + texteCellule(v).replace("\"", "\"\"") + '"');
        }
        out << l.join(';') << "\n";
    }
    return true;
}

bool RelevesWidget::ecrirePdf(const QString &chemin)
{
    const int MAXI = 300;                               // une carte Arduino envoie 1200 releves par heure
    while (m_modele->canFetchMore() && m_modele->rowCount() < MAXI) m_modele->fetchMore();
    const QString tete = "<tr bgcolor='#dfe6ee'>";
    QString h = "<h1 align='center'>Bilan climatique</h1><p>Station : <b>" + m_station->currentText().toHtmlEscaped() + "</b>, généré le "
                + QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm") + "</p>";
    if (m_periode->isChecked()) h += "<p>Période : du " + m_du->text() + " au " + m_au->text() + "</p>";
    h += "<h2>Synthèse mensuelle</h2><table border='1' cellpadding='4' cellspacing='0' width='100%'>" + tete
         + "<th>Mois</th><th>T min</th><th>T moyenne</th><th>T max</th><th>Pluie (mm)</th></tr>";
    QVariantList v;
    const QString ou = filtre(v);
    QSqlQuery q = executer("SELECT TO_CHAR(r.HORODATAGE, 'MM/YYYY'), MIN(r.TEMPERATURE), AVG(r.TEMPERATURE), MAX(r.TEMPERATURE), SUM("
                           + QString(PLUIE_MM) + ") FROM RELEVE_METEO r" + ou
                           + " GROUP BY TO_CHAR(r.HORODATAGE, 'MM/YYYY') ORDER BY MIN(r.HORODATAGE)", v);
    while (q.next()) {
        h += "<tr align='center'><td>" + q.value(0).toString() + "</td>";
        for (int i = 1; i < 5; ++i) h += "<td>" + (q.value(i).isNull() ? "-" : QString::number(q.value(i).toDouble(), 'f', 1)) + "</td>";
        h += "</tr>";
    }
    h += "</table><h2>Détail des relevés</h2>";
    const int n = qMin(MAXI, m_modele->rowCount());
    if (m_modele->rowCount() > n || m_modele->canFetchMore())
        h += QString("<p>Les %1 premiers relevés de la liste. L'export CSV les contient tous.</p>").arg(n);
    h += "<table border='1' cellpadding='3' cellspacing='0' width='100%'>" + tete;
    for (int c = 1; c < 9; ++c) h += "<th>" + m_modele->headerData(c, Qt::Horizontal).toString() + "</th>";
    h += "</tr>";
    for (int r = 0; r < n; ++r) {
        h += "<tr align='center'>";
        for (int c = 1; c < 9; ++c) h += "<td>" + texteCellule(m_modele->index(r, c).data()).toHtmlEscaped() + "</td>";
        h += "</tr>";
    }
    return ecrireHtmlPdf(h + "</table>", chemin);
}

// ----------------------------------------------------------------- Analyses
void RelevesWidget::histogramme()
{
    bool ok;
    const bool temp = QInputDialog::getItem(this, "Histogramme", "Grandeur :", {"Températures", "Précipitations"}, 0, false, &ok) == "Températures";
    if (!ok) return;
    const QString p = QInputDialog::getItem(this, "Histogramme", "Période :", {"Jour", "Mois", "Année"}, 1, false, &ok);
    if (!ok) return;
    const QString format = p == "Jour" ? "YYYY-MM-DD" : p == "Mois" ? "YYYY-MM" : "YYYY";
    QVariantList v;
    const QString ou = filtre(v);
    QSqlQuery q = executer(QString("SELECT * FROM (SELECT TO_CHAR(r.HORODATAGE, '%1') P, %2 FROM RELEVE_METEO r%3 AND %4 IS NOT NULL "
                                   "GROUP BY TO_CHAR(r.HORODATAGE, '%1') ORDER BY P DESC) WHERE ROWNUM <= 15 ORDER BY P")
                               .arg(format, temp ? "MIN(TEMPERATURE), AVG(TEMPERATURE), MAX(TEMPERATURE)" : QString("SUM(%1)").arg(PLUIE_MM),
                                    ou, temp ? "TEMPERATURE" : PLUIE_MM), v);
    QList<QBarSet *> barres;
    for (const char *n : temp ? QList<const char *>{"Minimale", "Moyenne", "Maximale"} : QList<const char *>{"Pluie (mm)"}) barres << new QBarSet(n);
    QStringList periodes;
    while (q.next()) {
        periodes << q.value(0).toString();
        for (int i = 0; i < barres.size(); ++i) *barres[i] << q.value(i + 1).toDouble();
    }
    if (periodes.isEmpty()) { qDeleteAll(barres); QMessageBox::information(this, "Histogramme", "Aucune mesure pour ce filtre."); return; }
    auto *serie = new QBarSeries;
    serie->append(barres);
    auto *g = new QChart;
    g->addSeries(serie);
    g->setTitle(QString(temp ? "Températures par %1 : %2" : "Pluie cumulée par %1 : %2").arg(p.toLower(), m_station->currentText()));
    auto *x = new QBarCategoryAxis;
    x->append(periodes);
    auto *y = new QValueAxis;
    y->setTitleText(temp ? "°C" : "mm");
    g->addAxis(x, Qt::AlignBottom);
    g->addAxis(y, Qt::AlignLeft);
    serie->attachAxis(x);
    serie->attachAxis(y);
    y->applyNiceNumbers();
    QDialog d(this);
    d.setWindowTitle("Histogramme");
    d.resize(860, 520);
    auto *vue = new QChartView(g);
    vue->setRenderHint(QPainter::Antialiasing);
    (new QVBoxLayout(&d))->addWidget(vue);
    d.exec();
}

QString RelevesWidget::anomalies()
{
    QStringList lignes;
    int total = 0;
    for (int i = 0; i < 4; ++i) {
        QSqlQuery q = executer(QString("SELECT x.*, COUNT(*) OVER () FROM (SELECT s.NOM_STATION, r.HORODATAGE, r.%1 V, "
                                       "AVG(r.%1) OVER (PARTITION BY r.ID_STATION) M, STDDEV(r.%1) OVER (PARTITION BY r.ID_STATION) E "
                                       "FROM RELEVE_METEO r JOIN STATION s ON s.ID_STATION = r.ID_STATION WHERE r.%1 IS NOT NULL "
                                       "AND NVL(r.MODE_COLLECTE, '-') <> 'Simulation') x WHERE E > 0 AND ABS(V - M) > 3 * E "
                                       "ORDER BY HORODATAGE DESC").arg(COLONNES[i]));
        for (int n = 0; q.next(); ++n) {
            if (!n) total += q.value(5).toInt();
            if (n >= 50) break;                         // les 50 dernieres de chaque grandeur suffisent
            lignes << QString("%1 | %2 | %3 = %4 (moyenne %5, écart-type %6)")
                          .arg(texteCellule(q.value(1)), q.value(0).toString(), NOMS[i]).arg(q.value(2).toDouble(), 0, 'f', 1)
                          .arg(q.value(3).toDouble(), 0, 'f', 1).arg(q.value(4).toDouble(), 0, 'f', 1);
        }
    }
    if (!total) return "Aucune anomalie : toutes les mesures sont cohérentes avec l'historique de leur station.";
    return QString("%1 mesure(s) à plus de 3 écarts-types de la moyenne de leur station, capteur à vérifier%2 :\n\n")
               .arg(total).arg(total > lignes.size() ? QString(" (les %1 plus récentes)").arg(lignes.size()) : "")
           + lignes.join("\n");
}
