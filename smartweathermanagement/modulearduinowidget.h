#ifndef MODULEARDUINOWIDGET_H
#define MODULEARDUINOWIDGET_H

// ============================================================================
// PROJET SMART WEATHER MANAGEMENT - MODULE 1 : GESTION DES EMPLOYÉS & STATION
// SEMAINE 11 : SCÉNARIO ARDUINO BIDIRECTIONNEL (INPUT & OUTPUT & PASSAGE PAR BD)
// CONFORMITÉ ODDs & MATÉRIEL RECYCLABLE
// ÉTUDIANTE : SALMA RIDENE
//
// 1. SENS INPUT  : Arduino ➡️ QT & Base de données (Télémétrie capteurs DHT22, Pluie, Gel)
// 2. SENS OUTPUT : QT & Base de données ➡️ Arduino (Ordres actionneurs Buzzer, LEDs, LCD, Ventilation)
// 3. PASSAGE PAR LA BASE DE DONNÉES (Condition d'excellence Note A)
// ============================================================================

#include <QWidget>
#include <QTimer>
#include "arduino.h"
#include "stationmeteo.h"

class QLabel;
class QComboBox;
class QPushButton;
class QTableView;
class QSqlQueryModel;
class QProgressBar;
class QDoubleSpinBox;
class QTextEdit;
class QLineEdit;

class ModuleArduinoWidget : public QWidget {
    Q_OBJECT
public:
    explicit ModuleArduinoWidget(QWidget *parent = nullptr);
    ~ModuleArduinoWidget();

private slots:
    void onConnecterClicked();
    void onLigneRecue(const QString &ligne);
    void onConnexionChanged(bool connecte, const QString &info);
    void onAlertOnClicked();
    void onAlertOffClicked();
    void onVentilToggleClicked();
    void onEnvoyerMessageLcdClicked();
    void onStatusClicked();
    void onSimulerInputClicked();
    void rafraichirTableau();
    void afficherInfosODD();

private:
    void construireUI();
    void mettreAJourJauges(double temp, double hum, int pluie, bool gel);
    void evaluerEtAlerte(double temp, double hum, int pluie, bool gel);
    QString typeAlerteMessage(double temp, double hum, int pluie, bool gel) const;

    // ── Objets métier ───────────────────────────────────────────────────────
    Arduino        *m_arduino        = nullptr;
    StationMeteo   *m_station        = nullptr;
    QTimer         *m_timerRefresh   = nullptr;
    bool            m_alerteActive   = false;
    bool            m_ventilActive   = false;
    bool            m_ventilAuto     = false;   // ventilation demarree par le seuil (et non a la main)
    bool            m_alarmeCoupee   = false;   // coupee a la main pendant l'incident en cours
    bool            m_ventilCoupee   = false;
    bool            m_simulation     = false;   // releve fabrique par « Simuler un relevé »

    // ── Widgets UI ──────────────────────────────────────────────────────────
    QComboBox      *m_cmbStation       = nullptr;
    QComboBox      *m_cmbPort          = nullptr;
    QPushButton    *m_btnConnecter     = nullptr;
    QLabel         *m_lblStatut        = nullptr;
    QLabel         *m_lblDbStatus      = nullptr;

    // Sens Input (Arduino ➡️ Qt)
    QLabel         *m_lblTemp          = nullptr;
    QLabel         *m_lblHum           = nullptr;
    QLabel         *m_lblPluie         = nullptr;
    QLabel         *m_lblGel           = nullptr;
    QProgressBar   *m_barTemp          = nullptr;
    QProgressBar   *m_barHum           = nullptr;
    QProgressBar   *m_barPluie         = nullptr;
    QPushButton    *m_btnSimulerInput  = nullptr;

    // Sens Output (Qt ➡️ Arduino)
    QLabel         *m_lblAlerte        = nullptr;
    QPushButton    *m_btnAlertOn       = nullptr;
    QPushButton    *m_btnAlertOff      = nullptr;
    QPushButton    *m_btnVentil        = nullptr;
    QLineEdit      *m_txtLcdMsg        = nullptr;
    QPushButton    *m_btnEnvoyerLcd    = nullptr;
    QPushButton    *m_btnStatus        = nullptr;

    // Configuration Seuils & ODD
    QDoubleSpinBox *m_spSeuilTemp      = nullptr;
    QDoubleSpinBox *m_spSeuilHum       = nullptr;
    QPushButton    *m_btnInfoODD       = nullptr;

    QTextEdit      *m_logSerial        = nullptr;
    QTableView     *m_tableReleves     = nullptr;
    QSqlQueryModel *m_modelReleves     = nullptr;
};

#endif // MODULEARDUINOWIDGET_H
