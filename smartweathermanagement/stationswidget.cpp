#include "stationswidget.h"
#include "attestationdialog.h"
#include "connection.h"
#include "uicommun.h"

#include <QChart>
#include <QChartView>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPieSeries>
#include <QProgressBar>
#include <QPushButton>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>

StationsWidget::StationsWidget(QWidget *parent) : QWidget(parent)
{
    auto *racine = new QVBoxLayout(this);
    racine->setContentsMargins(0, 0, 8, 8);
    auto *carte = nouvelleCarte();
    racine->addWidget(carte);
    auto *l = new QVBoxLayout(carte);
    l->setContentsMargins(18, 16, 18, 16);
    l->setSpacing(12);

    m_recherche = new QLineEdit;
    m_recherche->setPlaceholderText("Rechercher par nom, type ou gouvernorat");
    m_recherche->setClearButtonEnabled(true);
    m_tri = new QComboBox;
    m_tri->addItem("Trier : Nom", "s.NOM_STATION");
    m_tri->addItem("Trier : Altitude", "s.ALTITUDE, s.NOM_STATION");
    m_tri->addItem("Trier : Type", "s.TYPE_STATION, s.NOM_STATION");
    m_tri->addItem("Trier : Gouvernorat", "s.GOUVERNORAT, s.NOM_STATION");
    auto *f = new QHBoxLayout;
    f->addWidget(m_recherche, 1);
    f->addWidget(m_tri);
    l->addLayout(f);

    auto *b = new QHBoxLayout;
    auto bouton = [&](const QString &texte, const char *style, auto methode) {
        auto *p = new QPushButton(texte);
        p->setObjectName(style);
        p->setCursor(Qt::PointingHandCursor);
        connect(p, &QPushButton::clicked, this, methode);
        b->addWidget(p);
    };
    bouton("Ajouter", "", [this] { editer(false); });
    bouton("Modifier", "secondary", [this] { editer(true); });
    bouton("Supprimer", "danger", [this] { supprimer(); });
    b->addStretch();
    bouton("Exporter PDF / CSV", "secondary", [this] { exporter(); });
    bouton("Statistiques", "secondary", [this] { statistiques(); });
    bouton("Où installer ?", "innovant", [this] { suggestion(); });
    bouton("Heartbeat Score", "innovant", [this] { afficherHeartbeat(); });
    l->addLayout(b);

    m_modele = new QSqlQueryModel(this);
    m_table = nouvelleTable(m_modele, 1, {5, 9}, {0, 4, 11});
    l->addWidget(m_table, 1);
    connect(m_table, &QTableView::doubleClicked, this, [this] { editer(true); });
    connect(m_recherche, &QLineEdit::textChanged, this, &StationsWidget::rafraichir);
    connect(m_tri, &QComboBox::currentIndexChanged, this, &StationsWidget::rafraichir);
}

// Une ligne par station, reliee aux autres modules : equipements, interventions, alertes, derniere mesure
void StationsWidget::rafraichir()
{
    QSqlQuery q;
    q.prepare(
        "SELECT s.ID_STATION, s.NOM_STATION, s.TYPE_STATION, s.GOUVERNORAT, s.ALTITUDE, s.STATUT, "
        "(SELECT COUNT(*) FROM EQUIPEMENT e WHERE e.ID_STATION = s.ID_STATION), "
        "(SELECT COUNT(*) FROM EQUIPEMENT e WHERE e.ID_STATION = s.ID_STATION AND e.STATUT = 'En panne'), "
        "(SELECT COUNT(*) FROM INTERVENTION i WHERE i.ID_STATION = s.ID_STATION AND i.ARCHIVE = 0 "
        "  AND i.STATUT IN ('Planifiée', 'En cours')), "
        "(SELECT MIN(a.NIVEAU_SEVERITE) KEEP (DENSE_RANK FIRST ORDER BY CASE a.NIVEAU_SEVERITE WHEN 'Rouge' THEN 1 "
        "  WHEN 'Orange' THEN 2 ELSE 3 END) FROM ALERTES a WHERE a.ID_STATION = s.ID_STATION AND a.STATUT = 'En cours' "
        "  AND a.DATE_FIN >= SYSDATE), "
        "(SELECT MAX(r.TEMPERATURE) KEEP (DENSE_RANK LAST ORDER BY r.HORODATAGE, r.ID_RELEVE) || ' °C · ' "
        "  || TO_CHAR(MAX(r.HORODATAGE), 'DD/MM HH24:MI') FROM RELEVE_METEO r WHERE r.ID_STATION = s.ID_STATION AND r.TEMPERATURE IS NOT NULL "
        "  HAVING COUNT(*) > 0), s.DATE_INSTALLATION "
        "FROM STATION s WHERE UPPER(s.NOM_STATION || ' ' || s.TYPE_STATION || ' ' || s.GOUVERNORAT) LIKE ? ORDER BY "
        + m_tri->currentData().toString());
    q.addBindValue("%" + m_recherche->text().trimmed().toUpper() + "%");
    if (!q.exec()) QMessageBox::warning(this, "Stations", texteErreur(q.lastError()));
    m_modele->setQuery(std::move(q));
    const QStringList titres = {"N°", "Station", "Type", "Gouvernorat", "Alt. (m)", "Statut", "Équip.", "En panne",
                                "Interv.", "Alerte", "Dernière mesure", "Installée le"};
    for (int c = 0; c < titres.size(); ++c) m_modele->setHeaderData(c, Qt::Horizontal, titres[c]);
}

int StationsWidget::idChoisi() const
{
    const auto s = m_table->selectionModel()->selectedRows();
    return s.isEmpty() ? 0 : m_modele->index(s.first().row(), 0).data().toInt();
}

// ----------------------------------------------------------------- Saisie
QString StationsWidget::enregistrer(int id, const QString &nom, const QString &type, const QString &gouvernorat,
                                    double altitude, const QString &statut, const QDate &installation)
{
    if (nom.trimmed().isEmpty()) return "Le nom de la station est obligatoire.";
    if (installation > QDate::currentDate()) return "La date d'installation ne peut pas être dans le futur.";
    QSqlQuery d;
    d.prepare("SELECT COUNT(*) FROM STATION WHERE UPPER(NOM_STATION) = ? AND ID_STATION <> ?");
    d.addBindValue(nom.trimmed().toUpper());
    d.addBindValue(id);
    if (d.exec() && d.next() && d.value(0).toInt()) return "Une station porte déjà ce nom.";
    d.finish();
    QSqlQuery q;
    q.prepare(id ? "UPDATE STATION SET NOM_STATION = ?, TYPE_STATION = ?, GOUVERNORAT = ?, ALTITUDE = ?, STATUT = ?, "
                   "DATE_INSTALLATION = ? WHERE ID_STATION = ?"
                 : "INSERT INTO STATION (NOM_STATION, TYPE_STATION, GOUVERNORAT, ALTITUDE, STATUT, DATE_INSTALLATION, ID_STATION) "
                   "VALUES (?, ?, ?, ?, ?, ?, (SELECT NVL(MAX(ID_STATION), 0) + 1 FROM STATION))");
    for (const QVariant &v : QVariantList{nom.trimmed(), type, gouvernorat, altitude, statut, QDateTime(installation, QTime(0, 0))}) q.addBindValue(v);
    if (id) q.addBindValue(id);
    return q.exec() ? QString() : texteErreur(q.lastError());
}

void StationsWidget::editer(bool modification)
{
    const int id = modification ? idChoisi() : 0;
    if (modification && !id) { QMessageBox::information(this, "Modifier", "Sélectionnez une station."); return; }
    const int r = modification ? m_table->selectionModel()->selectedRows().first().row() : 0;
    auto val = [&](int c) { return modification ? m_modele->index(r, c).data() : QVariant(); };

    QDialog d(this);
    d.setWindowTitle(modification ? "Modifier la station" : "Nouvelle station");
    d.setMinimumWidth(420);
    auto *form = new QFormLayout(&d);
    auto *nom = new QLineEdit(val(1).toString());
    nom->setMaxLength(60);
    auto liste = [&](const QStringList &choix, const QString &actuel) {
        auto *c = new QComboBox;
        c->addItems(choix);
        if (!actuel.isEmpty() && c->findText(actuel) < 0) c->addItem(actuel);     // garde une valeur hors liste
        if (!actuel.isEmpty()) c->setCurrentText(actuel);
        return c;
    };
    auto *type = liste({"Synoptique", "Agrométéorologique", "Climatologique", "Pluviométrique", "Marine", "Aéronautique"}, val(2).toString());
    auto *gouv = liste(nomsGouvernorats(), val(3).toString());
    auto *statut = liste({"Active", "Inactive", "En maintenance"}, val(5).toString());
    auto *alt = new QDoubleSpinBox;
    alt->setRange(-50, 1600);
    alt->setDecimals(0);
    alt->setSuffix(" m");
    alt->setValue(val(4).toDouble());
    auto *date = new QDateEdit(val(11).toDate().isValid() ? val(11).toDate() : QDate::currentDate());
    date->setDisplayFormat("dd/MM/yyyy");
    date->setMaximumDate(QDate::currentDate());
    reglerCalendrier(date);
    form->addRow("Nom", nom);
    form->addRow("Type", type);
    form->addRow("Gouvernorat", gouv);
    form->addRow("Altitude", alt);
    form->addRow("Statut", statut);
    form->addRow("Installée le", date);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Save)->setText("Enregistrer");
    bb->button(QDialogButtonBox::Cancel)->setText("Annuler");
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    connect(bb, &QDialogButtonBox::accepted, &d, [&] {
        const QString e = enregistrer(id, nom->text(), type->currentText(), gouv->currentText(), alt->value(), statut->currentText(), date->date());
        if (e.isEmpty()) d.accept();
        else QMessageBox::warning(&d, "Station", e);
    });
    if (d.exec() == QDialog::Accepted) rafraichir();
}

QString StationsWidget::supprimerStation(int id)
{
    // Une station utilisee ne se supprime pas : ses equipements, releves, etc. seraient orphelins
    QStringList liens;
    for (const auto &[table, nom] : {std::pair{"EQUIPEMENT", "équipement(s)"}, {"INTERVENTION", "intervention(s)"},
                                     {"RELEVE_METEO", "relevé(s)"}, {"ALERTES", "alerte(s)"}, {"ATTESTATION", "attestation(s)"}}) {
        QSqlQuery n(QString("SELECT COUNT(*) FROM %1 WHERE ID_STATION = %2").arg(table).arg(id));
        if (n.next() && n.value(0).toInt()) liens << n.value(0).toString() + " " + nom;
    }
    if (!liens.isEmpty())
        return "Suppression refusée, cette station est encore utilisée : " + liens.join(", ") + ".\nPassez-la plutôt au statut « Inactive ».";
    QSqlQuery q;
    q.prepare("DELETE FROM STATION WHERE ID_STATION = ?");
    q.addBindValue(id);
    return q.exec() ? QString() : texteErreur(q.lastError());
}

void StationsWidget::supprimer()
{
    const int id = idChoisi();
    if (!id) { QMessageBox::information(this, "Supprimer", "Sélectionnez une station."); return; }
    const QString nom = m_modele->index(m_table->selectionModel()->selectedRows().first().row(), 1).data().toString();
    if (QMessageBox::question(this, "Supprimer", "Supprimer définitivement la station « " + nom + " » ?") != QMessageBox::Yes) return;
    const QString e = supprimerStation(id);
    if (!e.isEmpty()) QMessageBox::warning(this, "Supprimer", e);
    rafraichir();
}

// ----------------------------------------------------------------- Exports
void StationsWidget::exporter()
{
    const QString chemin = QFileDialog::getSaveFileName(this, "Exporter les stations", "stations.pdf", "PDF (*.pdf);;CSV (*.csv)");
    if (chemin.isEmpty()) return;
    const bool ok = chemin.endsWith(".csv", Qt::CaseInsensitive) ? ecrireCsv(chemin) : ecrirePdf(chemin);
    if (ok) QMessageBox::information(this, "Export", "Fichier généré :\n" + chemin);
    else QMessageBox::warning(this, "Export", "Impossible d'écrire le fichier (est-il déjà ouvert ?) :\n" + chemin);
}

bool StationsWidget::ecrireCsv(const QString &chemin)
{
    QFile f(chemin);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream out(&f);
    out.setGenerateByteOrderMark(true);
    for (int r = -1; r < m_modele->rowCount(); ++r) {
        QStringList l;
        for (int c = 0; c < m_modele->columnCount(); ++c)
            l << '"' + texteCellule(r < 0 ? m_modele->headerData(c, Qt::Horizontal) : m_modele->index(r, c).data()).replace("\"", "\"\"") + '"';
        out << l.join(';') << "\n";
    }
    return true;
}

bool StationsWidget::ecrirePdf(const QString &chemin)
{
    const int colonnes[] = {1, 2, 3, 4, 5, 6, 8, 11};
    QString h = "<h1 align='center'>Inventaire des stations météorologiques</h1><p align='center'>Généré le "
                + QDate::currentDate().toString("dd/MM/yyyy") + ", " + QString::number(m_modele->rowCount())
                + " station(s)</p><table border='1' cellspacing='0' cellpadding='4' width='100%'><tr bgcolor='#dfe6ee'>";
    for (int c : colonnes) h += "<th>" + m_modele->headerData(c, Qt::Horizontal).toString() + "</th>";
    h += "</tr>";
    for (int r = 0; r < m_modele->rowCount(); ++r) {
        h += "<tr>";
        for (int c : colonnes) h += "<td>" + texteCellule(m_modele->index(r, c).data()).toHtmlEscaped() + "</td>";
        h += "</tr>";
    }
    return ecrireHtmlPdf(h + "</table>", chemin);
}

// ----------------------------------------------------------------- Analyses
void StationsWidget::statistiques()
{
    QDialog d(this);
    d.setWindowTitle("Statistiques des stations");
    d.resize(960, 460);
    auto *l = new QHBoxLayout(&d);
    for (const auto &[colonne, titre] : {std::pair{"TYPE_STATION", "Stations par type"}, {"STATUT", "Stations par statut"}}) {
        auto *serie = new QPieSeries;
        QSqlQuery q(QString("SELECT %1, COUNT(*) FROM STATION GROUP BY %1 ORDER BY 2 DESC").arg(colonne));
        while (q.next()) serie->append(q.value(0).toString() + " : " + q.value(1).toString(), q.value(1).toInt());
        auto *g = new QChart;
        g->addSeries(serie);
        g->setTitle(titre);
        g->legend()->setAlignment(Qt::AlignBottom);
        auto *vue = new QChartView(g);
        vue->setRenderHint(QPainter::Antialiasing);
        l->addWidget(vue);
    }
    d.exec();
}

static QTableWidget *tableau(const QStringList &titres, int lignes)
{
    auto *t = new QTableWidget(lignes, titres.size());
    t->setHorizontalHeaderLabels(titres);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->verticalHeader()->hide();
    t->setShowGrid(false);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    return t;
}

void StationsWidget::suggestion()
{
    QHash<QString, int> actives;
    QSqlQuery q("SELECT GOUVERNORAT, COUNT(*) FROM STATION WHERE STATUT = 'Active' GROUP BY GOUVERNORAT");
    while (q.next()) actives[q.value(0).toString()] = q.value(1).toInt();
    QList<QPair<int, QString>> l;
    for (const QString &g : nomsGouvernorats()) l.append({actives.value(g), g});
    std::stable_sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    const int vides = std::count_if(l.cbegin(), l.cend(), [](const auto &x) { return x.first == 0; });

    QDialog d(this);
    d.setWindowTitle("Où installer une nouvelle station ?");
    d.resize(520, 560);
    auto *v = new QVBoxLayout(&d);
    v->addWidget(new QLabel(QString("%1 gouvernorat(s) sans aucune station active, à couvrir en priorité :").arg(vides)));
    auto *t = tableau({"Gouvernorat", "Stations actives"}, l.size());
    for (int i = 0; i < l.size(); ++i) {
        t->setItem(i, 0, new QTableWidgetItem(l[i].second));
        t->setItem(i, 1, new QTableWidgetItem(l[i].first ? QString::number(l[i].first) : QString("0 (non couvert)")));
    }
    v->addWidget(t);
    d.exec();
}

int StationsWidget::heartbeat(const QString &statut, const QDate &installation)
{
    const int etat = statut == "Active" ? 60 : statut == "En maintenance" ? 30 : 0;
    const int annees = installation.isValid() ? installation.daysTo(QDate::currentDate()) / 365 : 4;
    return etat + qBound(0, 40 - annees * 10, 40);
}

void StationsWidget::afficherHeartbeat()
{
    struct Ligne { int id, score; QString nom, statut; };
    QList<Ligne> l;
    QSqlQuery q("SELECT ID_STATION, NOM_STATION, STATUT, DATE_INSTALLATION FROM STATION");
    while (q.next())
        l.append({q.value(0).toInt(), heartbeat(q.value(2).toString(), q.value(3).toDate()), q.value(1).toString(), q.value(2).toString()});
    std::sort(l.begin(), l.end(), [](const Ligne &a, const Ligne &b) { return a.score < b.score; });

    QDialog d(this);
    d.setWindowTitle("Heartbeat Score des stations");
    d.resize(660, 480);
    auto *v = new QVBoxLayout(&d);
    v->addWidget(new QLabel("Score sur 100 : 60 pour le statut, 40 pour l'ancienneté (10 de moins par année)."));
    auto *t = tableau({"Station", "Statut", "Score"}, l.size());
    QStringList ids, noms;
    for (int i = 0; i < l.size(); ++i) {
        t->setItem(i, 0, new QTableWidgetItem(l[i].nom));
        t->setItem(i, 1, new QTableWidgetItem(l[i].statut));
        auto *b = new QProgressBar;
        b->setValue(l[i].score);
        b->setFormat("%v / 100");
        b->setStyleSheet(QString("QProgressBar { border:none; background:#ECEFF1; border-radius:6px; text-align:center; }"
                                 "QProgressBar::chunk { background:%1; border-radius:6px; }")
                             .arg(l[i].score >= 70 ? "#66BB6A" : l[i].score >= 50 ? "#FFB74D" : "#E57373"));
        t->setCellWidget(i, 2, b);
        if (l[i].score < 50 && l[i].statut != "En maintenance") { ids << QString::number(l[i].id); noms << l[i].nom; }
    }
    v->addWidget(t);
    auto *b = new QPushButton(QString("Mettre en maintenance les stations sous 50 (%1)").arg(ids.size()));
    b->setEnabled(!ids.isEmpty());
    v->addWidget(b, 0, Qt::AlignRight);
    connect(b, &QPushButton::clicked, &d, [&] {
        if (QMessageBox::question(&d, "Heartbeat Score", "Passer en maintenance : " + noms.join(", ") + " ?") != QMessageBox::Yes) return;
        QSqlQuery u;
        if (!u.exec("UPDATE STATION SET STATUT = 'En maintenance' WHERE ID_STATION IN (" + ids.join(",") + ")"))
            QMessageBox::warning(&d, "Heartbeat Score", texteErreur(u.lastError()));
        d.accept();
        rafraichir();
    });
    d.exec();
}
