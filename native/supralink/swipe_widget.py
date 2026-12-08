"""Build an app-owned ID6 PBW widget that handles horizontal CID swipes."""

import struct
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


WIDGET_NAME = "SupraLinkBodySwipe"

# ID6 widget expressions use type 2 for a float and 13 for a name.
FLOAT, BOOL, NAME = 2, 11, 13
AND, OR, SUB, EQUAL, GREATER = 4, 5, 7, 12, 15
TAP, PAN_X, SWIPE_X = 1, 4, 7


def _varint(value):
    result = bytearray()
    while value >= 128:
        result.append((value & 127) | 128)
        value >>= 7
    result.append(value)
    return bytes(result)


def _message(*fields):
    """PBW uses protobuf varints and length-delimited submessages."""
    result = bytearray()
    for number, value in fields:
        if isinstance(value, int):
            result += _varint(number << 3) + _varint(value)
        else:
            result += _varint((number << 3) | 2) + _varint(len(value)) + value
    return bytes(result)


def _name(text):
    return _message((2, text.encode("ascii")))


def _property(key):
    # Data binding to a property on this widget.
    return _message((1, _name(key)), (2, _message((4, 0))))


def _constant(value):
    return _message((2, _message((1, value))))


def _named_constant(key):
    return _constant(_message((6, 16), (7, _name(key))))


def _binary(operator, operand_type, left, right):
    operation = _message((1, operator), (2, operand_type), (2, operand_type),
                         (3, left), (3, right))
    return _message((2, _message((5, operation))))


def _emit(signal, condition=None):
    fields = [(4, _message((1, _name(signal))))]
    if condition is not None:
        fields.append((7, condition))
    return _message(*fields)


def _on_phase(phase, command):
    condition = _binary(EQUAL, NAME, _property("eParam_TouchInputGestureState"),
                        _named_constant("touchGestureState" + phase))
    return _message((1, _name("Swipe" + phase)), (2, 2),
                    (4, _message((1, condition), (2, command))))


def _float(value):
    # Numeric variant, float value: field 3 is a little-endian fixed32.
    return _message((5, b"\x1d" + struct.pack("<f", value)))


def write_widget_db(path: Path):
    offset = _property("eParam_TouchInputDragOffsetX")
    # The native drag offset spans -1 to +1 across the hit rectangle.
    # Require four percent of its width after native horizontal recognition.
    negative_limit, positive_limit = _constant(_float(-0.08)), _constant(_float(0.08))
    left = _binary(GREATER, FLOAT, negative_limit, offset)
    right = _binary(GREATER, FLOAT, offset, positive_limit)
    start, end, set_value = "eSignal_startEdit", "eSignal_endEdit", "eSignal_setValue"
    gesture = _property("eParam_TouchInputGesture")
    tap = _binary(EQUAL, NAME, gesture, _named_constant("touchGestureTap"))
    horizontal = _binary(OR, BOOL,
                         _binary(EQUAL, NAME, gesture, _named_constant("touchGesturePanX")),
                         _binary(EQUAL, NAME, gesture, _named_constant("touchGestureSwipeX")))

    # Some releases arrive without an accumulated drag offset. Compare
    # the current hit position to the start position on the same widget.
    start_x = _property("eParam_TouchInputStartPositionX")
    end_x = _property("eParam_TouchInputPositionX")
    travel_x = _binary(SUB, FLOAT, end_x, start_x)
    position_left = _binary(GREATER, FLOAT, negative_limit, travel_x)
    position_right = _binary(GREATER, FLOAT, travel_x, positive_limit)

    def set_intent(value, condition=None):
        parameter = _message((1, _name("newValue"))) + _constant(_float(value))
        signal = _message((1, _name(set_value)), (3, parameter))
        fields = [(4, signal)]
        if condition is not None:
            fields.append((7, condition))
        return _message(*fields)

    def latch(name, direction, value):
        # A native flick can start as SwipeX and end as PanX. Remember its
        # direction when the displacement first exceeds the threshold.
        moving = _binary(EQUAL, NAME, _property("eParam_TouchInputGestureState"),
                         _named_constant("touchGestureStateUpdate"))
        condition = _binary(AND, BOOL, moving, _binary(AND, BOOL, horizontal, direction))
        return _message((1, _name(name)), (2, 2),
                        (4, _message((1, condition), (2, set_intent(value)))))

    # A gauge sends its current value through the ordinary action on endEdit.
    # 3 ignores a short drag, 1 is a tap, 0 goes forward and 2 goes back.
    begin = _message((6, _message((1, _emit(start)), (1, set_intent(3)))))
    release = _message((6, _message(
        (1, set_intent(1, tap)),
        (1, set_intent(0, _binary(AND, BOOL, horizontal, position_left))),
        (1, set_intent(2, _binary(AND, BOOL, horizontal, position_right))),
        (1, set_intent(0, _binary(AND, BOOL, horizontal, left))),
        (1, set_intent(2, _binary(AND, BOOL, horizontal, right))),
        (1, _emit(end)),
    )))

    widget = _message(
        (1, _name(WIDGET_NAME)), (2, _name("eWidgetType_Empty")),
        (4, _message((1, _name("eParam_TouchInputDragOffsetX")), (2, _float(0)))),
        (4, _message((1, _name("eParam_TouchInputStartPositionX")), (2, _float(0)))),
        (4, _message((1, _name("eParam_TouchInputPositionX")), (2, _float(0)))),
        (13, _on_phase("Start", begin)),
        (13, latch("MoveLeft", left, 0)), (13, latch("MoveRight", right, 2)),
        (13, _on_phase("End", release)),
        # Reuse the gauge's model interface without any visible slider artwork.
        (14, _name("WID_Slider_TextLeft_TextRight")), (14, _name("Spec_DefaultInterface")),
        # Native taps, horizontal pans and flicks use the RHMI layout rectangle.
        (16, _message((9, TAP), (9, PAN_X), (9, SWIPE_X), (7, 1))),
        (18, _message(*((1, _name(signal)) for signal in (start, set_value, end)))),
    )
    entry = ZipInfo(WIDGET_NAME + ".pbw")
    entry.create_system = 0  # Same ZIP metadata on Windows and Linux.
    entry.compress_type = ZIP_DEFLATED
    with ZipFile(path, "w") as output:
        output.writestr(entry, _message((1, widget)))
