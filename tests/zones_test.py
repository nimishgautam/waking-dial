"""Exercise the same generator used by the watch build."""
import json
from pathlib import Path
import unittest

from tools.generate_zones import generate


class ZonesTest(unittest.TestCase):
    def setUp(self):
        path = Path(__file__).resolve().parents[1] / "resources/day-zones.json"
        self.data = json.loads(path.read_text())
        self.data["weekday"] = [
            {"start": "06:00", "end": "22:00", "icon": "sun"},
            {"start": "22:00", "end": "06:00", "icon": "moon", "rest": True},
        ]
        self.data["weekend"] = [
            {"start": "06:00", "end": "08:30", "icon": "sunrise"},
            {"start": "08:30", "end": "10:00", "icon": "coffee"},
            {"start": "10:00", "end": "20:00", "icon": "sun"},
            {"start": "20:00", "end": "23:00", "icon": "stars"},
            {"start": "23:00", "end": "06:00", "icon": "moon", "rest": True},
        ]

    def test_overlap_preserves_neighbour(self):
        coffee, sun = self.data["weekend"][1:3]
        coffee.update(start="08:00", end="10:00")
        sun.update(start="09:30", end="13:30")
        self.data["weekend"][3]["start"] = "13:30"
        output = generate(self.data)
        self.assertIn("{120, 2, false, ART_COFFEE, COLOR_COFFEE, 240}", output)
        self.assertIn("{210, 3, false, ART_SUN, COLOR_SUN, 450}", output)

    def test_midnight(self):
        evening, night = self.data["weekend"][-2:]
        evening["end"] = "00:45"
        night["start"] = "00:15"
        output = generate(self.data)
        self.assertIn("{840, 4, false, ART_STARS, COLOR_STARS, 1125}", output)
        self.assertIn("{1095, 5, true, ART_MOON, COLOR_MOON, 1440}", output)

    def test_invalid_edits(self):
        coffee = self.data["weekend"][1]
        for end in ("08:30", "09:59", "25:00", "sunset"):
            coffee["end"] = end
            with self.assertRaisesRegex(ValueError, "weekend row 2"):
                generate(self.data)


if __name__ == "__main__":
    unittest.main()
