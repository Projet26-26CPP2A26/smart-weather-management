#include "attestationdialog.h"
#include "connection.h"
#include "santestation.h"
#include "uicommun.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPdfWriter>
#include <QPushButton>
#include <QSqlQueryModel>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QtMath>
#include <algorithm>

// STATION n'a pas de coordonnees : on la situe au chef-lieu de son gouvernorat (distance approximative)
struct Lieu { const char *nom; double lat, lon; };
static const Lieu GOUVERNORATS[] = {
    {"Ariana", 36.86, 10.19}, {"Béja", 36.73, 9.18}, {"Ben Arous", 36.75, 10.22}, {"Bizerte", 37.27, 9.87},
    {"Gabès", 33.88, 10.10}, {"Gafsa", 34.42, 8.78}, {"Jendouba", 36.50, 8.78}, {"Kairouan", 35.68, 10.10},
    {"Kasserine", 35.17, 8.84}, {"Kébili", 33.70, 8.97}, {"Le Kef", 36.17, 8.70}, {"Mahdia", 35.50, 11.06},
    {"La Manouba", 36.81, 10.10}, {"Médenine", 33.35, 10.50}, {"Monastir", 35.78, 10.83}, {"Nabeul", 36.46, 10.74},
    {"Sfax", 34.74, 10.76}, {"Sidi Bouzid", 35.04, 9.48}, {"Siliana", 36.08, 9.37}, {"Sousse", 35.83, 10.64},
    {"Tataouine", 32.93, 10.45}, {"Tozeur", 33.92, 8.13}, {"Tunis", 36.81, 10.18}, {"Zaghouan", 36.40, 10.14}};

QStringList nomsGouvernorats()
{
    QStringList l;
    for (const Lieu &g : GOUVERNORATS) l << g.nom;
    return l;
}

bool ecrireHtmlPdf(const QString &html, const QString &chemin)
{
    { QFile f(chemin); if (!f.open(QIODevice::WriteOnly)) return false; }
    QPdfWriter pdf(chemin);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageMargins(QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter);
    QTextDocument doc;
    doc.setDefaultFont(QFont("Arial", 9));
    doc.setHtml(html);
    doc.print(&pdf);
    return true;
}

double AttestationDialog::distanceKm(double la1, double lo1, double la2, double lo2)
{
    const double p1 = qDegreesToRadians(la1), p2 = qDegreesToRadians(la2);
    const double a = qPow(qSin((p2 - p1) / 2), 2) + qCos(p1) * qCos(p2) * qPow(qSin(qDegreesToRadians(lo2 - lo1) / 2), 2);
    return 2 * 6371.0 * qAsin(qSqrt(a));
}

bool AttestationDialog::initialiserTable()
{
    QSqlQuery q;
    if (q.exec("SELECT 1 FROM ATTESTATION WHERE 1 = 0")) return true;
    if (q.exec("CREATE TABLE ATTESTATION (ID_ATTESTATION NUMBER PRIMARY KEY, NUMERO VARCHAR2(20) NOT NULL UNIQUE, "
               "DEMANDEUR VARCHAR2(150) NOT NULL, LIEU VARCHAR2(200) NOT NULL, LATITUDE NUMBER(9,6) NOT NULL, "
               "LONGITUDE NUMBER(9,6) NOT NULL, DATE_DEBUT DATE NOT NULL, DATE_FIN DATE NOT NULL, "
               "ID_STATION NUMBER REFERENCES STATION(ID_STATION), STATUT VARCHAR2(12) DEFAULT 'EN_COURS' "
               "CHECK (STATUT IN ('EN_COURS','DELIVREE','REFUSEE','ANNULEE')), "
               "DATE_DEMANDE DATE DEFAULT SYSDATE, DATE_TRAITEMENT DATE)")) return true;
    qWarning() << "Table ATTESTATION :" << texteErreur(q.lastError());
    return false;
}

AttestationDialog::AttestationDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Attestations météorologiques");
    resize(980, 640);
    m_demandeur = new QLineEdit;
    m_demandeur->setMaxLength(70);
    m_lieu = new QLineEdit;
    m_lieu->setMaxLength(90);
    m_gouvernorat = new QComboBox;
    m_gouvernorat->addItems(nomsGouvernorats());
    m_lat = new QDoubleSpinBox;
    m_lon = new QDoubleSpinBox;
    m_lat->setRange(-90, 90);
    m_lon->setRange(-180, 180);
    for (auto *s : {m_lat, m_lon}) s->setDecimals(4);
    connect(m_gouvernorat, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_lat->setValue(GOUVERNORATS[i].lat);
        m_lon->setValue(GOUVERNORATS[i].lon);
    });
    m_gouvernorat->setCurrentText("Tunis");
    m_du = new QDateEdit(QDate::currentDate());
    m_au = new QDateEdit(QDate::currentDate());
    for (auto *d : {m_du, m_au}) {
        d->setDisplayFormat("dd/MM/yyyy");
        d->setMaximumDate(QDate::currentDate());
        reglerCalendrier(d);
    }
    auto cote = [](QWidget *a, const QString &t, QWidget *b) {
        auto *h = new QHBoxLayout;
        h->addWidget(a, 1);
        h->addWidget(new QLabel(t));
        h->addWidget(b, 1);
        return h;
    };
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(20, 18, 20, 18);
    l->addWidget(titreSection("Nouvelle demande"));
    auto *form = new QFormLayout;
    form->addRow("Demandeur", m_demandeur);
    form->addRow("Lieu", cote(m_lieu, "Gouvernorat", m_gouvernorat));
    form->addRow("Latitude", cote(m_lat, "Longitude", m_lon));
    form->addRow("Du", cote(m_du, "au", m_au));
    l->addLayout(form);
    auto *creer = new QPushButton("Générer l'attestation PDF");
    creer->setDefault(true);
    l->addWidget(creer, 0, Qt::AlignRight);

    m_statut = new QComboBox;
    m_statut->addItems({"EN_COURS", "DELIVREE", "REFUSEE", "ANNULEE"});
    auto *maj = new QPushButton("Mettre à jour le statut");
    maj->setObjectName("secondary");
    auto *suivi = new QHBoxLayout;
    suivi->addWidget(titreSection("Suivi des demandes"), 1);
    suivi->addWidget(m_statut);
    suivi->addWidget(maj);
    l->addLayout(suivi);
    m_modele = new QSqlQueryModel(this);
    m_table = nouvelleTable(m_modele, 3, {}, {0});
    l->addWidget(m_table, 1);

    connect(creer, &QPushButton::clicked, this, &AttestationDialog::generer);
    connect(maj, &QPushButton::clicked, this, [this] {
        const auto s = m_table->selectionModel()->selectedRows();
        if (s.isEmpty()) { QMessageBox::information(this, "Statut", "Sélectionnez une demande."); return; }
        changerStatut(m_modele->index(s.first().row(), 0).data().toInt(), m_statut->currentText());
        recharger();
    });
    recharger();
}

void AttestationDialog::recharger()
{
    m_modele->setQuery("SELECT a.ID_ATTESTATION, a.NUMERO, a.DEMANDEUR, a.LIEU, a.DATE_DEBUT, a.DATE_FIN, s.NOM_STATION, a.STATUT, "
                       "a.DATE_DEMANDE FROM ATTESTATION a LEFT JOIN STATION s ON s.ID_STATION = a.ID_STATION ORDER BY a.ID_ATTESTATION DESC");
    const QStringList titres = {"N°", "Numéro", "Demandeur", "Lieu", "Du", "Au", "Station", "Statut", "Demandée le"};
    for (int c = 0; c < titres.size(); ++c) m_modele->setHeaderData(c, Qt::Horizontal, titres[c]);
}

bool AttestationDialog::changerStatut(int id, const QString &statut, int station)
{
    QSqlQuery q;
    q.prepare(QString("UPDATE ATTESTATION SET STATUT = ?, DATE_TRAITEMENT = SYSDATE%1 WHERE ID_ATTESTATION = ?")
                  .arg(station ? QString(", ID_STATION = %1").arg(station) : QString()));
    q.addBindValue(statut);
    q.addBindValue(id);
    if (q.exec()) return true;
    QMessageBox::warning(this, "Attestation", texteErreur(q.lastError()));
    return false;
}

void AttestationDialog::generer()
{
    const QString demandeur = m_demandeur->text().trimmed(), lieu = m_lieu->text().trimmed();
    if (demandeur.isEmpty() || lieu.isEmpty()) { QMessageBox::warning(this, "Demande", "Renseignez le demandeur et le lieu."); return; }
    if (m_au->date() < m_du->date()) { QMessageBox::warning(this, "Demande", "La date de fin précède la date de début."); return; }
    auto echec = [this](const QSqlQuery &q) { QMessageBox::warning(this, "Attestation", texteErreur(q.lastError())); };

    // 1) La demande est enregistree, meme si elle est ensuite refusee
    QSqlQuery n("SELECT NVL(MAX(ID_ATTESTATION), 0) + 1 FROM ATTESTATION");
    if (!n.next()) return echec(n);
    const int id = n.value(0).toInt();
    n.finish();
    const QString numero = QString("ATT-%1-%2").arg(QDate::currentDate().year()).arg(id, 5, 10, QChar('0'));
    const QDateTime t0(m_du->date(), QTime(0, 0)), t1(m_au->date().addDays(1), QTime(0, 0));
    QSqlQuery q;
    q.prepare("INSERT INTO ATTESTATION (ID_ATTESTATION, NUMERO, DEMANDEUR, LIEU, LATITUDE, LONGITUDE, DATE_DEBUT, DATE_FIN) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    for (const QVariant &v : QVariantList{id, numero, demandeur, lieu, m_lat->value(), m_lon->value(), t0, QDateTime(m_au->date(), QTime(0, 0))})
        q.addBindValue(v);
    if (!q.exec()) return echec(q);

    // 2) Station la plus proche ayant de vrais releves sur la periode
    QSqlQuery s;
    s.prepare("SELECT s.ID_STATION, s.NOM_STATION, s.GOUVERNORAT FROM STATION s WHERE EXISTS (SELECT 1 FROM RELEVE_METEO r "
              "WHERE r.ID_STATION = s.ID_STATION AND r.HORODATAGE >= ? AND r.HORODATAGE < ? AND NVL(r.MODE_COLLECTE, '-') <> 'Simulation')");
    s.addBindValue(t0);
    s.addBindValue(t1);
    if (!s.exec()) return echec(s);
    int station = 0;
    QString nom;
    double km = 1e9;
    while (s.next())
        for (const Lieu &g : GOUVERNORATS) {
            if (s.value(2).toString().compare(g.nom, Qt::CaseInsensitive)) continue;
            const double d = distanceKm(m_lat->value(), m_lon->value(), g.lat, g.lon);
            if (d < km) { km = d; station = s.value(0).toInt(); nom = s.value(1).toString(); }
        }
    if (!station) {
        changerStatut(id, "REFUSEE");
        recharger();
        QMessageBox::warning(this, "Attestation refusée", "Aucune station n'a de relevés sur cette période.\nDemande " + numero + " : REFUSEE.");
        return;
    }

    // 3) Synthese, puis moyennes par heure (une carte Arduino envoie jusqu'a 1200 releves par heure)
    const QString ou = " FROM RELEVE_METEO WHERE ID_STATION = ? AND HORODATAGE >= ? AND HORODATAGE < ? AND NVL(MODE_COLLECTE, '-') <> 'Simulation'";
    auto lire = [&](QSqlQuery &r, const QString &sql) {
        r.prepare(sql);
        for (const QVariant &v : QVariantList{station, t0, t1}) r.addBindValue(v);
        return r.exec();
    };
    auto nb = [](const QVariant &v, const QString &unite = QString()) {
        return v.isNull() ? QString("non mesuré") : QString::number(v.toDouble(), 'f', 1) + unite; };
    QSqlQuery st, rl;
    if (!lire(st, "SELECT COUNT(*), MIN(TEMPERATURE), AVG(TEMPERATURE), MAX(TEMPERATURE), AVG(HUMIDITE), AVG(PRESSION), "
                  "MAX(VITESSE_VENT), SUM(" + QString(PLUIE_MM) + ")" + ou) || !st.next()) return echec(st);
    QString h = "<h1 align='center'>ATTESTATION MÉTÉOROLOGIQUE</h1><h3 align='center'>N° " + numero + "</h3>"
        "<p>Demandeur : <b>" + demandeur.toHtmlEscaped() + "</b><br>Lieu : <b>" + lieu.toHtmlEscaped() + "</b> ("
        + QString::number(m_lat->value(), 'f', 4) + "°, " + QString::number(m_lon->value(), 'f', 4) + "°)<br>Période : du <b>"
        + m_du->text() + "</b> au <b>" + m_au->text() + "</b></p><p>Station de référence : <b>" + nom.toHtmlEscaped()
        + "</b>, à environ " + QString::number(km, 'f', 0) + " km (distance au chef-lieu de son gouvernorat).</p>"
        "<h2>Synthèse (" + st.value(0).toString() + " relevés)</h2><table border='1' cellpadding='4' cellspacing='0'>";
    const QPair<QString, QString> lignes[] = {
        {"Température minimale / moyenne / maximale", nb(st.value(1)) + " / " + nb(st.value(2)) + " / " + nb(st.value(3), " °C")},
        {"Humidité moyenne", nb(st.value(4), " %")}, {"Pression moyenne", nb(st.value(5), " hPa")},
        {"Vent maximal", nb(st.value(6), " km/h")}, {"Pluie cumulée", nb(st.value(7), " mm")}};
    for (const auto &x : lignes) h += "<tr><td>" + x.first + "</td><td>" + x.second + "</td></tr>";
    h += "</table><h2>Mesures par heure</h2><table border='1' cellpadding='3' cellspacing='0' width='100%'><tr bgcolor='#dfe6ee'>"
         "<th>Heure</th><th>T moy. (°C)</th><th>Hum. (%)</th><th>P (hPa)</th><th>Vent max (km/h)</th><th>Pluie (mm)</th><th>Relevés</th></tr>";
    if (!lire(rl, "SELECT TRUNC(HORODATAGE, 'HH24'), AVG(TEMPERATURE), AVG(HUMIDITE), AVG(PRESSION), MAX(VITESSE_VENT), SUM("
                  + QString(PLUIE_MM) + "), COUNT(*)" + ou + " GROUP BY TRUNC(HORODATAGE, 'HH24') ORDER BY 1")) return echec(rl);
    while (rl.next()) {
        h += "<tr align='center'><td>" + rl.value(0).toDateTime().toString("dd/MM/yyyy HH:mm") + "</td>";
        for (int i = 1; i < 6; ++i) h += "<td>" + (rl.value(i).isNull() ? "-" : nb(rl.value(i))) + "</td>";
        h += "<td>" + rl.value(6).toString() + "</td></tr>";
    }
    h += "</table><p><i>Document généré automatiquement le " + QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm") + ".</i></p>";

    // 4) PDF : sans fichier choisi, la demande reste EN_COURS
    const QString chemin = !m_chemin.isEmpty() ? m_chemin
        : QFileDialog::getSaveFileName(this, "Enregistrer l'attestation", numero + ".pdf", "PDF (*.pdf)");
    if (chemin.isEmpty()) { recharger(); return; }
    if (!ecrireHtmlPdf(h, chemin)) {
        recharger();
        QMessageBox::warning(this, "Attestation", "Impossible d'écrire le fichier :\n" + chemin);
        return;
    }
    changerStatut(id, "DELIVREE", station);
    recharger();
    QMessageBox::information(this, "Attestation délivrée", "Attestation " + numero + " générée (" + nom + ").\n" + chemin);
}
