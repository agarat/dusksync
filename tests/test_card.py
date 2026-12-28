import struct
import unittest
from zoneinfo import ZoneInfo

from dusksync import card, save
from samples import (BLOCK, EMPTY, OTHER, as_port, bat, card_without_save, directory, entry, gci, make_card, slot,
                     ticks, zelda_card)
from samples import save as save_data

GAME = b"GZ2E01"
ZELDA = bytes([5]) * BLOCK + bytes([8]) * BLOCK + bytes([6]) * BLOCK
NEW = b"a" * BLOCK + b"b" * BLOCK + b"c" * BLOCK


class CardTest(unittest.TestCase):
    def fails(self, code, function, *args):
        with self.assertRaises(save.SaveError) as caught:
            function(*args)
        self.assertEqual(caught.exception.code, code)


class ExtractTest(CardTest):
    def test_follows_block_chain_of_newest_directory(self):
        self.assertEqual(card.extract(make_card(), GAME), entry() + ZELDA)

    def test_falls_back_when_newest_directory_is_corrupt(self):
        content = bytearray(make_card())
        content[0x4000 + 0x30] ^= 1
        self.assertEqual(card.extract(bytes(content), GAME), entry(first=7, count=1) + bytes([7]) * BLOCK)

    def test_rejects_unusable_cards(self):
        def broken(*offsets):
            content = bytearray(make_card())
            for offset in offsets:
                content[offset] ^= 1
            return bytes(content)

        for name, content in {"header": broken(0x10), "both directories": broken(0x2030, 0x4030),
                              "both block maps": broken(0x6010, 0x8010), "truncated": make_card()[:-1]}.items():
            with self.subTest(name):
                self.fails("card_damaged", card.extract, content, GAME)

    def test_rejects_chain_that_disagrees_with_block_count(self):
        content = make_card()
        for chain in ({5: 8, 8: 0xFFFF, 7: 0xFFFF}, {5: 8, 8: 6, 6: 9, 9: 0xFFFF}, {5: 8, 8: 4000}):
            with self.subTest(chain):
                self.fails("card_damaged", card.extract, content[:0x6000] + bat(3, chain) + content[0x8000:], GAME)

    def test_card_without_the_game_has_no_save(self):
        self.assertIsNone(card.extract(make_card(), b"GZ2P01"))
        self.assertIsNone(card.extract(card_without_save(), GAME))


class InsertTest(CardTest):
    def test_new_save_is_read_back_with_the_cards_own_first_block(self):
        content = card.insert(make_card(), entry(first=40, mtime=200) + NEW)
        self.assertEqual(card.extract(content, GAME), entry(first=5, mtime=200) + NEW)

    def test_only_touches_old_directory_and_own_blocks(self):
        before = make_card()
        after = card.insert(before, entry(mtime=200) + NEW)
        changed = {i // BLOCK for i in range(len(before)) if before[i] != after[i]}
        self.assertEqual(changed, {1, 5, 6, 8})
        self.assertEqual(len(after), len(before))

    def test_writes_directory_with_valid_checksum_and_next_counter(self):
        content = card.insert(make_card(), entry(mtime=200) + NEW)
        self.assertEqual(content[0x2000:0x4000], directory(3, entry(mtime=200), OTHER))

    def test_rejects_saves_of_another_size(self):
        self.fails("save_damaged", card.insert, make_card(), entry(count=2) + NEW[:2 * BLOCK])
        self.fails("save_damaged", card.insert, make_card(), entry() + NEW[:-1])

    def test_adds_the_save_to_a_card_that_lacks_it(self):
        before = card_without_save(used=(5, 7))
        after = card.insert(before, entry(first=40, mtime=200) + NEW)
        self.assertEqual(card.extract(after, GAME), entry(first=6, mtime=200) + NEW)
        self.assertEqual(after[0x2000:0x4000], directory(3, OTHER, entry(first=6, mtime=200)))
        chain = {5: 0xFFFF, 7: 0xFFFF, 6: 8, 8: 9, 9: 0xFFFF}
        self.assertEqual(after[0x8000:0xA000], bat(4, chain, free=54, last=9))
        changed = {i // BLOCK for i in range(len(before)) if before[i] != after[i]}
        self.assertEqual(changed, {1, 4, 6, 8, 9})

    def test_full_cards_are_left_alone(self):
        self.fails("card_full", card.insert, card_without_save(used=range(5, 62)), entry() + NEW)
        many = card_without_save()
        many = many[:0x4000] + directory(2, *[OTHER] * 127) + many[0x6000:]
        self.fails("card_full", card.insert, many, entry() + NEW)


class ClockTest(unittest.TestCase):
    # 60.75 MHz on the Wii, 40.5 MHz in the .gci: 10 s and 20 s on each clock.
    wii = save_data(slot(607_500_000, 1_215_000_000), slot(5, 7, name=b""), slot(5, 7, intact=False))
    gamecube = save_data(slot(405_000_000, 810_000_000), slot(5, 7, name=b""), slot(5, 7, intact=False))

    def test_extract_converts_only_valid_used_slots(self):
        self.assertEqual(card.extract(zelda_card(self.wii), GAME)[64:], self.gamecube)

    def test_insert_converts_to_wii_clock(self):
        content = card.insert(zelda_card(bytes(4 * BLOCK)), entry(count=4) + self.gamecube)
        self.assertEqual(content[10 * BLOCK:14 * BLOCK], self.wii)

    def test_repeated_round_trips_do_not_drift(self):
        for value in range(1_000_000, 1_000_006):
            with self.subTest(value):
                content = entry(first=10, count=4) + save_data(slot(value, value), EMPTY, EMPTY)
                self.assertEqual(card.extract(card.insert(zelda_card(bytes(4 * BLOCK)), content), GAME), content)


class PortTest(unittest.TestCase):
    zone = ZoneInfo("America/Santiago")

    def test_utc_ports_are_converted_with_daylight_saving(self):
        for utc, local in (((2026, 12, 27, 22, 57), (2026, 12, 27, 19, 57)), ((2026, 7, 1, 2, 0), (2026, 6, 30, 22, 0))):
            with self.subTest(local):
                port, canonical = gci(1, date=ticks(*utc)), gci(1, date=ticks(*local))
                self.assertEqual(save.from_port(as_port(port), self.zone), canonical)
                self.assertEqual(save.to_utc_port(canonical, self.zone), port)

    def test_the_repeated_hour_keeps_the_same_canonical_save(self):
        for hour in (2, 3, 4):  # daylight saving ends on 2026-04-05 at 03:00 UTC
            with self.subTest(hour):
                canonical = save.from_port(gci(1, date=ticks(2026, 4, 5, hour, 30)), self.zone)
                self.assertEqual(save.from_port(save.to_utc_port(canonical, self.zone), self.zone), canonical)

    def test_local_ports_only_get_their_checksum_fixed(self):
        self.assertEqual(save.from_port(as_port(gci(1)), None), gci(1))

    def test_absurd_dates_do_not_fail(self):
        for value in (0, 5, 2**64 - 1):
            with self.subTest(value):
                content = save.from_port(gci(1, date=value), self.zone)
                save.to_utc_port(content, self.zone)
                self.assertEqual(save.describe(content)[0].name, "Link")


class CheckTest(CardTest):
    def test_tells_apart_what_is_wrong(self):
        good = gci(1)
        damaged = bytearray(good)
        damaged[64 + 0x4008 + 4] ^= 1
        damaged[64 + 0x6008 + 4] ^= 1
        for code, content in {"wrong_region": gci(1, game=b"GZ2P"), "not_a_save": good[:-1],
                              "empty_save": bytes(damaged)}.items():
            with self.subTest(code):
                self.fails(code, save.check, content, "USA")
        self.fails("not_a_save", save.check, b"GALE" + good[4:], "USA")
        save.check(good, "USA")
        save.check(gci(1, game=b"GZ2P"), "EUR")

    def test_describes_each_used_slot(self):
        found = save.describe(gci(123, date=ticks(2026, 12, 27, 19, 58)))
        self.assertEqual([(s.number, s.name, s.rupees, s.played, f"{s.saved:%Y-%m-%d %H:%M}") for s in found],
                         [(1, "Link", 123, 20, "2026-12-27 19:58")])


if __name__ == "__main__":
    unittest.main()
