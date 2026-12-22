from __future__ import annotations

from PySide6.QtCore import QObject, QTimer, Signal

from hotwire_protocol import commands as cmd
from hotwire_protocol.encoder import EncodeError, encode
from hotwire_protocol.sender import StreamingSender


class MachineService(QObject):
    status_updated = Signal(object)  # cmd.StatusReport
    job_progress = Signal(int, int)  # sent, total
    fault = Signal(str)
    message = Signal(str)  # user-facing notices
    job_active_changed = Signal(bool)

    def __init__(self, serial_service, parent: QObject | None = None):
        super().__init__(parent)
        self._serial = serial_service
        self._sender = StreamingSender(
            self._serial.send_line,
            on_progress=self.job_progress.emit,
        )
        self._serial.response_received.connect(self._on_response)
        self._serial.connected.connect(self._on_connected)
        self._serial.disconnected.connect(self._on_disconnected)
        self._status_timer = QTimer(self)
        self._status_timer.setInterval(1000)
        self._status_timer.timeout.connect(self.request_status)

    @property
    def job_active(self) -> bool:
        return self._sender.busy

    # manual control

    def jog(self, axis: cmd.Axis, distance_mm: float, feedrate_mm_min: float) -> None:
        self._send(cmd.Jog(axis, distance_mm, feedrate_mm_min))

    def jog_coordinated(self, dx_mm: float, dy_mm: float, feedrate_mm_min: float) -> None:
        self.message.emit("Coordinated jog not impl")

    def set_zero(self) -> None:
        self._send(cmd.SetZero())

    def set_heat(self, heat_percent: int) -> None:
        if heat_percent == 0:
            self.stop_job()
        elif not self.job_active:
            self._send(cmd.Heat(heat_percent))
        else:
            self.message.emit("Heat cannot be changed during a job")

    def request_status(self) -> None:
        if self._serial.is_connected:
            self._send(cmd.StatusRequest())

    # job control

    def run_job(self, toolpath, heat_percent: int = 0) -> None:
        if toolpath is None or not toolpath.moves:
            self.message.emit("No toolpath")
            return

        try:
            self._sender.start(toolpath, heat_percent)
            self.job_active_changed.emit(self.job_active)
            if heat_percent != 0 and self.job_active:
                self.message.emit("Preheating for 5 seconds")
        except (RuntimeError, ValueError) as exc:
            self.message.emit(str(exc))

    def stop_job(self) -> None:
        self._sender.stop()
        self.job_active_changed.emit(self.job_active)

    def emergency_stop(self) -> None:
        self.stop_job()

    # internals

    def _on_connected(self, _device: str) -> None:
        self.stop_job()
        if self._serial.is_connected:
            self._status_timer.start()
            self.request_status()

    def _on_disconnected(self) -> None:
        self._status_timer.stop()
        self._sender.reset()
        self.job_active_changed.emit(False)

    def _send(self, command: cmd.Command) -> None:
        try:
            self._serial.send_line(encode(command))
        except EncodeError as exc:
            self.message.emit(str(exc))

    def _on_response(self, response) -> None:
        error = self._sender.handle(response)
        self.job_active_changed.emit(self.job_active)
        if error:
            self.fault.emit(error)
        if isinstance(response, cmd.StatusReport):
            self.status_updated.emit(response)
        elif isinstance(response, cmd.Ok) and response.command_name in ("HEAT", "STOP", "RUN_END"):
            self.request_status()
