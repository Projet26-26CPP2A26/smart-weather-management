#pragma once
// Module Maintenance de Yassine et Aws (projet MeteoApp), relie aux equipements et aux releves de l'application.
#include <QDate>
#include <QDialog>
#include <QHeaderView>
#include <QLabel>
#include <QSet>
#include <QSqlQuery>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVector>
#include <algorithm>

#include "santestation.h"

// Planification preventive predictive.
// Analyse les mesures anormales des capteurs (santestation.h) pour proposer une intervention preventive avant la panne,
// avec une priorite et une date suggerees.
// Double-clic sur une ligne => signal planRequested(...)
class PredictiveDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PredictiveDialog(QWidget *parent = nullptr) : QDialog(parent)
    {
        setWindowTitle("Planification préventive prédictive");
        resize(780, 380);

        auto *v = new QVBoxLayout(this);
        v->addWidget(new QLabel("Stations à risque (mesures anormales sur 30 jours). "
                                "Double-cliquez pour planifier :"));

        m_table = new QTableWidget(0, 6);
        m_table->setHorizontalHeaderLabels({"Station", "Score", "Tendance", "Heures anormales",
                                            "Priorité suggérée", "Date suggérée"});
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->verticalHeader()->hide();
        v->addWidget(m_table);

        QSet<int> prevues;                      // une intervention preventive est deja ouverte
        QSqlQuery p("SELECT ID_STATION FROM INTERVENTION WHERE TYPE_INTERVENTION = 'Préventive' "
                    "AND STATUT IN ('Planifiée','En cours') AND ARCHIVE = 0");
        while (p.next()) prevues << p.value(0).toInt();

        QList<SanteStation> l = santeStations();
        std::stable_sort(l.begin(), l.end(), [](const SanteStation &a, const SanteStation &b) { return a.score() < b.score(); });
        for (const SanteStation &x : std::as_const(l)) {
            if (!x.anomalies || prevues.contains(x.id)) continue;
            const int score = x.score(), nbAno = x.anomalies, nbCrit = x.critiques;
            const QString trend = x.semaine > x.semainePrec ? "↓ en baisse" : x.semaine < x.semainePrec ? "↑ en hausse" : "→ stable";
            QString prio; int days;
            if (score < 40 || nbCrit > 0)      { prio = "Urgente"; days = 1; }
            else if (score < 60 || nbAno >= 2) { prio = "Haute";   days = 3; }
            else                               { prio = "Moyenne"; days = 7; }

            const QDate d = QDate::currentDate().addDays(days);
            const QString note = QString("Intervention préventive suggérée automatiquement : santé des capteurs %1/100 (%2), "
                                         "%3 heure(s) avec des mesures anormales dont %4 critique(s).")
                                     .arg(score).arg(trend).arg(nbAno).arg(nbCrit);
            m_sugs.push_back({x.id, prio, d, note});

            const int row = m_table->rowCount();
            m_table->insertRow(row);
            m_table->setItem(row, 0, new QTableWidgetItem(x.nom));
            m_table->setItem(row, 1, new QTableWidgetItem(QString::number(score)));
            m_table->setItem(row, 2, new QTableWidgetItem(trend));
            m_table->setItem(row, 3, new QTableWidgetItem(QString::number(nbAno)));
            m_table->setItem(row, 4, new QTableWidgetItem(prio));
            m_table->setItem(row, 5, new QTableWidgetItem(d.toString("dd/MM/yyyy")));
        }

        connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
            emit planRequested(m_sugs[row].id, m_sugs[row].prio, m_sugs[row].date, m_sugs[row].note);
        });
    }

    bool isEmpty() const { return m_sugs.isEmpty(); }

signals:
    void planRequested(int idStation, const QString &priorite, const QDate &date, const QString &note);

private:
    struct Sug { int id; QString prio; QDate date; QString note; };
    QVector<Sug> m_sugs;
    QTableWidget *m_table;
};
