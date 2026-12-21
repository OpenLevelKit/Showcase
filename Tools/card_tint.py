"""Compare foliage in matched red-minus-blue strips without an image dependency."""
from statistics import correlation


def fog_card_error(day, day_cards, fog, fog_cards, clipped):
    """Return the first problem in a pair of 480 by 101 forest strips."""
    if any(len(band) != 480 * 101 for band in (day, day_cards, fog, fog_cards, clipped)):
        return "Expected matching forest strips"

    reference = [b - a for a, b in zip(day, day_cards)]
    through = [b - a for a, b in zip(fog, fog_cards)]
    # The sunlit grass is paler on Deferred. Look for a shift toward the
    # correct colour AND that colour in the result, across a broad area.
    for name, sign, minimum in (("pine", 1, 6000), ("grass", -1, 900)):
        mask = [i for i, tint in enumerate(day_cards)
                if sign * reference[i] > 25 and sign * tint > 12]
        if len(mask) < minimum:
            return f"Missing {name} reference tint ({len(mask)} samples)"
        # Most of the very same patches must still change in the right
        # direction, with a weaker signal. Clipping a channel at white
        # can mimic attenuation, so don't credit saturated patches.
        matched = sum(not clipped[i] and 3 < sign * through[i] < .8 * sign * reference[i]
                      for i in mask)
        if matched < .75 * len(mask):
            return f"Expected attenuated {name} tint through fog ({matched}/{len(mask)} samples)"
    # Also detect new highlights away from either set of cards.
    if correlation(reference, through) <= .5:
        return "Fog highlight moved off the card locations"
    return None
