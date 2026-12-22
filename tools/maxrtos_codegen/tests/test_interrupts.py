"""Tests for partition-owned interrupts (partitions[].interrupts)."""

from __future__ import annotations

import pytest

from maxrtos_codegen.generators.c_config import generate_header, generate_source
from maxrtos_codegen.generators.limits import limit_definitions
from maxrtos_codegen.schema import ConfigError, load_config

from test_partition_data import _raw


def _config(a=None, b=None):
    raw = _raw()
    for partition, interrupts in zip(raw["partitions"], (a, b)):
        if interrupts is not None:
            partition["interrupts"] = interrupts
    return raw


def test_no_interrupts_adds_nothing():
    cfg = load_config(_raw())
    assert "maxrtos_irq" not in generate_source(cfg, "m.json")
    assert "IRQ" not in generate_header(cfg, "m.json")
    assert cfg.limits.max_irq_lines is None


def test_generated_output_registers_each_line():
    cfg = load_config(_config([37, 38], [0]))
    source = generate_source(cfg, "m.json")
    assert '#include "maxrtos/kernel/irq.h"' in source
    assert "maxrtos_irq_pool_init();" in source
    for irq, name in ((37, "a"), (38, "a"), (0, "b")):
        assert f"maxrtos_irq_register( {irq}U, PARTITION_ID_{name} )" in source
    assert ("MAXRTOS_MAX_IRQ_LINES", 3) in limit_definitions(cfg.limits)


@pytest.mark.parametrize("a, b", [
    (5, None),
    ([-1], None),
    ([240], None),
    ([True], None),
    (["5"], None),
    ([5, 5], None),
    ([5], [5]),
    (list(range(17)), None),
])
def test_bad_interrupts_rejected(a, b):
    with pytest.raises(ConfigError):
        load_config(_config(a, b))
