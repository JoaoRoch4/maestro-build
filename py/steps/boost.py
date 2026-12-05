"""The boost: the other apps frozen and the phone at high performance while
building. maestro's C++ since 2026-12-05 (src/boost.cpp, `maestro step
boost|unboost|unfreeze`): here stays the `with` around the worker's steps."""

from __future__ import annotations

from types import TracebackType

from .common import maestro_step


class Boost:
    """While the build runs (with Boost(enabled):): `maestro step boost`
    on the way in (an earlier run's boost undone first), `maestro step
    unboost` on the way out, even when the build fails. With browsers_on
    (--browsers-on) the browsers, YouTube and YouTube Music stay running.
    Without adb or Shizuku the step says so and the build goes on."""

    def __init__(self, enabled: bool, browsers_on: bool = False) -> None:
        self.enabled = enabled
        self.browsers_on = browsers_on

    @staticmethod
    def restore_leftover() -> None:
        """A boost a dead run left behind, undone (--unfreeze)."""
        maestro_step("unfreeze")

    def __enter__(self) -> Boost:
        if self.enabled:
            maestro_step("boost",
                         *(["--browsers-on"] if self.browsers_on else []))
        return self

    def __exit__(self, kind: type[BaseException] | None,
                 error: BaseException | None,
                 trace: TracebackType | None) -> None:
        if self.enabled:
            maestro_step("unboost")
