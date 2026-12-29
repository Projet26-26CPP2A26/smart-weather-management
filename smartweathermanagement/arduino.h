#ifndef ARDUINO_H
#define ARDUINO_H

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QHash>
#include <QTimer>

class Arduino : public QObject
{
    Q_OBJECT
public:
    explicit Arduino(QObject *parent = nullptr);
    ~Arduino();

    int connect_arduino(const QString &portName = QString(), qint32 baudRate = QSerialPort::Baud9600);
    int close_arduino();
    int write_to_arduino(const QByteArray &d);
    QByteArray read_from_arduino();

    QSerialPort* getserial() { return serial; }
    QString getarduino_port_name() const { return arduino_port_name; }
    bool is_available() const { return arduino_is_available; }
    bool is_connected() const { return serial && serial->isOpen() && !enEssai; }

    static QStringList available_ports();

    // Connexion automatique : la carte est reconnue a ce qu'elle envoie (debut de ligne), quel que soit son port COM.
    // Essaie les ports libres un par un et se rebranche toute seule apres un debranchement.
    // Plusieurs Arduino (un par page) se partagent les ports sans se gener.
    void connecter_auto(const QStringList &debutsDeLigne);

signals:
    void lineReceived(const QString &line);
    void connectionStatusChanged(bool connected, const QString &message);

private slots:
    void onReadyRead();
    void scanner();
    void essaiSuivant();

private:
    bool reconnait(const QString &ligne) const;
    QStringList signatures;                    // debuts de ligne propres a cette carte
    QStringList aEssayer;                      // ports restant a sonder pendant ce scan
    QTimer *scan = nullptr, *essai = nullptr;
    bool enEssai = false;                      // port ouvert mais carte pas encore reconnue
    static QList<Arduino *> instancesAuto;
    static QHash<QString, Arduino *> carteDuPort;   // port -> qui y a deja reconnu sa carte

    QSerialPort *serial;
    static const quint16 arduino_uno_vendor_id = 9025;   // 0x2341 (Arduino Uno officiel)
    static const quint16 arduino_uno_product_id = 67;    // 0x0043 (Arduino Uno officiel)
    static const quint16 arduino_ch340_vendor_id = 6790; // 0x1A86 (Arduino CH340 clones / Wokwi bridge)
    static const quint16 arduino_ch340_product_id = 29987;

    QString arduino_port_name;
    bool arduino_is_available;
    QByteArray readBuffer;
};

#endif // ARDUINO_H

