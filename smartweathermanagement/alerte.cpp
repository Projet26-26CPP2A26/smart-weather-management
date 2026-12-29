#include "alerte.h"
#include "connection.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>
#include <QFile>
#include <QTextStream>
#include <QTextDocument>
#include <QPrinter>
#include <QPainter>

Alerte::Alerte()
    : statut("En cours")
{
}

Alerte::Alerte(const QString &id, const QString &type, const QString &severite,
               const QDateTime &emission, const QDateTime &fin,
               const QString &station, const QString &gouv,
               const QString &statut, const QString &desc)
    : idAlerte(id), typeAlerte(type), niveauSeverite(severite),
      dateEmission(emission), dateFin(fin),
      idStation(station), gouvernorat(gouv),
      statut(statut), description(desc)
{
}

bool Alerte::existe(const QString &id)
{
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM ALERTES WHERE ID_ALERTE = :id");
    query.bindValue(":id", id);
    if (query.exec() && query.next()) {
        return query.value(0).toInt() > 0;
    }
    return false;
}

// Execute la requete et garde le message d'Oracle pour l'afficher a l'utilisateur
static QString g_erreur;
static bool executer(QSqlQuery &q)
{
    if (q.exec()) return true;
    g_erreur = texteErreur(q.lastError());
    qWarning() << "Alerte:" << g_erreur;
    return false;
}
QString Alerte::derniereErreur() { return g_erreur; }

// DATE_EMISSION / DATE_FIN sont des DATE : on lie des QDateTime (un texte donne ORA-01861)
bool Alerte::enregistrer(const QString &sql)
{
    QSqlQuery query;
    query.prepare(sql);
    query.bindValue(":type", typeAlerte);
    query.bindValue(":sev", niveauSeverite);
    query.bindValue(":demis", dateEmission);
    query.bindValue(":dfin", dateFin);
    query.bindValue(":st", idStation.toInt());
    query.bindValue(":gouv", gouvernorat);
    query.bindValue(":statut", statut);
    query.bindValue(":descr", description.left(500));
    query.bindValue(":id", idAlerte);
    return executer(query);
}

bool Alerte::ajouter()
{
    return enregistrer("INSERT INTO ALERTES (TYPE_ALERTE, NIVEAU_SEVERITE, DATE_EMISSION, DATE_FIN, ID_STATION, "
                       "GOUVERNORAT, STATUT, DESCRIPTION, ID_ALERTE) "
                       "VALUES (:type, :sev, :demis, :dfin, :st, :gouv, :statut, :descr, :id)");
}

bool Alerte::modifier()
{
    return enregistrer("UPDATE ALERTES SET TYPE_ALERTE = :type, NIVEAU_SEVERITE = :sev, DATE_EMISSION = :demis, "
                       "DATE_FIN = :dfin, ID_STATION = :st, GOUVERNORAT = :gouv, STATUT = :statut, "
                       "DESCRIPTION = :descr WHERE ID_ALERTE = :id");
}

Alerte Alerte::charger(const QString &id)
{
    Alerte a;
    QSqlQuery q;
    q.prepare("SELECT TYPE_ALERTE, NIVEAU_SEVERITE, DATE_EMISSION, DATE_FIN, ID_STATION, GOUVERNORAT, STATUT, "
              "DESCRIPTION FROM ALERTES WHERE ID_ALERTE = :id");
    q.bindValue(":id", id);
    if (executer(q) && q.next())
        a = Alerte(id, q.value(0).toString(), q.value(1).toString(), q.value(2).toDateTime(), q.value(3).toDateTime(),
                   QString::number(q.value(4).toInt()), q.value(5).toString(), q.value(6).toString(), q.value(7).toString());
    return a;
}

// ALT-2026-001, ALT-2026-002... : le tirage au hasard entre 100 et 999 finissait par retomber sur un ID existant
QString Alerte::prochainId()
{
    const QString prefixe = "ALT-" + QString::number(QDate::currentDate().year()) + "-";
    QSqlQuery q;
    q.prepare("SELECT NVL(MAX(TO_NUMBER(REGEXP_SUBSTR(ID_ALERTE, '[0-9]+$'))), 0) + 1 FROM ALERTES WHERE ID_ALERTE LIKE :p");
    q.bindValue(":p", prefixe + "%");
    const int n = executer(q) && q.next() ? q.value(0).toInt() : 1;
    return prefixe + QString("%1").arg(n, 3, 10, QChar('0'));
}

void Alerte::expirer()
{
    QSqlQuery q;
    q.prepare("UPDATE ALERTES SET STATUT = 'Expirée' WHERE STATUT = 'En cours' AND DATE_FIN < SYSDATE");
    executer(q);
}

bool Alerte::mettreAJourSeverite(const QString &id, const QString &nouveauNiveau)
{
    QSqlQuery query;
    query.prepare("UPDATE ALERTES SET NIVEAU_SEVERITE = :sev WHERE ID_ALERTE = :id");
    query.bindValue(":sev", nouveauNiveau);
    query.bindValue(":id", id);
    return query.exec();
}

bool Alerte::supprimer(const QString &id)
{
    QSqlQuery query;
    query.prepare("DELETE FROM ALERTES WHERE ID_ALERTE = :id");
    query.bindValue(":id", id);
    return query.exec();
}

bool Alerte::archiver(const QString &id)
{
    QSqlQuery query;
    query.prepare("UPDATE ALERTES SET STATUT = 'Archivée' WHERE ID_ALERTE = :id");
    query.bindValue(":id", id);
    return query.exec();
}

// Une seule requete pour les tableaux et les exports : dates lisibles et nom de la station
static const QString SELECTION =
    "SELECT a.ID_ALERTE, a.TYPE_ALERTE, a.NIVEAU_SEVERITE, TO_CHAR(a.DATE_EMISSION, 'DD/MM/YYYY HH24:MI'), "
    "TO_CHAR(a.DATE_FIN, 'DD/MM/YYYY HH24:MI'), NVL(s.NOM_STATION, 'Station inconnue'), a.GOUVERNORAT, a.STATUT, "
    "a.DESCRIPTION FROM ALERTES a LEFT JOIN STATION s ON s.ID_STATION = a.ID_STATION";

void Alerte::rechercher(QSqlQueryModel *model, const QString &terme, const QString &type, const QString &severite,
                        const QString &statut, bool parSeverite)
{
    QString sql = SELECTION + " WHERE 1 = 1";
    QStringList valeurs;
    const QString t = terme.trimmed();
    if (!t.isEmpty()) {
        QStringList champs;
        for (const char *c : {"a.ID_ALERTE", "a.TYPE_ALERTE", "a.GOUVERNORAT", "s.NOM_STATION", "a.DESCRIPTION"}) {
            champs << QString("UPPER(%1) LIKE UPPER(?)").arg(c);
            valeurs << "%" + t + "%";
        }
        sql += " AND (" + champs.join(" OR ") + ")";
    }
    if (!type.isEmpty())     { sql += " AND a.TYPE_ALERTE = ?";     valeurs << type; }
    if (!severite.isEmpty()) { sql += " AND a.NIVEAU_SEVERITE = ?"; valeurs << severite; }
    if (!statut.isEmpty())   { sql += " AND a.STATUT = ?";          valeurs << statut; }
    sql += " ORDER BY ";
    if (parSeverite)
        sql += "CASE a.NIVEAU_SEVERITE WHEN 'Rouge' THEN 1 WHEN 'Orange' THEN 2 WHEN 'Jaune' THEN 3 ELSE 4 END, ";
    sql += "a.DATE_EMISSION DESC";

    QSqlQuery q;
    q.prepare(sql);
    for (const QString &v : valeurs) q.addBindValue(v);
    executer(q);
    model->setQuery(std::move(q));
    while (model->canFetchMore()) model->fetchMore();
    const QStringList titres = {"N°", "Type", "Sévérité", "Émission", "Fin", "Station", "Gouvernorat", "Statut", "Description"};
    for (int c = 0; c < titres.size(); ++c) model->setHeaderData(c, Qt::Horizontal, titres[c]);
}

bool Alerte::exporterTXT(const QString &cheminFichier)
{
    QFile file(cheminFichier);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream out(&file);
    out << "========================================================================================\n";
    out << "       SMART WEATHER MANAGEMENT - JOURNAL OFFICIEL DES ALERTES METEOROLOGIQUES\n";
    out << "       Module 4 : Gestion des Alertes & Predictions\n";
    out << "       Date d'exportation : " << QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm:ss") << "\n";
    out << "========================================================================================\n\n";

    QSqlQuery query(SELECTION + " ORDER BY a.DATE_EMISSION DESC");

    int count = 0;
    while (query.next()) {
        count++;
        out << QString("[%1] %2\n").arg(count, 3, 10, QChar('0')).arg(query.value(0).toString());
        out << "   * Type de Risque   : " << query.value(1).toString() << "\n";
        out << "   * Niveau Severite  : " << query.value(2).toString() << "\n";
        out << "   * Periode          : du " << query.value(3).toString() << " au " << query.value(4).toString() << "\n";
        out << "   * Station / Region : " << query.value(5).toString() << " (" << query.value(6).toString() << ")\n";
        out << "   * Statut Operation : " << query.value(7).toString() << "\n";
        out << "   * Description      : " << query.value(8).toString() << "\n";
        out << "----------------------------------------------------------------------------------------\n";
    }

    out << "\nTotal des alertes exportees : " << count << "\n";
    out << "Document certifie conforme pour archivage reglementaire.\n";
    file.close();
    return true;
}

bool Alerte::exporterPDF(const QString &cheminFichier, const QString &utilisateur)
{
    QPrinter printer(QPrinter::ScreenResolution);   // en haute resolution, les px du HTML etaient microscopiques
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(cheminFichier);
    printer.setPageSize(QPageSize(QPageSize::A4));
    printer.setPageOrientation(QPageLayout::Landscape);

    QString html;
    html += "<!DOCTYPE html><html><head><meta charset='utf-8'/>";
    html += "<style>";
    html += "body { font-family: 'Helvetica Neue', Arial, sans-serif; margin: 20px; color: #2c3e50; }";
    html += ".header { text-align: center; border-bottom: 3px solid #2980b9; padding-bottom: 12px; margin-bottom: 20px; }";
    html += ".title { font-size: 24px; font-weight: bold; color: #1a365d; margin: 0; }";
    html += ".subtitle { font-size: 14px; color: #4a5568; margin-top: 5px; }";
    html += ".meta-box { background: #edf2f7; border-radius: 6px; padding: 10px; margin-bottom: 15px; font-size: 12px; }";
    html += "table { width: 100%; border-collapse: collapse; margin-top: 10px; font-size: 11px; }";
    html += "th { background: #2b6cb0; color: white; padding: 8px 6px; text-align: left; }";
    html += "td { padding: 7px 6px; border-bottom: 1px solid #e2e8f0; }";
    html += "tr:nth-child(even) { background-color: #f7fafc; }";
    html += ".badge-rouge { background-color: #e53e3e; color: white; padding: 3px 7px; border-radius: 4px; font-weight: bold; }";
    html += ".badge-orange { background-color: #dd6b20; color: white; padding: 3px 7px; border-radius: 4px; font-weight: bold; }";
    html += ".badge-jaune { background-color: #d69e2e; color: white; padding: 3px 7px; border-radius: 4px; font-weight: bold; }";
    html += ".footer { margin-top: 25px; text-align: right; font-size: 10px; color: #718096; border-top: 1px solid #cbd5e0; padding-top: 8px; }";
    html += "</style></head><body>";

    html += "<div class='header'>";
    html += "<div class='title'>SMART WEATHER MANAGEMENT</div>";
    html += "<div class='subtitle'>Direction de la Vigilance &amp; des Alertes Météorologiques — Module 4</div>";
    html += "</div>";

    html += "<div class='meta-box'>";
    html += "<b>Date d'édition :</b> " + QDateTime::currentDateTime().toString("dd/MM/yyyy à hh:mm:ss") + " | ";
    html += "<b>Émis par :</b> " + utilisateur + " | ";
    html += "<b>Usage :</b> Archivage réglementaire &amp; Protection Civile";
    html += "</div>";

    html += "<table>";
    html += "<thead><tr>";
    html += "<th>ID Alerte</th>";
    html += "<th>Type</th>";
    html += "<th>Sévérité</th>";
    html += "<th>Date Début</th>";
    html += "<th>Date Fin</th>";
    html += "<th>Station</th>";
    html += "<th>Gouvernorat</th>";
    html += "<th>Statut</th>";
    html += "<th>Description</th>";
    html += "</tr></thead><tbody>";

    QSqlQuery query(SELECTION + " ORDER BY a.DATE_EMISSION DESC");

    int rowCount = 0;
    while (query.next()) {
        rowCount++;
        QString sev = query.value(2).toString();
        QString badgeClass = "badge-jaune";
        if (sev.compare("Rouge", Qt::CaseInsensitive) == 0) badgeClass = "badge-rouge";
        else if (sev.compare("Orange", Qt::CaseInsensitive) == 0) badgeClass = "badge-orange";

        html += "<tr>";
        html += QString("<td><b>%1</b></td>").arg(query.value(0).toString());
        html += QString("<td>%1</td>").arg(query.value(1).toString());
        html += QString("<td><span class='%1'>%2</span></td>").arg(badgeClass, sev);
        html += QString("<td>%1</td>").arg(query.value(3).toString());
        html += QString("<td>%1</td>").arg(query.value(4).toString());
        html += QString("<td>%1</td>").arg(query.value(5).toString().toHtmlEscaped());
        html += QString("<td>%1</td>").arg(query.value(6).toString());
        html += QString("<td>%1</td>").arg(query.value(7).toString());
        html += QString("<td>%1</td>").arg(query.value(8).toString().toHtmlEscaped());
        html += "</tr>";
    }

    html += "</tbody></table>";
    html += QString("<div class='footer'>Rapport officiel généré automatiquement par Smart Weather Management System (SWM) - Total alertes : %1</div>").arg(rowCount);
    html += "</body></html>";

    QTextDocument doc;
    doc.setPageSize(printer.pageLayout().paintRectPixels(printer.resolution()).size());
    doc.setHtml(html);
    doc.print(&printer);

    return true;
}

QMap<QString, int> Alerte::statistiquesParGouvernorat(int annee)
{
    QMap<QString, int> stats;
    QSqlQuery query;
    // Utilisation de TO_CHAR pour Oracle au lieu de strftime
    query.prepare("SELECT GOUVERNORAT, COUNT(*) FROM ALERTES WHERE TO_CHAR(DATE_EMISSION, 'YYYY') = :annee GROUP BY GOUVERNORAT ORDER BY COUNT(*) DESC");
    query.bindValue(":annee", QString::number(annee));

    if (query.exec()) {
        while (query.next()) {
            stats.insert(query.value(0).toString(), query.value(1).toInt());
        }
    }

    return stats;
}

QMap<QString, int> Alerte::statistiquesParSeverite(int annee)
{
    QMap<QString, int> stats;
    QSqlQuery query("SELECT NIVEAU_SEVERITE, COUNT(*) FROM ALERTES "
                    + (annee ? QString("WHERE EXTRACT(YEAR FROM DATE_EMISSION) = %1 ").arg(annee) : QString())
                    + "GROUP BY NIVEAU_SEVERITE");
    while (query.next()) {
        stats.insert(query.value(0).toString(), query.value(1).toInt());
    }
    return stats;
}

QMap<QString, int> Alerte::statistiquesParType()
{
    QMap<QString, int> stats;
    QSqlQuery query("SELECT TYPE_ALERTE, COUNT(*) FROM ALERTES GROUP BY TYPE_ALERTE");
    while (query.next()) {
        stats.insert(query.value(0).toString(), query.value(1).toInt());
    }
    return stats;
}

int Alerte::compterAlertesEnCours()
{
    QSqlQuery query("SELECT COUNT(*) FROM ALERTES WHERE STATUT = 'En cours'");
    if (query.next()) return query.value(0).toInt();
    return 0;
}

int Alerte::compterAlertesCritiques()
{
    QSqlQuery query("SELECT COUNT(*) FROM ALERTES WHERE STATUT = 'En cours' AND NIVEAU_SEVERITE = 'Rouge'");
    if (query.next()) return query.value(0).toInt();
    return 0;
}
