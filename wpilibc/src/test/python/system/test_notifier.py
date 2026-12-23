# Copyright (c) FIRST and other WPILib contributors.
# Open Source Software; you can modify and/or share it under the terms of
# the WPILib BSD license file in the root directory of this project.

import functools
import threading
import weakref

import pytest

from wpilib import Notifier
from wpilib.simulation import (
    pause_timing,
    restart_timing,
    resume_timing,
    step_timing,
    step_timing_async,
)


@pytest.fixture(autouse=True)
def timing_setup():
    pause_timing()
    restart_timing()
    yield
    resume_timing()


def test_start_periodic_and_stop():
    class Callback:
        count = 0

        def __call__(self):
            self.count += 1

    callback = Callback()
    notifier = Notifier(callback)
    notifier.start_periodic(1.0)
    step_timing(10.0)
    notifier.stop()
    assert callback.count == 10
    step_timing(3.0)
    assert callback.count == 10


def test_set_callback_during_callback():
    started = threading.Event()
    resume = threading.Event()
    calls = []

    def run():
        started.set()
        resume.wait()
        calls.append("original")

    # Track the wrapper independently of the running Python frame.
    callback = functools.partial(run)
    lifetime = weakref.ref(callback)
    notifier = Notifier(callback)
    del callback
    notifier.start_periodic(1.0)
    step_timing_async(1.0)
    try:
        assert started.wait(5)
        notifier.set_callback(lambda: calls.append("replacement"))
        assert lifetime() is not None
    finally:
        resume.set()

    step_timing(1.0)
    notifier.stop()
    assert lifetime() is None
    assert calls == ["original", "replacement"]


def test_set_callback_allows_reentry():
    calls = []

    def original():
        calls.append("original")

    notifier = Notifier(original)
    # Replacing the last reference can run Python cleanup inside set_callback.
    weakref.finalize(original, notifier.set_callback, lambda: calls.append("final"))
    del original
    notifier.set_callback(lambda: calls.append("intermediate"))
    notifier.start_single(1.0)
    step_timing(10.0)
    assert calls == ["final"]
