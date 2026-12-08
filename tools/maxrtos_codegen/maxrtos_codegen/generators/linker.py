from __future__ import annotations

import pathlib
from types import SimpleNamespace

from jinja2 import Environment, FileSystemLoader, StrictUndefined

from ..schema import RtosConfig, select_kernel_region


_TEMPLATE_DIR = pathlib.Path(__file__).parent.parent / "templates"


def generate_linker_script(
    cfg: RtosConfig,
    config_path: str,
    min_heap_size: int = 0x200,
    min_stack_size: int = 0x400,
) -> str:
    """Generate the linker script.

    Raises ValueError if no memory region is left for kernel data.
    """
    env = Environment(
        loader=FileSystemLoader(str(_TEMPLATE_DIR)),
        undefined=StrictUndefined,
        trim_blocks=True,
        lstrip_blocks=True,
    )

    template = env.get_template("linker.ld.j2")

    stack_regions: dict[str, list] = {}

    for partition in cfg.partitions:
        # Offset order, to match the schema's packing.
        ordered = [
            partition.processes[i]
            for i in sorted(
                range(len(partition.processes)),
                key=lambda k: partition.stack_offsets[k],
            )
        ]
        stack_regions.setdefault(
            partition.stack_region,
            [],
        ).append(SimpleNamespace(
            name=partition.name,
            domain_size=partition.domain_size,
            data_size=partition.data_size,
            processes=ordered,
        ))

    kernel_region = select_kernel_region(cfg.memory, set(stack_regions.keys()))

    if kernel_region is None:
        raise ValueError(
            "no memory region available for kernel .data/.bss "
            "(all non-flash regions are used for partition stacks) -- "
            "add a dedicated region, e.g. 'dtcm'"
        )

    return template.render(
        config_path=config_path,
        memory=cfg.memory,
        stack_regions=stack_regions,
        kernel_region=kernel_region,
        min_heap_size=hex(min_heap_size),
        min_stack_size=hex(min_stack_size),
    )
