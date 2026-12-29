#ifndef STATIONMETEO_H
#define STATIONMETEO_H

// ============================================================================
// PROJET SMART WEATHER MANAGEMENT - MODULE 1 : GESTION DES EMPLOYÉS
// SEMAINE 10 : CLASSE MÉTIER StationMeteo
// ÉTUDIANTE : SALMA RIDENE
//
// Rôle : persistance des relevés Arduino dans la base de données Oracle/SQLite
//        + détection d'alertes météo (température, humidité, gel, pluie)
// ============================================================================

#include <QString>
#include <QSqlQueryModel>

struct ReleverMeteo {
    double temperature = 0.0;   // °C
    double humidite    = 0.0;   // %
    int    pluie       = 0;     // 0–1023 (valeur brute ADC)
    bool   gelDetecte  = false;
    QString dateHeure;          // "YYYY-MM-DD HH:MM:SS"
    QString stationId;          // ex. "Arduino-UNO-INM-01"
};

class StationMeteo {
public:
    // ── Constructeur ───────────────────────────────────────────────────────
    explicit StationMeteo(const QString &stationId = "Arduino-UNO-INM-01");

    // ── DDL : crée les tables si elles n'existent pas ─────────────────────
    static bool initialiserTables();

    // ── CRUD ───────────────────────────────────────────────────────────────
    bool enregistrerReleve(double temp, double hum, int pluie, bool gel, const QString &mode = "Automatique");
    static void afficherReleves(QSqlQueryModel *model, int limite = 50, int station = 0);   // 0 = toutes

    // ── Logique métier ─────────────────────────────────────────────────────
    bool detecterAlerte(const ReleverMeteo &r) const;
    bool synchroniserAlertes(const ReleverMeteo &r, bool simulation = false);   // ouvre / clôture dans ALERTES

    // Ouvre, aggrave ou clôture l'alerte d'une carte (« Station Arduino », « Station vent et pluie »)
    bool tenirAlerte(const QString &carte, bool simulation, const QString &type, bool depasse, bool normal,
                     const QString &severite, const QString &detail);

    // ── Station vent et pluie (Yassine et Aws) ─────────────────────────────
    bool enregistrerVentPluie(double vent, double pluie);
    static void afficherVentPluie(QSqlQueryModel *model, int station);

    // ── Parsing ligne série ────────────────────────────────────────────────
    // "T:28.50,H:65.30,R:120,GEL:0" → true + valeurs remplies
    static bool parseLigneSerie(const QString &ligne,
                                double &temp, double &hum,
                                int    &pluie, bool &gel);

    int idStation = 1;             // STATION.ID_STATION où la carte est installée

    // ── Seuils configurables ───────────────────────────────────────────────
    double seuilTempMax  = 35.0;   // °C  → alerte chaleur
    double seuilHumMin   =  20.0;  // %   → alerte sécheresse
    int    seuilPluieMax =  700;   // ADC → alerte pluie forte (sur 1023)

    QString lastError() const { return m_lastError; }

private:
    QString m_stationId;
    mutable QString m_lastError;
    static bool tableExiste(const QString &nom);
};

#endif // STATIONMETEO_H

