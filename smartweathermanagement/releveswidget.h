#ifndef RELEVESWIDGET_H
#define RELEVESWIDGET_H

// Page « Relevés météo » : saisie, recherche, export, histogramme, anomalies et attestations.
// Reprise du module 3 de Yassine et Aws (projet MeteoApp).
#include <QVariantList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QSqlQuery;
class QSqlQueryModel;
class QTableView;

class RelevesWidget : public QWidget
{
    Q_OBJECT
public:
    explicit RelevesWidget(QWidget *parent = nullptr);
    void rafraichir();
    bool ecrirePdf(const QString &chemin);
    bool ecrireCsv(const QString &chemin);
    QString anomalies();                      // releves a plus de 3 ecarts-types de la moyenne de leur station

private:
    void chargerStations();
    void editer(bool modification);
    void supprimer();
    void exporter();
    void histogramme();
    QString filtre(QVariantList &valeurs) const;
    QSqlQuery executer(const QString &sql, const QVariantList &valeurs = {});
    int ligne() const;

    QComboBox *m_station, *m_tri;
    QCheckBox *m_periode;
    QDateEdit *m_du, *m_au;
    QSqlQueryModel *m_modele;
    QTableView *m_table;
};

#endif // RELEVESWIDGET_H
