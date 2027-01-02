"""python3 main.py DATA COMMAND ARGUMENT"""
import sys

from core.load import load
@imports@

GROUPS = {
@branches@
}


def main(path: str, command: str, argument: str) -> str:
    try:
        data = load(path)
    except (OSError, ValueError, KeyError) as error:
        return f"cannot read the data: {error}"
    group = GROUPS.get(command.split("-")[0])
    if group is None:
        return "unknown command " + command
    return group.run(data, command, argument)


if __name__ == "__main__":
    print(main(sys.argv[1], sys.argv[2], sys.argv[3]))
