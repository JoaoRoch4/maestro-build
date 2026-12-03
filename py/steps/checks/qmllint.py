"""qmllint on the build's QML modules."""

from __future__ import annotations

from ..common import capture, native_python, stream
from ..targets import Target


class QmlLint:
    """The build's qmllint: any warning fails, an untyped binding too
    (.qmllint.ini's compiler category), but the "can be shadowed" notes,
    which cmake/qmllint_check.py lets through."""

    def __init__(self, target: Target) -> None:
        self.target = target

    def run(self) -> bool:
        """True when nothing was found."""
        # The target fails on any warning (.qmllint.ini's MaxWarnings=0);
        # -k 0 lints every module, and qmllint_check.py decides.
        capture(["cmake", "--build", str(self.target.build_dir), "--target",
                 "all_qmllint_json", "--", "-k", "0"], timeout=1800)
        return stream([native_python(), "cmake/qmllint_check.py",
                       str(self.target.build_dir), "."])[0] == 0
