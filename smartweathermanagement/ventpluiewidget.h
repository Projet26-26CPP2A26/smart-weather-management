#ifndef VENTPLUIEWIDGET_H
#define VENTPLUIEWIDGET_H

// Station vent et pluie avec cadran d'alerte : Arduino de Yassine et Aws (3e groupe, projet MeteoApp).
// INPUT  : KY-003 + HC-SR04 -> Arduino -> Qt -> RELEVE_METEO
// OUTPUT : RELEVE_METEO -> Qt (niveau 0..3) -> Arduino -> servo SG90 (aiguille) et table ALERTES
// Lignes serie, 9600 bauds : « V:12.5;P:35.0 », « READY », « OK:x » ; Qt repond « N:x ».

#include <QDateTime>
#include <QWidget>

class Arduino;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QSqlQueryModel;

// Cadran a aiguille, meme position que le servo (niveau 0..3 -> 0..180°)
class CadranAlerte : public QWidget
{
public:
    explicit CadranAlerte(QWidget *parent = nullptr);
    void setNiveau(int niveau);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    int m_niveau = 0;
};

class VentPluieWidget : public QWidget
{
    Q_OBJECT
public:
    explicit VentPluieWidget(QWidget *parent = nullptr);
    void rafraichirDonnees();                 // relit la base (ouverture de la page)

    // Seuils : 0 vert, 1 jaune, 2 orange, 3 rouge
    static int niveauVent(double kmh);        // rafale max des 10 dernieres minutes
    static int niveauPluie(double mm1h);      // cumul de la derniere heure

private:
    void chargerStations();
    void onLigne(const QString &ligne);
    void onConnexion(bool ok, const QString &message);
    void enregistrer(double eau);
    void evaluer(bool alertes);               // niveau calcule depuis la base -> cadran, servo (et ALERTES)
    void envoyerNiveau(int niveau);
    void journal(const QString &message);
    int idStation() const;

    Arduino *m_arduino;
    QComboBox *m_port, *m_station, *m_test;
    QPushButton *m_connecter;
    QSpinBox *m_periode;
    QLabel *m_etat, *m_vent, *m_eau, *m_pluie1h, *m_niveauTexte;
    CadranAlerte *m_cadran;
    QSqlQueryModel *m_historique;
    QPlainTextEdit *m_journal;

    QDateTime m_dernierEnregistrement;
    double m_rafale = 0;                      // vent max depuis le dernier enregistrement
    double m_derniereEau = -1;                // niveau du pluviometre au dernier enregistrement
    int m_niveauEnvoye = -1;
};

#endif // VENTPLUIEWIDGET_H
