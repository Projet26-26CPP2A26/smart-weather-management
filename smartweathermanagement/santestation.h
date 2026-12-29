#ifndef SANTESTATION_H
#define SANTESTATION_H

// Sante des stations d'apres leurs releves (module Maintenance de Yassine et Aws).
// Mesure anormale : ecart de plus de 3 ecarts-types avec la moyenne de la station, critique au-dela de 4.
// On compte les HEURES touchees et non les releves : une carte Arduino en envoie un toutes les 3 s.
// Requete directe et non des vues : le compte Oracle « smartweather » n'a pas le droit CREATE VIEW.
#include <QDebug>
#include <QList>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>

// PRECIPITATION en mm, ou NULL : la carte meteo (DHT, ni pression ni vent) y range la valeur brute 0-1023 de son capteur
static const char *const PLUIE_MM =
    "(CASE WHEN PRESSION IS NOT NULL OR VITESSE_VENT IS NOT NULL OR MODE_COLLECTE = 'Manuel' THEN PRECIPITATION END)";

struct SanteStation {
    int id;
    QString nom;
    int anomalies, critiques;      // heures touchees sur 30 jours
    int semaine, semainePrec;      // 7 derniers jours, 7 jours d'avant
    int score() const { return qMax(0, 100 - 10 * anomalies - 20 * critiques); }
    bool alerteRouge() const { return critiques > 0 || score() < 40; }
};

inline QList<SanteStation> santeStations()
{
    QStringList ecarts, stats;
    for (const char *c : {"TEMPERATURE", "HUMIDITE", "PRESSION", "VITESSE_VENT"}) {
        ecarts << QString("NVL(ABS(r.%1 - f.M_%1) / NULLIF(f.E_%1, 0), 0)").arg(c);
        stats << QString("AVG(%1) M_%1, STDDEV(%1) E_%1").arg(c);
    }
    QSqlQuery q;
    QList<SanteStation> l;
    if (!q.exec(QString(
            "SELECT s.ID_STATION, s.NOM_STATION, NVL(a.N, 0), NVL(a.C, 0), NVL(a.S1, 0), NVL(a.S2, 0) FROM STATION s LEFT JOIN "
            "(SELECT ID_STATION, COUNT(DISTINCT H) N, COUNT(DISTINCT CASE WHEN Z > 4 THEN H END) C, "
            " COUNT(DISTINCT CASE WHEN H >= SYSDATE - 7 THEN H END) S1, "
            " COUNT(DISTINCT CASE WHEN H < SYSDATE - 7 AND H >= SYSDATE - 14 THEN H END) S2 FROM "
            " (SELECT r.ID_STATION, TRUNC(r.HORODATAGE, 'HH24') H, GREATEST(%1) Z FROM RELEVE_METEO r JOIN "
            "  (SELECT ID_STATION, %2 FROM RELEVE_METEO WHERE NVL(MODE_COLLECTE, '-') <> 'Simulation' "
            "   GROUP BY ID_STATION HAVING COUNT(*) >= 10) f ON f.ID_STATION = r.ID_STATION "
            "  WHERE r.HORODATAGE >= SYSDATE - 30 AND NVL(r.MODE_COLLECTE, '-') <> 'Simulation') "
            " WHERE Z > 3 GROUP BY ID_STATION) a ON a.ID_STATION = s.ID_STATION ORDER BY s.NOM_STATION")
            .arg(ecarts.join(", "), stats.join(", "))))
        qWarning() << "Sante des stations :" << q.lastError().text();
    while (q.next())
        l.append({q.value(0).toInt(), q.value(1).toString(), q.value(2).toInt(), q.value(3).toInt(), q.value(4).toInt(), q.value(5).toInt()});
    return l;
}

#endif // SANTESTATION_H
