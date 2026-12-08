#ifndef TERRAIN_H
#define TERRAIN_H

#include <QString>
#include <QChar>
#include <QList>
#include <QDateTime>

class QSqlQueryModel;

// Reponse de Qt a un message de l'Arduino
struct ResultatTerrain {
    QString evenement;          // BADGE / ARRIVE / FIN (vide = message ignore)
    QString uid;
    bool    accepte = false;
    bool    baseModifiee = false; // l'intervention a change d'etat dans Oracle (ARRIVEE / FIN acceptees)
    QChar   ordre;              // 'O' ouvrir / 'F' fermer le coffret, nul = le moteur ne bouge pas
    int     idEmploye = 0;      // 0 si badge inconnu
    QString employe;            // "Yousri Shabou"
    QString fiche;              // "Technicien de maintenance · Tunis"
    int     idIntervention = 0;
    QString message;            // phrase affichee a l'ecran (resultat ou motif du refus)
};

// Une intervention ouverte d'un technicien, telle qu'il la choisit sur le terrain
struct InterventionTerrain {
    int       id = 0;
    QString   objet;            // "Baromètre Médenine" ou "Station Tunis-Carthage"
    QString   station, type, priorite, statut;
    QDateTime prevue, debut;    // debut = heure de l'ARRIVEE badgee (invalide si pas encore commencee)
    bool      equipement = false;
    bool      coffretOuvert = false;
};

// Couche metier du scenario "technicien sur le terrain" (tables BADGE_RFID, INTERVENTION_EQUIPEMENT,
// JOURNAL_TERRAIN, INTERVENTION.DATE_DEBUT). Le SQL est ICI, la page TerrainWidget ne fait qu'afficher.
class Terrain
{
public:
    // Traite une ligne de l'Arduino : "BADGE;UID", "ARRIVE;UID" ou "FIN;UID".
    // idChoisi : l'intervention choisie a l'ecran par le technicien (0 = la recommandee).
    // Verifie le badge, fait avancer l'intervention, journalise : tout dans UNE transaction.
    // L'ordre moteur n'est rendu qu'apres le COMMIT (base et coffret restent coherents).
    static ResultatTerrain traiter(const QString &ligne, int idChoisi = 0);

    // Interventions "Planifiée" / "En cours" du technicien, la recommandee en premier :
    // en cours d'abord, puis priorite (Urgente > Haute > Moyenne > Basse), puis date prevue.
    static QList<InterventionTerrain> interventionsDe(int idEmploye);

    // Interventions dont le coffret est ouvert. Chaque intervention a son coffret (un par site) ;
    // l'etat vient du dernier ordre journalise : il survit a un redemarrage de l'application.
    static QList<int> coffretsOuverts();

    struct Bilan { int terminees = 0, enCours = 0, refus = 0; };
    static Bilan bilanDuJour();

    // Remplissage des tableaux de la page
    enum Vue { Ouvertes, Aujourdhui, Historique };
    static void chargerInterventions(QSqlQueryModel *m, Vue vue);
    static void chargerJournal(QSqlQueryModel *m);         // 100 derniers evenements
    static void chargerBadges(QSqlQueryModel *m);
    static void chargerEmployes(QSqlQueryModel *m);        // actifs : colonne 0 = id, 1 = libelle

    // Badges : attribuer (ou reattribuer) un UID a un employe, activer / desactiver
    static bool attribuerBadge(const QString &uid, int idEmploye, QString &message);
    static bool changerEtatBadge(const QString &uid, bool actif);
    static bool supprimerBadge(const QString &uid);
    static QString proprietaireBadge(const QString &uid);  // "" si badge libre
    static QString normaliserUid(const QString &uid);       // "1d 23 23 07" -> "1D232307", "" si invalide
    static QString formaterDuree(qint64 minutes);           // 105 -> "1 h 45 min", 5274 -> "3 j 15 h"
};

#endif // TERRAIN_H
