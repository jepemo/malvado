#!/usr/bin/env python3
"""Build and check disposable milestone 1 scheduler links."""

import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
BASE = [
    "src/core/clock.c",
    "src/core/schedule.c",
    "src/core/context.c",
    "src/core/game_path.c",
    "src/core/entropy.c",
]
OPTIONAL = [
    "src/core/text.c",
    "src/core/graphic.c",
    "src/core/animation.c",
    "src/core/camera.c",
    "src/core/collision.c",
]
TESTS = [
    "tests/process.c",
    "tests/process_handle.c",
    "tests/termination_reason.c",
    "tests/message_ownership.c",
    "tests/resource_ownership.c",
]
OPTIONAL_SYMBOLS = (
    "mv_animation_create", "mv_animation_retain", "mv_animation_destroy",
    "mv_animation_count", "mv_animation_sample", "mv_animation_advance",
    "malvado_animation_finished", "mv_camera_init", "mv_camera_set",
    "mv_camera_move", "mv_camera_project", "mv_camera_center",
    "mv_camera_follow_step", "mv_camera_clip", "mv_graphic_rect",
    "mv_graphic_circle", "mv_graphic_sprite", "mv_text_aligned_x",
    "mv_rect_overlaps", "mv_rect_contains", "mv_collision_bounds",
    "mv_collision_overlap", "mv_collision_world_create",
    "mv_collision_world_destroy", "mv_collision_world_add_rect",
    "mv_collision_world_move", "mv_collision_world_query", "mv_text_create",
    "mv_text_update", "mv_text_read", "mv_text_destroy",
    "mv_camera_main", "mv_camera_create", "mv_camera_get", "mv_camera_put",
    "mv_camera_close", "mv_process_camera_set", "mv_process_camera_get",
    "mv_process_camera_resolve", "mv_process_region_set", "mv_process_region_get",
    "mv_process_scroll_set", "mv_process_scroll_get", "mv_process_view_clip",
    "mv_process_view_offset", "mv_process_animation_clock_set",
    "mv_process_animation_clock_get", "mv_process_animation_clock_clear",
    "malvado_process_animation_finished", "malvado_process_visual_set",
    "malvado_process_visual_animation_set", "malvado_process_visual_animation_uses",
    "malvado_process_visual_get", "mv_process_draw_count", "mv_process_draw_clear",
    "malvado_process_draw_owned", "malvado_process_draw_visit", "mv_process_draw_box",
    "mv_process_draw_circle", "mv_process_draw_line", "mv_process_draw_text",
    "mv_process_draw_text_aligned", "mv_process_graphic_set", "mv_process_graphic_get",
    "mv_process_graphic_clear", "mv_process_collider_bind", "mv_process_collider_set",
    "mv_process_collider_clear", "mv_process_collider_test", "mv_process_collider_first",
    "mv_process_collider_find", "mv_process_world_query", "mv_process_world_move",
    "mv_process_world_query_selected", "mv_process_world_move_selected",
    "mv_process_draw_order", "mv_text_entry_create", "mv_text_entry_update",
    "mv_text_entry_read", "mv_text_entry_remove", "malvado_text_entry_bind",
    "malvado_text_entry_binding", "malvado_text_entries_draw", "mv_text_entries",
)
REMOVE_FUNCTIONS = (
    "mv_camera_main", "mv_camera_create", "mv_camera_get", "mv_camera_put",
    "mv_camera_close", "mv_process_camera_set", "mv_process_camera_get",
    "mv_process_camera_resolve", "mv_process_region_set", "mv_process_region_get",
    "mv_process_scroll_set", "mv_process_scroll_get", "mv_process_view_clip",
    "mv_process_view_offset", "mv_process_animation_clock_set",
    "mv_process_animation_clock_get", "malvado_process_animation_finished",
    "mv_process_animation_clock_clear", "malvado_process_visual_set",
    "malvado_process_visual_animation_set", "malvado_process_visual_animation_uses",
    "malvado_process_visual_get", "mv_process_draw_count", "mv_process_draw_clear",
    "malvado_process_draw_owned", "malvado_process_draw_visit", "mv_process_draw_box",
    "mv_process_draw_circle", "mv_process_draw_line", "mv_process_draw_text",
    "mv_process_draw_text_aligned", "mv_process_graphic_set", "mv_process_graphic_get",
    "mv_process_graphic_clear", "mv_process_collider_bind", "mv_process_collider_set",
    "mv_process_collider_clear", "mv_process_collider_test", "mv_process_collider_first",
    "mv_process_collider_find", "mv_process_world_query", "mv_process_world_move",
    "mv_process_world_query_selected", "mv_process_world_move_selected",
    "mv_process_draw_order", "mv_text_entry_create", "mv_text_entry_update",
    "mv_text_entry_read", "mv_text_entry_remove", "malvado_text_entry_bind",
    "malvado_text_entry_binding", "malvado_text_entries_draw", "mv_text_entries",
    "camera_value", "camera_copy_valid", "release_draw_commands",
    "release_graphic_data", "refresh_collider", "collider_candidates",
    "release_text_entries", "find_text_entry", "draw_info_less",
    "draw_sift_down", "sort_draw_info",
)
ANCHORS = (
    "        mv_animation_destroy(p->items[i].animation);\n",
    "        release_graphic_data(&p->items[i]);\n",
    "        release_draw_commands(&p->items[i]);\n",
    "    release_text_entries(p, 0, 1);\n",
)
TICK_ANCHORS = (
    "        mv_animation_destroy(p->items[i].animation);\n",
    "        release_graphic_data(&p->items[i]);\n",
    "        release_draw_commands(&p->items[i]);\n",
    "        release_text_entries(p, lineage->id, 0);\n",
    "    /* Cleanup callbacks may change another process's status or clock. Apply\n"
    "     * the final end-of-tick state, including newly assigned-clock skips. */\n"
    "    for (size_t i = 0; i < p->count; ++i) {\n"
    "        Process *item = &p->items[i];\n"
    "        if (item->animation && !item->killed && item->status == MV_PROCESS_RUNNING &&\n"
    "            item->animation_tick < p->ticks) {\n"
    "            if (!mv_animation_advance(item->animation, &item->animation_state, item->animation_rate))\n"
    "                result = MV_INVALID_ARGUMENT;\n"
    "            if (item->visual_sample) {\n"
    "                MvAnimationSample sample;\n"
    "                MvCollisionShape shape;\n"
    "                if (!mv_animation_sample(item->animation, item->animation_state.elapsed_us, &sample) ||\n"
    "                    !item->visual_sample(item->graphic_data, sample.index, &shape))\n"
    "                    result = MV_INVALID_ARGUMENT;\n"
    "                else item->graphic.shape = shape;\n"
    "            }\n"
    "        }\n"
    "    }\n",
)


def run(command, **kwargs):
    print("+", shlex.join(map(str, command)), flush=True)
    subprocess.run(command, check=True, **kwargs)


def symbols(nm, archive):
    result = subprocess.run(nm + ["-g", str(archive)], check=True, text=True,
                            capture_output=True)
    return result.stdout


def defined_symbols(output):
    return {line.split()[-1].lstrip("_") for line in output.splitlines()
            if len(line.split()) >= 2 and line.split()[-2] in {"T", "D", "B", "R", "S"}}


def undefined_symbols(output):
    return {line.split()[-1].lstrip("_") for line in output.splitlines()
            if len(line.split()) >= 2 and line.split()[-2] == "U"}


def function_end(source, opening):
    depth = 0
    index = opening
    state = "code"
    while index < len(source):
        char = source[index]
        next_char = source[index + 1] if index + 1 < len(source) else ""
        if state == "code":
            if char == "/" and next_char == "*":
                state = "block-comment"
                index += 2
                continue
            if char == "/" and next_char == "/":
                state = "line-comment"
                index += 2
                continue
            if char == '"':
                state = "string"
            elif char == "'":
                state = "character"
            elif char == "{":
                depth += 1
            elif char == "}":
                depth -= 1
                if depth == 0:
                    return index + 1
        elif state in {"string", "character"}:
            if char == "\\":
                index += 2
                continue
            if (state == "string" and char == '"') or (state == "character" and char == "'"):
                state = "code"
        elif state == "block-comment" and char == "*" and next_char == "/":
            state = "code"
            index += 2
            continue
        elif state == "line-comment" and char == "\n":
            state = "code"
        index += 1
    raise SystemExit("source projection found an unterminated C function")


def remove_functions(source):
    ranges = []
    for name in REMOVE_FUNCTIONS:
        matches = list(re.finditer(rf"(?m)^{re.escape(name)}\s*\(", source))
        if len(matches) != 1:
            raise SystemExit(f"source projection function anchor drifted or duplicated: {name}")
        match = matches[0]
        opening = source.find("{", match.start())
        if opening < 0:
            raise SystemExit(f"source projection could not locate function body: {name}")
        declaration_separator = source.rfind("\n\n", 0, match.start())
        start = 0 if declaration_separator < 0 else declaration_separator + 2
        end = function_end(source, opening)
        while end < len(source) and source[end] == "\n":
            end += 1
        ranges.append((start, end, name))
    for start, end, name in sorted(ranges, reverse=True):
        if any(start < other_end and end > other_start
               for other_start, other_end, other_name in ranges if other_name != name):
            raise SystemExit(f"overlapping capability projection ranges near {name}")
        source = source[:start] + source[end:]
    return source


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", type=Path,
                        default=Path(tempfile.gettempdir()) / "malvado-scheduler-mod1")
    args = parser.parse_args()
    build = args.build_dir.resolve()
    if build == ROOT or ROOT in build.parents:
        parser.error("build directory must be outside the repository")
    build.mkdir(parents=True, exist_ok=True)

    cc = shlex.split(os.environ.get("CC", "cc"))
    ar = shlex.split(os.environ.get("AR", "ar"))
    nm = shlex.split(os.environ.get("NM", "nm"))
    compile_flags = ["-std=c11", "-O3", "-DNDEBUG", "-ffunction-sections",
                     "-fdata-sections", "-Isrc/include", "-Isrc/core"]
    fixture_flags = ["-std=c11", "-O3", "-ffunction-sections", "-fdata-sections",
                     "-Isrc/include", "-Isrc/core", "-Isrc"]
    projection_dir = build / "projection"
    projection_dir.mkdir(exist_ok=True)
    process_text = remove_functions((ROOT / "src/core/process.c").read_text())
    begin = process_text.index("void mv_processes_destroy(MvProcesses *p)")
    end = process_text.index("static MvResult spawn_related", begin)
    lifecycle = process_text[begin:end]
    for anchor in ANCHORS:
        if lifecycle.count(anchor) != 1:
            raise SystemExit(f"source projection anchor drifted or duplicated: {anchor.strip()}")
        lifecycle = lifecycle.replace(anchor,
            "        /* capability state is unavailable in this experiment */\n", 1)
    process_text = process_text[:begin] + lifecycle + process_text[end:]
    tick_start = process_text.index("MvResult mv_process_tick(MvContext *ctx)")
    tick = process_text[tick_start:]
    for anchor in TICK_ANCHORS:
        if tick.count(anchor) != 1:
            raise SystemExit(f"tick projection anchor drifted or duplicated: {anchor.splitlines()[0].strip()}")
        tick = tick.replace(anchor,
            "        /* capability state is unavailable in this experiment */\n" if len(anchor) < 100
            else "    /* Capability clocks are absent from this experiment. */\n", 1)
    process_text = process_text[:tick_start] + tick
    projected = projection_dir / "process_scheduler.c"
    projected.write_text(process_text)

    fixture = build / "fixture.o"
    run(cc + fixture_flags + ["-c", "tools/experiments/mod1/fixture.c", "-o", fixture], cwd=ROOT)

    def make_archive(name, sources, handle_allocation_hook=False):
        objdir = build / f"{name}-objects"
        objdir.mkdir(exist_ok=True)
        objects = []
        for index, source in enumerate(sources):
            source_path = (projection_dir / "process_scheduler.c"
                           if source == "src/core/process.c" and name.startswith("scheduler")
                           else ROOT / source)
            obj = objdir / f"{index:02d}-{Path(source).stem}.o"
            flags = ["-Dcalloc=test_handle_calloc"] if (
                handle_allocation_hook and source == "src/core/process.c") else []
            run(cc + compile_flags + flags + ["-c", source_path, "-o", obj], cwd=ROOT)
            objects.append(obj)
        archive = build / f"lib{name}.a"
        if archive.exists():
            archive.unlink()
        run(ar + ["rcs", archive] + objects)
        return archive

    scheduler_sources = BASE + ["src/core/process.c"]
    scheduler = make_archive("scheduler", scheduler_sources)
    members = subprocess.run(ar + ["-t", scheduler], check=True, text=True,
                             capture_output=True).stdout.splitlines()
    members = [member for member in members if not member.startswith("__.SYMDEF")]
    expected_members = [f"{index:02d}-{Path(source).stem}.o"
                        for index, source in enumerate(scheduler_sources)]
    if members != expected_members:
        raise SystemExit(f"unexpected scheduler archive members: {members}")
    combined = make_archive("combined", OPTIONAL + BASE + ["src/core/process.c"])
    combined_symbols = defined_symbols(symbols(nm, combined))
    missing = sorted(set(OPTIONAL_SYMBOLS) - combined_symbols)
    if missing:
        raise SystemExit(f"combined control archive lacks expected symbols: {missing}")
    optional_members = {f"{index:02d}-{Path(source).stem}.o"
                        for index, source in enumerate(OPTIONAL)}
    optional_symbols = set(OPTIONAL_SYMBOLS)
    for member in optional_members:
        exports = defined_symbols(symbols(nm, build / "combined-objects" / member))
        if not exports:
            raise SystemExit(f"optional object has no detectable exports: {member}")
        optional_symbols.update(exports)
    handle_archives = {
        "scheduler": make_archive("scheduler-handle", scheduler_sources, True),
        "combined": make_archive("combined-handle", OPTIONAL + BASE + ["src/core/process.c"], True),
    }
    for archive in (scheduler, handle_archives["scheduler"]):
        output = symbols(nm, archive)
        forbidden = (defined_symbols(output) | undefined_symbols(output)) & optional_symbols
        if forbidden:
            raise SystemExit(f"optional symbols in {archive.name}: {sorted(forbidden)}")

    sizes = {"scheduler-archive": scheduler.stat().st_size,
             "combined-archive": combined.stat().st_size,
             "scheduler-handle-archive": handle_archives["scheduler"].stat().st_size,
             "combined-handle-archive": handle_archives["combined"].stat().st_size}
    for name, archive in (("scheduler", scheduler), ("combined", combined)):
        executable = build / name
        map_file = build / f"{name}.map"
        run(cc + [fixture, archive, "-lm", f"-Wl,-map,{map_file}",
                  "-o", executable], cwd=ROOT)
        run([executable])
        sizes[name + "-executable"] = executable.stat().st_size
        map_text = map_file.read_text()
        mapped = {member for member in optional_members if f"({member})" in map_text}
        expected = set() if name == "scheduler" else optional_members
        if mapped != expected:
            raise SystemExit(f"unexpected optional objects in {map_file.name}: {sorted(mapped)}"
                             f" (expected {sorted(expected)})")
        for test_source in TESTS:
            test_name = Path(test_source).stem
            test_object = build / f"{name}-{test_name}.o"
            test_executable = build / f"{name}-{test_name}"
            test_map = build / f"{name}-{test_name}.map"
            run(cc + fixture_flags + ["-c", test_source, "-o", test_object], cwd=ROOT)
            test_archive = handle_archives[name] if test_name == "process_handle" else archive
            run(cc + [test_object, test_archive, "-lm", f"-Wl,-map,{test_map}",
                      "-o", test_executable], cwd=ROOT)
            run([test_executable])
            print(f"{name} {test_name}: passed", flush=True)
    print("sizes in bytes: " + ", ".join(f"{name}={size}" for name, size in sizes.items()))
    print(f"scheduler and combined links and C lifecycle tests passed; artifacts: {build}")


if __name__ == "__main__":
    main()
