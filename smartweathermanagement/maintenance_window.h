#pragma once
// Module Maintenance de Yassine et Aws (projet MeteoApp), relie aux equipements et aux releves de l'application.
#include <QMainWindow>

QT_BEGIN_NAMESPACE
namespace Ui { class MaintenanceWindow; }
QT_END_NAMESPACE

class SlaModel;

class MaintenanceWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MaintenanceWindow(QWidget *parent = nullptr);
    ~MaintenanceWindow() override;

    void setRoleConnexion(const QString &role);   // droits d'apres le compte connecte
    void reload();

private slots:
    void addIntervention();
    void editIntervention();
    void deleteIntervention();
    void archiveIntervention();
    void exportCsv();
    void exportHistoryPdf();
    void generateMissionOrder();
    void showSlaDelays();
    void predictivePlanning();
    void refreshStats();

private:
    bool ecrirePdfHistorique(const QString &path);
    bool ecrireOrdre(int ligne, const QString &path);
    static QString numeroOrdre(int id);
    int selectedId() const;
    void applyRole();
    bool allowed(const QString &action, const QString &title);

    QString m_role;

    Ui::MaintenanceWindow *ui;
    SlaModel *m_model;
};
