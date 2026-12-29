#include "terrain.h"
#include "connection.h"
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QSqlDatabase>
#include <QSqlError>
#include <QRegularExpression>
#include <QStringList>
#include <QVariant>

namespace {

QVariant entierOuNull(int v) { return v ? QVariant(v) : QVariant(QMetaType::fromType<int>()); }

// UPDATE qui ne prend qu'un parametre :i (l'intervention). false + erreur Oracle si echec.
bool executer(const QString &sql, int idIntervention, QString &erreur)
{
    QSqlQuery q;
    q.prepare(sql);
    q.bindValue(":i", idIntervention);
    if (q.exec()) return true;
    erreur = texteErreur(q.lastError());
    return false;
}

// Dernier ordre envoye au coffret de l'intervention i ('O' = ouvert ; 'F' ou NULL = ferme)
const char *ETAT_COFFRET =
    "(SELECT MAX(j.ORDRE_ENVOYE) KEEP (DENSE_RANK LAST ORDER BY j.ID_JOURNAL) FROM JOURNAL_TERRAIN j"
    " WHERE j.ID_INTERVENTION = i.ID_INTERVENTION AND j.ORDRE_ENVOYE IS NOT NULL)";

// Remplit un modele et pose des titres de colonnes lisibles (accents cote Qt, pas dans Oracle)
void remplir(QSqlQueryModel *m, const QString &sql, const QStringList &titres)
{
    m->setQuery(sql);
    while (m->canFetchMore()) m->fetchMore();
    for (int c = 0; c < titres.size(); ++c)
        m->setHeaderData(c, Qt::Horizontal, titres[c]);
}

} // namespace

QString Terrain::normaliserUid(const QString &uid)
{
    QString u = uid.toUpper();
    u.remove(QRegularExpression("[\\s:-]"));
    static const QRegularExpression hexa("^[0-9A-F]{8,20}$");   // 4, 7 ou 10 octets
    return hexa.match(u).hasMatch() ? u : QString();
}

QString Terrain::formaterDuree(qint64 minutes)
{
    if (minutes < 60) return QString("%1 min").arg(qMax<qint64>(minutes, 0));
    if (minutes < 1440) return QString("%1 h %2 min").arg(minutes / 60).arg(minutes % 60, 2, 10, QChar('0'));
    return QString("%1 j %2 h").arg(minutes / 1440).arg(minutes % 1440 / 60);
}

QList<int> Terrain::coffretsOuverts()
{
    QList<int> ids;
    QSqlQuery q(QString("SELECT i.ID_INTERVENTION FROM INTERVENTION i WHERE %1 = 'O' ORDER BY 1").arg(ETAT_COFFRET));
    while (q.next()) ids.append(q.value(0).toInt());
    return ids;
}

QList<InterventionTerrain> Terrain::interventionsDe(int idEmploye)
{
    QList<InterventionTerrain> liste;
    QSqlQuery q;
    q.prepare(QString(
        "SELECT i.ID_INTERVENTION, q.NOM_EQUIPEMENT, s.NOM_STATION, i.TYPE_INTERVENTION, i.PRIORITE, i.STATUT,"
        " i.DATE_PLANIFIEE, i.DATE_DEBUT, %1 FROM INTERVENTION i"
        " JOIN STATION s ON s.ID_STATION = i.ID_STATION"
        " LEFT JOIN INTERVENTION_EQUIPEMENT ie ON ie.ID_INTERVENTION = i.ID_INTERVENTION"
        " LEFT JOIN EQUIPEMENT q ON q.ID_EQUIPEMENT = ie.ID_EQUIPEMENT"
        " WHERE i.ID_EMPLOYE = :e AND i.ARCHIVE = 0 AND i.STATUT IN ('Planifiée', 'En cours')"
        " ORDER BY CASE i.STATUT WHEN 'En cours' THEN 0 ELSE 1 END,"
        "  CASE i.PRIORITE WHEN 'Urgente' THEN 0 WHEN 'Haute' THEN 1 WHEN 'Moyenne' THEN 2 ELSE 3 END,"
        "  i.DATE_PLANIFIEE, i.ID_INTERVENTION").arg(ETAT_COFFRET));
    q.bindValue(":e", idEmploye);
    if (!q.exec()) return liste;
    while (q.next()) {
        InterventionTerrain t;
        t.id = q.value(0).toInt();
        t.equipement = !q.value(1).isNull();
        t.station = q.value(2).toString();
        t.objet = t.equipement ? q.value(1).toString() : "Station " + t.station;
        t.type = q.value(3).toString();
        t.priorite = q.value(4).toString();
        t.statut = q.value(5).toString();
        t.prevue = q.value(6).toDateTime();
        t.debut = q.value(7).toDateTime();
        t.coffretOuvert = q.value(8).toString() == "O";
        liste.append(t);
    }
    return liste;
}

ResultatTerrain Terrain::traiter(const QString &ligne, int idChoisi)
{
    ResultatTerrain r;
    const QStringList p = ligne.trimmed().split(';');
    // "ARRIVE;" / "FIN;" (sans UID) = bouton appuye sans badge valide : refuse, mais affiche et journalise
    const bool sansBadge = p.size() == 2 && p[0] != "BADGE" && p[1].trimmed().isEmpty();
    if (p.size() != 2 || !QStringList{"BADGE", "ARRIVE", "FIN"}.contains(p[0])
        || (normaliserUid(p[1]).isEmpty() && !sansBadge)) {
        r.message = "Message ignoré : " + ligne.trimmed();
        return r;                                           // pas un evenement du protocole
    }
    r.evenement = p[0];
    r.uid = normaliserUid(p[1]);

    QSqlDatabase db = QSqlDatabase::database();
    db.transaction();
    QString erreur, refus;                                  // erreur Oracle / motif du refus

    // 1. Le badge appartient-il a un employe en service ?
    QSqlQuery b;
    b.prepare("SELECT b.ACTIF, e.ID_EMPLOYE, e.PRENOM || ' ' || e.NOM, e.STATUT, e.POSTE, e.GOUVERNORAT "
              "FROM BADGE_RFID b JOIN EMPLOYE e ON e.ID_EMPLOYE = b.ID_EMPLOYE WHERE b.UID_BADGE = :uid");
    b.bindValue(":uid", r.uid);
    if (sansBadge) refus = "Aucun badge lu : passez votre badge, puis appuyez sur le bouton (dans les 2 minutes).";
    else if (!b.exec()) erreur = texteErreur(b.lastError());
    else if (!b.next()) refus = "Badge inconnu : attribuez-le à un employé.";
    else {
        r.idEmploye = b.value(1).toInt();
        r.employe = b.value(2).toString();
        r.fiche = QStringList{b.value(4).toString(), b.value(5).toString()}.join(" · ");
        if (b.value(0).toInt() != 1) refus = "Badge désactivé.";
        else if (b.value(3).toString() != "Actif")
            refus = r.employe + " n'est pas en service (" + b.value(3).toString() + ").";
    }

    // 2. L'evenement fait avancer l'intervention choisie (ou la recommandee)
    if (erreur.isEmpty() && refus.isEmpty()) {
        const QList<InterventionTerrain> liste = interventionsDe(r.idEmploye);
        const InterventionTerrain *c = nullptr;
        for (const auto &t : liste)
            if (idChoisi ? t.id == idChoisi : (r.evenement != "FIN" || t.statut == "En cours")) { c = &t; break; }

        if (r.evenement == "BADGE") {
            if (c) r.idIntervention = c->id;
            r.message = liste.isEmpty() ? "Aucune intervention ouverte."
                      : QString("%1 intervention(s) ouverte(s) : choisissez-en une puis appuyez sur ARRIVÉE.")
                            .arg(liste.size());
        } else if (!c) {
            refus = idChoisi ? QString("L'intervention n°%1 n'est pas ouverte pour %2.").arg(idChoisi).arg(r.employe)
                  : r.evenement == "ARRIVE" ? "Aucune intervention planifiée pour " + r.employe + "."
                                            : "Aucune intervention en cours : appuyez d'abord sur ARRIVÉE.";
        } else if (r.evenement == "FIN" && c->statut != "En cours") {
            refus = QString("L'intervention n°%1 n'a pas commencé : appuyez d'abord sur ARRIVÉE.").arg(c->id);
        } else {
            r.idIntervention = c->id;
            const QString nom = QString("n°%1 · %2").arg(c->id).arg(c->objet);
            if (r.evenement == "ARRIVE") {
                // ponytail: la maquette n'a qu'un servo ; on suit l'etat par intervention (un coffret par site)
                if (c->coffretOuvert)
                    r.message = nom + " : le coffret est déjà ouvert.";
                else if (executer("UPDATE INTERVENTION SET STATUT = 'En cours', DATE_DEBUT = NVL(DATE_DEBUT, SYSDATE) "
                                  "WHERE ID_INTERVENTION = :i", r.idIntervention, erreur)
                      && executer("UPDATE EQUIPEMENT SET STATUT = 'En maintenance' WHERE ID_EQUIPEMENT IN "
                                  "(SELECT ID_EQUIPEMENT FROM INTERVENTION_EQUIPEMENT WHERE ID_INTERVENTION = :i)",
                                  r.idIntervention, erreur)) {
                    r.ordre = 'O';
                    r.baseModifiee = true;
                    const QDateTime debut = c->debut.isValid() ? c->debut : QDateTime::currentDateTime();
                    r.message = nom + " : en cours depuis " + debut.toString("HH:mm") + " · ouverture du coffret.";
                }
            } else if (executer("UPDATE INTERVENTION SET STATUT = 'Terminée', DATE_CLOTURE = SYSDATE WHERE ID_INTERVENTION = :i",
                                r.idIntervention, erreur)
                       && executer("UPDATE EQUIPEMENT SET STATUT = 'Opérationnel' WHERE ID_EQUIPEMENT IN "
                                   "(SELECT ID_EQUIPEMENT FROM INTERVENTION_EQUIPEMENT WHERE ID_INTERVENTION = :i)",
                                   r.idIntervention, erreur)) {
                if (c->coffretOuvert) r.ordre = 'F';
                r.baseModifiee = true;
                const QString duree = c->debut.isValid()
                    ? " en " + formaterDuree(c->debut.secsTo(QDateTime::currentDateTime()) / 60) : QString();
                r.message = nom + " terminée" + duree
                          + (c->equipement ? " · équipement Opérationnel" : "")
                          + (c->coffretOuvert ? " · fermeture du coffret." : " (coffret déjà fermé).");
            }
        }
    }
    r.accepte = erreur.isEmpty() && refus.isEmpty();
    if (!refus.isEmpty()) r.message = refus;

    // 3. Journal, dans la meme transaction (accepte ou refuse)
    if (erreur.isEmpty()) {
        QSqlQuery j;
        j.prepare("INSERT INTO JOURNAL_TERRAIN (ID_JOURNAL, UID_BADGE, ID_EMPLOYE, ID_INTERVENTION, "
                  "EVENEMENT, RESULTAT, ORDRE_ENVOYE, MOTIF) "
                  "VALUES (SEQ_JOURNAL_TERRAIN.NEXTVAL, :uid, :emp, :inter, :evt, :res, :ordre, :motif)");
        j.bindValue(":uid", sansBadge ? QString("-") : r.uid);
        j.bindValue(":emp", entierOuNull(r.idEmploye));
        j.bindValue(":inter", entierOuNull(r.idIntervention));
        j.bindValue(":evt", r.evenement);
        j.bindValue(":res", r.accepte ? "ACCEPTE" : "REFUSE");
        j.bindValue(":ordre", r.ordre.isNull() ? QVariant(QMetaType::fromType<QString>()) : QVariant(QString(r.ordre)));
        j.bindValue(":motif", r.message.left(200));
        if (!j.exec()) erreur = texteErreur(j.lastError());
    }

    if (!erreur.isEmpty() || !db.commit()) {
        if (erreur.isEmpty()) erreur = texteErreur(db.lastError());
        db.rollback();
        r.accepte = r.baseModifiee = false;
        r.ordre = QChar();                                  // rien en base -> le moteur ne bouge pas
        r.message = "Erreur Oracle, rien n'a été enregistré : " + erreur;
    }
    return r;
}

Terrain::Bilan Terrain::bilanDuJour()
{
    Bilan b;
    QSqlQuery q("SELECT (SELECT COUNT(*) FROM INTERVENTION WHERE STATUT = 'Terminée' AND DATE_CLOTURE >= TRUNC(SYSDATE)),"
                " (SELECT COUNT(*) FROM INTERVENTION WHERE STATUT = 'En cours' AND ARCHIVE = 0),"
                " (SELECT COUNT(*) FROM JOURNAL_TERRAIN WHERE RESULTAT = 'REFUSE' AND DATE_EVENEMENT >= TRUNC(SYSDATE))"
                " FROM DUAL");
    if (q.next()) b = {q.value(0).toInt(), q.value(1).toInt(), q.value(2).toInt()};
    return b;
}

void Terrain::chargerInterventions(QSqlQueryModel *m, Vue vue)
{
    static const QString filtres[] = {
        "i.STATUT IN ('Planifiée', 'En cours')",
        "(i.STATUT = 'En cours' OR i.DATE_DEBUT >= TRUNC(SYSDATE) OR i.DATE_CLOTURE >= TRUNC(SYSDATE)"
        " OR (i.STATUT = 'Planifiée' AND TRUNC(i.DATE_PLANIFIEE) = TRUNC(SYSDATE)))",
        "1 = 1"};
    const QString ordre = vue == Historique
        ? "NVL(i.DATE_DEBUT, i.DATE_PLANIFIEE) DESC, i.ID_INTERVENTION DESC"
        : "CASE i.STATUT WHEN 'En cours' THEN 0 WHEN 'Planifiée' THEN 1 ELSE 2 END, i.DATE_PLANIFIEE, i.ID_INTERVENTION";
    // MINUTES : duree reelle (jusqu'a maintenant si l'intervention est encore en cours)
    remplir(m,
        "SELECT i.ID_INTERVENTION, TO_CHAR(NVL(i.DATE_DEBUT, i.DATE_PLANIFIEE), 'DD/MM/YYYY'), "
        "TO_CHAR(i.DATE_DEBUT, 'HH24:MI'), "
        "TO_CHAR(i.DATE_CLOTURE, CASE WHEN TRUNC(i.DATE_CLOTURE) = TRUNC(NVL(i.DATE_DEBUT, i.DATE_CLOTURE)) "
        "  THEN 'HH24:MI' ELSE 'DD/MM HH24:MI' END), "
        "CASE WHEN i.MINUTES IS NULL THEN NULL WHEN i.MINUTES < 60 THEN i.MINUTES || ' min' "
        "  WHEN i.MINUTES < 1440 THEN FLOOR(i.MINUTES / 60) || ' h ' || LPAD(MOD(i.MINUTES, 60), 2, '0') "
        "  ELSE FLOOR(i.MINUTES / 1440) || ' j ' || FLOOR(MOD(i.MINUTES, 1440) / 60) || ' h' END, "
        "e.PRENOM || ' ' || e.NOM, NVL(q.NOM_EQUIPEMENT, 'Station ' || s.NOM_STATION), s.NOM_STATION, "
        "i.STATUT, i.PRIORITE, i.TYPE_INTERVENTION, "
        "CASE WHEN " + QString(ETAT_COFFRET) + " = 'O' THEN 'Ouvert' ELSE 'Fermé' END, "
        "DBMS_LOB.SUBSTR(i.RAPPORT_INTERVENTION, 300, 1) "
        "FROM (SELECT x.*, ROUND((NVL(x.DATE_CLOTURE, SYSDATE) - x.DATE_DEBUT) * 1440) MINUTES FROM INTERVENTION x) i "
        "JOIN EMPLOYE e ON e.ID_EMPLOYE = i.ID_EMPLOYE "
        "JOIN STATION s ON s.ID_STATION = i.ID_STATION "
        "LEFT JOIN INTERVENTION_EQUIPEMENT ie ON ie.ID_INTERVENTION = i.ID_INTERVENTION "
        "LEFT JOIN EQUIPEMENT q ON q.ID_EQUIPEMENT = ie.ID_EQUIPEMENT "
        "WHERE i.ARCHIVE = 0 AND " + filtres[vue] + " ORDER BY " + ordre,
        {"N°", "Date", "Début", "Fin", "Durée", "Technicien", "Objet", "Station", "Statut", "Priorité", "Type",
         "Coffret", "Rapport"});
}

void Terrain::chargerJournal(QSqlQueryModel *m)
{
    remplir(m,
        "SELECT * FROM ("
        " SELECT TO_CHAR(j.DATE_EVENEMENT, 'DD/MM HH24:MI:SS'), j.EVENEMENT,"
        " CASE WHEN e.ID_EMPLOYE IS NOT NULL THEN e.PRENOM || ' ' || e.NOM END,"
        " j.ID_INTERVENTION, j.RESULTAT, j.ORDRE_ENVOYE, j.MOTIF, j.UID_BADGE"
        " FROM JOURNAL_TERRAIN j LEFT JOIN EMPLOYE e ON e.ID_EMPLOYE = j.ID_EMPLOYE"
        " ORDER BY j.ID_JOURNAL DESC) WHERE ROWNUM <= 100",
        {"Heure", "Événement", "Employé", "N°", "Résultat", "Moteur", "Détail", "Badge"});
}

void Terrain::chargerBadges(QSqlQueryModel *m)
{
    remplir(m,
        "SELECT b.UID_BADGE, e.PRENOM || ' ' || e.NOM, e.POSTE, "
        "CASE b.ACTIF WHEN 1 THEN 'Actif' ELSE 'Désactivé' END, TO_CHAR(b.DATE_ATTRIBUTION, 'DD/MM/YYYY'), b.ID_EMPLOYE "
        "FROM BADGE_RFID b JOIN EMPLOYE e ON e.ID_EMPLOYE = b.ID_EMPLOYE ORDER BY e.NOM, e.PRENOM",
        {"Badge", "Employé", "Poste", "État", "Attribué le", "N° employé"});
}

void Terrain::chargerEmployes(QSqlQueryModel *m)
{
    remplir(m, "SELECT ID_EMPLOYE, PRENOM || ' ' || NOM || ' (' || NVL(POSTE, '?') || ')' "
               "FROM EMPLOYE WHERE STATUT = 'Actif' ORDER BY NOM, PRENOM", {});
}

bool Terrain::attribuerBadge(const QString &uid, int idEmploye, QString &message)
{
    const QString u = normaliserUid(uid);
    if (u.isEmpty()) {
        message = "UID invalide : 8 à 20 caractères hexadécimaux (ex. 1D232307).";
        return false;
    }
    // Badge deja connu -> reattribue et reactive ; sinon -> nouveau badge
    QSqlQuery q;
    q.prepare("UPDATE BADGE_RFID SET ID_EMPLOYE = :e, ACTIF = 1, DATE_ATTRIBUTION = SYSDATE WHERE UID_BADGE = :u");
    q.bindValue(":e", idEmploye);
    q.bindValue(":u", u);
    bool ok = q.exec();
    const bool nouveau = ok && q.numRowsAffected() == 0;
    if (nouveau) {
        q.prepare("INSERT INTO BADGE_RFID (UID_BADGE, ID_EMPLOYE) VALUES (:u, :e)");
        q.bindValue(":u", u);
        q.bindValue(":e", idEmploye);
        ok = q.exec();
    }
    message = ok ? QString("Badge %1 %2.").arg(u, nouveau ? "enregistré et attribué" : "réattribué et activé")
                 : "Attribution impossible : " + texteErreur(q.lastError());
    return ok;
}

bool Terrain::supprimerBadge(const QString &uid)
{
    QSqlQuery q;
    q.prepare("DELETE FROM BADGE_RFID WHERE UID_BADGE = :u");   // le journal garde l'UID en texte
    q.bindValue(":u", uid);
    return q.exec() && q.numRowsAffected() > 0;
}
QString Terrain::proprietaireBadge(const QString &uid)
{
    QSqlQuery q;
    q.prepare("SELECT e.PRENOM || ' ' || e.NOM FROM BADGE_RFID b JOIN EMPLOYE e ON e.ID_EMPLOYE = b.ID_EMPLOYE "
              "WHERE b.UID_BADGE = :u");
    q.bindValue(":u", normaliserUid(uid));
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}
bool Terrain::changerEtatBadge(const QString &uid, bool actif)
{
    QSqlQuery q;
    q.prepare("UPDATE BADGE_RFID SET ACTIF = :a WHERE UID_BADGE = :u");
    q.bindValue(":a", actif ? 1 : 0);
    q.bindValue(":u", uid);
    return q.exec() && q.numRowsAffected() > 0;
}
