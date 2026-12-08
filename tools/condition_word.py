"""Interpret a condition word using the value supplied by an original-state adapter."""

from collections.abc import Callable


def evaluate_condition(word: int, read_flag: Callable[[int], int]) -> bool:
    """Evaluate the observed comparison, delegating any computed state to read_flag."""
    if not -32768 <= word <= 32767 or word == 0:
        raise ValueError("A condition must be a nonzero signed 16-bit word")
    magnitude = abs(word)
    value = read_flag(magnitude & 0x07FF)
    if not -128 <= value <= 127:
        raise ValueError("A flag must be a signed byte")
    # The original shifts the magnitude as a signed 16-bit word. Its sole
    # negative magnitude (-32768) follows the same branch as a zero high field.
    comparison = (magnitude & 0x7FFF) >> 11
    matches = value != 0 if comparison == 0 else value == comparison - 1
    return matches != (word < 0)


_COMPUTED_KEYS = {17: "ctrl", 18: "alt", 19: "shift", 20: "left_mouse", 21: "e"}


def read_condition_flag(index, read_stored_flag, is_pressed, read_combined_state):
    """Resolve live flags with host input and the two original state fields."""
    key = _COMPUTED_KEYS.get(index)
    if key is not None:
        return int(is_pressed(key))
    if index == 27:
        first, second = read_combined_state()
        return ((first | second) + 128) % 256 - 128
    return read_stored_flag(index)
