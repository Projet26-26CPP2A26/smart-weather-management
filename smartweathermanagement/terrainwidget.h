#ifndef TERRAINWIDGET_H
#define TERRAINWIDGET_H

#include <QWidget>
#include "terrain.h"

class Arduino;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QPlainTextEdit;
class QTableView;
class QListWidget;
class QStackedWidget;
class QSqlQueryModel;
class QTimer;

// Page "Terrain RFID" : le technicien badge sur l'Arduino, choisit son intervention a l'ecran,
// appuie sur ARRIVEE / FIN ; Qt decide (Oracle) et ordonne au moteur d'ouvrir / fermer le coffret.
class TerrainWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TerrainWidget(QWidget *parent = nullptr);
    void refreshData();                         // appelee a l'affichage de la page (apres connexion Oracle)

private slots:
    void traiterLigne(const QString &ligne);    // une ligne recue de l'Arduino

private:
    void afficherResultat(const ResultatTerrain &r, const QString &avertissement);
    void majListe(int idASelectionner);         // interventions ouvertes du technicien present
    void majEtapes();                           // 1 Badge -> 2 Arrivee -> 3 Fin
    void majChrono();
    void majTables();
    void detailIntervention(int ligne);
    void attribuer(const QString &uid, QComboBox *choix);
    void majBoutonsBadge();                     // textes / etats selon le badge selectionne
    void journaliser(const QString &texte);
    const InterventionTerrain *selection() const;

    Arduino *m_arduino;
    QSqlQueryModel *m_interventions, *m_journal, *m_badges, *m_employes;

    // Liaison serie et etat general
    QComboBox *m_port;
    QPushButton *m_btnLiaison;
    QLabel *m_etatLiaison, *m_coffret, *m_bilan;

    // Carte "Sur le terrain"
    QStackedWidget *m_carte;                    // 0 attente, 1 technicien, 2 badge inconnu
    QLabel *m_avatar, *m_nom, *m_fiche, *m_uid, *m_etapes[3], *m_chrono, *m_decision, *m_uidInconnu;
    QListWidget *m_liste;
    QComboBox *m_employeInconnu;
    QTimer *m_minuteur;

    // Onglets
    QComboBox *m_vue;
    QTableView *m_tblInterventions, *m_tblBadges;
    QLabel *m_detail;
    QLineEdit *m_uidBadge;
    QComboBox *m_employe;
    QPushButton *m_btnAttribuer, *m_btnEtat, *m_btnSupprimer;
    QPlainTextEdit *m_moniteur;

    QString m_uidCourant;                       // dernier badge presente
    int m_employeCourant = 0;
    bool m_termine = false;                     // derniere action : FIN acceptee
    QList<InterventionTerrain> m_ouvertes;
};

#endif // TERRAINWIDGET_H
