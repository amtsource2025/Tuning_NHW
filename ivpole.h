#ifndef IVPOLE_H
#define IVPOLE_H

#include <QObject>
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QGraphicsPixmapItem>
#include <QGraphicsTextItem>
#include <QGraphicsLineItem>
#include <QGraphicsRectItem>
#include <QTimer>
#include <QColor>
#include <QEvent>
#include "movablehook.h"

class IVPole : public QObject
{
    Q_OBJECT

public:
    // Pass ui->graphicsView from your MainWindow constructor
    explicit IVPole(QGraphicsView *view, QObject *parent = nullptr);
    ~IVPole();

    // Install this on the QGraphicsView for ruler click detection
    bool eventFilter(QObject *obj, QEvent *event) override;

    // ── UI helpers ────────────────────────────────────────────────────
    void setUIPosition(int mm);
    void setTargetPreview(int mm);
    void hideTargetPreview();
    void setMotorRunning(bool running);
    void updateStatusBar(const QString &msg, const QColor &color);
    void sendMotorCommand(int mm);

    // ── Motor hardware ────────────────────────────────────────────────
    bool initMotor();
    void closeMotor();
    void autoCalibrate();
    bool moveToMM(int mm);
    int  getCurrentMM();

    // ── Geometry ─────────────────────────────────────────────────────
    double mmToY(int mm) const;
    int    rulerYToMM(double sceneY) const;

public slots:
    void onUserRequestedMM(int mm);
    void onDraggingToMM(int mm);
    void onLabelEditFinished();
    void pollMotor();

signals:

private:
    // QGraphicsView owned by MainWindow — just a pointer, not owned here
    QGraphicsView *graphicsView;

    // ── Scene / visual items ──────────────────────────────────────────
    QGraphicsScene      *scene;
    QGraphicsPixmapItem *bottomItem;
    MovableHook         *hook;
    QGraphicsTextItem   *mmLabel;
    QGraphicsRectItem  *mmLabelBg;
    QGraphicsLineItem   *ghostLine;
    QGraphicsTextItem   *tooltipItem;
    QGraphicsLineItem   *targetLine;
    QGraphicsTextItem   *targetLabel;
    QGraphicsRectItem   *statusBar;
    QGraphicsTextItem   *statusText;

    // ── Layout ────────────────────────────────────────────────────────
    double innerStartY;
    double verticalOffset;
    double maxTravelPixels;
    double hookX;

    // ── State ─────────────────────────────────────────────────────────
    int  currentMM;
    int  targetMM;
    bool isUpdatingUI;
    bool motorRunning;

    // ── Motor hardware ────────────────────────────────────────────────
    int    motor_fd;
    void  *motor_map_base;
    bool   motorConnected;
    bool   motorCalibrated;
    int    lastCommandedMM;
    QTimer *motorTimer;

    // ── Label debounce ────────────────────────────────────────────────
    QTimer *labelDebounceTimer;
    int     pendingLabelMM;

    // ── Motor registers ──────────────────────────────────────────────
    static const uint32_t IV_POLE_BASE      = 0x40020000UL;
    static const uint32_t REG_CMD           = 0x40020020;
    static const uint32_t REG_TARGET_MM     = 0x40020024;
    static const uint32_t REG_PWM_FULL      = 0x40020028;
    static const uint32_t REG_PWM_SLOW      = 0x4002002C;
    static const uint32_t REG_SLOW_ZONE_MM  = 0x40020030;
    static const uint32_t REG_TOLERANCE_MM  = 0x40020034;
    static const uint32_t REG_SENTINEL      = 0x4002003C;
    static const uint32_t REG_CURR_MM       = 0x40020040;
    static const uint32_t REG_STATUS        = 0x40020044;
    static const uint32_t REG_ERR_CODE      = 0x4002005C;

    static const uint32_t CMD_STOP          = 0x01;
    static const uint32_t CMD_MOVE_TO       = 0x02;
    static const uint32_t CMD_CALIBRATE     = 0x03;

    static const uint32_t STS_IDLE          = (1 << 0);
    static const uint32_t STS_MOVING        = (1 << 1);
    static const uint32_t STS_CALIBRATED    = (1 << 2);
    static const uint32_t STS_AT_TARGET     = (1 << 3);
    static const uint32_t STS_ERROR         = (1 << 6);
    static const uint32_t STS_CALIBRATING   = (1 << 7);

#define IV_WR(reg, val) \
    *((volatile uint32_t*)((char*)motor_map_base + ((reg) - IV_POLE_BASE))) = (uint32_t)(val)
#define IV_RD(reg) \
        (*((volatile uint32_t*)((char*)motor_map_base + ((reg) - IV_POLE_BASE))))
};

#endif // IVPOLE_H
