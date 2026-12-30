Import("env")

from pathlib import Path

targets = set(COMMAND_LINE_TARGETS)
compile_targets = {"buildprog", "upload", "program", "uploadota", "checkprogsize", "size"}

if not targets or targets.intersection(compile_targets):
    counter_file = Path(env["PROJECT_DIR"]) / "build_number.txt"

    try:
        current_build = int(counter_file.read_text().strip())
    except (OSError, ValueError) as error:
        raise RuntimeError("Unable to read build_number.txt") from error

    next_build = current_build + 1
    temporary_file = counter_file.with_suffix(".tmp")
    temporary_file.write_text(f"{next_build}\n")
    temporary_file.replace(counter_file)

    env.Append(CPPDEFINES=[("VERSION_BUILD", next_build)])
    print(f"ESP32 firmware version build: {next_build}")
