
#include "movablehook.h"
#include <QtMath>
#include <QGraphicsScene>
#include <QFont>
#include <QDebug>
#include <QCursor>

MovableHook::MovableHook(const QPixmap &pix)
{
    setPixmap(pix);
    setFlag(QGraphicsItem::ItemIsMovable,   false);
    setFlag(QGraphicsItem::ItemIsFocusable, true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    setCursor(QCursor(Qt::OpenHandCursor));
}

void MovableHook::setMovementRange(double minYVal, double maxYVal)
{
    minY = minYVal;
    maxY = maxYVal;
}

void MovableHook::setMMRange(int minMMVal, int maxMMVal)
{
    minMM = minMMVal;
    maxMM = maxMMVal;
    currentMM = maxMMVal;
}

void MovableHook::setFrozen(bool f)
{
    frozen = f;
    setCursor(QCursor(frozen ? Qt::ForbiddenCursor : Qt::OpenHandCursor));
    if (frozen) hideGhostAndTooltip();
}

void MovableHook::setGhostLine(QGraphicsLineItem *line)
{
    ghostLine = line;
}

void MovableHook::setTooltipItem(QGraphicsTextItem *tip)
{
    tooltipItem = tip;
}

// Coordinate helpers
int MovableHook::yToMM(double y) const
{
    double pixelRange = maxY - minY;
    if (pixelRange <= 0) return maxMM;
    double pixelTravel = y - minY;
    int mm = maxMM - (int)qRound(pixelTravel * (maxMM - minMM) / pixelRange);
    return qBound(minMM, mm, maxMM);
}

double MovableHook::mmToY(int mm) const
{
    double ratio = (double)(maxMM - mm) / (double)(maxMM - minMM);
    return minY + ratio * (maxY - minY);
}

void MovableHook::setPositionSilent(double newY)
{
    newY = qBound(minY, newY, maxY);
    setPos(pos().x(), newY);
    currentMM = yToMM(newY);
}

void MovableHook::updateGhostAndTooltip(double /*y*/, int mm)
{
    Q_UNUSED(mm)
    // Ghost line and tooltip are permanently hidden — do nothing
    if (ghostLine)   ghostLine->setVisible(false);
    if (tooltipItem) tooltipItem->setVisible(false);
}

void MovableHook::hideGhostAndTooltip()
{
    if (ghostLine)   ghostLine->setVisible(false);
    if (tooltipItem) tooltipItem->setVisible(false);
}

void MovableHook::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    if (frozen) { event->ignore(); return; }
    dragging = true;
    setFocus();
    setCursor(QCursor(Qt::ClosedHandCursor));
    QPointF mousePosInParent = mapToParent(event->pos());
    dragOffsetY = mousePosInParent.y() - pos().y();
    event->accept();
}

void MovableHook::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (frozen || !dragging) { event->ignore(); return; }
    QPointF mousePosInParent = mapToParent(event->pos());
    qreal newY = mousePosInParent.y() - dragOffsetY;
    newY = qBound(minY, newY, maxY);
    setPos(pos().x(), newY);
    int mm = yToMM(newY);
    currentMM = mm;
    updateGhostAndTooltip(newY, mm);
    emit draggingToMM(mm);
    event->accept();
}

void MovableHook::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    if (frozen) { event->ignore(); return; }
    dragging = false;
    setCursor(QCursor(Qt::OpenHandCursor));
    hideGhostAndTooltip();
    int mm = yToMM(pos().y());
    currentMM = mm;
    double exactY = mmToY(mm);
    setPos(pos().x(), exactY);
    qDebug() << "Release at exact:" << mm << "mm";
    emit userRequestedMM(mm);
    event->accept();
}

void MovableHook::keyPressEvent(QKeyEvent *event)
{
    if (frozen) { event->ignore(); return; }
    int delta = 0;
    switch (event->key()) {
    case Qt::Key_Up:
        delta = (event->modifiers() & Qt::ShiftModifier) ? +10 : +1;
        break;
    case Qt::Key_Down:
        delta = (event->modifiers() & Qt::ShiftModifier) ? -10 : -1;
        break;
    default:
        event->ignore();
        return;
    }
    int newMM = qBound(minMM, currentMM + delta, maxMM);
    if (newMM == currentMM) { event->accept(); return; }
    currentMM = newMM;
    double exactY = mmToY(newMM);
    setPos(pos().x(), exactY);
    qDebug() << "Arrow key:" << newMM << "mm";
    emit userRequestedMM(newMM);
    event->accept();
}

void MovableHook::hoverEnterEvent(QGraphicsSceneHoverEvent *event)
{
    if (!frozen) setCursor(QCursor(Qt::OpenHandCursor));
    QGraphicsPixmapItem::hoverEnterEvent(event);
}

void MovableHook::hoverLeaveEvent(QGraphicsSceneHoverEvent *event)
{
    hideGhostAndTooltip();
    QGraphicsPixmapItem::hoverLeaveEvent(event);
}

// QGraphicsItem uses QFocusEvent for both focusIn and focusOut
void MovableHook::focusInEvent(QFocusEvent *event)
{
    setOpacity(0.85);
    QGraphicsPixmapItem::focusInEvent(event);
}

void MovableHook::focusOutEvent(QFocusEvent *event)
{
    setOpacity(1.0);
    QGraphicsPixmapItem::focusOutEvent(event);
}
