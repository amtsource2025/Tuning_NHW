#ifndef MOVABLEHOOK_H
#define MOVABLEHOOK_H

#include <QObject>
#include <QGraphicsPixmapItem>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsLineItem>
#include <QGraphicsTextItem>
#include <QKeyEvent>
#include <QFocusEvent>
#include <QCursor>

class MovableHook : public QObject, public QGraphicsPixmapItem
{
    Q_OBJECT

public:
    explicit MovableHook(const QPixmap &pix);

    void setMovementRange(double minYVal, double maxYVal);
    void setMMRange(int minMMVal, int maxMMVal);
    void setFrozen(bool frozen);

    // Silently reposition — no signal (used by motor sync)
    void setPositionSilent(double newY);

    // Inject preview items created by MainWindow
    void setGhostLine(QGraphicsLineItem *line);
    void setTooltipItem(QGraphicsTextItem *tip);

    bool isDragging() const { return dragging; }

signals:
    void userRequestedMM(int mm);   // drag release OR arrow key → send to motor
    void draggingToMM(int mm);      // live drag preview → label only, NO motor

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    void hoverEnterEvent(QGraphicsSceneHoverEvent *event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    // QGraphicsItem uses QFocusEvent (NOT QFocusInEvent/QFocusOutEvent)
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    double minY = 0;
    double maxY = 0;
    int    minMM = 0;
    int    maxMM = 900;
    qreal  dragOffsetY = 0.0;
    bool   frozen   = false;
    bool   dragging = false;
    int    currentMM = 900;

    QGraphicsLineItem *ghostLine   = nullptr;
    QGraphicsTextItem *tooltipItem = nullptr;

    int    yToMM(double y) const;
    double mmToY(int mm)   const;
    void   updateGhostAndTooltip(double y, int mm);
    void   hideGhostAndTooltip();
};

#endif // MOVABLEHOOK_H
