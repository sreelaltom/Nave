"""The @group@ commands."""
from core.model import Data
@imports@

COMMANDS = {
@branches@
}


def run(data: Data, command: str, argument: str) -> str:
    report = COMMANDS.get(command)
    return report(data, argument) if report else "unknown command " + command
