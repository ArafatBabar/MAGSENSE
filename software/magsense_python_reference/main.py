"""MagSense Studio (Qt Quick/QML + PyQtGraph) application entry point."""

import argparse
import os
import sys

# Ensure magsense_app root is on sys.path for clean module imports
APP_ROOT = os.path.dirname(os.path.abspath(__file__))
if APP_ROOT not in sys.path:
    sys.path.insert(0, APP_ROOT)

from PySide6.QtCore import QUrl
from PySide6.QtGui import QFont, QFontDatabase
from PySide6.QtQml import QQmlApplicationEngine, qmlRegisterType
from PySide6.QtQuickControls2 import QQuickStyle
from PySide6.QtWidgets import QApplication

from acquisition.acquisition_controller import AcquisitionController
from viewmodels.dashboard_vm import DashboardViewModel
from viewmodels.navigation_vm import NavigationViewModel
from visualization.waveform_plot_item import WaveformPlotItem
from visualization.heatmap_plot_item import HeatmapPlotItem
from visualization.spectrum_plot_item import SpectrumPlotItem
from visualization.field3d_plot_item import Field3DPlotItem


def main() -> int:
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--usb", action="store_true", help="Start directly in USB hardware mode")
    parser.add_argument("--sim", action="store_true", help="Start in Simulator mode (default)")
    parser.add_argument("--port", default="", help="USB CDC port (e.g. COM9)")
    parser.add_argument("--rate", type=int, default=100, help="Initial sample rate in Hz")
    args, qt_args = parser.parse_known_args()

    QQuickStyle.setStyle("Basic")

    app = QApplication([sys.argv[0], *qt_args])
    app.setApplicationName("MagSense Studio")
    app.setOrganizationName("MagSense")
    if not QFontDatabase.families():
        for fp in (
            r"C:\Windows\Fonts\segoeui.ttf",
            r"C:\Windows\Fonts\segoeuib.ttf",
            r"C:\Windows\Fonts\consola.ttf",
            r"C:\Windows\Fonts\consolab.ttf",
            r"C:\Windows\Fonts\seguisym.ttf",
        ):
            if os.path.exists(fp):
                QFontDatabase.addApplicationFont(fp)
    app.setFont(QFont("Segoe UI", 10))

    # Register custom PyQtGraph-backed QQuickPaintedItem visualizers for QML
    qmlRegisterType(WaveformPlotItem, "MagSense.Charts", 1, 0, "WaveformPlotItem")
    qmlRegisterType(HeatmapPlotItem, "MagSense.Charts", 1, 0, "HeatmapPlotItem")
    qmlRegisterType(SpectrumPlotItem, "MagSense.Charts", 1, 0, "SpectrumPlotItem")
    qmlRegisterType(Field3DPlotItem, "MagSense.Charts", 1, 0, "Field3DPlotItem")

    controller = AcquisitionController(history_capacity=2000)
    dashboard_vm = DashboardViewModel(controller)
    nav_vm = NavigationViewModel()

    engine = QQmlApplicationEngine()
    ctx = engine.rootContext()
    ctx.setContextProperty("acqController", controller)
    ctx.setContextProperty("dashboardVM", dashboard_vm)
    ctx.setContextProperty("navVM", nav_vm)

    qml_path = os.path.join(APP_ROOT, "ui", "Main.qml")
    engine.load(QUrl.fromLocalFile(qml_path))
    if not engine.rootObjects():
        return 1

    if args.usb and not args.sim:
        dashboard_vm.selectSource("USB", args.port)
        if args.rate != 100:
            dashboard_vm.setSampleRate(args.rate)
    else:
        controller.start()
        if args.rate != 100:
            dashboard_vm.setSampleRate(args.rate)
    return app.exec()


if __name__ == "__main__":
    sys.exit(main())
