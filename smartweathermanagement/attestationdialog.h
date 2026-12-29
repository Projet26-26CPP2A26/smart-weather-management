#ifndef ATTESTATIONDIALOG_H
#define ATTESTATIONDIALOG_H

// Attestation meteorologique : demande -> station la plus proche ayant des releves -> PDF numerote -> suivi.
// Reprise du module 3 de Yassine et Aws (projet MeteoApp).
#include <QDialog>

class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QLineEdit;
class QSqlQueryModel;
class QTableView;

bool ecrireHtmlPdf(const QString &html, const QString &chemin);     // A4, false si le fichier n'est pas inscriptible

QStringList nomsGouvernorats();

class AttestationDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AttestationDialog(QWidget *parent = nullptr);
    static bool initialiserTable();
    static double distanceKm(double lat1, double lon1, double lat2, double lon2);

private:
    void recharger();
    void generer();
    bool changerStatut(int id, const QString &statut, int station = 0);

    QLineEdit *m_demandeur, *m_lieu;
    QComboBox *m_gouvernorat, *m_statut;
    QDoubleSpinBox *m_lat, *m_lon;
    QDateEdit *m_du, *m_au;
    QTableView *m_table;
    QSqlQueryModel *m_modele;
    QString m_chemin;                       // impose le fichier de sortie (tests) ; vide : on demande
};

#endif // ATTESTATIONDIALOG_H
