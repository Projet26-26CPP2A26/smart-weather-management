#pragma once
// Module Maintenance de Yassine et Aws (projet MeteoApp), relie aux equipements et aux releves de l'application.
#include <QDate>
#include <QDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlError>
#include <QSqlQuery>

#include "ui_intervention_dialog.h"
#include "connection.h"
#include "uicommun.h"

// Dialogue d'ajout / modification d'une intervention.
// id == 0  -> creation   |   id > 0 -> modification
class InterventionDialog : public QDialog
{
    Q_OBJECT
public:
    explicit InterventionDialog(int id = 0, QWidget *parent = nullptr)
        : QDialog(parent), ui(new Ui::InterventionDialog), m_id(id)
    {
        ui->setupUi(this);
        setWindowTitle(id ? "Modifier l'intervention" : "Nouvelle intervention");
        ui->dlgTitle->setText(id ? QString("✎  Modifier l'intervention n°%1").arg(id)
                                 : QString("🛠  Nouvelle intervention de maintenance"));
        setMinimumWidth(600);

        ui->dePlan->setDate(QDate::currentDate());
        reglerCalendrier(ui->dePlan);
        ui->spCout->setRange(0, 9999999);
        ui->spCout->setDecimals(2);
        ui->spCout->setSuffix(" DT");

        QPushButton *save = ui->buttonBox->button(QDialogButtonBox::Save);
        save->setText("💾  Enregistrer");
        save->setProperty("role", "primary");
        QPushButton *cancel = ui->buttonBox->button(QDialogButtonBox::Cancel);
        cancel->setText("Annuler");
        save->setCursor(Qt::PointingHandCursor);
        cancel->setCursor(Qt::PointingHandCursor);
        connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

        loadCombos();
        if (m_id) loadExisting();
    }

    ~InterventionDialog() override { delete ui; }

    // Pre-remplissage (ex: depuis la planification predictive)
    void preset(int idStation, const QString &type, const QString &priorite, const QDate &datePlanifiee,
                const QString &note = QString())
    {
        ui->cbStation->setCurrentIndex(ui->cbStation->findData(idStation));
        ui->cbType->setCurrentText(type);
        ui->cbPriorite->setCurrentText(priorite);
        ui->dePlan->setDate(datePlanifiee);
        if (!note.isEmpty()) ui->teRapport->setPlainText(note);
    }

protected:
    void accept() override
    {
        if (ui->cbStation->currentIndex() < 0 || ui->cbEmploye->currentIndex() < 0) {
            QMessageBox::warning(this, "Champs manquants", "Station et technicien sont obligatoires.");
            return;
        }
        // Nouvelle intervention : la date planifiee ne peut pas etre dans le passe
        if (m_id == 0 && ui->dePlan->date() < QDate::currentDate()) {
            QMessageBox::warning(this, "Date invalide", "La date planifiée ne peut pas être dans le passé.");
            return;
        }
        if (ui->dePlan->date() < QDate::currentDate().addYears(-5)) {
            QMessageBox::warning(this, "Date invalide", "La date planifiée est incorrecte.");
            return;
        }
        if (ui->cbStatut->currentText() == "Terminée"
            && ui->teRapport->toPlainText().trimmed().isEmpty()) {
            QMessageBox::warning(this, "Rapport requis",
                                 "Un rapport est obligatoire pour clôturer une intervention.");
            return;
        }

        QSqlQuery q;
        if (m_id == 0) {
            q.prepare(("INSERT INTO INTERVENTION (ID_INTERVENTION, ID_STATION, ID_EMPLOYE, TYPE_INTERVENTION, "
                      "PRIORITE, DATE_CREATION, DATE_PLANIFIEE, DATE_CLOTURE, STATUT, COUT, RAPPORT_INTERVENTION) "
                      "VALUES ((SELECT NVL(MAX(ID_INTERVENTION), 0) + 1 FROM INTERVENTION), ?, ?, ?, ?, SYSDATE, ?, "
                      "CASE WHEN ? = 'Terminée' THEN SYSDATE ELSE NULL END, ?, ?, ?)"));
        } else {
            q.prepare(("UPDATE INTERVENTION SET ID_STATION=?, ID_EMPLOYE=?, TYPE_INTERVENTION=?, PRIORITE=?, "
                      "DATE_PLANIFIEE=?, "
                      "DATE_CLOTURE = CASE WHEN ? = 'Terminée' THEN NVL(DATE_CLOTURE, SYSDATE) ELSE NULL END, "
                      "STATUT=?, COUT=?, RAPPORT_INTERVENTION=? WHERE ID_INTERVENTION=?"));
        }
        q.addBindValue(ui->cbStation->currentData());
        q.addBindValue(ui->cbEmploye->currentData());
        q.addBindValue(ui->cbType->currentText());
        q.addBindValue(ui->cbPriorite->currentText());
        q.addBindValue(m_plan.date() == ui->dePlan->date() ? m_plan : QDateTime(ui->dePlan->date(), QTime(9, 0)));   // garde l'heure prevue
        q.addBindValue(ui->cbStatut->currentText());   // pour le CASE
        q.addBindValue(ui->cbStatut->currentText());
        q.addBindValue(ui->spCout->value());
        q.addBindValue(ui->teRapport->toPlainText());
        if (m_id) q.addBindValue(m_id);

        // Tout ou rien : intervention et equipement relie (comme les boutons de la page Terrain)
        QSqlDatabase db = QSqlDatabase::database();
        db.transaction();
        QSqlError e = q.exec() ? QSqlError() : q.lastError();
        const QString st = ui->cbStatut->currentText();
        if (!e.isValid() && m_id && st != m_statut) {
            const QString etat = st == "Terminée" ? "Opérationnel"
                               : st != "Annulée" ? "En maintenance"
                               : ui->cbType->currentText() == "Corrective" ? "En panne" : "Opérationnel";
            QSqlQuery u;
            u.prepare("UPDATE EQUIPEMENT SET STATUT = ? WHERE ID_EQUIPEMENT IN "
                      "(SELECT ID_EQUIPEMENT FROM INTERVENTION_EQUIPEMENT WHERE ID_INTERVENTION = ?)");
            u.addBindValue(etat);
            u.addBindValue(m_id);
            if (!u.exec()) e = u.lastError();
            QSqlQuery d;
            if (!e.isValid() && st == "En cours"
                && !d.exec(QString("UPDATE INTERVENTION SET DATE_DEBUT = NVL(DATE_DEBUT, SYSDATE) WHERE ID_INTERVENTION = %1").arg(m_id)))
                e = d.lastError();
        }
        if (e.isValid()) {
            db.rollback();
            QMessageBox::critical(this, "Erreur Oracle", texteErreur(e));
            return;
        }
        db.commit();
        QDialog::accept();
    }

private:
    void loadCombos()
    {
        QSqlQuery q("SELECT ID_STATION, NOM_STATION FROM STATION ORDER BY NOM_STATION");
        while (q.next())
            ui->cbStation->addItem(q.value(1).toString(), q.value(0));

        // Employes actifs, plus celui deja affecte ; les techniciens en premier
        QSqlQuery e(QString("SELECT ID_EMPLOYE, NOM || ' ' || PRENOM || ' (' || POSTE || ')' FROM EMPLOYE WHERE STATUT = 'Actif' "
                            "OR ID_EMPLOYE = (SELECT ID_EMPLOYE FROM INTERVENTION WHERE ID_INTERVENTION = %1) "
                            "ORDER BY CASE WHEN POSTE LIKE 'Technicien%' THEN 0 ELSE 1 END, NOM").arg(m_id));
        while (e.next())
            ui->cbEmploye->addItem(e.value(1).toString(), e.value(0));
    }

    void loadExisting()
    {
        QSqlQuery q;
        q.prepare("SELECT ID_STATION, ID_EMPLOYE, TYPE_INTERVENTION, PRIORITE, DATE_PLANIFIEE, "
                  "STATUT, COUT, RAPPORT_INTERVENTION FROM INTERVENTION WHERE ID_INTERVENTION = ?");
        q.addBindValue(m_id);
        if (!q.exec() || !q.next()) return;

        ui->cbStation->setCurrentIndex(ui->cbStation->findData(q.value(0)));
        ui->cbEmploye->setCurrentIndex(ui->cbEmploye->findData(q.value(1)));
        ui->cbType->setCurrentText(q.value(2).toString());
        ui->cbPriorite->setCurrentText(q.value(3).toString());
        if (!q.value(4).isNull()) ui->dePlan->setDate(q.value(4).toDateTime().date());
        m_statut = q.value(5).toString();
        m_plan = q.value(4).toDateTime();
        ui->cbStatut->setCurrentText(m_statut);
        ui->spCout->setValue(q.value(6).toDouble());
        ui->teRapport->setPlainText(q.value(7).toString());
    }

    Ui::InterventionDialog *ui;
    int m_id;
    QString m_statut;       // statut avant modification
    QDateTime m_plan;
};
