import unittest

from check import HYPRLAND, OWNER, statement, verify

SHA = "a" * 40


def signature(uid, number=35, sha=SHA):
    return {"body": statement(number, sha), "user": {"id": uid, "type": "User"},
            "updated_at": "2027-01-01", "html_url": "https://github.com/"}


class TestCLA(unittest.TestCase):
    def test_owner_only(self):
        self.assertFalse(verify(36, SHA, [(OWNER, "paell0")], [])[0])

    def test_carried_contribution(self):
        for comment in (signature(OWNER), signature(1), signature(HYPRLAND[0], 28),
                        signature(HYPRLAND[0], sha="b" * 40)):
            self.assertEqual(verify(35, SHA, [(OWNER, "paell0")], [comment])[0], dict([HYPRLAND]))
        self.assertFalse(verify(35, SHA, [HYPRLAND], [signature(HYPRLAND[0])])[0])

    def test_every_author(self):
        people = [(1, "one"), (2, "two")]
        comments = [signature(1, 42), signature(1, 42)]
        self.assertEqual(verify(42, SHA, people, comments)[0], {2: "two"})
        comments.append(signature(2, 42))
        self.assertFalse(verify(42, SHA, people, comments)[0])
        comments[-1]["body"] += " except commercial use"
        self.assertTrue(verify(42, SHA, people, comments)[0])


if __name__ == "__main__":
    unittest.main()
