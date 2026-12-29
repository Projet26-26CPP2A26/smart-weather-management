#include "equipement.h"
#include "connection.h"
#include "uicommun.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QRegularExpression>
#include <QDateTime>
#include <QFile>
#include <QPdfWriter>
#include <QPageSize>
#include <QPageLayout>
#include <QTextDocument>

#include <QSqlDatabase>
#include <algorithm>

static QString g_erreur;

// Ecrit un document HTML en PDF A4 paysage (partage par les deux exports)
static bool ecrirePdf(const QString &html, const QString &fichier)
{
    QPdfWriter pdf(fichier);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageOrientation(QPageLayout::Landscape);
    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&pdf);
    return QFile::exists(fichier);
}

// Memes colonnes, meme ordre, partout. Les 3 dernieres (station) servent a la fiche detaillee.
static const QString SELECT_BASE =
    "SELECT e.ID_EQUIPEMENT, e.NOM_EQUIPEMENT, e.TYPE_EQUIPEMENT, e.MARQUE, e.NUMERO_SERIE, "
    "TO_CHAR(e.DATE_INSTALLATION, 'DD/MM/YYYY'), e.STATUT, s.NOM_STATION, e.ID_STATION, "
    "s.GOUVERNORAT, s.STATUT "
    "FROM EQUIPEMENT e JOIN STATION s ON s.ID_STATION = e.ID_STATION";

Equipement::Equipement()
    : id_equipement(0), date_installation(QDate::currentDate()),
      statut("Opérationnel") {}

Equipement::Equipement(int id, const QString &nom, const QString &type, const QString &marque,
                       const QString &serie, const QDate &date, const QString &statut, const QString &idStation)
    : id_equipement(id), nom_equipement(nom), type_equipement(type), marque(marque),
      numero_serie(serie), date_installation(date), statut(statut), id_station(idStation) {}

QString Equipement::verifier() const
{
    if (nom_equipement.trimmed().isEmpty())
        return "Le nom de l'équipement est obligatoire.";
    if (nom_equipement.size() > 80)
        return "Le nom est trop long (80 caractères maximum).";
    if (marque.size() > 40)
        return "La marque est trop longue (40 caractères maximum).";
    // Numero de serie : lettres, chiffres et tirets, 3 a 40 caracteres
    static const QRegularExpression reSerie("^[A-Za-z0-9-]{3,40}$");
    if (!reSerie.match(numero_serie).hasMatch())
        return "Le numéro de série doit contenir 3 à 40 lettres, chiffres ou tirets.";
    if (!date_installation.isValid() || date_installation > QDate::currentDate())
        return "La date d'installation est invalide (elle ne peut pas être dans le futur).";
    if (id_station.isEmpty())
        return "Choisissez une station.";
    return "";
}

bool Equipement::ajouter()
{
    QSqlQuery q;
    q.prepare("INSERT INTO EQUIPEMENT (ID_EQUIPEMENT, NOM_EQUIPEMENT, TYPE_EQUIPEMENT, MARQUE, "
              "NUMERO_SERIE, DATE_INSTALLATION, STATUT, ID_STATION) "
              "VALUES (SEQ_EQUIPEMENT.NEXTVAL, :nom, :type, :marque, :serie, :date, :statut, :station)");
    q.bindValue(":nom", nom_equipement.trimmed());
    q.bindValue(":type", type_equipement);
    q.bindValue(":marque", marque.trimmed());
    q.bindValue(":serie", numero_serie.trimmed());
    q.bindValue(":date", date_installation);
    q.bindValue(":statut", statut);
    q.bindValue(":station", id_station);
    if (!q.exec()) { g_erreur = texteErreur(q.lastError()); return false; }
    return true;
}

QSqlQueryModel *Equipement::afficher(const QString &recherche, const QString &tri)
{
    auto *model = new QSqlQueryModel;
    remplir(model, recherche, tri, "");
    return model;
}

void Equipement::remplir(QSqlQueryModel *model, const QString &recherche, const QString &tri, const QString &statut)
{
    // Tri : liste blanche (jamais de texte libre dans ORDER BY)
    static const QMap<QString, QString> colonnes = {
        {"Nom", "e.NOM_EQUIPEMENT"}, {"Type", "e.TYPE_EQUIPEMENT"},
        {"Statut", "e.STATUT"}, {"Date d'installation", "e.DATE_INSTALLATION"},
        {"Station", "s.NOM_STATION"}
    };

    QString sql = SELECT_BASE + " WHERE 1 = 1";
    const bool filtre = !recherche.trimmed().isEmpty();
    if (filtre)
        sql += " AND (UPPER(e.NOM_EQUIPEMENT) LIKE UPPER(:v1) OR UPPER(e.TYPE_EQUIPEMENT) LIKE UPPER(:v2) "
               "OR UPPER(e.MARQUE) LIKE UPPER(:v3) OR UPPER(e.NUMERO_SERIE) LIKE UPPER(:v4) "
               "OR UPPER(s.NOM_STATION) LIKE UPPER(:v5))";
    if (!statut.isEmpty())
        sql += " AND e.STATUT = :statut";
    sql += colonnes.contains(tri) ? " ORDER BY " + colonnes.value(tri) : " ORDER BY e.ID_EQUIPEMENT";

    QSqlQuery q;
    q.prepare(sql);
    if (filtre) {
        const QString v = "%" + recherche.trimmed() + "%";
        for (const char *p : {":v1", ":v2", ":v3", ":v4", ":v5"})
            q.bindValue(p, v);
    }
    if (!statut.isEmpty()) q.bindValue(":statut", statut);
    q.exec();

    model->setQuery(std::move(q));
    while (model->canFetchMore()) model->fetchMore();
    model->setHeaderData(0, Qt::Horizontal, "ID");
    model->setHeaderData(1, Qt::Horizontal, "Nom");
    model->setHeaderData(2, Qt::Horizontal, "Type");
    model->setHeaderData(3, Qt::Horizontal, "Marque");
    model->setHeaderData(4, Qt::Horizontal, "N° série");
    model->setHeaderData(5, Qt::Horizontal, "Installation");
    model->setHeaderData(6, Qt::Horizontal, "Statut");
    model->setHeaderData(7, Qt::Horizontal, "Station");
    model->setHeaderData(8, Qt::Horizontal, "N° station");
    model->setHeaderData(9, Qt::Horizontal, "Gouvernorat");
    model->setHeaderData(10, Qt::Horizontal, "État station");
}

bool Equipement::modifier()
{
    QSqlQuery q;
    q.prepare("UPDATE EQUIPEMENT SET NOM_EQUIPEMENT = :nom, TYPE_EQUIPEMENT = :type, MARQUE = :marque, "
              "NUMERO_SERIE = :serie, DATE_INSTALLATION = :date, STATUT = :statut, ID_STATION = :station "
              "WHERE ID_EQUIPEMENT = :id");
    q.bindValue(":nom", nom_equipement.trimmed());
    q.bindValue(":type", type_equipement);
    q.bindValue(":marque", marque.trimmed());
    q.bindValue(":serie", numero_serie.trimmed());
    q.bindValue(":date", date_installation);
    q.bindValue(":statut", statut);
    q.bindValue(":station", id_station);
    q.bindValue(":id", id_equipement);
    if (!q.exec()) { g_erreur = texteErreur(q.lastError()); return false; }
    return q.numRowsAffected() > 0;
}

bool Equipement::supprimer(int id)
{
    QSqlQuery q;
    q.prepare("DELETE FROM EQUIPEMENT WHERE ID_EQUIPEMENT = :id");
    q.bindValue(":id", id);
    if (!q.exec()) { g_erreur = texteErreur(q.lastError()); return false; }
    return q.numRowsAffected() > 0;
}

QMap<QString, int> Equipement::repartition(const QString &champ)
{
    // Liste blanche : le nom de colonne n'est jamais pris tel quel depuis l'exterieur
    const QString col = (champ == "Type") ? "TYPE_EQUIPEMENT" : "STATUT";
    QMap<QString, int> resultat;
    QSqlQuery q("SELECT " + col + ", COUNT(*) FROM EQUIPEMENT GROUP BY " + col);
    while (q.next())
        resultat[q.value(0).toString()] = q.value(1).toInt();
    return resultat;
}

bool Equipement::exporterPdf(const QString &fichier, const QString &recherche, const QString &tri)
{
    QScopedPointer<QSqlQueryModel> m(afficher(recherche, tri));
    while (m->canFetchMore()) m->fetchMore();     // Oracle charge les lignes par paquets

    QString html = "<h2 align='center'>Liste des équipements</h2>"
                   "<p align='center'>Généré le " + QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm") +
                   " — " + QString::number(m->rowCount()) + " équipement(s)</p>"
                   "<table border='1' cellspacing='0' cellpadding='4' width='100%'><tr bgcolor='#1F3B57'>";
    for (int c = 0; c < 8; ++c)                   // la colonne 8 (ID_STATION) n'est pas affichee
        html += "<th><font color='white'>" + m->headerData(c, Qt::Horizontal).toString().toHtmlEscaped() + "</font></th>";
    html += "</tr>";
    for (int r = 0; r < m->rowCount(); ++r) {
        html += (r % 2) ? "<tr bgcolor='#F4F8FC'>" : "<tr>";
        for (int c = 0; c < 8; ++c)
            html += "<td>" + texteCellule(m->data(m->index(r, c))).toHtmlEscaped() + "</td>";
        html += "</tr>";
    }
    html += "</table>";
    return ecrirePdf(html, fichier);
}

// ---------------------------------------------------------------------------
// Metier innovant 1 : score de sante
// ---------------------------------------------------------------------------
int Equipement::calculerScore(const QString &type, const QDate &installation, const QString &statut,
                              const QString &statutStation, double *ageAns)
{
    // Duree de vie moyenne (en annees) par type d'equipement
    static const QMap<QString, int> vie = {
        {"Capteur", 6}, {"Anémomètre", 5}, {"Baromètre", 8},
        {"Pluviomètre", 7}, {"Thermomètre", 6}, {"Autre", 5}
    };
    const double age = installation.isValid() ? installation.daysTo(QDate::currentDate()) / 365.25 : 0.0;
    if (ageAns) *ageAns = age;

    const double usure = qBound(0.0, age / vie.value(type, 5), 1.0);   // 0 = neuf, 1 = fin de vie
    int score = 100 - qRound(60 * usure);                              // l'age pese jusqu'a 60 points
    if (statut == "En panne")             score -= 40;
    else if (statut == "En maintenance")  score -= 20;
    if (statutStation == "En maintenance") score -= 10;                // la station est deja a l'arret
    return qBound(0, score, 100);
}

QString Equipement::niveauSante(int score)
{
    return score < 40 ? "Critique" : (score < 70 ? "À surveiller" : "Bon");
}

QList<SanteEquipement> Equipement::classementSante()
{
    QList<SanteEquipement> liste;
    QSqlQuery q("SELECT e.ID_EQUIPEMENT, e.NOM_EQUIPEMENT, e.TYPE_EQUIPEMENT, s.NOM_STATION, "
                "e.DATE_INSTALLATION, e.STATUT, s.STATUT "
                "FROM EQUIPEMENT e JOIN STATION s ON s.ID_STATION = e.ID_STATION");
    while (q.next()) {
        SanteEquipement h;
        h.id = q.value(0).toInt();
        h.nom = q.value(1).toString();
        h.type = q.value(2).toString();
        h.station = q.value(3).toString();
        h.statut = q.value(5).toString();
        h.score = calculerScore(h.type, q.value(4).toDate(), h.statut, q.value(6).toString(), &h.ageAns);
        h.niveau = niveauSante(h.score);
        liste.append(h);
    }
    std::sort(liste.begin(), liste.end(), [](const SanteEquipement &a, const SanteEquipement &b) {
        return a.score != b.score ? a.score < b.score : a.nom < b.nom;
    });
    return liste;
}

bool Equipement::exporterSantePdf(const QString &fichier)
{
    const auto liste = classementSante();
    QString html = "<h2 align='center'>Équipements à remplacer – score de santé</h2>"
                   "<p align='center'>Généré le " + QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm") +
                   " — " + QString::number(liste.size()) + " équipement(s)</p>"
                   "<table border='1' cellspacing='0' cellpadding='4' width='100%'><tr bgcolor='#1F3B57'>";
    for (const char *t : {"Équipement", "Type", "Station", "Statut", "Âge (ans)", "Score", "Niveau"})
        html += QString("<th><font color='white'>%1</font></th>").arg(QString::fromUtf8(t));
    html += "</tr>";
    for (const auto &h : liste) {
        const QString fond = h.niveau == "Critique" ? "#FDECEA" : (h.niveau == "Bon" ? "#E8F5E9" : "#FFF4E0");
        html += "<tr bgcolor='" + fond + "'><td>" + h.nom.toHtmlEscaped() + "</td><td>" + h.type.toHtmlEscaped() +
                "</td><td>" + h.station.toHtmlEscaped() + "</td><td>" + h.statut.toHtmlEscaped() +
                "</td><td>" + QString::number(h.ageAns, 'f', 1) + "</td><td>" + QString::number(h.score) +
                "</td><td>" + h.niveau.toHtmlEscaped() + "</td></tr>";
    }
    html += "</table>";
    return ecrirePdf(html, fichier);
}

// ---------------------------------------------------------------------------
// Metier innovant 2 : panne -> intervention de maintenance
// ---------------------------------------------------------------------------
QList<TechnicienPropose> Equipement::techniciensPour(int idEquipement)
{
    QList<TechnicienPropose> liste;
    QSqlQuery q;
    q.prepare("SELECT e.ID_EMPLOYE, e.PRENOM || ' ' || e.NOM, e.POSTE, e.GOUVERNORAT, "
              "(SELECT COUNT(*) FROM INTERVENTION i WHERE i.ID_EMPLOYE = e.ID_EMPLOYE "
              " AND i.STATUT IN ('Planifiée','En cours') AND i.ARCHIVE = 0) AS CHARGE, "
              "CASE WHEN e.GOUVERNORAT = s.GOUVERNORAT THEN 1 ELSE 0 END AS MEME_REGION, "
              "(SELECT COUNT(*) FROM BADGE_RFID b WHERE b.ID_EMPLOYE = e.ID_EMPLOYE AND b.ACTIF = 1) "
              "FROM EMPLOYE e CROSS JOIN EQUIPEMENT q JOIN STATION s ON s.ID_STATION = q.ID_STATION "
              "WHERE q.ID_EQUIPEMENT = :id AND e.STATUT = 'Actif' "
              "ORDER BY CASE WHEN UPPER(e.POSTE) LIKE '%TECH%' THEN 0 ELSE 1 END, MEME_REGION DESC, CHARGE, e.ID_EMPLOYE");
    q.bindValue(":id", idEquipement);
    if (!q.exec()) { g_erreur = texteErreur(q.lastError()); return liste; }
    while (q.next())
        liste.append({q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
                      q.value(4).toInt(), q.value(5).toInt() == 1, q.value(6).toInt() > 0});
    return liste;
}

bool Equipement::creerInterventionPanne(int idEquipement, int idTechnicien, const QDateTime &prevue,
                                        const QString &priorite, QString &message)
{
    if (!QStringList{"Urgente", "Haute", "Moyenne", "Basse"}.contains(priorite)) {
        message = "Priorité invalide.";
        return false;
    }
    if (!prevue.isValid() || prevue < QDateTime::currentDateTime().addSecs(-3600)) {
        message = "La date prévue ne peut pas être dans le passé.";
        return false;
    }
    QSqlQuery e;
    e.prepare("SELECT NOM_EQUIPEMENT, NUMERO_SERIE, STATUT, ID_STATION FROM EQUIPEMENT WHERE ID_EQUIPEMENT = :id");
    e.bindValue(":id", idEquipement);
    if (!e.exec() || !e.next()) { message = "Équipement introuvable."; return false; }
    const QString nom = e.value(0).toString(), serie = e.value(1).toString();
    const QVariant station = e.value(3);
    // En panne -> corrective ; sinon (passage volontaire "En maintenance") -> preventive
    const bool panne = e.value(2).toString() == "En panne";

    // Doublon : une intervention encore ouverte est deja reliee a cet equipement
    QSqlQuery d;
    d.prepare("SELECT MIN(i.ID_INTERVENTION) FROM INTERVENTION i "
              "JOIN INTERVENTION_EQUIPEMENT ie ON ie.ID_INTERVENTION = i.ID_INTERVENTION "
              "WHERE ie.ID_EQUIPEMENT = :id AND i.STATUT IN ('Planifiée','En cours') AND i.ARCHIVE = 0");
    d.bindValue(":id", idEquipement);
    if (d.exec() && d.next() && !d.value(0).isNull()) {
        message = QString("L'intervention n°%1 est déjà ouverte pour cet équipement.").arg(d.value(0).toInt());
        return false;
    }

    // Le technicien choisi doit exister et etre actif (controle cote metier, pas seulement dans la fenetre)
    QSqlQuery t;
    t.prepare("SELECT PRENOM || ' ' || NOM, STATUT FROM EMPLOYE WHERE ID_EMPLOYE = :id");
    t.bindValue(":id", idTechnicien);
    if (!t.exec() || !t.next()) { message = "Technicien introuvable."; return false; }
    if (t.value(1).toString() != "Actif") {
        message = t.value(0).toString() + " n'est pas actif (" + t.value(1).toString() + ").";
        return false;
    }
    const QString technicien = t.value(0).toString();

    // ID : meme methode que le module Maintenance (MAX + 1)
    // ponytail: pas de verrou, deux creations simultanees pourraient entrer en conflit.
    QSqlQuery n("SELECT COALESCE(MAX(ID_INTERVENTION), 0) + 1 FROM INTERVENTION");
    n.next();
    const int idIntervention = n.value(0).toInt();

    QSqlDatabase db = QSqlDatabase::database();
    db.transaction();
    QSqlQuery i;
    i.prepare("INSERT INTO INTERVENTION (ID_INTERVENTION, ID_STATION, ID_EMPLOYE, TYPE_INTERVENTION, PRIORITE, "
              "DATE_CREATION, DATE_PLANIFIEE, STATUT, RAPPORT_INTERVENTION) "
              "VALUES (:id, :st, :emp, :type, :prio, :cree, :plan, 'Planifiée', :rap)");
    i.bindValue(":id", idIntervention);
    i.bindValue(":type", panne ? "Corrective" : "Préventive");
    i.bindValue(":st", station);
    i.bindValue(":emp", idTechnicien);
    i.bindValue(":cree", QDateTime::currentDateTime());
    i.bindValue(":prio", priorite);
    i.bindValue(":plan", prevue);
    i.bindValue(":rap", QString(panne ? "Panne de l'équipement « %1 » (n° série %2)."
                                      : "Maintenance de l'équipement « %1 » (n° série %2).").arg(nom, serie));
    QSqlQuery l;
    l.prepare("INSERT INTO INTERVENTION_EQUIPEMENT (ID_INTERVENTION, ID_EQUIPEMENT) VALUES (:i, :e)");
    l.bindValue(":i", idIntervention);
    l.bindValue(":e", idEquipement);
    QSqlQuery u;
    u.prepare("UPDATE EQUIPEMENT SET STATUT = 'En maintenance' WHERE ID_EQUIPEMENT = :id");
    u.bindValue(":id", idEquipement);
    // Tout ou rien : intervention + lien + statut de l'equipement
    if (!i.exec() || !l.exec() || !u.exec()) {
        for (const QSqlQuery *x : {&i, &l, &u})
            if (x->lastError().isValid()) { g_erreur = texteErreur(x->lastError()); break; }
        db.rollback();
        message = "Création impossible : " + g_erreur;
        return false;
    }
    db.commit();
    message = QString("Intervention n°%1 créée pour %2 (priorité %3, prévue le %4).\n"
                      "L'équipement passe « En maintenance ».")
                  .arg(idIntervention).arg(technicien, priorite, prevue.toString("dd/MM/yyyy à HH:mm"));
    return true;
}

bool Equipement::modifierIntervention(int idIntervention, int idTechnicien, const QDateTime &prevue,
                                      const QString &priorite, QString &message)
{
    if (!QStringList{"Urgente", "Haute", "Moyenne", "Basse"}.contains(priorite)) {
        message = "Priorité invalide.";
        return false;
    }
    QSqlQuery a;
    a.prepare("SELECT STATUT, DATE_PLANIFIEE FROM INTERVENTION WHERE ID_INTERVENTION = :id");
    a.bindValue(":id", idIntervention);
    if (!a.exec() || !a.next()) { message = "Intervention introuvable."; return false; }
    if (a.value(0).toString() != "Planifiée" && a.value(0).toString() != "En cours") {
        message = QString("L'intervention n°%1 est %2 : elle ne se modifie plus.").arg(idIntervention).arg(a.value(0).toString());
        return false;
    }
    // Une date deja passee peut etre gardee telle quelle ; une NOUVELLE date doit etre a venir
    if (!prevue.isValid() || (prevue != a.value(1).toDateTime() && prevue < QDateTime::currentDateTime().addSecs(-3600))) {
        message = "La nouvelle date prévue ne peut pas être dans le passé.";
        return false;
    }
    QSqlQuery t;
    t.prepare("SELECT PRENOM || ' ' || NOM, STATUT FROM EMPLOYE WHERE ID_EMPLOYE = :id");
    t.bindValue(":id", idTechnicien);
    if (!t.exec() || !t.next()) { message = "Technicien introuvable."; return false; }
    if (t.value(1).toString() != "Actif") {
        message = t.value(0).toString() + " n'est pas actif (" + t.value(1).toString() + ").";
        return false;
    }
    QSqlQuery u;
    u.prepare("UPDATE INTERVENTION SET ID_EMPLOYE = :emp, PRIORITE = :prio, DATE_PLANIFIEE = :plan "
              "WHERE ID_INTERVENTION = :id AND STATUT IN ('Planifiée', 'En cours')");
    u.bindValue(":emp", idTechnicien);
    u.bindValue(":prio", priorite);
    u.bindValue(":plan", prevue);
    u.bindValue(":id", idIntervention);
    if (!u.exec() || u.numRowsAffected() != 1) {
        message = "Modification impossible : " + texteErreur(u.lastError());
        return false;
    }
    message = QString("Intervention n°%1 modifiée : %2, priorité %3, prévue le %4.")
                  .arg(idIntervention).arg(t.value(0).toString(), priorite, prevue.toString("dd/MM/yyyy à HH:mm"));
    return true;
}

QList<HistoriqueIntervention> Equipement::historique(int idEquipement)
{
    QList<HistoriqueIntervention> liste;
    QSqlQuery q;
    q.prepare("SELECT i.ID_INTERVENTION, i.TYPE_INTERVENTION, i.STATUT, e.PRENOM || ' ' || e.NOM, "
              "TO_CHAR(NVL(i.DATE_DEBUT, i.DATE_PLANIFIEE), 'DD/MM/YYYY HH24:MI'), "
              "ROUND((i.DATE_CLOTURE - i.DATE_DEBUT) * 1440), DBMS_LOB.SUBSTR(i.RAPPORT_INTERVENTION, 300, 1), "
              "i.ID_EMPLOYE, i.PRIORITE, i.DATE_PLANIFIEE "
              "FROM INTERVENTION i JOIN INTERVENTION_EQUIPEMENT ie ON ie.ID_INTERVENTION = i.ID_INTERVENTION "
              "JOIN EMPLOYE e ON e.ID_EMPLOYE = i.ID_EMPLOYE "
              "WHERE ie.ID_EQUIPEMENT = :id ORDER BY NVL(i.DATE_DEBUT, i.DATE_PLANIFIEE) DESC, i.ID_INTERVENTION DESC");
    q.bindValue(":id", idEquipement);
    if (!q.exec()) { g_erreur = texteErreur(q.lastError()); return liste; }
    while (q.next())
        liste.append({q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
                      q.value(4).toString(), q.value(5).isNull() ? -1 : q.value(5).toInt(), q.value(6).toString(),
                      q.value(7).toInt(), q.value(8).toString(), q.value(9).toDateTime()});
    return liste;
}

QString Equipement::derniereErreur() { return g_erreur; }

QList<QPair<QString, QString>> Equipement::stations()
{
    QList<QPair<QString, QString>> liste;
    QSqlQuery q("SELECT ID_STATION, NOM_STATION FROM STATION ORDER BY NOM_STATION");
    while (q.next()) liste.append({q.value(0).toString(), q.value(1).toString()});
    return liste;
}
