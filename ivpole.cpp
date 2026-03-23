#include "ivpole.h"
#include <QGraphicsTextItem>
#include <QGraphicsLineItem>
#include <QGraphicsRectItem>
#include <QDebug>
#include <QtMath>
#include <QTextDocument>
#include <QColor>
#include <QFont>
#include <QTimer>
#include <QMouseEvent>
#include <QPen>
#include <QBrush>
#include <QPainter>

#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <linux/types.h>
#include <errno.h>
#include <string.h>

// ═════════════════════════════════════════════════════════════════════════════
// CONSTRUCTOR
// graphicsView is ui->graphicsView passed in from your MainWindow
// ═════════════════════════════════════════════════════════════════════════════
IVPole::IVPole(QGraphicsView *view, QObject *parent)
    : QObject(parent),
    graphicsView(view),
    scene(nullptr),
    bottomItem(nullptr),
    hook(nullptr),
    mmLabel(nullptr),
    ghostLine(nullptr),
    tooltipItem(nullptr),
    targetLine(nullptr),
    targetLabel(nullptr),
    statusBar(nullptr),
    statusText(nullptr),
    innerStartY(0),
    verticalOffset(0),
    maxTravelPixels(0),
    hookX(0),
    currentMM(900),
    targetMM(900),
    isUpdatingUI(false),
    motorRunning(false),
    motor_fd(-1),
    motor_map_base(nullptr),
    motorConnected(false),
    motorCalibrated(false),
    lastCommandedMM(-1),
    motorTimer(nullptr),
    labelDebounceTimer(nullptr),
    pendingLabelMM(900)
{

        graphicsView->setFixedSize(250, 720);
        graphicsView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        graphicsView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        graphicsView->setAlignment(Qt::AlignCenter);
        graphicsView->setRenderHint(QPainter::Antialiasing);
        graphicsView->installEventFilter(this);   // ruler click detection

        scene = new QGraphicsScene(this);
        graphicsView->setScene(scene);
        scene->setSceneRect(0, 0,
                            graphicsView->width(),
                            graphicsView->height());

        // ── Bottom image ──────────────────────────────────────────────────
        QPixmap bottomPixmap(":/images/bottom.png");
        if (bottomPixmap.isNull()) {
            bottomPixmap = QPixmap(220, 700);
            bottomPixmap.fill(QColor(40, 40, 60));
        }
        bottomPixmap = bottomPixmap.scaledToHeight(
            graphicsView->height(), Qt::SmoothTransformation);

        bottomItem = scene->addPixmap(bottomPixmap);
        double centerX = (graphicsView->width() - bottomPixmap.width()) / 2.0;
        bottomItem->setPos(centerX, 0);
        bottomItem->setAcceptedMouseButtons(Qt::NoButton);

        // ── Scale factor ──────────────────────────────────────────────────
        double scaleFactor = bottomPixmap.height() / 3865.0;

        // ── Hook ──────────────────────────────────────────────────────────
        QPixmap topPixmap(":/images/top1.png");
        if (topPixmap.isNull()) {
            topPixmap = QPixmap(40, 30);
            topPixmap.fill(QColor(100, 150, 255));
        }

        hook = new MovableHook(topPixmap);
        hook->setParentItem(bottomItem);
        hook->setScale(scaleFactor);
        hook->setZValue(10);

        innerStartY     = 0;
        maxTravelPixels = bottomPixmap.height() * 0.33;

        hook->setMovementRange(innerStartY, innerStartY + maxTravelPixels);
        hook->setMMRange(0, 900);

        hookX = (bottomPixmap.width() -
                 hook->boundingRect().width() * hook->scale()) / 2.0;
        hook->setPos(hookX, innerStartY);

        // ── Ghost line (dashed, shown during drag) ────────────────────────
        ghostLine = new QGraphicsLineItem(0, 0, bottomPixmap.width(), 0, bottomItem);
        QPen ghostPen(QColor(0, 255, 255, 180));   // cyan, semi-transparent
        ghostPen.setStyle(Qt::DashLine);
        ghostPen.setWidth(2);
        ghostLine->setPen(ghostPen);
        ghostLine->setZValue(15);
        ghostLine->setVisible(false);
        hook->setGhostLine(ghostLine);

        // ── Tooltip (floating "→ 347 mm" during drag) ─────────────────────
        tooltipItem = new QGraphicsTextItem(bottomItem);
        tooltipItem->setDefaultTextColor(QColor(0, 255, 255));   // cyan
        QFont tipFont;
        tipFont.setPointSize(10);
        tipFont.setBold(true);
        tooltipItem->setFont(tipFont);
        tooltipItem->setZValue(30);
        tooltipItem->setVisible(false);
        hook->setTooltipItem(tooltipItem);

        // ── Target line (solid green — where motor is going) ──────────────
        targetLine = new QGraphicsLineItem(0, 0, bottomPixmap.width(), 0, bottomItem);
        QPen targetPen(QColor(0, 255, 100));   // green
        targetPen.setWidth(2);
        targetLine->setPen(targetPen);
        targetLine->setZValue(12);
        targetLine->setVisible(false);

        // ── Target label ──────────────────────────────────────────────────
        targetLabel = new QGraphicsTextItem(bottomItem);
        targetLabel->setDefaultTextColor(QColor(0, 255, 100));
        QFont tgtFont;
        tgtFont.setPointSize(8);
        tgtFont.setBold(true);
        targetLabel->setFont(tgtFont);
        targetLabel->setZValue(30);
        targetLabel->setVisible(false);

        // ── Status bar (top of view) ──────────────────────────────────────
        statusBar = new QGraphicsRectItem(0, 0, bottomPixmap.width(), 24, bottomItem);
        statusBar->setBrush(QBrush(QColor(30, 30, 30, 220)));
        statusBar->setPen(Qt::NoPen);
        statusBar->setZValue(50);
        statusBar->setPos(0, 0);

        statusText = new QGraphicsTextItem(bottomItem);
        statusText->setDefaultTextColor(Qt::green);
        QFont statusFont;
        statusFont.setPointSize(8);
        statusFont.setBold(true);
        statusText->setFont(statusFont);
        statusText->setZValue(51);
        statusText->setPos(6, 4);
        statusText->setPlainText("READY");

        // ── Ruler ─────────────────────────────────────────────────────────
        int rulerX = bottomPixmap.width() / 2 - 15;
        double verticalOffset = bottomPixmap.height() * 0.12;

        QFont font;
        font.setPointSize(8);
        font.setBold(true);

        for (int i = 0; i <= 900; i += 50) {
            double ratio = (900.0 - i) / 900.0;
            double y = innerStartY + verticalOffset + ratio * maxTravelPixels;

            if (i % 100 == 0) {
                auto *tick = new QGraphicsLineItem(rulerX, y, rulerX - 18, y, bottomItem);
                tick->setPen(QPen(Qt::white, 2));
                auto *text = new QGraphicsTextItem(QString::number(i), bottomItem);
                text->setDefaultTextColor(Qt::white);
                text->setFont(font);
                text->setPos(rulerX - 45, y - 8);
            } else {
                auto *tick = new QGraphicsLineItem(rulerX, y, rulerX - 10, y, bottomItem);
                tick->setPen(QPen(Qt::white, 1));
            }
        }

        // ── MM Label (editable) ───────────────────────────────────────────
        mmLabel = new QGraphicsTextItem(bottomItem);
        mmLabel->setDefaultTextColor(Qt::yellow);
        mmLabel->setZValue(20);
        mmLabel->setTextInteractionFlags(Qt::TextEditorInteraction);
        mmLabel->setFlag(QGraphicsItem::ItemIsFocusable);

        QFont hoverFont;
        hoverFont.setPointSize(9);
        hoverFont.setBold(true);
        mmLabel->setFont(hoverFont);

        // ── Label debounce timer ──────────────────────────────────────────
        labelDebounceTimer = new QTimer(this);
        labelDebounceTimer->setSingleShot(true);
        connect(labelDebounceTimer, &QTimer::timeout,
                this,&IVPole::onLabelEditFinished);

        // ── Label change signal ───────────────────────────────────────────
        connect(mmLabel->document(), &QTextDocument::contentsChanged,
                this, [this]() {
                    if (isUpdatingUI) return;   // ← blocks programmatic changes

                    QString text = mmLabel->toPlainText();
                    text.remove("mm", Qt::CaseInsensitive);
                    text = text.trimmed();

                    bool ok;
                    int value = text.toInt(&ok);
                    if (ok) {
                        pendingLabelMM = qBound(0, value, 900);
                        labelDebounceTimer->start(600);   // 600ms after typing stops
                    }
                });

        // ── Connect hook signals ──────────────────────────────────────────
        connect(hook, &MovableHook::userRequestedMM,
                this, &IVPole::onUserRequestedMM);
        connect(hook, &MovableHook::draggingToMM,
                this, &IVPole::onDraggingToMM);

        // ── Initial position ──────────────────────────────────────────────
        setUIPosition(900);

        // ── Motor init ────────────────────────────────────────────────────
        if (initMotor()) {
            qDebug() << "✅ Motor connected - starting auto calibration";
            updateStatusBar("CALIBRATING...", QColor(255, 165, 0));
            autoCalibrate();
        } else {
            updateStatusBar("NO MOTOR - SIMULATION MODE", QColor(128, 128, 128));
        }

        motorTimer = new QTimer(this);
        connect(motorTimer, &QTimer::timeout, this, &IVPole::pollMotor);
        motorTimer->start(100);
}

// ═════════════════════════════════════════════════════════════════════════════
// DESTRUCTOR
// ═════════════════════════════════════════════════════════════════════════════
IVPole::~IVPole()
{
    closeMotor();
    // graphicsView is owned by MainWindow — do NOT delete it here
}

// ═════════════════════════════════════════════════════════════════════════════
// eventFilter — ruler click detection on the graphicsView
// ═════════════════════════════════════════════════════════════════════════════
//bool IVPole::eventFilter(QObject *obj, QEvent *event)
//{
//    if (obj == graphicsView && event->type() == QEvent::MouseButtonPress) {
//        if (motorRunning) return false;

//        QMouseEvent *me = static_cast<QMouseEvent*>(event);
//        QPointF scenePos = graphicsView->mapToScene(me->pos());

//        double centerX = graphicsView->width() / 2.0;
//        if (scenePos.x() < centerX - 30) {
//            int mm = rulerYToMM(scenePos.y());
//            if (mm >= 0 && mm <= 900) {
//                qDebug() << "📍 Ruler click → jump to:" << mm << "mm";
//                onUserRequestedMM(mm);
//                return true;
//            }
//        }
//    }
//    return QObject::eventFilter(obj, event);
//}

bool IVPole::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == graphicsView && event->type() == QEvent::MouseButtonPress) {
        if (motorRunning) {
            // Don't consume - let it propagate, but do nothing
            return QObject::eventFilter(obj, event);
        }

        QMouseEvent *me = static_cast<QMouseEvent*>(event);
        QPointF scenePos = graphicsView->mapToScene(me->pos());

        double centerX = graphicsView->width() / 2.0;
        if (scenePos.x() < centerX - 30) {
            int mm = rulerYToMM(scenePos.y());
            if (mm >= 0 && mm <= 900) {
                qDebug() << "Ruler click → jump to:" << mm << "mm";
                onUserRequestedMM(mm);
                return true; // ✅ Consume ONLY ruler clicks - stop propagation
            }
        }
        // Click was outside ruler zone - don't consume, pass through
        return false;
    }
    // For all other objects/events, pass to base class
    return QObject::eventFilter(obj, event);
}

// ═════════════════════════════════════════════════════════════════════════════
// mmToY — THE single Y formula (matches ruler + hook + target line)
// ═════════════════════════════════════════════════════════════════════════════
double IVPole::mmToY(int mm) const
{
    double ratio = (900.0 - mm) / 900.0;
    return innerStartY + verticalOffset + ratio * maxTravelPixels;
}

// ═════════════════════════════════════════════════════════════════════════════
// rulerYToMM — convert scene Y to mm
// ═════════════════════════════════════════════════════════════════════════════
int IVPole::rulerYToMM(double sceneY) const
{
    // Adjust for bottomItem offset
    double itemY = sceneY - bottomItem->pos().y();
    double verticalOffset = bottomItem->boundingRect().height() * 0.12;
    double effectiveY = itemY - innerStartY - verticalOffset;
    double ratio = effectiveY / maxTravelPixels;
    ratio = qBound(0.0, ratio, 1.0);
    int mm = (int)qRound(900.0 * (1.0 - ratio));
    return qBound(0, mm, 900);
}

// ═════════════════════════════════════════════════════════════════════════════
// setUIPosition — moves hook + label, NO signals, NO motor
// ═════════════════════════════════════════════════════════════════════════════
void IVPole::setUIPosition(int mm)
{
    mm = qBound(0, mm, 900);
    currentMM = mm;

    double ratio = (900.0 - mm) / 900.0;
    double newY  = innerStartY + ratio * maxTravelPixels;

    // Move hook silently
    if (hook) hook->setPositionSilent(newY);

    // Update label with guard
    if (mmLabel) {
        isUpdatingUI = true;
        QString newText = QString::number(mm) + " mm";
        if (mmLabel->toPlainText() != newText)
            mmLabel->setPlainText(newText);
        isUpdatingUI = false;
    }

    // Reposition label next to hook
    if (bottomItem && mmLabel) {
        QRectF rect = bottomItem->boundingRect();
        mmLabel->setPos(rect.width() / 2.0 + 15, newY + 2);
    }
}

// ═════════════════════════════════════════════════════════════════════════════
// setTargetPreview — green line while motor is moving
// ═════════════════════════════════════════════════════════════════════════════
void IVPole::setTargetPreview(int mm)
{
    mm = qBound(0, mm, 900);
    targetMM = mm;

    double ratio = (900.0 - mm) / 900.0;
    double baseY = innerStartY + ratio * maxTravelPixels;
    double lineY = baseY + 55.0;  // ← MOVE DOWN 25px (adjust as needed: +10 shallow, +40 deep)

    if (targetLine) {
        targetLine->setLine(0, lineY, bottomItem->boundingRect().width(), lineY);
        targetLine->setVisible(true);
    }

    if (targetLabel) {
        targetLabel->setPlainText(QString("→ %1 mm").arg(mm));
        targetLabel->setPos(10, baseY - 18);  // Label stays at hook level
        targetLabel->setVisible(true);
    }
}

// ═════════════════════════════════════════════════════════════════════════════
// hideTargetPreview
// ═════════════════════════════════════════════════════════════════════════════
void IVPole::hideTargetPreview()
{

    if (targetLine)  targetLine->setVisible(false);
    if (targetLabel) targetLabel->setVisible(false);
}

// ═════════════════════════════════════════════════════════════════════════════
// setMotorRunning — freeze/unfreeze UI controls
// ═════════════════════════════════════════════════════════════════════════════
void IVPole::setMotorRunning(bool running)
{
    motorRunning = running;

    if (hook) hook->setFrozen(running);

    if (mmLabel) {
        mmLabel->setTextInteractionFlags(
            running ? Qt::NoTextInteraction : Qt::TextEditorInteraction);
        mmLabel->setDefaultTextColor(running ? Qt::gray : Qt::yellow);
    }
}

// ═════════════════════════════════════════════════════════════════════════════
// updateStatusBar
// ═════════════════════════════════════════════════════════════════════════════
void IVPole::updateStatusBar(const QString &msg, const QColor &color)
{    if (statusText) {
        statusText->setPlainText(msg);
        statusText->setDefaultTextColor(color);
    }
}

// ═════════════════════════════════════════════════════════════════════════════
// sendMotorCommand
// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::sendMotorCommand(int mm)
//{

//    mm = qBound(0, mm, 900);

//    if (!motorConnected || !motorCalibrated) {
//        qDebug() << "⚠️ Motor not ready - UI only move to:" << mm;
//        setUIPosition(mm);   // simulation mode: just move UI
//        return;
//    }

//    if (lastCommandedMM == mm) return;

//    setMotorRunning(true);
//    setTargetPreview(mm);
//    updateStatusBar(QString("MOVING → %1 mm").arg(mm), QColor(255, 165, 0));

//    moveToMM(mm);

//    qDebug() << "➡️ Motor CMD:" << mm << "mm";
//}

void IVPole::sendMotorCommand(int mm)
{
    mm = qBound(0, mm, 900);

    if (!motorConnected || !motorCalibrated) {
        setUIPosition(mm);
        return;
    }

    // Guard: don't send if last known position is invalid
    int nowMM = getCurrentMM();
    if (nowMM < 0 || nowMM > 900) {
        qDebug() << "Refusing command - current position invalid:" << nowMM;
        updateStatusBar("ERROR: INVALID POSITION", Qt::red);
        return;
    }

    if (lastCommandedMM == mm) return;

    setMotorRunning(true);
    setTargetPreview(mm);
    updateStatusBar(QString("MOVING → %1 mm").arg(mm), QColor(255, 165, 0));

    moveToMM(mm);
}

// ═════════════════════════════════════════════════════════════════════════════
// SLOTS
// ═════════════════════════════════════════════════════════════════════════════
void IVPole::onUserRequestedMM(int mm)
{

    if (motorRunning) return;

    mm = qBound(0, mm, 900);

    // DO NOT call setUIPosition(mm) here.
    // Hook stays at its current released position.
    // Green target line appears at target mm.
    // pollMotor() drives hook live as motor moves.
    // When motor arrives, green line disappears via setMotorRunning(false).
    sendMotorCommand(mm);

    qDebug() << "Target set:" << mm << "mm - hook will follow motor live";
}


void IVPole::onDraggingToMM(int mm)
{
    // Only update the mm label text live while dragging
    // Hook already moved visually by MovableHook itself
    if (mmLabel) {
        isUpdatingUI = true;
        mmLabel->setPlainText(QString::number(mm) + " mm");
        isUpdatingUI = false;
    }

    // Reposition label next to hook
    if (bottomItem && mmLabel && hook) {
        QRectF rect = bottomItem->boundingRect();
        mmLabel->setPos(rect.width() / 2.0 + 15, hook->y() + 2);
    }
}

void IVPole::onLabelEditFinished()
{
    if (motorRunning) return;

    int mm = qBound(0, pendingLabelMM, 900);
    qDebug() << "Label typed exact:" << mm << "mm";

    // DO NOT jump hook immediately.
    // Green line appears at typed target, hook follows motor live.
    sendMotorCommand(mm);
}

// ═════════════════════════════════════════════════════════════════════════════
// pollMotor — 100ms hardware poll
// ═════════════════════════════════════════════════════════════════════════════
void IVPole::pollMotor()
{
    if (!motorConnected) return;

    uint32_t status = IV_RD(REG_STATUS);
    int currMM      = getCurrentMM();

    // ── Calibration complete ──────────────────────────────────────────
    static bool calDone = false;
//    if (!motorCalibrated && !calDone && (status & STS_CALIBRATED)) {
//        motorCalibrated = true;
//        calDone         = true;
//        qDebug() << " Calibration complete! Position:" << currMM << "mm";
//        setUIPosition(qBound(0, currMM, 900));
//        updateStatusBar("READY", Qt::green);
//    }

    // In pollMotor, calibration complete block:
    if (!motorCalibrated && !calDone && (status & STS_CALIBRATED)) {
        motorCalibrated = true;
        calDone = true;

        if (currMM < 0) {
            qDebug() << "Negative cal position" << currMM << "- resyncing to 0";
            lastCommandedMM = -1;
            setMotorRunning(true);
            updateStatusBar("RESYNCING → 0 mm", QColor(255, 165, 0));
            moveToMM(0);   // drive to true zero
        } else {
            lastCommandedMM = currMM;   // ← sync lastCommandedMM at startup too
            setUIPosition(qBound(0, currMM, 900));
            updateStatusBar("READY", Qt::green);
        }
    }

    if (!motorCalibrated) return;

    bool isMoving = (status & STS_MOVING) || (status & STS_CALIBRATING);
    bool isAtTarget = (status & STS_AT_TARGET) || (status & STS_IDLE);

    // ── Motor still moving: track hook live toward green target line ──
    if (motorRunning && isMoving) {
        if (currMM >= 0 && currMM <= 900) {
            setUIPosition(currMM);   // hook follows motor in real time
            updateStatusBar(
                QString("MOVING -> %1 mm  |  NOW: %2 mm").arg(targetMM).arg(currMM),
                QColor(255, 165, 0));
        }
    }

    // ── Motor reached target: hide green line NOW ─────────────────────
//    if (motorRunning && isAtTarget && !isMoving) {
//        if (currMM >= 0 && currMM <= 900) {
//            setUIPosition(currMM);   // final sync to exact hardware position
//        }
//        hideTargetPreview();         // ← green line disappears HERE on arrival
//        setMotorRunning(false);
//        updateStatusBar(
//            QString("READY  |  AT: %1 mm").arg(currMM),
//            Qt::green);
//        qDebug() << "Motor arrived at:" << currMM << "mm - target line hidden";
//    }

    if (motorRunning && isAtTarget && !isMoving) {
        int confirmedMM = getCurrentMM();   // re-read fresh

        // Add a settling guard: if position is out of range, wait one more poll
        if (confirmedMM < 0 || confirmedMM > 900) {
            qDebug() << "Position out of range on arrival:" << confirmedMM << "- waiting to settle";
            return;   // don't declare arrived yet, try again next 100ms tick
        }

        setUIPosition(confirmedMM);
        lastCommandedMM = confirmedMM;   // ← sync to ACTUAL position, not commanded
        hideTargetPreview();
        setMotorRunning(false);
        updateStatusBar(
            QString("READY  |  AT: %1 mm").arg(confirmedMM),
            Qt::green);
        qDebug() << "Motor arrived at:" << confirmedMM << "mm";
    }

}

// ═════════════════════════════════════════════════════════════════════════════
// Motor hardware
// ═════════════════════════════════════════════════════════════════════════════
bool IVPole::initMotor()
{

    motor_fd = ::open("/dev/mem", O_RDWR | O_SYNC);
    if (motor_fd < 0) {
        qDebug() << "❌ Motor: Failed to open /dev/mem:" << strerror(errno);
        return false;
    }

    motor_map_base = ::mmap(nullptr, 0x1000, PROT_READ | PROT_WRITE,
                            MAP_SHARED, motor_fd, IV_POLE_BASE);
    if (motor_map_base == MAP_FAILED) {
        qDebug() << "❌ Motor: mmap failed:" << strerror(errno);
        ::close(motor_fd);
        motor_fd = -1;
        return false;
    }

    IV_WR(REG_PWM_FULL,      700);
    IV_WR(REG_PWM_SLOW,      400);
    IV_WR(REG_SLOW_ZONE_MM,  15);
    IV_WR(REG_TOLERANCE_MM,  2);
    IV_WR(REG_SENTINEL,      0xA5A5A5UL);

    motorConnected = true;
    qDebug() << "✅ Motor: Hardware initialized";
    return true;
}

void IVPole::closeMotor()
{

    if (motorConnected && motor_fd >= 0) {
        IV_WR(REG_CMD, CMD_STOP);
        usleep(100000);
        ::munmap(motor_map_base, 0x1000);
        ::close(motor_fd);
        motorConnected  = false;
        motorCalibrated = false;
        qDebug() << "✅ Motor: Closed";
    }
}

void IVPole::autoCalibrate()
{
    if (!motorConnected) return;
    motorCalibrated = false;
    IV_WR(REG_CMD, CMD_CALIBRATE);
    qDebug() << "🔧 Motor: Calibrating...";
}

//bool IVPole::moveToMM(int mm)
//{
//    if (!motorConnected || !motorCalibrated) return false;

//    mm = qBound(0, mm, 900);
//    if (lastCommandedMM == mm) return true;

//    IV_WR(REG_CMD,       CMD_STOP);
//    usleep(20000);
//    IV_WR(REG_TARGET_MM, mm);
//    IV_WR(REG_CMD,       CMD_MOVE_TO);

//    lastCommandedMM = mm;
//    return true;
//}

bool IVPole::moveToMM(int mm)
{
    if (!motorConnected || !motorCalibrated) return false;

    mm = qBound(0, mm, 900);
    if (lastCommandedMM == mm) return true;

    IV_WR(REG_CMD, CMD_STOP);
    usleep(100000);   // ← increase from 20ms to 100ms — give firmware time to fully stop
    IV_WR(REG_TARGET_MM, mm);
    IV_WR(REG_CMD, CMD_MOVE_TO);

    lastCommandedMM = mm;
    return true;
}

int IVPole::getCurrentMM()
{
    if (!motorConnected) return -1;
    return (int)IV_RD(REG_CURR_MM);
}


//#include "ivpole.h"
//#include <QGraphicsTextItem>
//#include <QGraphicsLineItem>
//#include <QGraphicsRectItem>
//#include <QDebug>
//#include <QtMath>
//#include <QTextDocument>
//#include <QColor>
//#include <QFont>
//#include <QTimer>
//#include <QMouseEvent>
//#include <QPen>
//#include <QBrush>
//#include <QPainter>

//#include <sys/mman.h>
//#include <fcntl.h>
//#include <unistd.h>
//#include <linux/types.h>
//#include <errno.h>
//#include <string.h>

//// ═════════════════════════════════════════════════════════════════════════════
//// CONSTRUCTOR
//// graphicsView is ui->graphicsView passed in from your MainWindow
//// ═════════════════════════════════════════════════════════════════════════════
//IVPole::IVPole(QGraphicsView *view, QObject *parent)
//    : QObject(parent),
//    graphicsView(view),
//    scene(nullptr),
//    bottomItem(nullptr),
//    hook(nullptr),
//    mmLabel(nullptr),
//    mmLabelBg(nullptr),        // FIX 2: background rect for mm label
//    ghostLine(nullptr),
//    tooltipItem(nullptr),
//    targetLine(nullptr),
//    targetLabel(nullptr),
//    statusBar(nullptr),
//    statusText(nullptr),
//    innerStartY(0),
//    verticalOffset(0),
//    maxTravelPixels(0),
//    hookX(0),
//    currentMM(900),
//    targetMM(900),
//    isUpdatingUI(false),
//    motorRunning(false),
//    motor_fd(-1),
//    motor_map_base(nullptr),
//    motorConnected(false),
//    motorCalibrated(false),
//    lastCommandedMM(-1),
//    motorTimer(nullptr),
//    labelDebounceTimer(nullptr),
//    pendingLabelMM(900)
//{
//    // ── Graphics View setup ───────────────────────────────────────────
//    graphicsView->setFixedSize(250, 720);
//    graphicsView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
//    graphicsView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
//    graphicsView->setAlignment(Qt::AlignCenter);
//    graphicsView->setRenderHint(QPainter::Antialiasing);
//    graphicsView->installEventFilter(this);   // ruler click detection

//    scene = new QGraphicsScene(this);
//    graphicsView->setScene(scene);
//    scene->setSceneRect(0, 0,
//                        graphicsView->width(),
//                        graphicsView->height());

//    // ── Bottom image ──────────────────────────────────────────────────
//    QPixmap bottomPixmap(":/images/bottom.png");
//    if (bottomPixmap.isNull()) {
//        bottomPixmap = QPixmap(220, 690);
//        bottomPixmap.fill(QColor(40, 40, 60));
//    }
//    bottomPixmap = bottomPixmap.scaledToHeight(
//        graphicsView->height(), Qt::SmoothTransformation);

//    bottomItem = scene->addPixmap(bottomPixmap);
//    double centerX = (graphicsView->width() - bottomPixmap.width()) / 2.0;
//    bottomItem->setPos(centerX, 0);
//    bottomItem->setAcceptedMouseButtons(Qt::NoButton);

//    // ── Scale factor ──────────────────────────────────────────────────
//    double scaleFactor = bottomPixmap.height() / 3865.0;

//    // ── Hook ──────────────────────────────────────────────────────────
//    QPixmap topPixmap(":/images/top1.png");
//    if (topPixmap.isNull()) {
//        topPixmap = QPixmap(40, 30);
//        topPixmap.fill(QColor(100, 150, 255));
//    }

//    hook = new MovableHook(topPixmap);
//    hook->setParentItem(bottomItem);
//    hook->setScale(scaleFactor);
//    hook->setZValue(10);

//    // FIX 1: Reduce maxTravelPixels so pole height is smaller — use 0.26 instead of 0.33
//    innerStartY     = 0;
//    verticalOffset  = bottomPixmap.height() * 0.12;
//    maxTravelPixels = bottomPixmap.height() * 0.26;   // was 0.33 — reduced to prevent bottom hide

//    hook->setMovementRange(innerStartY, innerStartY + maxTravelPixels);
//    hook->setMMRange(0, 900);

//    hookX = (bottomPixmap.width() -
//             hook->boundingRect().width() * hook->scale()) / 2.0;
//    hook->setPos(hookX, innerStartY);

//    // ── Ghost line (dashed, shown during drag) ────────────────────────
//    ghostLine = new QGraphicsLineItem(0, 0, bottomPixmap.width(), 0, bottomItem);
//    QPen ghostPen(QColor(0, 255, 255, 180));
//    ghostPen.setStyle(Qt::DashLine);
//    ghostPen.setWidth(2);
//    ghostLine->setPen(ghostPen);
//    ghostLine->setZValue(15);
//    ghostLine->setVisible(false);
//    hook->setGhostLine(ghostLine);

//    // ── Tooltip (floating "→ 347 mm" during drag) ─────────────────────
//    tooltipItem = new QGraphicsTextItem(bottomItem);
//    tooltipItem->setDefaultTextColor(QColor(0, 255, 255));
//    QFont tipFont;
//    tipFont.setPointSize(10);
//    tipFont.setBold(true);
//    tooltipItem->setFont(tipFont);
//    tooltipItem->setZValue(30);
//    tooltipItem->setVisible(false);
//    hook->setTooltipItem(tooltipItem);

//    // ── Target line (solid green — where motor is going) ──────────────
//    targetLine = new QGraphicsLineItem(0, 0, bottomPixmap.width(), 0, bottomItem);
//    QPen targetPen(QColor(0, 255, 100));
//    targetPen.setWidth(2);
//    targetLine->setPen(targetPen);
//    targetLine->setZValue(12);
//    targetLine->setVisible(false);

//    // ── Target label ──────────────────────────────────────────────────
//    targetLabel = new QGraphicsTextItem(bottomItem);
//    targetLabel->setDefaultTextColor(QColor(0, 255, 100));
//    QFont tgtFont;
//    tgtFont.setPointSize(8);
//    tgtFont.setBold(true);
//    targetLabel->setFont(tgtFont);
//    targetLabel->setZValue(30);
//    targetLabel->setVisible(false);

//    // ── Status bar (top of view) ──────────────────────────────────────
//    statusBar = new QGraphicsRectItem(0, 0, bottomPixmap.width(), 24, bottomItem);
//    statusBar->setBrush(QBrush(QColor(30, 30, 30, 220)));
//    statusBar->setPen(Qt::NoPen);
//    statusBar->setZValue(50);
//    statusBar->setPos(0, 0);

//    statusText = new QGraphicsTextItem(bottomItem);
//    statusText->setDefaultTextColor(Qt::green);
//    QFont statusFont;
//    statusFont.setPointSize(8);
//    statusFont.setBold(true);
//    statusText->setFont(statusFont);
//    statusText->setZValue(51);
//    statusText->setPos(6, 4);
//    statusText->setPlainText("READY");

//    // ── Ruler ─────────────────────────────────────────────────────────
//    // FIX 3: Increase ruler font size from 8 to 11
//    int rulerX = bottomPixmap.width() / 2 - 15;

//    QFont font;
//    font.setPointSize(11);   // was 8 — increased for better readability
//    font.setBold(true);

//    for (int i = 0; i <= 900; i += 50) {
//        double ratio = (900.0 - i) / 900.0;
//        double y = innerStartY + verticalOffset + ratio * maxTravelPixels;

//        if (i % 100 == 0) {
//            auto *tick = new QGraphicsLineItem(rulerX, y, rulerX - 20, y, bottomItem);
//            tick->setPen(QPen(Qt::white, 2));
//            auto *text = new QGraphicsTextItem(QString::number(i), bottomItem);
//            text->setDefaultTextColor(Qt::white);
//            text->setFont(font);
//            // Shift label left a bit more to accommodate larger font
//            text->setPos(rulerX - 58, y - 10);
//        } else {
//            auto *tick = new QGraphicsLineItem(rulerX, y, rulerX - 12, y, bottomItem);
//            tick->setPen(QPen(Qt::white, 1));
//        }
//    }

//    // ── MM Label background (FIX 2) ───────────────────────────────────
//    // Create a solid rounded background rect so label is always visible
//    mmLabelBg = new QGraphicsRectItem(bottomItem);
//    mmLabelBg->setBrush(QBrush(QColor(0, 0, 0, 200)));       // dark semi-transparent bg
//    mmLabelBg->setPen(QPen(QColor(255, 220, 0), 1));          // yellow border
//    mmLabelBg->setZValue(14);

//    // ── MM Label (editable) ───────────────────────────────────────────
//    mmLabel = new QGraphicsTextItem(bottomItem);
//    mmLabel->setDefaultTextColor(QColor(255, 220, 0));  // bright yellow, always visible
//    mmLabel->setZValue(15);
//    mmLabel->setTextInteractionFlags(Qt::TextEditorInteraction);
//    mmLabel->setFlag(QGraphicsItem::ItemIsFocusable);

//    QFont hoverFont;
//    hoverFont.setPointSize(20);
//    hoverFont.setBold(true);
//    mmLabel->setFont(hoverFont);

//    // ── Label debounce timer ──────────────────────────────────────────
//    labelDebounceTimer = new QTimer(this);
//    labelDebounceTimer->setSingleShot(true);
//    connect(labelDebounceTimer, &QTimer::timeout,
//            this, &IVPole::onLabelEditFinished);

//    // ── Label change signal ───────────────────────────────────────────
//    connect(mmLabel->document(), &QTextDocument::contentsChanged,
//            this, [this]() {
//                if (isUpdatingUI) return;

//                QString text = mmLabel->toPlainText();
//                text.remove("mm", Qt::CaseInsensitive);
//                text = text.trimmed();

//                bool ok;
//                int value = text.toInt(&ok);
//                if (ok) {
//                    pendingLabelMM = qBound(0, value, 900);
//                    labelDebounceTimer->start(600);
//                }
//            });

//    // ── Connect hook signals ──────────────────────────────────────────
//    connect(hook, &MovableHook::userRequestedMM,
//            this, &IVPole::onUserRequestedMM);
//    connect(hook, &MovableHook::draggingToMM,
//            this, &IVPole::onDraggingToMM);

//    // ── Initial position ──────────────────────────────────────────────
//    setUIPosition(900);

//    // ── Motor init ────────────────────────────────────────────────────
//    if (initMotor()) {
//        qDebug() << "✅ Motor connected - starting auto calibration";
//        updateStatusBar("CALIBRATING...", QColor(255, 165, 0));
//        autoCalibrate();
//    } else {
//        updateStatusBar("NO MOTOR - SIMULATION MODE", QColor(128, 128, 128));
//    }

//    motorTimer = new QTimer(this);
//    connect(motorTimer, &QTimer::timeout, this, &IVPole::pollMotor);
//    motorTimer->start(100);
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// DESTRUCTOR
//// ═════════════════════════════════════════════════════════════════════════════
//IVPole::~IVPole()
//{
//    closeMotor();
//    // graphicsView is owned by MainWindow — do NOT delete it here
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// eventFilter — ruler click detection on the graphicsView
//// ═════════════════════════════════════════════════════════════════════════════
//bool IVPole::eventFilter(QObject *obj, QEvent *event)
//{
//    if (obj == graphicsView && event->type() == QEvent::MouseButtonPress) {
//        if (motorRunning) return false;

//        QMouseEvent *me = static_cast<QMouseEvent*>(event);
//        QPointF scenePos = graphicsView->mapToScene(me->pos());

//        double centerX = graphicsView->width() / 2.0;
//        if (scenePos.x() < centerX - 30) {
//            int mm = rulerYToMM(scenePos.y());
//            if (mm >= 0 && mm <= 900) {
//                qDebug() << "📍 Ruler click → jump to:" << mm << "mm";
//                onUserRequestedMM(mm);
//                return true;
//            }
//        }
//    }
//    return QObject::eventFilter(obj, event);
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// mmToY — THE single Y formula (matches ruler + hook + target line)
//// ═════════════════════════════════════════════════════════════════════════════
//double IVPole::mmToY(int mm) const
//{
//    double ratio = (900.0 - mm) / 900.0;
//    return innerStartY + verticalOffset + ratio * maxTravelPixels;
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// rulerYToMM — convert scene Y to mm
//// ═════════════════════════════════════════════════════════════════════════════
//int IVPole::rulerYToMM(double sceneY) const
//{
//    double itemY     = sceneY - bottomItem->pos().y();
//    double effectiveY = itemY - innerStartY - verticalOffset;
//    double ratio     = effectiveY / maxTravelPixels;
//    ratio = qBound(0.0, ratio, 1.0);
//    int mm = (int)qRound(900.0 * (1.0 - ratio));
//    return qBound(0, mm, 900);
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// setUIPosition — moves hook + label, NO signals, NO motor
//// FIX 2: Also updates mmLabelBg position and size to center the label
//// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::setUIPosition(int mm)
//{
//    mm = qBound(0, mm, 900);
//    currentMM = mm;

//    double ratio = (900.0 - mm) / 900.0;
//    double newY  = innerStartY + ratio * maxTravelPixels;

//    if (hook) hook->setPositionSilent(newY);

//    if (mmLabel) {
//        isUpdatingUI = true;
//        QString newText = QString::number(mm) + " mm";
//        if (mmLabel->toPlainText() != newText)
//            mmLabel->setPlainText(newText);
//        isUpdatingUI = false;
//    }

//    if (bottomItem && mmLabel) {
//        QRectF rect = bottomItem->boundingRect();

//        // FIX 2: Center the label horizontally in the right half of the widget
//        QRectF labelBounds = mmLabel->boundingRect();
//        double labelW = labelBounds.width();
//        double labelH = labelBounds.height();

//        // Place label centered around the right side of the view
//        double labelX = rect.width() / 2.0 + (rect.width() / 2.0 - labelW) / 2.0;
//        double labelY = newY - labelH / 2.0 + 5;

//        mmLabel->setPos(labelX, labelY);

//        // Update background rect to match label with padding
//        if (mmLabelBg) {
//            double pad = 6.0;
//            mmLabelBg->setRect(labelX - pad, labelY - pad,
//                               labelW + pad * 2, labelH + pad * 2);
//        }
//    }
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// setTargetPreview — green line while motor is moving
//// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::setTargetPreview(int mm)
//{
//    mm = qBound(0, mm, 900);
//    targetMM = mm;

//    double ratio = (900.0 - mm) / 900.0;
//    double baseY = innerStartY + ratio * maxTravelPixels;
//    double lineY = baseY + 55.0;

//    if (targetLine) {
//        targetLine->setLine(0, lineY, bottomItem->boundingRect().width(), lineY);
//        targetLine->setVisible(true);
//    }

//    if (targetLabel) {
//        targetLabel->setPlainText(QString("→ %1 mm").arg(mm));
//        targetLabel->setPos(10, baseY - 18);
//        targetLabel->setVisible(true);
//    }
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// hideTargetPreview
//// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::hideTargetPreview()
//{
//    if (targetLine)  targetLine->setVisible(false);
//    if (targetLabel) targetLabel->setVisible(false);
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// setMotorRunning — freeze/unfreeze UI controls
//// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::setMotorRunning(bool running)
//{
//    motorRunning = running;

//    if (hook) hook->setFrozen(running);

//    if (mmLabel) {
//        mmLabel->setTextInteractionFlags(
//            running ? Qt::NoTextInteraction : Qt::TextEditorInteraction);
//        // FIX 2: Keep label bright even when running; use gray only for bg border hint
//        mmLabel->setDefaultTextColor(running ? QColor(255, 180, 0) : QColor(255, 220, 0));
//    }

//    if (mmLabelBg) {
//        mmLabelBg->setPen(QPen(running ? QColor(255, 165, 0) : QColor(255, 220, 0), 1));
//    }
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// updateStatusBar
//// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::updateStatusBar(const QString &msg, const QColor &color)
//{
//    if (statusText) {
//        statusText->setPlainText(msg);
//        statusText->setDefaultTextColor(color);
//    }
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// sendMotorCommand
//// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::sendMotorCommand(int mm)
//{
//    mm = qBound(0, mm, 900);

//    if (!motorConnected || !motorCalibrated) {
//        qDebug() << "⚠️ Motor not ready - UI only move to:" << mm;
//        setUIPosition(mm);
//        return;
//    }

//    if (lastCommandedMM == mm) return;

//    setMotorRunning(true);
//    setTargetPreview(mm);
//    updateStatusBar(QString("MOVING → %1 mm").arg(mm), QColor(255, 165, 0));

//    moveToMM(mm);

//    qDebug() << "➡️ Motor CMD:" << mm << "mm";
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// SLOTS
//// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::onUserRequestedMM(int mm)
//{
//    if (motorRunning) return;
//    mm = qBound(0, mm, 900);
//    sendMotorCommand(mm);
//    qDebug() << "Target set:" << mm << "mm - hook will follow motor live";
//}

//void IVPole::onDraggingToMM(int mm)
//{
//    if (mmLabel) {
//        isUpdatingUI = true;
//        mmLabel->setPlainText(QString::number(mm) + " mm");
//        isUpdatingUI = false;
//    }

//    if (bottomItem && mmLabel && hook) {
//        QRectF rect = bottomItem->boundingRect();
//        QRectF labelBounds = mmLabel->boundingRect();
//        double labelW = labelBounds.width();
//        double labelH = labelBounds.height();

//        // FIX 2: Keep centering consistent during drag too
//        double labelX = rect.width() / 2.0 + (rect.width() / 2.0 - labelW) / 2.0;
//        double labelY = hook->y() - labelH / 2.0 + 5;

//        mmLabel->setPos(labelX, labelY);

//        if (mmLabelBg) {
//            double pad = 6.0;
//            mmLabelBg->setRect(labelX - pad, labelY - pad,
//                               labelW + pad * 2, labelH + pad * 2);
//        }
//    }
//}

//void IVPole::onLabelEditFinished()
//{
//    if (motorRunning) return;
//    int mm = qBound(0, pendingLabelMM, 900);
//    qDebug() << "Label typed exact:" << mm << "mm";
//    sendMotorCommand(mm);
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// pollMotor — 100ms hardware poll
//// ═════════════════════════════════════════════════════════════════════════════
//void IVPole::pollMotor()
//{
//    if (!motorConnected) return;

//    uint32_t status = IV_RD(REG_STATUS);
//    int currMM      = getCurrentMM();

//    static bool calDone = false;
//    if (!motorCalibrated && !calDone && (status & STS_CALIBRATED)) {
//        motorCalibrated = true;
//        calDone         = true;
//        qDebug() << "🎉 Calibration complete! Position:" << currMM << "mm";
//        setUIPosition(qBound(0, currMM, 900));
//        updateStatusBar("READY", Qt::green);
//    }

//    if (!motorCalibrated) return;

//    bool isMoving   = (status & STS_MOVING)    || (status & STS_CALIBRATING);
//    bool isAtTarget = (status & STS_AT_TARGET)  || (status & STS_IDLE);

//    if (motorRunning && isMoving) {
//        if (currMM >= 0 && currMM <= 900) {
//            setUIPosition(currMM);
//            updateStatusBar(
//                QString("MOVING -> %1 mm  |  NOW: %2 mm").arg(targetMM).arg(currMM),
//                QColor(255, 165, 0));
//        }
//    }

//    if (motorRunning && isAtTarget && !isMoving) {
//        if (currMM >= 0 && currMM <= 900)
//            setUIPosition(currMM);
//        hideTargetPreview();
//        setMotorRunning(false);
//        updateStatusBar(QString("READY  |  AT: %1 mm").arg(currMM), Qt::green);
//        qDebug() << "Motor arrived at:" << currMM << "mm - target line hidden";
//    }
//}

//// ═════════════════════════════════════════════════════════════════════════════
//// Motor hardware
//// ═════════════════════════════════════════════════════════════════════════════
//bool IVPole::initMotor()
//{
//    motor_fd = ::open("/dev/mem", O_RDWR | O_SYNC);
//    if (motor_fd < 0) {
//        qDebug() << "❌ Motor: Failed to open /dev/mem:" << strerror(errno);
//        return false;
//    }

//    motor_map_base = ::mmap(nullptr, 0x1000, PROT_READ | PROT_WRITE,
//                            MAP_SHARED, motor_fd, IV_POLE_BASE);
//    if (motor_map_base == MAP_FAILED) {
//        qDebug() << "❌ Motor: mmap failed:" << strerror(errno);
//        ::close(motor_fd);
//        motor_fd = -1;
//        return false;
//    }

//    IV_WR(REG_PWM_FULL,      700);
//    IV_WR(REG_PWM_SLOW,      400);
//    IV_WR(REG_SLOW_ZONE_MM,  15);
//    IV_WR(REG_TOLERANCE_MM,  2);
//    IV_WR(REG_SENTINEL,      0xA5A5A5UL);

//    motorConnected = true;
//    qDebug() << "✅ Motor: Hardware initialized";
//    return true;
//}

//void IVPole::closeMotor()
//{
//    if (motorConnected && motor_fd >= 0) {
//        IV_WR(REG_CMD, CMD_STOP);
//        usleep(100000);
//        ::munmap(motor_map_base, 0x1000);
//        ::close(motor_fd);
//        motorConnected  = false;
//        motorCalibrated = false;
//        qDebug() << "✅ Motor: Closed";
//    }
//}

//void IVPole::autoCalibrate()
//{
//    if (!motorConnected) return;
//    motorCalibrated = false;
//    IV_WR(REG_CMD, CMD_CALIBRATE);
//    qDebug() << "🔧 Motor: Calibrating...";
//}

//bool IVPole::moveToMM(int mm)
//{
//    if (!motorConnected || !motorCalibrated) return false;

//    mm = qBound(0, mm, 900);
//    if (lastCommandedMM == mm) return true;

//    IV_WR(REG_CMD,       CMD_STOP);
//    usleep(20000);
//    IV_WR(REG_TARGET_MM, mm);
//    IV_WR(REG_CMD,       CMD_MOVE_TO);

//    lastCommandedMM = mm;
//    return true;
//}

//int IVPole::getCurrentMM()
//{
//    if (!motorConnected) return -1;
//    return (int)IV_RD(REG_CURR_MM);
//}
