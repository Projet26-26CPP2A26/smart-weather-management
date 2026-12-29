#ifndef EQUIPEMENT_H
#define EQUIPEMENT_H

#include <QString>
#include <QDate>
#include <QDateTime>
#include <QSqlQueryModel>
#include <QMap>
#include <QList>

// Une ligne du classement "sante" (metier innovant 1)
struct SanteEquipement {
    int     id;
    QString nom, type, station, statut, niveau;   // niveau : Critique / A surveiller / Bon
    double  ageAns;
    int     score;                                // 0 (a remplacer) .. 100 (parfait)
};

// Un employe proposable pour une intervention (metier innovant 2)
struct TechnicienPropose {
    int     id;
    QString nom, poste, gouvernorat;
    int     charge;       // interventions deja ouvertes (Planifiee / En cours)
    bool    memeRegion;   // meme gouvernorat que la station de l'equipement
    bool    badgeActif;   // peut pointer sur le terrain avec son badge RFID
};

// Une intervention de l'historique d'un equipement (fiche detaillee)
struct HistoriqueIntervention {
    int     id;
    QString type, statut, technicien, quand;      // quand : debut reel, sinon date prevue
    int     minutes;                              // duree reelle, -1 si pas terminee
    QString rapport;
    int     idTechnicien;
    QString priorite;
    QDateTime prevue;
    bool ouverte() const { return statut == "Planifiée" || statut == "En cours"; }
};

// Couche metier : toute la logique SQL de la table EQUIPEMENT est ICI,
// jamais derriere un bouton (architecture Modele-Vue de l'atelier CRUD).
class Equipement
{
private:
    int     id_equipement;
    QString nom_equipement;
    QString type_equipement;
    QString marque;
    QString numero_serie;
    QDate   date_installation;
    QString statut;
    QString id_station;

public:
    Equipement();
    Equipement(int id, const QString &nom, const QString &type, const QString &marque,
               const QString &serie, const QDate &date, const QString &statut, const QString &idStation);

    // Controle de saisie : renvoie un message d'erreur, ou "" si tout est valide
    QString verifier() const;

    // CRUD
    bool ajouter();                 // Create (l'ID vient de SEQ_EQUIPEMENT)
    static QSqlQueryModel *afficher(const QString &recherche = "", const QString &tri = ""); // Read
    // Read dans un modele existant (la page garde le meme modele) ; statut "" = tous
    static void remplir(QSqlQueryModel *model, const QString &recherche, const QString &tri, const QString &statut);
    bool modifier();                // Update (utilise id_equipement)
    static bool supprimer(int id);  // Delete

    // Metiers
    // Statistiques : nombre d'equipements par "Statut" ou par "Type"
    static QMap<QString, int> repartition(const QString &champ);
    // Export PDF de la liste (avec la recherche et le tri courants)
    static bool exporterPdf(const QString &fichier, const QString &recherche = "", const QString &tri = "");

    // Metier innovant 1 : score de sante (age / duree de vie du type, statut, etat de la station)
    static int calculerScore(const QString &type, const QDate &installation, const QString &statut,
                             const QString &statutStation, double *ageAns = nullptr);
    static QString niveauSante(int score);
    static QList<SanteEquipement> classementSante();            // du plus risque au moins risque
    static bool exporterSantePdf(const QString &fichier);

    // Metier innovant 2 : un equipement en panne (corrective) ou mis "En maintenance" (preventive) -> intervention.
    // Il ne passe "En maintenance" que si l'intervention est creee.
    // techniciensPour : employes actifs, le recommande en premier
    //   (technicien d'abord, puis meme gouvernorat que la station, puis le moins charge).
    static QList<TechnicienPropose> techniciensPour(int idEquipement);
    // Cree l'intervention (station de l'equipement, technicien choisi), la relie a l'equipement
    // et passe l'equipement "En maintenance", en une seule transaction. false + message si impossible.
    static bool creerInterventionPanne(int idEquipement, int idTechnicien, const QDateTime &prevue,
                                       const QString &priorite, QString &message);
    // Modifie une intervention encore ouverte (technicien, priorite, date prevue). false + message si impossible.
    static bool modifierIntervention(int idIntervention, int idTechnicien, const QDateTime &prevue,
                                     const QString &priorite, QString &message);
    // Interventions reliees a l'equipement, la plus recente en premier
    static QList<HistoriqueIntervention> historique(int idEquipement);

    // Stations pour la liste deroulante du formulaire : (id, nom), triees par nom
    static QList<QPair<QString, QString>> stations();

    // Dernier message d'erreur Oracle, pour l'affichage dans la fenetre
    static QString derniereErreur();
};

#endif // EQUIPEMENT_H
