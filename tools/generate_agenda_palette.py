"""Generate native swatches from the day and agenda palettes."""
import json
from pathlib import Path
import re
import sys

source = Path(__file__).resolve().parents[1] / "resources/palettes/agenda.json"
colors = json.loads(source.read_text())
roles = ("near", "far", "window", "departure", "point")
if set(colors) != set(roles) or any(
    not re.fullmatch(r"#(?:00|55|aa|ff){3}", color, re.I) for color in colors.values()
):
    sys.exit(f"{source.name}: expected near, far, window, departure and point in Emery colors")
district = json.loads(source.with_name("day-zones.json").read_text())
district_roles = "sunrise bike plan bowl laptop home lamp moon coffee sun pack chair stars".split()
if set(district) != set(district_roles) or any(
    not re.fullmatch(r"#(?:00|55|aa|ff){3}", color, re.I) for color in district.values()
):
    sys.exit("day-zones.json: expected all district keys in Emery colors")


def light_ink(color):
    red, green, blue = (int(color[i:i+2], 16) for i in (1, 3, 5))
    return str(red * 299 + green * 587 + blue * 114 < 128000).lower()


lines = [f"#define AGENDA_{role.upper()} 0x{colors[role][1:]}" for role in roles]
for role in district_roles:
    color = district[role]
    lines.append(f"#define DISTRICT_{role.upper()} {{0x{color[1:]}, {light_ink(color)}}}")
Path(sys.argv[1]).write_text("\n".join(lines) + "\n")
