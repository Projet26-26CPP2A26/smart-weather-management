#ifndef EQUIPEMENTWINDOW_H
#define EQUIPEMENTWINDOW_H

#include <QWidget>
#include "equipement.h"

class QSqlQueryModel;
class QTableView;
class QLineEdit;
class QComboBox;
class QLabel;
class QPushButton;
class QButtonGroup;
class QFrame;
class QListWidget;
class QProgressBar;

// Page "Gestion des equipements" : compteurs cliquables, liste epuree, fiche detaillee au clic.
// Le SQL reste dans la classe Equipement (architecture Modele-Vue).
class EquipementWindow : public QWidget
{
    Q_OBJECT

public:
    explicit EquipementWindow(QWidget *parent = nullptr);
    void refreshData();                     // appelee a l'affichage de la page (apres connexion Oracle)

private:
    void actualiser();                      // tableau (recherche + statut + tri) et compteurs
    void afficherFiche(int ligne);          // panneau de droite
    void ouvrirFormulaire(bool modification);
    void supprimer();
    void exporterPdf();
    void statistiques();
    void santeDuParc();                     // metier innovant 1
    void creerIntervention();               // metier innovant 2 : creer, ou modifier celle deja ouverte

    QSqlQueryModel *m_modele;
    QTableView *m_table;
    QLineEdit *m_recherche;
    QComboBox *m_tri;
    QButtonGroup *m_filtres;                // tuiles : Tous / Operationnels / En panne / En maintenance
    QLabel *m_compteurs[4];
    QLabel *m_nbResultats;

    // Fiche detaillee
    QFrame *m_fiche;
    QLabel *m_fNom, *m_fSous, *m_fStatut, *m_fSerie, *m_fInstallation, *m_fStation, *m_fSante;
    QProgressBar *m_fBarre;
    QListWidget *m_fHistorique;
    QPushButton *m_fIntervention;

    int m_id = 0;                           // equipement affiche dans la fiche (0 = aucun)
    QStringList m_ligne;                    // ses valeurs (colonnes du modele)
    HistoriqueIntervention m_ouverte{};     // intervention ouverte de l'equipement (id 0 = aucune)
};

#endif // EQUIPEMENTWINDOW_H
