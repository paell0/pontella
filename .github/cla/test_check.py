import unittest
from unittest.mock import patch

from check import HYPRLAND, OWNER, STATEMENT, pages, verify


def signature(uid, number=35):
    return {"body": STATEMENT, "user": {"id": uid, "type": "User"},
            "updated_at": "2027-01-01",
            "html_url": f"https://github.com/paell0/pontella/pull/{number}#issuecomment-456"}


class TestCLA(unittest.TestCase):
    def test_owner_needs_no_history(self):
        with patch("check.api") as api:
            self.assertFalse(verify(36, [(OWNER, "paell0")], pages("issues/comments"))[0])
            api.assert_not_called()

    def test_carried_contribution(self):
        self.assertEqual(verify(35, [(OWNER, "paell0")], [signature(OWNER)])[0], dict([HYPRLAND]))
        self.assertFalse(verify(35, [HYPRLAND], [signature(HYPRLAND[0])])[0])

    def test_reuse_across_prs_and_renames(self):
        comment = signature(1, 42)
        for number, name in [(42, "one"), (42, "new-name"), (53, "new-name")]:
            missing, records = verify(number, [(1, name)], [comment])
            self.assertFalse(missing)
            self.assertEqual(records, [(1, comment["html_url"], comment["updated_at"])])

    def test_every_author(self):
        people = [(1, "one"), (2, "two")]
        comments = [signature(1), signature(1)]
        self.assertEqual(verify(42, people, comments)[0], {2: "two"})
        comments.append(signature(2, 42))
        self.assertFalse(verify(42, people, comments)[0])

    def test_invalid_signatures(self):
        for change in ({"body": STATEMENT.replace("v2.0", "v1.0")},
                       {"body": STATEMENT + " except commercial use"},
                       {"user": {"type": "Bot", "id": 1}}, {"user": None},
                       {"html_url": "https://github.com/paell0/pontella/issues/1#issuecomment-2"},
                       {"html_url": "https://github.com/other/project/pull/42#issuecomment-2"}):
            self.assertTrue(verify(42, [(1, "one")], [signature(1) | change])[0])

    def test_paginated_history(self):
        with patch("check.api", side_effect=[[signature(2)] * 100, [signature(1)]]) as api:
            self.assertFalse(verify(42, [(1, "one")], pages("issues/comments"))[0])
            api.assert_called_with("issues/comments?per_page=100&page=2")


if __name__ == "__main__":
    unittest.main()
