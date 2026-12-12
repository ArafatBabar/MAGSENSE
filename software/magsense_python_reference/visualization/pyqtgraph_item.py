"""Base QQuickPaintedItem hosting an interactive offscreen PyQtGraph PlotWidget."""

from PySide6 import QtCore, QtGui, QtQuick, QtWidgets
import pyqtgraph as pg


pg.setConfigOptions(antialias=False, useOpenGL=False)


class PyQtGraphPlotItem(QtQuick.QQuickPaintedItem):
    """
    Renders a full-featured PyQtGraph PlotWidget directly into the Qt Quick scene graph
    while forwarding pointer, hover, double-click, and wheel events for native interaction.
    Uses an offscreen QPixmap cache so unchanged QML scene repaints are zero-cost blits.
    """

    cursorTextChanged = QtCore.Signal()
    controllerChanged = QtCore.Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setAcceptedMouseButtons(QtCore.Qt.AllButtons)
        self.setAcceptHoverEvents(True)
        self.setRenderTarget(QtQuick.QQuickPaintedItem.RenderTarget.Image)

        self._cursor_text = ""
        self._controller = None
        self._dirty = True
        self._cache_pixmap = QtGui.QPixmap()

        self.plot_widget = pg.PlotWidget()
        self.plot_widget.setAttribute(QtCore.Qt.WA_DontShowOnScreen, True)
        self.plot_widget.setFrameShape(QtWidgets.QFrame.NoFrame)
        self.plot_widget.setBackground("#070E1C")
        self.plot_widget.resize(640, 320)
        self.plot_widget.show()

        self.plot_item = self.plot_widget.getPlotItem()
        self._apply_instrument_theme()

        pen_xhair = pg.mkPen(color=(34, 211, 238, 110), width=1, style=QtCore.Qt.DashLine)
        self._vline = pg.InfiniteLine(angle=90, movable=False, pen=pen_xhair)
        self._hline = pg.InfiniteLine(angle=0, movable=False, pen=pen_xhair)
        self._vline.setVisible(False)
        self._hline.setVisible(False)
        self.plot_item.addItem(self._vline, ignoreBounds=True)
        self.plot_item.addItem(self._hline, ignoreBounds=True)

    def _apply_instrument_theme(self) -> None:
        pi = self.plot_item
        pi.showGrid(x=True, y=True, alpha=0.16)
        axis_pen = pg.mkPen("#1E3256", width=1)
        tick_font = QtGui.QFont("Consolas", 8)
        for side in ("bottom", "left"):
            ax = pi.getAxis(side)
            ax.setPen(axis_pen)
            ax.setTextPen("#94A3B8")
            ax.setTickFont(tick_font)
        pi.getAxis("top").setStyle(showValues=False)
        pi.getAxis("right").setStyle(showValues=False)
        pi.hideButtons()

    @QtCore.Property(str, notify=cursorTextChanged)
    def cursorText(self) -> str:
        return self._cursor_text

    def _set_cursor_text(self, text: str) -> None:
        if text != self._cursor_text:
            self._cursor_text = text
            self.cursorTextChanged.emit()

    @QtCore.Slot()
    def resetView(self) -> None:
        self.plot_item.getViewBox().autoRange()
        self._mark_dirty()

    @QtCore.Property(QtCore.QObject, notify=controllerChanged)
    def controller(self):
        return self._controller

    @controller.setter
    def controller(self, value) -> None:
        if value is not self._controller:
            self.set_controller(value)
            self.controllerChanged.emit()

    def set_controller(self, controller) -> None:
        if self._controller is not None:
            try:
                self._controller.ui_refresh_tick.disconnect(self.refresh_data)
            except RuntimeError:
                pass
        self._controller = controller
        if self._controller is not None:
            self._controller.ui_refresh_tick.connect(self.refresh_data)

    def _mark_dirty(self) -> None:
        self._dirty = True
        self.update()

    @QtCore.Slot()
    def refresh_data(self) -> None:
        self._mark_dirty()

    def itemChange(self, change: QtQuick.QQuickItem.ItemChange, value) -> None:
        if change == QtQuick.QQuickItem.ItemChange.ItemVisibleHasChanged and value:
            self.refresh_data()
        super().itemChange(change, value)

    def geometryChange(self, newGeometry: QtCore.QRectF, oldGeometry: QtCore.QRectF) -> None:
        super().geometryChange(newGeometry, oldGeometry)
        w = max(64, int(round(newGeometry.width())))
        h = max(64, int(round(newGeometry.height())))
        if self.plot_widget.width() != w or self.plot_widget.height() != h:
            self.plot_widget.resize(w, h)
            self._mark_dirty()

    def paint(self, painter: QtGui.QPainter) -> None:
        w = max(1, int(round(self.width())))
        h = max(1, int(round(self.height())))
        if self.plot_widget.width() != w or self.plot_widget.height() != h:
            self.plot_widget.resize(w, h)
            self._dirty = True

        if self._dirty or self._cache_pixmap.size() != QtCore.QSize(w, h):
            self._cache_pixmap = QtGui.QPixmap(w, h)
            self._cache_pixmap.fill(QtGui.QColor("#070E1C"))
            cache_painter = QtGui.QPainter(self._cache_pixmap)
            self.plot_widget.render(cache_painter)
            cache_painter.end()
            self._dirty = False

        painter.drawPixmap(0, 0, self._cache_pixmap)

    # ---- Mouse / Wheel Interaction Forwarding ----
    def _forward_mouse(self, ev_type: QtCore.QEvent.Type, event: QtGui.QMouseEvent) -> None:
        pos = event.position()
        gpos = event.globalPosition()
        me = QtGui.QMouseEvent(
            ev_type, pos, gpos, event.button(), event.buttons(), event.modifiers()
        )
        QtWidgets.QApplication.sendEvent(self.plot_widget.viewport(), me)
        self._mark_dirty()

    def mousePressEvent(self, event: QtGui.QMouseEvent) -> None:
        self._forward_mouse(QtCore.QEvent.MouseButtonPress, event)
        event.accept()

    def mouseMoveEvent(self, event: QtGui.QMouseEvent) -> None:
        self._forward_mouse(QtCore.QEvent.MouseMove, event)
        self._update_crosshair(event.position())
        event.accept()

    def mouseReleaseEvent(self, event: QtGui.QMouseEvent) -> None:
        self._forward_mouse(QtCore.QEvent.MouseButtonRelease, event)
        event.accept()

    def mouseDoubleClickEvent(self, event: QtGui.QMouseEvent) -> None:
        self.resetView()
        event.accept()

    def hoverMoveEvent(self, event: QtGui.QHoverEvent) -> None:
        self._update_crosshair(event.position())
        self._mark_dirty()

    def hoverLeaveEvent(self, event: QtGui.QHoverEvent) -> None:
        self._vline.setVisible(False)
        self._hline.setVisible(False)
        self._set_cursor_text("")
        self._mark_dirty()

    def wheelEvent(self, event: QtGui.QWheelEvent) -> None:
        we = QtGui.QWheelEvent(
            event.position(),
            event.globalPosition(),
            event.pixelDelta(),
            event.angleDelta(),
            event.buttons(),
            event.modifiers(),
            event.phase(),
            event.inverted(),
        )
        QtWidgets.QApplication.sendEvent(self.plot_widget.viewport(), we)
        self._mark_dirty()
        event.accept()

    def _update_crosshair(self, pos: QtCore.QPointF) -> None:
        vb = self.plot_item.getViewBox()
        scene_pos = self.plot_widget.mapToScene(pos.toPoint())
        if self.plot_item.sceneBoundingRect().contains(scene_pos):
            pt = vb.mapSceneToView(scene_pos)
            self._vline.setPos(pt.x())
            self._hline.setPos(pt.y())
            self._vline.setVisible(True)
            self._hline.setVisible(True)
            self._set_cursor_text(f"X: {pt.x():.2f}   Y: {pt.y():.2f}")
        else:
            self._vline.setVisible(False)
            self._hline.setVisible(False)
