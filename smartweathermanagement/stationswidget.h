#ifndef STATIONSWIDGET_H
#define STATIONSWIDGET_H

// Page « Stations » : gestion (ajout, modification, suppression), statistiques, suggestion d'emplacement
// et Heartbeat Score. Reprise du module 2 (projet « integration final »), sur le tableau relie aux autres modules.
#include <QDate>
#include <QWidget>

class QComboBox;
class QLineEdit;
class QSqlQueryModel;
class QTableView;

class StationsWidget : public QWidget
{
    Q_OBJECT
public:
    explicit StationsWidget(QWidget *parent = nullptr);
    void rafraichir();
    static int heartbeat(const QString &statut, const QDate &installation);   // 0..100 : statut (60) + jeunesse (40)
    bool ecrirePdf(const QString &chemin);
    bool ecrireCsv(const QString &chemin);
    // id 0 : nouvelle station. Renvoie un message d'erreur, vide si tout va bien.
    static QString enregistrer(int id, const QString &nom, const QString &type, const QString &gouvernorat,
                               double altitude, const QString &statut, const QDate &installation);
    static QString supprimerStation(int id);

private:
    void editer(bool modification);
    void supprimer();
    void exporter();
    void statistiques();
    void suggestion();
    void afficherHeartbeat();
    int idChoisi() const;

    QLineEdit *m_recherche;
    QComboBox *m_tri;
    QSqlQueryModel *m_modele;
    QTableView *m_table;
};

#endif // STATIONSWIDGET_H
