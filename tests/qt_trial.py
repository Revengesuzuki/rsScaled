# The same trial as samples/wpf.cs, with Qt.
import sys
from PySide6.QtWidgets import QApplication, QCheckBox, QLabel, QLineEdit, QPushButton, QWidget

app = QApplication(sys.argv)
window = QWidget()
window.setWindowTitle("Qt")
window.resize(520, 440)


def put(widget, x, y, width, height):
    widget.setParent(window)
    widget.setGeometry(x, y, width, height)


put(QLabel("fits"), 10, 10, 100, 20)
put(QLabel("own width is too small"), 10, 40, 60, 20)
put(QLabel("own height is too small"), 10, 70, 200, 8)
put(QPushButton("A button that is too narrow"), 10, 100, 60, 26)
put(QCheckBox("A check box that is too narrow"), 10, 130, 60, 20)
put(QLabel("covered by a field"), 200, 10, 150, 20)
put(QLineEdit("typed"), 240, 8, 80, 24)
put(QLabel("past the right edge of the window"), 400, 40, 300, 20)
put(QPushButton("A button that has room"), 200, 270, 200, 26)
window.show()
sys.exit(app.exec())
