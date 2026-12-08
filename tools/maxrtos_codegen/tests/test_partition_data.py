"""Tests for per-partition globals (partitions[].data_size)."""

from __future__ import annotations

import pytest

from maxrtos_codegen.generators.c_config import generate_header, generate_source
from maxrtos_codegen.generators.linker import generate_linker_script
from maxrtos_codegen.schema import ConfigError, load_config


def _raw(data_size=None):
    def partition(pid, name):
        return {"id": pid, "name": name, "mpu": {}, "processes": [
            {"name": f"{name}1", "stack_size": "1K", "stack_alignment": "1K",
             "priority": 5}]}

    raw = {
        "module": {"name": "m"},
        "memory": {
            "flash": {"origin": "0x08000000", "size": "2M"},
            "dtcm": {"origin": "0x20000000", "size": "128K"},
            "sram": {"origin": "0x24000000", "size": "512K"},
        },
        "stack_region": "sram",
        "partitions": [partition(0, "a"), partition(1, "b")],
        "schedule": {"tick_period_ns": 1000000, "major_frame": [
            {"partition": 0, "duration_ticks": 2},
            {"partition": 1, "duration_ticks": 2},
        ]},
        "mpu": {"regions": [
            {"number": 0, "base": "0x08000000", "size": "2M",
             "access": "read_only", "executable": True},
            {"number": 2, "base": "0x20000000", "size": "128K",
             "access": "priv_read_write"},
            {"number": 3, "base": "0x24000000", "size": "512K",
             "access": "priv_read_write"},
        ]},
    }
    if data_size is not None:
        raw["partitions"][0]["data_size"] = data_size
    return raw


def test_data_size_grows_the_domain():
    a, b = load_config(_raw("64B")).partitions
    assert a.data_size == 64
    assert a.domain_size == 2048
    assert b.data_size == 0
    assert b.domain_size == 1024


def test_data_size_defaults_to_none():
    cfg = load_config(_raw())
    assert [p.data_size for p in cfg.partitions] == [0, 0]
    assert "PARTITION_DATA_" not in generate_header(cfg, "m.json")
    assert "memset" not in generate_source(cfg, "m.json")
    assert "_data_start" not in generate_linker_script(cfg, "m.json")


@pytest.mark.parametrize("bad", [-1, True, "lots"])
def test_bad_data_size_rejected(bad):
    with pytest.raises(ConfigError):
        load_config(_raw(bad))


def test_generated_output_places_and_zeroes_globals():
    cfg = load_config(_raw("64B"))

    header = generate_header(cfg, "m.json")
    assert "#define PARTITION_DATA_a " in header
    assert 'section( ".bss.maxrtos.partition.a" )' in header
    assert "PARTITION_DATA_b" not in header

    source = generate_source(cfg, "m.json")
    assert "memset( __partition_a_data_start, 0, 64U );" in source
    assert "__partition_b_data_start" not in source

    linker = generate_linker_script(cfg, "m.json")
    assert "*(.bss.maxrtos.partition.a)" in linker
    assert "__partition_a_data_end - __partition_a_data_start <= 64" in linker
    assert (linker.index("*(.partition_a_a1_stack)")
            < linker.index("*(.bss.maxrtos.partition.a)")
            < linker.index("        *(.bss*)\n"))
