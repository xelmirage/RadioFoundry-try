# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The RadioFoundry Authors
"""Close Call / F counter (docs/spec/radio-features.md 2.3), radio only, nothing transmitted.

The hardware scan may find an ambient carrier or nothing; this checks that the screen starts the scan and that Back
stops it, through the `f_counter` view section (debuglink.md 3.7). The frequency/tone result is checked on the bench
with a known signal in a bench test."""
import pytest

from rfoundry_hil import skip


@pytest.mark.feature("f_counter")
def test_f_counter_starts_and_stops(radio):
    if "cc" not in radio.view(["f_counter"]):
        skip("not_built", "built without CONFIG_F_COUNTER")
    radio.go_home()
    with radio.vfo_session():
        # Tools > F counter (the row after Scan)
        radio.press("ok")
        radio.press("6")
        radio.press("down")
        radio.press("ok")
        v = radio.wait_for(lambda x: x.get("cc") in ("search", "tone", "done", "failed"),
                           sections=("f_counter",), what="the F counter to start")
        assert v.get("cc") in ("search", "tone", "done", "failed"), v
        radio.press("back")
        radio.wait_for(lambda x: x.get("cc") == "off", sections=("f_counter",),
                       what="the F counter to stop")
