"""Exercise the same foliage test used by native, portable and browser captures."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from card_tint import fog_card_error


def band(pine, grass, other=0):
    return [pine] * 10000 + [grass] * 1600 + [other] * (480 * 101 - 11600)


class FogCardTests(unittest.TestCase):
    day = band(10, 13)
    painted = band(80, -22)
    fog = band(-5, -4)
    tinted = band(15, -14)
    clear = bytes(480 * 101)

    def test_pale_grass_and_bright_grass(self):
        # A clear grass shift of 35 is typical of the Deferred river view.
        for grass in (-22, -42):
            self.assertIsNone(fog_card_error(self.day, band(80, grass), self.fog, self.tinted, self.clear))

    def test_missing_or_sparse_reference(self):
        for missing in (self.day, band(80, 13), band(10, -22), band(80, 13)[:-100] + [-95] * 100):
            self.assertIsNotNone(fog_card_error(self.day, missing, self.fog, self.tinted, self.clear))

    def test_changes_in_light_alone(self):
        self.assertIsNotNone(fog_card_error(band(-45, 45), band(0, 0), self.fog, self.tinted, self.clear))

    def test_attenuation_at_both_sets_of_cards(self):
        for wrong in (self.fog, self.painted, band(15, -4), band(-5, -14), band(15, 6),
                      band(65, -14), band(15, -39), band(15, -14, 60)):
            self.assertIsNotNone(fog_card_error(self.day, self.painted, self.fog, wrong, self.clear))

    def test_clipping_can_mimic_attenuation(self):
        for start, size in [(0, 10000), (10000, 1600)]:
            clipped = bytearray(self.clear)
            clipped[start:start + size] = bytes([255]) * size
            self.assertIsNotNone(fog_card_error(self.day, self.painted, self.fog, self.tinted, clipped))

    def test_same_mean_in_wrong_places(self):
        # Half the grass patches disappear. Doubling the tint in the rest
        # keeps the mean unchanged and leaves the pine signal intact.
        moved = band(15, -4)
        moved[10000:10800] = [-24] * 800
        self.assertEqual(sum(moved), sum(self.tinted))
        self.assertIsNotNone(fog_card_error(self.day, self.painted, self.fog, moved, self.clear))
