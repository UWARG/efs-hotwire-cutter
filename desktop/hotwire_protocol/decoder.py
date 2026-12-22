from __future__ import annotations

from hotwire_protocol.commands import (
    Ack,
    Error,
    Invalid,
    MachineState,
    Ok,
    Response,
    StatusReport,
    UnknownLine,
)


def _parse_status(body: str) -> Response:
    fields: dict[str, str] = {}
    for token in body.split():
        key, sep, value = token.partition("=")
        if not sep or not value:
            return UnknownLine(raw=f"STATUS {body}")
        fields[key] = value

    try:
        return StatusReport(
            state=MachineState(fields["STATE"]),
            zeroed=fields["ZEROED"] == "1",
            xl_mm=float(fields["XL"]),
            yl_mm=float(fields["YL"]),
            xr_mm=float(fields["XR"]),
            yr_mm=float(fields["YR"]),
            buffer_free=int(fields["BUFFER_FREE"]),
            buffer_used=int(fields["BUFFER_USED"]),
            heat_percent=int(fields.get("HEAT", "0")),
        )
    except (KeyError, ValueError):
        return UnknownLine(raw=f"STATUS {body}")


def decode_line(line: str) -> Response:
    """Decode one stripped response line from the firmware."""
    line = line.strip()

    if line == "ACK":
        return Ack()

    if line == "INVALID":
        return Invalid()

    if line.startswith("ERR CODE="):
        return Error(code=line[len("ERR CODE="):])

    if line.startswith("OK CMD="):
        tokens = line[len("OK CMD="):].split()
        name = tokens[0] if tokens else ""
        if name:
            buffer_free = None
            for token in tokens[1:]:
                key, sep, value = token.partition("=")
                if key == "BUFFER_FREE" and sep:
                    try:
                        buffer_free = int(value)
                    except ValueError:
                        return UnknownLine(raw=line)
            return Ok(command_name=name, buffer_free=buffer_free)
        return UnknownLine(raw=line)

    if line.startswith("STATUS "):
        return _parse_status(line[len("STATUS "):])

    return UnknownLine(raw=line)
